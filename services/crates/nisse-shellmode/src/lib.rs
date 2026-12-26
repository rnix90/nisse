// SPDX-License-Identifier: GPL-2.0-or-later
//! Which shell a person gets (N-940, docs/superpowers/specs/2026-12-23-ai-native-shell-design.md, "Modes").
//!
//! The install records a base (Traditional Desktop or Handheld) and whether AI Native is wanted. AI Native is used only when it is wanted AND the screen is at least
//! `MIN_WIDTH` pixels wide; otherwise the shell is the base. An unknown width never gives AI Native.

/// AI Native needs a screen at least this many pixels wide (Bert, 2026-12-22).
pub const MIN_WIDTH: u32 = 1080;

/// What the install (or Settings) chose as the computer's own mode.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Base {
    Traditional,
    Handheld,
}

/// The shell that runs.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Shell {
    AiNative,
    Traditional,
    Handheld,
}

/// The base plus whether AI Native is wanted.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Choice {
    pub base: Base,
    pub ai_native: bool,
}

impl Shell {
    /// The Plasma shell package id for `ShellPackage` in plasmashellrc. Handheld has no package of its own yet (its own plan), so it uses the desktop's.
    pub fn package(self) -> &'static str {
        match self {
            Shell::AiNative => "org.nisse.shell",
            Shell::Traditional | Shell::Handheld => "org.kde.plasma.desktop",
        }
    }
}

/// The shell for a choice and the narrowest enabled screen's width (None when it could not be read).
pub fn decide(choice: &Choice, width: Option<u32>) -> Shell {
    if choice.ai_native && width.is_some_and(|w| w >= MIN_WIDTH) {
        return Shell::AiNative;
    }
    match choice.base {
        Base::Traditional => Shell::Traditional,
        Base::Handheld => Shell::Handheld,
    }
}

/// The three answers of the install question `shell-mode`.
pub fn parse_choice(answer: &str) -> Option<Choice> {
    match answer.trim() {
        "ai-native" => Some(Choice { base: Base::Traditional, ai_native: true }),
        "traditional" => Some(Choice { base: Base::Traditional, ai_native: false }),
        "handheld" => Some(Choice { base: Base::Handheld, ai_native: false }),
        _ => None,
    }
}

// ---- N-940 task 2: applying the mode -------------------------------------------------------------------------------------------------

pub mod own_shell;

use std::fs;
use std::io;
use std::path::PathBuf;
use std::process::{Command, Stdio};

/// The shell package Plasma uses when nothing was written (stock Plasma).
const STOCK_PACKAGE: &str = "org.kde.plasma.desktop";

/// The files and programs the mode manager uses (tests point them at a scratch folder and stand-in scripts).
#[derive(Debug, Clone)]
pub struct Paths {
    /// Holds `shell-mode`: the install's answer (`ai-native`, `traditional` or `handheld`).
    pub system_dir: PathBuf,
    /// Holds `ai-native`: this person's own preference, `on` or `off`; it beats the system's.
    pub user_dir: PathBuf,
    /// Holds `shell.active`: the package this tool last wrote, so a second apply does not restart plasmashell.
    pub state_dir: PathBuf,
    pub kwriteconfig: String,
    pub kreadconfig: String,
    pub plasmashell: String,
    pub systemctl: String,
    pub screen_probe: String,
    /// Used to tell the nisse panel (org.nisse.Panel) to pin itself as the third column, or not.
    pub busctl: String,
}

fn env_path(name: &str) -> Option<PathBuf> {
    std::env::var_os(name).filter(|v| !v.is_empty()).map(PathBuf::from)
}

fn env_text(name: &str, default: &str) -> String {
    std::env::var(name).ok().filter(|v| !v.is_empty()).unwrap_or_else(|| default.to_string())
}

