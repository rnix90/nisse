// SPDX-License-Identifier: GPL-2.0-or-later
//! Devices (N-611): development boards on a serial port. List the ports, read what a board prints, and flash an ESP32 with
//! esptool. Ruling (the task's call): overwriting a board's firmware is a normal action, not a guarded one; it is the point of
//! the tool, and the board is the person's own bench.

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{ok, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(Ports), Box::new(Read), Box::new(Flash)]
}

/// A serial device: /dev/ttyUSBn, /dev/ttyACMn, /dev/ttySn or a /dev/serial/by-id link. Not a pseudo-terminal: that is the person's
/// own terminal, which a read would break and whose typing it would hand over (review N-812d).
fn serial(port: &str) -> bool {
    let num = |rest: &str| !rest.is_empty() && rest.chars().all(|c| c.is_ascii_digit());
    if let Some(name) = port.strip_prefix("/dev/serial/by-id/") {
        return !name.is_empty() && !name.contains('/') && !name.starts_with('.');
    }
    ["/dev/ttyUSB", "/dev/ttyACM", "/dev/ttyS"].iter().any(|p| port.strip_prefix(p).is_some_and(num))
}

struct Ports;
impl Tool for Ports {
    fn name(&self) -> &'static str {
        "list_serial_ports"
    }
    fn description(&self) -> &'static str {
        "Lists the serial ports a board can be on, with their stable names when the system gives them."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, _run: &mut dyn Runner) -> Result<Value, String> {
        let mut ports = Vec::new();
        if let Ok(dir) = std::fs::read_dir("/dev/serial/by-id") {
            for e in dir.flatten() {
                let link = e.path();
                let target = std::fs::canonicalize(&link).map(|t| t.to_string_lossy().to_string()).unwrap_or_default();
                ports.push(json!({ "port": link.to_string_lossy(), "device": target }));
            }
        }
        if let Ok(dir) = std::fs::read_dir("/dev") {
            for e in dir.flatten() {
                let n = e.file_name().to_string_lossy().to_string();
                if n.starts_with("ttyUSB") || n.starts_with("ttyACM") {
                    ports.push(json!({ "port": format!("/dev/{n}") }));
                }
            }
        }
        Ok(json!({ "ports": ports }))
    }
}

struct Read;
impl Tool for Read {
    fn name(&self) -> &'static str {
        "read_serial"
    }
    fn description(&self) -> &'static str {
        "Reads what a board prints on a serial port for a few seconds (115200 baud unless set)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "port": {"type": "string"}, "baud": {"type": "integer"}, "seconds": {"type": "integer", "minimum": 1, "maximum": 60}
        }, "required": ["port"]})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let port = text(input, "port")?;
        if !serial(port) {
            return Err(format!("{port:?} is not a serial port."));
        }
        let baud = input["baud"].as_u64().unwrap_or(115_200);
        if ![9600, 19200, 38400, 57600, 74880, 115_200, 230_400, 460_800, 921_600].contains(&baud) {
            return Err(format!("{baud} is not a usual baud rate."));
        }
        let seconds = input["seconds"].as_u64().unwrap_or(5).clamp(1, 60);
        ok("stty", run.run(&strings(&["stty", "-F", port, &baud.to_string(), "raw", "-echo"]), None)?)?;
        // timeout ends the read with 124, which is the normal way it ends
        let out = run.run(&strings(&["timeout", &seconds.to_string(), "cat", port]), None)?;
        if out.status != 0 && out.status != 124 {
            return Err(format!("Reading {port} failed: {}.", out.stderr.trim().trim_end_matches('.')));
        }
        Ok(json!({ "port": port, "text": out.stdout }))
    }
}

struct Flash;
impl Tool for Flash {
    fn name(&self) -> &'static str {
        "flash_board"
    }
    fn description(&self) -> &'static str {
        "Writes a firmware file to an ESP32 board with esptool, at an address (0x0 unless set)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "port": {"type": "string"}, "file": {"type": "string"}, "address": {"type": "string"}
        }, "required": ["port", "file"]})
    }
    fn undo(&self) -> &'static str {
        "Flash the earlier firmware again, if it was kept."
    }
    fn guard(&self, input: &Value) -> Guard {
        // a secret written to a board leaves the computer (review N-812d): held as reading it is
        let file = input["file"].as_str().unwrap_or("");
        let home = std::env::var("HOME").unwrap_or_default();
        if crate::files::classify(file, &home) == crate::files::PathClass::Secret {
            return Guard::Held { class: "secret", reason: format!("would write {file}, a secret, to a board") };
        }
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let port = text(input, "port")?;
        let file = text(input, "file")?;
        let address = input["address"].as_str().unwrap_or("0x0");
        if !serial(port) {
            return Err(format!("{port:?} is not a serial port."));
        }
        if !(address.starts_with("0x") && address.len() > 2 && address[2..].chars().all(|c| c.is_ascii_hexdigit())) {
            return Err(format!("{address:?} is not an address like 0x10000."));
        }
        if file.starts_with('-') {
            return Err(format!("{file:?} is not a file."));
        }
        let out = ok("esptool", run.run(&strings(&["esptool", "--port", port, "write_flash", address, file]), None)?)?;
        Ok(json!({ "flashed": file, "port": port, "said": crate::args::last_lines(&out.stdout, 3) }))
    }
}
