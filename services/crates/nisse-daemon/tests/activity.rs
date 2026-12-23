// SPDX-License-Identifier: GPL-2.0-or-later
//! What the panel says while the AI works: a plain phrase for the tool it just started (N-901p).

use nisse_daemon::activity::tool_phrase;

#[test]
fn common_tools_get_plain_phrases() {
    assert_eq!(tool_phrase("Read"), "Reading a file...");
    assert_eq!(tool_phrase("Grep"), "Searching your files...");
    assert_eq!(tool_phrase("Glob"), "Looking through folders...");
    assert_eq!(tool_phrase("Edit"), "Changing a file...");
    assert_eq!(tool_phrase("Write"), "Changing a file...");
    assert_eq!(tool_phrase("Bash"), "Running a command...");
    assert_eq!(tool_phrase("WebSearch"), "Searching the web...");
    assert_eq!(tool_phrase("WebFetch"), "Reading a web page...");
}

#[test]
fn the_screen_tools_say_what_they_do() {
    let prefix = nisse_audit::SCREEN_TOOLS;
    assert_eq!(tool_phrase(&format!("{prefix}observe")), "Looking at the screen...");
    assert_eq!(tool_phrase(&format!("{prefix}look")), "Looking at the screen...");
    assert_eq!(tool_phrase(&format!("{prefix}act")), "Using the mouse and keyboard...");
}

#[test]
fn a_tool_nobody_has_named_still_says_something() {
    assert_eq!(tool_phrase("mcp__something__odd"), "Using a tool...");
    assert_eq!(tool_phrase(""), "Using a tool...");
}

#[test]
fn every_phrase_is_a_short_sentence_that_ends_in_punctuation() {
    for name in ["Read", "Grep", "Glob", "LS", "Edit", "Write", "NotebookEdit", "Bash", "WebFetch", "WebSearch", "TodoWrite", "ToolSearch", "AskUserQuestion", "x"] {
        let p = tool_phrase(name);
        assert!(p.ends_with("...") && p.len() <= 40 && p.is_ascii(), "{name}: {p}");
    }
}