impl Paths {
    pub fn from_env() -> Paths {
        let home = env_path("HOME");
        let config = env_path("XDG_CONFIG_HOME").or_else(|| home.as_ref().map(|h| h.join(".config"))).unwrap_or_else(|| PathBuf::from(".config"));
        let state = env_path("XDG_STATE_HOME").or_else(|| home.as_ref().map(|h| h.join(".local/state"))).unwrap_or_else(|| PathBuf::from(".local/state"));
        Paths {
            system_dir: env_path("NISSE_SHELLMODE_SYSTEM").unwrap_or_else(|| PathBuf::from("/etc/nisse/shell")),
            user_dir: env_path("NISSE_SHELLMODE_USER").unwrap_or_else(|| config.join("nisse/shell")),
            state_dir: env_path("NISSE_SHELLMODE_STATE").unwrap_or_else(|| state.join("nisse")),
            kwriteconfig: env_text("NISSE_SHELLMODE_KWRITECONFIG", "kwriteconfig6"),
            kreadconfig: env_text("NISSE_SHELLMODE_KREADCONFIG", "kreadconfig6"),
            plasmashell: env_text("NISSE_SHELLMODE_PLASMASHELL", "plasmashell"),
            systemctl: env_text("NISSE_SHELLMODE_SYSTEMCTL", "systemctl"),
            screen_probe: env_text("NISSE_SHELLMODE_SCREEN", "kscreen-doctor"),
            busctl: env_text("NISSE_SHELLMODE_BUSCTL", "busctl"),
        }
    }

    /// The install's answer, if one is written and valid.
    pub fn system_choice(&self) -> Option<Choice> {
        parse_choice(&fs::read_to_string(self.system_dir.join("shell-mode")).ok()?)
    }

    /// This person's own AI Native preference, if they set one.
    pub fn user_preference(&self) -> Option<bool> {
        match fs::read_to_string(self.user_dir.join("ai-native")).ok()?.trim() {
            "on" => Some(true),
            "off" => Some(false),
            _ => None,
        }
    }

    /// The choice in force: the install's base, and the person's preference if they have one, else the install's.
    pub fn effective_choice(&self) -> Choice {
        let system = self.system_choice().unwrap_or(Choice { base: Base::Traditional, ai_native: false });
        Choice { base: system.base, ai_native: self.user_preference().unwrap_or(system.ai_native) }
    }

    pub fn set_user_preference(&self, on: bool) -> io::Result<()> {
        fs::create_dir_all(&self.user_dir)?;
        fs::write(self.user_dir.join("ai-native"), if on { "on\n" } else { "off\n" })
    }

    /// Records the install's answer; anything but the three answers is refused.
    pub fn set_system_answer(&self, answer: &str) -> io::Result<()> {
        if parse_choice(answer).is_none() {
            return Err(io::Error::new(io::ErrorKind::InvalidInput, "the answer must be ai-native, traditional or handheld"));
        }
        fs::create_dir_all(&self.system_dir)?;
        fs::write(self.system_dir.join("shell-mode"), format!("{}\n", answer.trim()))
    }

    fn active_package(&self) -> String {
        fs::read_to_string(self.state_dir.join("shell.active")).map(|t| t.trim().to_string()).ok().filter(|t| !t.is_empty()).unwrap_or_else(|| STOCK_PACKAGE.to_string())
    }
}

/// The width in logical pixels of the narrowest enabled output, or None when it cannot be read (no probe, bad output, no enabled output).
pub fn screen_width(paths: &Paths) -> Option<u32> {
    let out = Command::new(&paths.screen_probe).arg("-j").stderr(Stdio::null()).output().ok()?;
    if !out.status.success() {
        return None;
    }
    let json: serde_json::Value = serde_json::from_slice(&out.stdout).ok()?;
    json.get("outputs")?
        .as_array()?
        .iter()
        .filter(|o| o.get("enabled").and_then(|e| e.as_bool()).unwrap_or(false))
        .filter_map(|o| {
            let width = o.get("size")?.get("width")?.as_f64()?;
            let scale = o.get("scale").and_then(|s| s.as_f64()).filter(|s| *s > 0.0).unwrap_or(1.0);
            Some((width / scale).floor() as u32)
        })
        .min()
}

/// What `apply` did.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Applied {
    pub shell: Shell,
    pub changed: bool,
}

