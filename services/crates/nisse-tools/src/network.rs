// SPDX-License-Identifier: GPL-2.0-or-later
//! Network (N-606), through NetworkManager's command line: the state, a Wi-Fi scan, joining a network (the password goes to
//! nmcli on standard input, never on a command line other users can see), DNS servers, and VPN connections. None is held:
//! they change only this machine and are undone by the opposite call. Changes go through sudo: NetworkManager lets only an
//! active local session change a system connection, and a Claude session the daemon starts has none ("Insufficient
//! privileges" on a real machine).

use std::net::IpAddr;

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{list, ok, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(Status), Box::new(Scan), Box::new(Connect), Box::new(Dns), Box::new(Vpn), Box::new(PrivateNetwork)]
}

/// A connection or network name nmcli takes as one argument: anything but empty or starting with a dash.
fn name(word: &str, what: &str) -> Result<(), String> {
    if word.is_empty() || word.starts_with('-') || word.contains('\n') {
        Err(format!("{word:?} is not a {what}."))
    } else {
        Ok(())
    }
}

/// nmcli's terse lines: fields split on ':', where a ':' inside a field is written "\:".
fn terse(line: &str) -> Vec<String> {
    let mut fields = vec![String::new()];
    let mut chars = line.chars().peekable();
    while let Some(c) = chars.next() {
        match c {
            '\\' if chars.peek().is_some() => fields.last_mut().unwrap().push(chars.next().unwrap()),
            ':' => fields.push(String::new()),
            c => fields.last_mut().unwrap().push(c),
        }
    }
    fields
}

fn free() -> Guard {
    Guard::Free
}

struct Status;
impl Tool for Status {
    fn name(&self) -> &'static str {
        "network_status"
    }
    fn description(&self) -> &'static str {
        "Shows each network device, its kind, state and connection."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        free()
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let out = ok("nmcli", run.run(&strings(&["nmcli", "-t", "-f", "DEVICE,TYPE,STATE,CONNECTION", "device", "status"]), None)?)?;
        let devices: Vec<Value> = out
            .stdout
            .lines()
            .map(terse)
            .filter(|f| f.len() >= 4)
            .map(|f| json!({ "device": f[0], "type": f[1], "state": f[2], "connection": f[3] }))
            .collect();
        Ok(json!({ "devices": devices }))
    }
}

/// The private network the person picked at setup (N-928) and whether it is up: connected, starting, signed-out, stopped, not-installed or not-picked.
struct PrivateNetwork;
impl Tool for PrivateNetwork {
    fn name(&self) -> &'static str {
        "private_network_status"
    }
    fn description(&self) -> &'static str {
        "Says which private network the person picked at setup (Tailscale, Cloudflare WARP or a VPN file) and whether it is up, signed out, stopped or not installed."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        free()
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let out = ok("nisse-private-network", run.run(&strings(&["nisse-private-network", "status"]), None)?)?;
        let v: Value = serde_json::from_str(out.stdout.trim()).map_err(|_| "The private network status could not be read.".to_string())?;
        if v["state"].is_string() {
            Ok(v)
        } else {
            Err("The private network status could not be read.".into())
        }
    }
}

struct Scan;
impl Tool for Scan {
    fn name(&self) -> &'static str {
        "scan_wifi"
    }
    fn description(&self) -> &'static str {
        "Scans for Wi-Fi networks: name, signal, security, and the one in use."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        free()
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let argv = strings(&["nmcli", "-t", "-f", "SSID,SIGNAL,SECURITY,IN-USE", "device", "wifi", "list", "--rescan", "yes"]);
        let out = ok("nmcli", run.run(&argv, None)?)?;
        let networks: Vec<Value> = out
            .stdout
            .lines()
            .map(terse)
            .filter(|f| f.len() >= 4 && !f[0].is_empty())
            .map(|f| {
                json!({
                    "ssid": f[0], "signal": f[1].parse::<u32>().unwrap_or(0), "security": f[2], "in_use": f[3] == "*"
                })
            })
            .collect();
        Ok(json!({ "networks": networks }))
    }
}

