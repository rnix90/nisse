// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse's own AI tools (Stage 6, docs/superpowers/plans/2026-12-09-stages-6-7.md), served by `nisse-tools-mcp` as the nisse
//! plugin's `system` server, so the model sees them as `mcp__plugin_nisse_system__<tool>`. Root commands go through sudo,
//! the AI's own route (N-306a), so there is one root route.

use nisse_mcp_core::{Registry, Tool};

mod args;
pub mod dev;
pub mod devices;
pub mod files;
pub mod hardware;
pub mod jobs;
pub mod kde;
pub mod network;
pub mod packages;
pub mod secrets;
pub mod services;
pub mod windows;

/// The plugin's name for this server (the middle of the tool names the model sees).
pub const SERVER: &str = "system";
/// How Claude Code names these tools: this prefix, then the tool's own name.
pub const PREFIX: &str = "mcp__plugin_nisse_system__";

/// Every tool, in the order the model sees them.
pub fn registry() -> Registry {
    let mut tools: Vec<Box<dyn Tool>> = Vec::new();
    tools.extend(packages::tools());
    tools.extend(services::tools());
    tools.extend(files::tools());
    tools.extend(network::tools());
    tools.extend(hardware::tools());
    tools.extend(kde::tools());
    tools.extend(windows::tools());
    tools.extend(dev::tools());
    tools.extend(devices::tools());
    tools.extend(jobs::tools());
    tools.extend(secrets::tools());
    Registry::new(tools)
}