/// Works out the shell, writes `ShellPackage` and restarts plasmashell (through its own unit, or `--replace` where there is none) only when the package is not the one already active.
pub fn apply(paths: &Paths) -> Applied {
    let shell = decide(&paths.effective_choice(), screen_width(paths));
    // the panel is the third column in AI Native (pinned: always out, reserving its width) and the sidebar it was everywhere else; asked on every apply, so a panel
    // that started after the shell switched still gets it. A panel that is not running is not an error.
    pin_panel(paths, shell == Shell::AiNative);
    sync_watch_button(paths, shell == Shell::AiNative);
    if !write_package(paths, shell.package()) {
        return Applied { shell, changed: false };
    }
    // its own unit, so it is nobody's child, its log has a place, and the unit's state is true (N-940g)
    let unit = Command::new(&paths.systemctl).args(["--user", "restart", "plasma-plasmashell.service"]).stdout(Stdio::null()).stderr(Stdio::null()).status();
    if unit.is_ok_and(|s| s.success()) {
        return Applied { shell, changed: true };
    }
    if let Ok(mut child) = Command::new(&paths.plasmashell).arg("--replace").stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).spawn() {
        // reap it when it ends, so the long-running watcher leaves no zombie
        std::thread::spawn(move || {
            let _ = child.wait();
        });
    }
    Applied { shell, changed: true }
}

/// Writes the shell package for the choice in force, before Plasma's shell starts (the ExecStartPre of its unit). Nothing is restarted, and a screen that cannot be read
/// leaves what was there. True when something was written.
pub fn prepare(paths: &Paths) -> bool {
    let width = screen_width(paths);
    width.is_some() && write_package(paths, decide(&paths.effective_choice(), width).package())
}

/// Says loudly why AI Native is not there: it is wanted, and the screen is too narrow (Bert, 2026-12-26: picked at setup, and the ordinary desktop came up without a word).
/// Said once until AI Native fits or is turned off; `again` says it every time (the person pressed the switch). `tell` gets a title and the words.
pub fn tell_if_narrow(paths: &Paths, width: Option<u32>, again: bool, tell: impl FnOnce(&str, &str)) {
    let Some(width) = width else { return };
    let told = paths.state_dir.join("narrow-told");
    let choice = paths.effective_choice();
    if !choice.ai_native || width >= MIN_WIDTH {
        let _ = fs::remove_file(told);
        return;
    }
    if told.exists() && !again {
        return;
    }
    let instead = if choice.base == Base::Handheld { "Handheld" } else { "the Traditional Desktop" };
    tell(
        "AI Native Can't Start on This Screen",
        // short on purpose: on a 600 pixel high screen a longer notice leaves Plasma no room for the next one with buttons, and it stays hidden (seen 2026-12-26)
        &format!("It needs {MIN_WIDTH} pixels across and this screen has {width}, so you have {instead}. A wider screen or a lower display Scale starts it."),
    );
    let _ = fs::create_dir_all(&paths.state_dir);
    let _ = fs::write(told, "");
}

/// One look of the watcher, giving back the width it saw. A switch that `prepare` did not make waits first: Plasma's shell crashes when it is started again while it is still starting.
pub fn follow(paths: &Paths, wait: impl FnOnce()) -> Option<u32> {
    let width = screen_width(paths);
    width?; // a probe failure must never flip a running session
    if decide(&paths.effective_choice(), width).package() != paths.active_package() {
        wait();
    }
    apply(paths);
    width
}

/// Writes `ShellPackage` and remembers it. False when it is already the one in use, or could not be written.
fn write_package(paths: &Paths, package: &str) -> bool {
    if paths.active_package() == package {
        return false;
    }
    let wrote = Command::new(&paths.kwriteconfig)
        .args(["--file", "plasmashellrc", "--group", "Shell", "--key", "ShellPackage", package])
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status()
        .map(|s| s.success())
        .unwrap_or(false);
    if wrote {
        let _ = fs::create_dir_all(&paths.state_dir);
        let _ = fs::write(paths.state_dir.join("shell.active"), format!("{package}\n"));
    }
    wrote
}

/// Asks the running nisse panel to pin (the AI Native shell's third column) or unpin itself. False when the panel is not reachable.
pub fn pin_panel(paths: &Paths, pinned: bool) -> bool {
    Command::new(&paths.busctl)
        .args(["--user", "call", "org.nisse.Panel", "/org/nisse/Panel", "org.nisse.Panel", "SetPinned", "b", if pinned { "true" } else { "false" }])
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status()
        .map(|s| s.success())
        .unwrap_or(false)
}

