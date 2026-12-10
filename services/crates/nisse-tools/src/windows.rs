// SPDX-License-Identifier: GPL-2.0-or-later
//! Windows and the desktop (N-609), through KWin and D-Bus: list the windows (KWin's window runner), act on one by its title
//! (a short KWin script; the title goes in as a JSON string, so it cannot break out of it), launch an app by its desktop id,
//! switch virtual desktops, and run a global shortcut by its name. Free: they change what is on screen, nothing kept.

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{ok, plain, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(List), Box::new(Act), Box::new(Launch), Box::new(Desktop), Box::new(Shortcut)]
}

const ACTIONS: &[&str] = &["activate", "close", "minimize", "maximize", "restore", "fullscreen"];

/// The windows in `gdbus` text of krunner1.Match: entries like ('0_{uuid}', 'Title', 'icon', ...).
fn titles(gvariant: &str) -> Vec<String> {
    let mut out = Vec::new();
    for part in gvariant.split("('").skip(1) {
        // id', 'title', ...
        let Some((id, rest)) = part.split_once("', '") else { continue };
        if !id.contains("_{") {
            continue;
        }
        let mut title = String::new();
        let mut chars = rest.chars().peekable();
        while let Some(c) = chars.next() {
            match c {
                '\\' => {
                    if let Some(n) = chars.next() {
                        title.push(n);
                    }
                }
                '\'' => break,
                c => title.push(c),
            }
        }
        out.push(title);
    }
    out
}

struct List;
impl Tool for List {
    fn name(&self) -> &'static str {
        "list_windows"
    }
    fn description(&self) -> &'static str {
        "Lists the open windows by title."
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
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let argv = strings(&[
            "gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/WindowsRunner", "--method",
            "org.kde.krunner1.Match", "",
        ]);
        let out = ok("reading the window list", run.run(&argv, None)?)?;
        Ok(json!({ "windows": titles(&out.stdout) }))
    }
}

/// The KWin script that does `action` to the first window whose title contains `title`.
fn script(title: &str, action: &str) -> String {
    let what = match action {
        "activate" => "workspace.activeWindow = w;",
        "close" => "w.closeWindow();",
        "minimize" => "w.minimized = true;",
        "maximize" => "w.setMaximize(true, true);",
        "restore" => "w.minimized = false; w.setMaximize(false, false); workspace.activeWindow = w;",
        _ => "w.fullScreen = !w.fullScreen;",
    };
    let t = serde_json::to_string(title).unwrap_or_else(|_| "\"\"".into());
    format!(
        "const t = {t};\nfor (const w of workspace.windowList()) {{\n  if (w.normalWindow && w.caption.indexOf(t) >= 0) {{ {what} break; }}\n}}\n"
    )
}

struct Act;
impl Tool for Act {
    fn name(&self) -> &'static str {
        "window_action"
    }
    fn description(&self) -> &'static str {
        "Activates, closes, minimizes, maximizes, restores or toggles full screen for the first window whose title contains \
         the text."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"window": {"type": "string"}, "action": {"type": "string", "enum": ACTIONS}}, "required": ["window", "action"]})
    }
    fn undo(&self) -> &'static str {
        "The opposite action; a closed window is opened again with launch_app."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let window = text(input, "window")?;
        let action = text(input, "action")?;
        if !ACTIONS.contains(&action) || window.is_empty() {
            return Err(format!("Name a window and one of: {}.", ACTIONS.join(", ")));
        }
        // the person's own runtime folder (0700) when there is one, a name nobody can guess, and create_new so that a link put
        // in the way is refused instead of followed (second review of Milestone 2, M5)
        let dir = std::env::var_os("XDG_RUNTIME_DIR").map(std::path::PathBuf::from).unwrap_or_else(std::env::temp_dir);
        let nonce = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0);
        // the script's name is this call's own: KWin refuses a name already loaded (a failed call's, another session's)
        let name = format!("nisse-window-{}-{nonce}", std::process::id());
        let path = dir.join(format!("{name}.js"));
        {
            use std::io::Write;
            let mut file = std::fs::OpenOptions::new()
                .write(true)
                .create_new(true)
                .open(&path)
                .map_err(|e| format!("Could not write the KWin script: {e}."))?;
            file.write_all(script(window, action).as_bytes()).map_err(|e| format!("Could not write the KWin script: {e}."))?;
        }
        let p = path.to_string_lossy().to_string();
        let load = strings(&[
            "gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/Scripting", "--method",
            "org.kde.kwin.Scripting.loadScript", &p, &name,
        ]);
        let loaded = run.run(&load, None).and_then(|out| ok("loading the KWin script", out));
        // gdbus prints "(7,)"; KWin says -1 when it did not load the script (review N-812d: the digits alone read that as 1)
        let id = loaded.as_ref().ok().and_then(|out| out.stdout.trim().trim_start_matches('(').trim_end_matches(')').trim_end_matches(',').trim().parse::<i64>().ok());
        let Some(id) = id.filter(|id| *id >= 0) else {
            let _ = std::fs::remove_file(&path);
            loaded?;
            return Err("KWin did not load the window script, so nothing was done.".into());
        };
        let start = strings(&[
            "gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/Scripting", "--method",
            "org.kde.kwin.Scripting.start",
        ]);
        let ran = run.run(&start, None);
        let unload = strings(&[
            "gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/Scripting", "--method",
            "org.kde.kwin.Scripting.unloadScript", &name,
        ]);
        let _ = run.run(&unload, None);
        let _ = std::fs::remove_file(&path);
        ok("the KWin script", ran?)?;
        Ok(json!({ "window": window, "action": action, "script": id }))
    }
}

