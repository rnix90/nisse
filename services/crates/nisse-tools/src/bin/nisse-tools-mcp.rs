// SPDX-License-Identifier: GPL-2.0-or-later
//! The nisse plugin's `system` MCP server: nisse's own tools on standard input and output.

use std::io::{stdin, stdout};

use nisse_mcp_core::{Server, SystemRunner};

fn main() {
    let mut server = Server::new("nisse-tools", nisse_tools::registry(), Box::new(SystemRunner));
    if let Err(e) = server.serve(stdin().lock(), stdout().lock()) {
        eprintln!("nisse-tools-mcp: {e}");
        std::process::exit(1);
    }
}
