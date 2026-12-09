// SPDX-License-Identifier: GPL-2.0-or-later
//! Hardware (N-607): the devices on the buses, Bluetooth, audio (WirePlumber), displays (kscreen-doctor) and power (UPower,
//! power-profiles-daemon). None is held: each changes only this machine and the opposite call undoes it. In a VM some of these
//! have nothing to show (no Bluetooth adapter, no battery); they are checked on real hardware in Stage 9.

use nisse_mcp_core::{Guard, Output, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{ok, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![
        Box::new(Devices),
        Box::new(Bluetooth),
        Box::new(AudioStatus),
        Box::new(Volume),
        Box::new(Mute),
        Box::new(Displays),
        Box::new(SetDisplay),
        Box::new(Power),
        Box::new(Profile),
    ]
}

/// The power-profiles D-Bus interface: power-profiles-daemon's, and tuned's, which Fedora KDE ships (it has no powerprofilesctl).
const PROFILES: &str = "org.freedesktop.UPower.PowerProfiles";

fn profiles(rest: &[&str]) -> Vec<String> {
    let mut argv = strings(&[
        "gdbus", "call", "--system", "--dest", PROFILES, "--object-path", "/org/freedesktop/UPower/PowerProfiles",
    ]);
    argv.extend(rest.iter().map(|s| s.to_string()));
    argv
}

fn said(out: &Output) -> Value {
    json!({ "said": out.stdout.trim() })
}

macro_rules! simple_tool {
    ($ty:ident, $name:expr, $desc:expr, $undo:expr) => {
        impl $ty {
            const NAME: &'static str = $name;
            const DESC: &'static str = $desc;
            const UNDO: &'static str = $undo;
        }
    };
}

struct Devices;
simple_tool!(Devices, "list_hardware", "Lists the USB and PCI devices.", "Nothing to undo: it only reads.");
impl Tool for Devices {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        // a machine with no USB bus makes lsusb fail; that is an answer, not an error
        let usb = run.run(&strings(&["lsusb"]), None)?;
        let pci = run.run(&strings(&["lspci"]), None)?;
        Ok(json!({ "usb": usb.stdout.lines().collect::<Vec<_>>(), "pci": pci.stdout.lines().collect::<Vec<_>>() }))
    }
}

/// A Bluetooth address: six pairs of hex digits.
fn address(a: &str) -> bool {
    let parts: Vec<&str> = a.split(':').collect();
    parts.len() == 6 && parts.iter().all(|p| p.len() == 2 && p.chars().all(|c| c.is_ascii_hexdigit()))
}

struct Bluetooth;
simple_tool!(
    Bluetooth,
    "bluetooth",
    "Bluetooth: list devices, turn the adapter on or off, pair, connect, disconnect or remove a device by its address.",
    "The opposite action (disconnect for connect, power-on for power-off, pair again for remove)."
);
impl Tool for Bluetooth {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "action": {"type": "string", "enum": ["list", "power-on", "power-off", "pair", "connect", "disconnect", "remove"]},
            "address": {"type": "string"}
        }, "required": ["action"]})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let argv = match text(input, "action")? {
            "list" => strings(&["bluetoothctl", "devices"]),
            "power-on" => strings(&["bluetoothctl", "power", "on"]),
            "power-off" => strings(&["bluetoothctl", "power", "off"]),
            action @ ("pair" | "connect" | "disconnect" | "remove") => {
                let a = text(input, "address")?;
                if !address(a) {
                    return Err(format!("{a:?} is not a Bluetooth address."));
                }
                strings(&["bluetoothctl", action, a])
            }
            other => return Err(format!("{other:?} is not a Bluetooth action.")),
        };
        Ok(said(&ok("bluetoothctl", run.run(&argv, None)?)?))
    }
}

struct AudioStatus;
simple_tool!(AudioStatus, "audio_status", "Shows the audio devices, streams and the default output.", "Nothing to undo: it only reads.");
impl Tool for AudioStatus {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        Ok(said(&ok("wpctl status", run.run(&strings(&["wpctl", "status"]), None)?)?))
    }
}

struct Volume;
simple_tool!(Volume, "set_volume", "Sets the default output's volume, 0 to 150 percent.", "Set it back with set_volume.");
impl Tool for Volume {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"percent": {"type": "integer", "minimum": 0, "maximum": 150}}, "required": ["percent"]})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let p = input["percent"].as_u64().filter(|p| *p <= 150).ok_or("percent must be 0 to 150.")?;
        ok("wpctl set-volume", run.run(&strings(&["wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", &format!("{p}%")]), None)?)?;
        Ok(json!({ "volume": p }))
    }
}