struct Launch;
impl Tool for Launch {
    fn name(&self) -> &'static str {
        "launch_app"
    }
    fn description(&self) -> &'static str {
        "Starts an app by its desktop id, for example org.kde.kate or chromium-browser."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"app": {"type": "string"}}, "required": ["app"]})
    }
    fn undo(&self) -> &'static str {
        "Close it with window_action."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let app = text(input, "app")?;
        let app = app.strip_suffix(".desktop").unwrap_or(app);
        if !plain(app) {
            return Err(format!("{app:?} is not a desktop id."));
        }
        // spawned, not run: gtk-launch hands its output pipes on to the app, so waiting for them waits for the app to close
        run.spawn(&strings(&["gtk-launch", app]))?;
        Ok(json!({ "launched": app }))
    }
}

struct Desktop;
impl Tool for Desktop {
    fn name(&self) -> &'static str {
        "switch_desktop"
    }
    fn description(&self) -> &'static str {
        "Switches to a virtual desktop by its number (1 is the first)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"number": {"type": "integer", "minimum": 1, "maximum": 20}}, "required": ["number"]})
    }
    fn undo(&self) -> &'static str {
        "Switch back with switch_desktop."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let n = input["number"].as_u64().filter(|n| (1..=20).contains(n)).ok_or("number must be 1 to 20.")?;
        let argv = strings(&[
            "dbus-send", "--session", "--dest=org.kde.KWin", "--type=method_call", "/KWin", "org.kde.KWin.setCurrentDesktop",
            &format!("int32:{n}"),
        ]);
        ok("switching the desktop", run.run(&argv, None)?)?;
        Ok(json!({ "desktop": n }))
    }
}

struct Shortcut;
impl Tool for Shortcut {
    fn name(&self) -> &'static str {
        "run_shortcut"
    }
    fn description(&self) -> &'static str {
        "Runs a global shortcut by its name (for example 'Show Desktop' in kwin), as if its keys were pressed."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"name": {"type": "string"}, "component": {"type": "string"}}, "required": ["name"]})
    }
    fn undo(&self) -> &'static str {
        "Run it again, or the shortcut that does the opposite."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let name = text(input, "name")?;
        let component = input["component"].as_str().unwrap_or("kwin");
        if !plain(component) || name.is_empty() || name.starts_with('-') {
            return Err("Give a shortcut name and a component like kwin.".into());
        }
        let argv = strings(&[
            "gdbus", "call", "--session", "--dest", "org.kde.kglobalaccel", "--object-path", &format!("/component/{component}"),
            "--method", "org.kde.kglobalaccel.Component.invokeShortcut", name,
        ]);
        ok("kglobalaccel", run.run(&argv, None)?)?;
        Ok(json!({ "ran": name, "component": component }))
    }
}
