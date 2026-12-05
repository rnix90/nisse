// SPDX-License-Identifier: GPL-2.0-or-later
//! `nisse-screen-mcp`: the screen tools for the AI, started by Claude Code. It talks to the screen service as the person
//! it runs as, so the service's rules apply to it like to any other program.

use std::io::{BufRead, Write};
use std::path::Path;

use nisse_config::{default_config_path, load_eye, EYE_DEFAULT};
use nisse_screen::mcp::{Mcp, Screen};
use nisse_screen::proto::{ErrorKind, Op, WireError};
use nisse_screen::server::{call, SOCKET};

struct Service;

impl Screen for Service {
    fn call(&mut self, op: Op) -> Result<serde_json::Value, WireError> {
        let answer = call(Path::new(SOCKET), op)
            .map_err(|e| WireError::new(ErrorKind::Failed, format!("The screen service cannot be reached: {e}.")))?;
        match answer.error {
            Some(error) => Err(error),
            None => Ok(answer.result.unwrap_or_default()),
        }
    }
}

fn main() -> std::io::Result<()> {
    let eyes = || load_eye(&default_config_path(), Path::new(EYE_DEFAULT)).map_err(|e| e.to_string());
    let mut server = Mcp::new(Service, Box::new(eyes));
    let mut out = std::io::stdout().lock();
    for line in std::io::stdin().lock().lines() {
        let line = line?;
        if line.trim().is_empty() {
            continue;
        }
        if let Some(answer) = server.handle(&line) {
            writeln!(out, "{answer}")?;
            out.flush()?;
        }
    }
    Ok(())
}