struct Mute;
simple_tool!(Mute, "set_mute", "Mutes or unmutes the default output.", "Call it again with the other value.");
impl Tool for Mute {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"muted": {"type": "boolean"}}, "required": ["muted"]})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let m = input["muted"].as_bool().ok_or("muted must be true or false.")?;
        let v = if m { "1" } else { "0" };
        ok("wpctl set-mute", run.run(&strings(&["wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", v]), None)?)?;
        Ok(json!({ "muted": m }))
    }
}

struct Displays;
simple_tool!(Displays, "display_info", "Shows the displays: outputs, modes, scale, position, which is on.", "Nothing to undo: it only reads.");
impl Tool for Displays {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let out = ok("kscreen-doctor", run.run(&strings(&["kscreen-doctor", "-j"]), None)?)?;
        serde_json::from_str(out.stdout.trim()).map_err(|e| format!("kscreen-doctor's answer was not JSON: {e}"))
    }
}

struct SetDisplay;
simple_tool!(
    SetDisplay,
    "set_display",
    "Changes one display: its mode (for example 1920x1080@60), its scale, or turns it on or off.",
    "Set the old mode or scale again (display_info shows it), or turn the output back on."
);
impl Tool for SetDisplay {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "output": {"type": "string"}, "mode": {"type": "string"}, "scale": {"type": "number"}, "enabled": {"type": "boolean"}
        }, "required": ["output"]})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let output = text(input, "output")?;
        if output.is_empty() || !output.chars().all(|c| c.is_ascii_alphanumeric() || c == '-' || c == '_') {
            return Err(format!("{output:?} is not an output name."));
        }
        let mut argv = strings(&["kscreen-doctor"]);
        if let Some(mode) = input["mode"].as_str() {
            if !mode.chars().all(|c| c.is_ascii_digit() || "x@.".contains(c)) {
                return Err(format!("{mode:?} is not a mode like 1920x1080@60."));
            }
            argv.push(format!("output.{output}.mode.{mode}"));
        }
        if let Some(scale) = input["scale"].as_f64() {
            if !(0.5..=4.0).contains(&scale) {
                return Err("scale must be 0.5 to 4.".into());
            }
            argv.push(format!("output.{output}.scale.{scale}"));
        }
        if let Some(on) = input["enabled"].as_bool() {
            argv.push(format!("output.{output}.{}", if on { "enable" } else { "disable" }));
        }
        if argv.len() == 1 {
            return Err("Say what to change: mode, scale or enabled.".into());
        }
        ok("kscreen-doctor", run.run(&argv, None)?)?;
        Ok(json!({ "output": output, "changed": argv[1..] }))
    }
}

struct Power;
simple_tool!(Power, "power_status", "Shows the batteries and power supply, and the power profile.", "Nothing to undo: it only reads.");
impl Tool for Power {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let up = run.run(&strings(&["upower", "-d"]), None)?;
        let argv = profiles(&["--method", "org.freedesktop.DBus.Properties.Get", PROFILES, "ActiveProfile"]);
        // a machine with no profile service (some VMs) has no profile: say so rather than fail
        let profile = match run.run(&argv, None) {
            Ok(out) if out.status == 0 => out.stdout.split('\'').nth(1).unwrap_or("unknown").to_string(),
            _ => "unknown".into(),
        };
        Ok(json!({ "upower": up.stdout.trim(), "profile": profile }))
    }
}

struct Profile;
simple_tool!(Profile, "set_power_profile", "Sets the power profile: power-saver, balanced or performance.", "Set the old profile again.");
impl Tool for Profile {
    fn name(&self) -> &'static str {
        Self::NAME
    }
    fn description(&self) -> &'static str {
        Self::DESC
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"profile": {"type": "string", "enum": ["power-saver", "balanced", "performance"]}}, "required": ["profile"]})
    }
    fn undo(&self) -> &'static str {
        Self::UNDO
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let p = text(input, "profile")?;
        if !["power-saver", "balanced", "performance"].contains(&p) {
            return Err(format!("{p:?} is not power-saver, balanced or performance."));
        }
        let value = format!("<'{p}'>");
        let argv = profiles(&["--method", "org.freedesktop.DBus.Properties.Set", PROFILES, "ActiveProfile", &value]);
        ok("the power profile service", run.run(&argv, None)?)?;
        Ok(json!({ "profile": p }))
    }
}
