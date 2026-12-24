// SPDX-License-Identifier: GPL-2.0-or-later
//! What the panel says while the AI works (N-901p): a plain phrase for the tool a turn has just started, so a long wait shows what is going on.
//! The phrases are for a person, not a log: no tool names, no paths, and the same few words for the same kind of step.

/// A short phrase for the tool called `name` ("Reading a file...", "Running a command..."); a tool nobody has named still gets one.
pub fn tool_phrase(name: &str) -> String {
    if let Some(screen) = name.strip_prefix(nisse_audit::SCREEN_TOOLS) {
        return match screen {
            "observe" | "look" => "Looking at the screen...",
            "act" => "Using the mouse and keyboard...",
            _ => "Using a tool...",
        }
        .to_string();
    }
    match name {
        "Read" => "Reading a file...",
        "Glob" | "LS" => "Looking through folders...",
        "Grep" => "Searching your files...",
        "Edit" | "Write" | "NotebookEdit" => "Changing a file...",
        "Bash" => "Running a command...",
        "WebFetch" => "Reading a web page...",
        "WebSearch" => "Searching the web...",
        "TodoWrite" => "Planning the steps...",
        "ToolSearch" => "Looking for a tool...",
        "AskUserQuestion" => "Waiting for your answer...",
        _ => "Using a tool...",
    }
    .to_string()
}

/// Said when a turn starts on the model of this computer, whose first answer after a quiet time waits for it to load.
pub const LOCAL_MODEL: &str = "Waking the local model. The first answer can take a few minutes.";