// ---- N-940b: the title-bar watch button ---------------------------------------------------------------------------------------------

/// Breeze's own title-bar layout on the right, and the same with the pin slot ("S", which nisse's Breeze draws as the watch button).
const DEFAULT_BUTTONS: &str = "IAX";
const WATCH_BUTTONS: &str = "SIAX";
/// The left side keeps the menu button only: Breeze's default "MS" would draw the same pin a second time.
const DEFAULT_LEFT: &str = "MS";
const WATCH_LEFT: &str = "M";
const WATCH_SCRIPT_NAME: &str = "nisse-watch-button";
const WATCH_SCRIPT_MAIN: &str = "/usr/share/kwin/scripts/nisse-watch-button/contents/code/main.js";

fn kwrite(paths: &Paths, file: &str, group: &str, key: &str, value: &str) -> bool {
    Command::new(&paths.kwriteconfig)
        .args(["--file", file, "--group", group, "--key", key, value])
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status()
        .map(|s| s.success())
        .unwrap_or(false)
}

fn kwin_call(paths: &Paths, path: &str, interface: &str, method: &str, args: &[&str]) {
    let _ = Command::new(&paths.busctl)
        .args(["--user", "call", "org.kde.KWin", path, interface, method])
        .args(args)
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status();
}

/// Puts the title bar's watch button and its KWin script in step with the shell: both on in AI Native, both off anywhere else. It acts only when that differs from what this
/// tool last did (`watch-button` in the state folder), and never over a title-bar layout the person made: only Breeze's own layout is changed.
pub fn sync_watch_button(paths: &Paths, on: bool) {
    let state = paths.state_dir.join("watch-button");
    let was_on = fs::read_to_string(&state).map(|t| t.trim() == "on").unwrap_or(false);
    if was_on == on {
        return;
    }
    let read = |key: &str, default: &str| {
        Command::new(&paths.kreadconfig)
            .args(["--file", "kwinrc", "--group", "org.kde.kdecoration2", "--key", key, "--default", default])
            .stderr(Stdio::null())
            .output()
            .ok()
            .map(|o| String::from_utf8_lossy(&o.stdout).trim().to_string())
            .filter(|t| !t.is_empty())
            .unwrap_or_else(|| default.to_string())
    };
    let right = read("ButtonsOnRight", DEFAULT_BUTTONS);
    let left = read("ButtonsOnLeft", DEFAULT_LEFT);
    let (from, to) = if on { (DEFAULT_BUTTONS, WATCH_BUTTONS) } else { (WATCH_BUTTONS, DEFAULT_BUTTONS) };
    let (left_from, left_to) = if on { (DEFAULT_LEFT, WATCH_LEFT) } else { (WATCH_LEFT, DEFAULT_LEFT) };
    if (right != from && right != to) || (left != left_from && left != left_to) {
        return; // their own layout: no button, no script
    }
    if !kwrite(paths, "kwinrc", "Plugins", "nisse-watch-buttonEnabled", if on { "true" } else { "false" }) {
        return;
    }
    kwrite(paths, "kwinrc", "org.kde.kdecoration2", "ButtonsOnRight", to);
    kwrite(paths, "kwinrc", "org.kde.kdecoration2", "ButtonsOnLeft", left_to);
    let _ = fs::create_dir_all(&paths.state_dir);
    let _ = fs::write(&state, if on { "on\n" } else { "off\n" });
    kwin_call(paths, "/KWin", "org.kde.KWin", "reconfigure", &[]);
    if on {
        kwin_call(paths, "/Scripting", "org.kde.kwin.Scripting", "loadScript", &["ss", WATCH_SCRIPT_MAIN, WATCH_SCRIPT_NAME]);
        kwin_call(paths, "/Scripting", "org.kde.kwin.Scripting", "start", &[]);
    } else {
        kwin_call(paths, "/Scripting", "org.kde.kwin.Scripting", "unloadScript", &["s", WATCH_SCRIPT_NAME]);
    }
}