struct Connect;
impl Tool for Connect {
    fn name(&self) -> &'static str {
        "connect_wifi"
    }
    fn description(&self) -> &'static str {
        "Joins a Wi-Fi network, with its password when it has one. The password is handed to NetworkManager directly and \
         kept in its own store."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"ssid": {"type": "string"}, "password": {"type": "string"}}, "required": ["ssid"]})
    }
    fn undo(&self) -> &'static str {
        "Join the network that was in use before, or remove the new connection with nmcli."
    }
    fn guard(&self, _input: &Value) -> Guard {
        free()
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let ssid = text(input, "ssid")?;
        name(ssid, "network name")?;
        match input["password"].as_str() {
            None => {
                ok("nmcli", run.run(&strings(&["sudo", "nmcli", "device", "wifi", "connect", ssid]), None)?)?;
            }
            Some(password) => {
                // a line end would add lines to the passwd-file below (review N-812d)
                if password.chars().any(char::is_control) {
                    return Err("The password holds a control character (a line end or a tab), so nothing was done.".into());
                }
                // a profile of that name is changed, not added again: a retry made duplicates, and `up id` could pick the stale one
                let known = ok("nmcli connection show", run.run(&strings(&["nmcli", "-t", "-f", "NAME", "connection", "show"]), None)?)?;
                let exists = known.stdout.lines().any(|line| terse(line).first().is_some_and(|n| n == ssid));
                let change = if exists {
                    strings(&["sudo", "nmcli", "connection", "modify", "id", ssid, "wifi-sec.key-mgmt", "wpa-psk"])
                } else {
                    strings(&[
                        "sudo", "nmcli", "connection", "add", "type", "wifi", "con-name", ssid, "ssid", ssid, "wifi-sec.key-mgmt", "wpa-psk",
                    ])
                };
                ok("nmcli connection", run.run(&change, None)?)?;
                let secret = format!("802-11-wireless-security.psk:{password}\n");
                let up = strings(&["sudo", "nmcli", "connection", "up", "id", ssid, "passwd-file", "/dev/stdin"]);
                ok("nmcli connection up", run.run(&up, Some(secret.as_bytes()))?)?;
            }
        }
        Ok(json!({ "connected": ssid }))
    }
}

struct Dns;
impl Tool for Dns {
    fn name(&self) -> &'static str {
        "set_dns"
    }
    fn description(&self) -> &'static str {
        "Sets the DNS servers of a connection (in place of the ones the network hands out) and brings it up again."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"connection": {"type": "string"}, "servers": {"type": "array", "items": {"type": "string"}}}, "required": ["connection", "servers"]})
    }
    fn undo(&self) -> &'static str {
        "Set them back with set_dns, or clear ipv4.dns and ignore-auto-dns with nmcli."
    }
    fn guard(&self, _input: &Value) -> Guard {
        free()
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let connection = text(input, "connection")?;
        name(connection, "connection name")?;
        let mut v4 = Vec::new();
        let mut v6 = Vec::new();
        for s in list(input, "servers")? {
            match s.parse::<IpAddr>() {
                Ok(IpAddr::V4(_)) => v4.push(s),
                Ok(IpAddr::V6(_)) => v6.push(s),
                Err(_) => return Err(format!("{s:?} is not an IP address.")),
            }
        }
        let mut argv = strings(&["sudo", "nmcli", "connection", "modify", "id", connection]);
        if !v4.is_empty() {
            argv.extend(["ipv4.dns".into(), v4.join(",")]);
        }
        if !v6.is_empty() {
            argv.extend(["ipv6.dns".into(), v6.join(",")]);
        }
        if !v4.is_empty() {
            argv.extend(strings(&["ipv4.ignore-auto-dns", "yes"]));
        }
        if !v6.is_empty() {
            argv.extend(strings(&["ipv6.ignore-auto-dns", "yes"]));
        }
        ok("nmcli connection modify", run.run(&argv, None)?)?;
        ok("nmcli connection up", run.run(&strings(&["sudo", "nmcli", "connection", "up", "id", connection]), None)?)?;
        Ok(json!({ "connection": connection, "ipv4": v4, "ipv6": v6 }))
    }
}

struct Vpn;
impl Tool for Vpn {
    fn name(&self) -> &'static str {
        "vpn"
    }
    fn description(&self) -> &'static str {
        "Imports a VPN (a WireGuard or OpenVPN file), or brings a VPN connection up or down."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "action": {"type": "string", "enum": ["import", "up", "down"]},
            "connection": {"type": "string"}, "file": {"type": "string"},
            "kind": {"type": "string", "enum": ["wireguard", "openvpn"]}
        }, "required": ["action"]})
    }
    fn undo(&self) -> &'static str {
        "Bring it down, or delete the imported connection with nmcli."
    }
    fn guard(&self, _input: &Value) -> Guard {
        free()
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let argv = match text(input, "action")? {
            "import" => {
                let file = text(input, "file")?;
                let kind = input["kind"].as_str().unwrap_or("wireguard");
                if !["wireguard", "openvpn"].contains(&kind) {
                    return Err(format!("{kind:?} is not wireguard or openvpn."));
                }
                strings(&["sudo", "nmcli", "connection", "import", "type", kind, "file", file])
            }
            action @ ("up" | "down") => {
                let connection = text(input, "connection")?;
                name(connection, "connection name")?;
                strings(&["sudo", "nmcli", "connection", action, "id", connection])
            }
            other => return Err(format!("{other:?} is not import, up or down.")),
        };
        let out = ok("nmcli", run.run(&argv, None)?)?;
        Ok(json!({ "said": out.stdout.trim() }))
    }
}
