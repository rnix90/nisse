// SPDX-License-Identifier: GPL-2.0-or-later
//! The screen tools reach every Claude session on the computer through a plugin the machine-wide settings turn on
//! (ledger N-621). These check that the packaged files agree with each other and with the names nisse's rules know.

use std::path::Path;

use serde_json::{json, Value};

fn packaged(name: &str) -> Value {
    let path = Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../../../packaging/rpm/nisse-daemon")
        .join(name);
    let text = std::fs::read_to_string(&path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    serde_json::from_str(&text).unwrap_or_else(|e| panic!("{name} is not JSON: {e}"))
}

#[test]
fn the_plugin_gives_the_tool_names_the_rest_of_nisse_knows() {
    let plugin = packaged("claude-plugin.json");
    let servers = packaged("claude-plugin-mcp.json");
    let servers = servers["mcpServers"].as_object().unwrap();
    // the screen tools (N-621) and nisse's own tools (Stage 6), each under the prefix the audit and the guard know
    assert_eq!(servers.len(), 2, "the screen tools and the system tools");
    let prefix = |key: &str| format!("mcp__plugin_{}_{key}__", plugin["name"].as_str().unwrap());
    assert_eq!(prefix("screen"), nisse_audit::SCREEN_TOOLS);
    assert_eq!(servers["screen"]["command"], "/usr/bin/nisse-screen-mcp");
    assert_eq!(prefix("system"), nisse_tools::PREFIX);
    assert_eq!(servers["system"]["command"], "/usr/bin/nisse-tools-mcp");
    let market = packaged("claude-marketplace.json");
    assert_eq!(market["plugins"][0]["name"], plugin["name"]);
    assert_eq!(market["plugins"][0]["source"], "./screen");
}

#[test]
fn the_machine_wide_settings_turn_the_plugin_on() {
    let managed = packaged("managed-settings.json");
    let market = packaged("claude-marketplace.json")["name"]
        .as_str()
        .unwrap()
        .to_string();
    let plugin = packaged("claude-plugin.json")["name"].as_str().unwrap().to_string();
    assert_eq!(
        managed["extraKnownMarketplaces"][&market]["source"],
        json!({ "source": "directory", "path": "/usr/share/nisse/claude-plugins" })
    );
    assert_eq!(managed["enabledPlugins"][format!("{plugin}@{market}")], true);
    // Only adds: nothing here may limit the person's own servers, plugins or permissions.
    let keys: Vec<&str> = managed.as_object().unwrap().keys().map(String::as_str).collect();
    let mut keys = keys;
    keys.sort_unstable();
    assert_eq!(keys, ["enabledPlugins", "extraKnownMarketplaces", "hooks"]);
}
