// SPDX-License-Identifier: GPL-2.0-or-later
//! The operations: one request in, one response out, with the rules of `policy` applied, the audit line written and the
//! virtual devices kept only while they are used.

use std::collections::HashMap;
use std::io::{self, Write};
use std::os::unix::fs::{OpenOptionsExt, PermissionsExt};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

use base64::Engine;

use crate::eyes::{active_screen, caps_lock_on, capture, live_keys, System};
use crate::frame::{changed_fraction, is_blank, png_encode, settle_loop, Frame, SettleCfg, SettleOutcome};
use crate::hands::{perform, type_password, Device, Event};
use crate::keymap::shown_chord;
use crate::person::Person;
use crate::policy::{decide, Caller, Screen, ScreenKind, State};
use crate::proto::*;

const IDLE: Duration = Duration::from_secs(30);
const KEEP_PICTURES: usize = 20;
const KEEP_FOR: Duration = Duration::from_secs(600);
/// Each picture is a run of the screenshot tool, so "settled" is two alike in a row.
const SETTLE: SettleCfg = SettleCfg {
    poll_ms: 150,
    stable_polls: 1,
    max_polls: 8,
    floor: 0.01,
};
const AFTER_ACT: Duration = Duration::from_millis(150);

/// Where the service keeps things.
#[derive(Debug, Clone)]
pub struct Dirs {
    pub pictures: PathBuf,
    /// Screenshots in passing, written by the screen's owner.
    pub shot: PathBuf,
    /// One file per kill switch that is engaged.
    pub stop: PathBuf,
    /// One file per daemon with an approval waiting.
    pub approvals: PathBuf,
    pub leds: PathBuf,
    /// Exists while Remote Screen Control is on.
    pub remote_flag: PathBuf,
    /// One file per account whose screen an AI is using, touched as it does.
    pub active: PathBuf,
    /// The running processes (`/proc`): polkit's password helper among them means a password box is up (N-812d).
    pub processes: PathBuf,
}

impl Dirs {
    pub fn system() -> Dirs {
        Dirs {
            pictures: "/run/nisse-screen/pictures".into(),
            shot: "/run/nisse-screen/shot".into(),
            stop: "/var/lib/nisse-screen/stop".into(),
            approvals: "/run/nisse-screen/approvals".into(),
            leds: "/sys/class/leds".into(),
            remote_flag: "/etc/nisse-screen/remote".into(),
            active: "/run/nisse-screen/active".into(),
            processes: "/proc".into(),
        }
    }
}

fn any_file(dir: &Path) -> bool {
    match std::fs::read_dir(dir) {
        Ok(mut entries) => entries.next().is_some(),
        // A folder that cannot be looked into may hold a stop: when in doubt, stopped.
        Err(error) => error.kind() != io::ErrorKind::NotFound,
    }
}

/// polkit's password box is up (N-812d): its root helper runs for as long as the box asks (seen 2026-12-10:
/// `/usr/lib/polkit-1/polkit-agent-helper-1 USER`). The box is the person's to answer, so nothing is typed, pressed or clicked
/// meanwhile, whoever asks. A process that only pretends to be the helper stops the AI's input and nothing else.
fn password_box_up(processes: &Path) -> bool {
    let Ok(entries) = std::fs::read_dir(processes) else { return false };
    entries.flatten().any(|entry| {
        let numeric = entry.file_name().to_str().is_some_and(|n| !n.is_empty() && n.bytes().all(|c| c.is_ascii_digit()));
        numeric
            && std::fs::read(entry.path().join("cmdline")).is_ok_and(|cmdline| {
                cmdline.split(|&c| c == 0).next().is_some_and(|argv0| argv0.ends_with(b"/polkit-agent-helper-1"))
            })
    })
}

fn password_box() -> WireError {
    WireError::new(
        ErrorKind::Invalid,
        "A password box is waiting for the person, so nothing was done. Wait for them to answer it.",
    )
}

fn set_flag(dir: &Path, uid: u32, on: bool) -> io::Result<()> {
    let flag = dir.join(uid.to_string());
    if on {
        std::fs::create_dir_all(dir)?;
        std::fs::write(flag, "")
    } else if uid == 0 {
        // Root clears everybody's.
        for entry in std::fs::read_dir(dir).into_iter().flatten().flatten() {
            std::fs::remove_file(entry.path())?;
        }
        Ok(())
    } else {
        match std::fs::remove_file(flag) {
            Err(error) if error.kind() != io::ErrorKind::NotFound => Err(error),
            _ => Ok(()),
        }
    }
}

/// Records a stop or its release. Separate from the service so that it takes effect while an action is running.
pub fn apply_stop(dirs: &Dirs, caller: &Caller, engaged: bool) -> Result<(), WireError> {
    let nobody = Screen {
        uid: caller.uid,
        kind: ScreenKind::Person,
        session: String::new(),
        user: String::new(),
    };
    let state = State {
        stopped: false,
        approval_waiting: false,
        remote_allowed: false,
    };
    decide(&Op::Stop { engaged }, caller, &nobody, &state)?;
    set_flag(&dirs.stop, caller.uid, engaged)
        .map_err(|e| WireError::new(ErrorKind::Failed, format!("the stop could not be recorded: {e}")))
}

/// Records that one of this account's approvals is waiting, or that none is. Also separate from the service: an approval
/// that arrives while the AI is typing has to stop it.
pub fn apply_approvals(dirs: &Dirs, caller: &Caller, waiting: bool) -> Result<(), WireError> {
    let nobody = Screen {
        uid: caller.uid,
        kind: ScreenKind::Person,
        session: String::new(),
        user: String::new(),
    };
    let state = State {
        stopped: false,
        approval_waiting: false,
        remote_allowed: false,
    };
    decide(&Op::Approvals { waiting }, caller, &nobody, &state)?;
    set_flag(&dirs.approvals, caller.uid, waiting)
        .map_err(|e| WireError::new(ErrorKind::Failed, format!("the approval could not be recorded: {e}")))
}

fn approval_waiting() -> WireError {
    WireError::new(ErrorKind::ApprovalWaiting, "An approval is waiting for your answer.")
}

/// How long after the person's last input the AI keeps its hands off.
const PERSON_PAUSE: Duration = Duration::from_secs(3);
/// How often a running action says it is still using the screen.
const MARK_EVERY: Duration = Duration::from_secs(1);
/// How often a running action looks for polkit's password box (N-812d).
const BOX_EVERY: Duration = Duration::from_millis(200);
/// A mark this fresh means the indicator is up and will stay up past the next picture (it goes after 5 seconds).
const STILL_SHOWN: Duration = Duration::from_secs(3);
/// How long nisse takes to put its indicator on the screen.
const TO_SHOW: Duration = Duration::from_millis(800);

fn person_here(person: &mut dyn Person) -> bool {
    person.idle().is_some_and(|idle| idle < PERSON_PAUSE)
}

fn person_active() -> WireError {
    WireError::new(
        ErrorKind::PersonActive,
        "Someone is using the computer. Try again in a few seconds.",
    )
}

/// Says that an AI is using the screen of `uid` now, for the indicator. Not saying it must not stop the action.
fn mark_active(folder: &Path, uid: u32) {
    let write = || -> io::Result<()> {
        std::fs::create_dir_all(folder)?;
        std::fs::set_permissions(folder, std::fs::Permissions::from_mode(0o755))?;
        let file = std::fs::OpenOptions::new()
            .write(true)
            .create(true)
            .truncate(false)
            .open(folder.join(uid.to_string()))?;
        file.set_permissions(std::fs::Permissions::from_mode(0o644))?;
        file.set_modified(SystemTime::now())
    };
    let _ = write();
}

fn marked_within(folder: &Path, uid: u32, age: Duration) -> bool {
    std::fs::metadata(folder.join(uid.to_string()))
        .and_then(|mark| mark.modified())
        .is_ok_and(|at| at.elapsed().is_ok_and(|ago| ago < age))
}

/// Lets only releases through once a stop is engaged, an approval waits or the person has touched the computer, and marks
/// the screen as in use while it lets presses through.
struct Guarded<'a> {
    inner: &'a mut dyn Device,
    stop: &'a Path,
    approvals: &'a Path,
    person: &'a mut dyn Person,
    active: &'a Path,
    processes: &'a Path,
    uid: u32,
    marked: Option<Instant>,
    box_checked: Option<Instant>,
}

impl Device for Guarded<'_> {
    fn emit(&mut self, event: Event) -> io::Result<()> {
        let release = matches!(event, Event::Key(_, false) | Event::Button(_, false));
        if !release {
            if any_file(self.stop) {
                return Err(io::Error::other("stopped"));
            }
            if any_file(self.approvals) {
                return Err(io::Error::other("an approval is waiting"));
            }
            if person_here(self.person) {
                return Err(io::Error::other("the person is active"));
            }
            // a box that comes up during a long action: looked for a few times a second, not at every key
            if self.box_checked.is_none_or(|at| at.elapsed() >= BOX_EVERY) {
                if password_box_up(self.processes) {
                    return Err(io::Error::other("a password box is up"));
                }
                self.box_checked = Some(Instant::now());
            }
            if self.marked.is_none_or(|at| at.elapsed() >= MARK_EVERY) {
                mark_active(self.active, self.uid);
                self.marked = Some(Instant::now());
            }
        }
        self.inner.emit(event)
    }

    fn pause(&mut self, ms: u64) {
        self.inner.pause(ms);
    }
}

/// What an act is, for the audit: positions and lengths, never what was typed.
fn describe(args: &ActArgs) -> String {
    let mut line = format!("act {}", args.kind.as_str());
    for (name, value) in [
        ("x", args.x),
        ("y", args.y),
        ("x2", args.x2),
        ("y2", args.y2),
        ("dx", args.dx),
        ("dy", args.dy),
    ] {
        if let Some(value) = value {
            line.push_str(&format!(" {name}={value}"));
        }
    }
    if let Some(text) = &args.text {
        line.push_str(&format!(" text_len={}", text.chars().count()));
    }
    if let Some(name) = &args.name {
        line.push_str(&format!(" name={}", shown_name(name)));
    }
    if let Some(control) = &args.control {
        // a control's label, not a secret: written down, printable ASCII only and at most 60 characters
        let shown: String = control.chars().take(60).map(|c| if c.is_ascii_graphic() || c == ' ' { c } else { '?' }).collect();
        line.push_str(&format!(" control={shown}"));
    }
    if let Some(chord) = &args.key {
        // A single character key is typing one letter at a time, so it is not written down either.
        line.push_str(&format!(" key={}", shown_chord(chord)));
    }
    line
}

fn kind_name(kind: ErrorKind) -> String {
    serde_json::to_value(kind)
        .ok()
        .and_then(|v| v.as_str().map(str::to_string))
        .unwrap_or_default()
}

/// What is recorded for a request; None for what is not.
pub fn audit_what(op: &Op) -> Option<String> {
    match op {
        Op::Ping => None,
        Op::Observe { .. } => Some("observe".to_string()),
        Op::Read { .. } => Some("read".to_string()),
        Op::Act(args) => Some(describe(args)),
        Op::Stop { engaged } => Some(format!("stop {}", if *engaged { "on" } else { "off" })),
        Op::Approvals { waiting } => Some(format!("approvals waiting={waiting}")),
    }
}

/// A name as it is recorded: something that is not a name may be a password put in the wrong place.
fn shown_name(name: &str) -> &str {
    if nisse_secrets::valid_name(name).is_ok() {
        name
    } else {
        "<invalid>"
    }
}

/// One journal line: who, what, and why not.
pub fn audit_line(caller: &Caller, what: &str, refused: Option<&WireError>) -> String {
    let remote = if caller.remote { " remote" } else { "" };
    let outcome = refused.map_or_else(String::new, |e| format!(" refused={}", kind_name(e.kind)));
    format!("uid={}{remote} {what}{outcome}", caller.uid)
}

fn crop(frame: &Frame, region: Rect) -> Result<Frame, WireError> {
    let fits = region.x >= 0
        && region.y >= 0
        && region.w > 0
        && region.h > 0
        && i64::from(region.x) + i64::from(region.w) <= i64::from(frame.w)
        && i64::from(region.y) + i64::from(region.h) <= i64::from(frame.h);
    if !fits {
        let message = format!("That region is not inside the {}x{} screen.", frame.w, frame.h);
        return Err(WireError::new(ErrorKind::Invalid, message));
    }
    let (x, y, w, h) = (
        region.x as usize,
        region.y as usize,
        region.w as usize,
        region.h as usize,
    );
    let rgb = frame
        .rgb
        .chunks(frame.w as usize * 3)
        .skip(y)
        .take(h)
        .flat_map(|row| row[x * 3..(x + w) * 3].iter().copied())
        .collect();
    Ok(Frame {
        w: w as u32,
        h: h as u32,
        rgb,
    })
}

fn failed(message: impl Into<String>) -> WireError {
    WireError::new(ErrorKind::Failed, message)
}

fn to_value<T: serde::Serialize>(value: &T) -> Result<serde_json::Value, WireError> {
    serde_json::to_value(value).map_err(|e| failed(e.to_string()))
}

/// `snap-<number>.png`, the only names `read` serves.
fn picture_number(name: &str) -> Option<u64> {
    let digits = name.strip_prefix("snap-")?.strip_suffix(".png")?;
    (!digits.is_empty() && digits.bytes().all(|b| b.is_ascii_digit())).then(|| digits.parse().ok())?
}

pub type MakeDevice = Box<dyn FnMut() -> io::Result<Box<dyn Device>>>;

pub struct Service {
    system: Box<dyn System>,
    make_device: MakeDevice,
    device: Option<(Box<dyn Device>, Instant)>,
    person: Box<dyn Person>,
    dirs: Dirs,
    log: Box<dyn FnMut(String)>,
    /// The session and size of the last picture each caller saw: what their positions refer to.
    seen: HashMap<u32, (String, u32, u32)>,
    next_picture: u64,
}

impl Service {
    pub fn new(
        system: Box<dyn System>,
        make_device: MakeDevice,
        mut person: Box<dyn Person>,
        dirs: Dirs,
        log: Box<dyn FnMut(String)>,
    ) -> Service {
        // Watching from the start, so that what the person does before the first action is known.
        person.refresh();
        let next_picture = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map_or(1, |d| d.as_millis() as u64);
        Service {
            system,
            make_device,
            device: None,
            person,
            dirs,
            log,
            seen: HashMap::new(),
            next_picture,
        }
    }

    pub fn handle(&mut self, caller: &Caller, request: Request) -> Response {
        let what = audit_what(&request.op);
        let result = self.run(caller, request.op);
        if let Some(what) = what {
            (self.log)(audit_line(caller, &what, result.as_ref().err()));
        }
        match result {
            Ok(value) => Response::ok_with(request.id, value),
            Err(error) => Response::err(request.id, error.kind, &error.message),
        }
    }

    /// Drops idle devices and old pictures.
    pub fn tick(&mut self, now: Instant) {
        let idle = |used: &Instant| now.saturating_duration_since(*used) >= IDLE;
        // A stop is recorded by the connection that brought it, so the devices are let go here.
        let stopped = any_file(&self.dirs.stop);
        self.person.refresh();
        if self.device.as_ref().is_some_and(|(_, used)| stopped || idle(used)) {
            self.device = None;
        }
        for entry in std::fs::read_dir(&self.dirs.pictures).into_iter().flatten().flatten() {
            prune(&entry.path(), KEEP_PICTURES);
        }
    }

    fn state(&self) -> State {
        State {
            stopped: any_file(&self.dirs.stop),
            approval_waiting: any_file(&self.dirs.approvals),
            remote_allowed: self.dirs.remote_flag.exists(),
        }
    }

    /// The screen the rules are about; for operations that do not touch one, a stand-in that is the caller's own.
    fn screen_for(&self, caller: &Caller, op: &Op) -> Result<Screen, WireError> {
        match op {
            Op::Observe { .. } | Op::Act(_) => {
                active_screen(self.system.as_ref()).map_err(|e| failed(format!("No screen: {e}.")))
            }
            _ => Ok(Screen {
                uid: caller.uid,
                kind: ScreenKind::Person,
                session: String::new(),
                user: String::new(),
            }),
        }
    }

    fn run(&mut self, caller: &Caller, op: Op) -> Result<serde_json::Value, WireError> {
        if let Op::Stop { engaged } = op {
            apply_stop(&self.dirs, caller, engaged)?;
            if engaged {
                self.device = None;
            }
            return Ok(serde_json::json!({}));
        }
        // A stop answers before anything is asked about the screen.
        let state = self.state();
        if state.stopped {
            self.device = None;
        }
        let screen = self.screen_for(caller, &op)?;
        decide(&op, caller, &screen, &state)?;
        match op {
            Op::Ping | Op::Stop { .. } => Ok(serde_json::json!({})),
            Op::Approvals { waiting } => {
                apply_approvals(&self.dirs, caller, waiting)?;
                Ok(serde_json::json!({}))
            }
            Op::Observe { region } => self.observe(caller, &screen, region),
            Op::Read { path } => self.read(caller, &path),
            Op::Act(args) => self.act(caller, &screen, args),
        }
    }

    fn picture(&self, screen: &Screen) -> Result<Frame, String> {
        capture(self.system.as_ref(), screen, &self.dirs.shot)
    }

    /// `acting` keeps the indicator up while an action's effect is waited for.
    fn settle(&self, screen: &Screen, acting: bool) -> Result<SettleOutcome, WireError> {
        let mut next = || {
            if acting {
                mark_active(&self.dirs.active, screen.uid);
            }
            self.picture(screen)
        };
        let mut sleep = |ms| std::thread::sleep(Duration::from_millis(ms));
        settle_loop(&mut next, &mut sleep, &SETTLE).map_err(failed)
    }

    fn observe(
        &mut self,
        caller: &Caller,
        screen: &Screen,
        region: Option<Rect>,
    ) -> Result<serde_json::Value, WireError> {
        let outcome = self.settle(screen, false)?;
        // the screen may have changed hands while the picture was taken, and the card's fallback reads whatever is shown: no
        // picture of another session is given (review N-812d, as act does)
        let now = active_screen(self.system.as_ref()).map_err(|e| failed(format!("No screen: {e}.")))?;
        if (now.session, now.uid) != (screen.session.clone(), screen.uid) {
            return Err(WireError::new(ErrorKind::Stale, "Another session took the screen, so no picture was taken. Observe again."));
        }
        let full = outcome.frame;
        self.seen.insert(caller.uid, (screen.session.clone(), full.w, full.h));
        let shown = match region {
            Some(region) => crop(&full, region)?,
            None => full.clone(),
        };
        let (snapshot, path) = self
            .save(caller.uid, &shown)
            .map_err(|e| failed(format!("no picture saved: {e}")))?;
        to_value(&ObserveResult {
            snapshot,
            settled: outcome.settled,
            frame_change: outcome.last_change,
            width: shown.w,
            height: shown.h,
            screenshot_path: path.to_string_lossy().into_owned(),
            blank: is_blank(&full),
        })
    }

    /// The pictures folder is the service's, so a caller cannot plant links in it; each file is the caller's alone.
    fn save(&mut self, uid: u32, frame: &Frame) -> io::Result<(u64, PathBuf)> {
        let folder = self.dirs.pictures.join(uid.to_string());
        std::fs::create_dir_all(&folder)?;
        std::fs::set_permissions(&self.dirs.pictures, std::fs::Permissions::from_mode(0o755))?;
        std::fs::set_permissions(&folder, std::fs::Permissions::from_mode(0o711))?;
        prune(&folder, KEEP_PICTURES - 1);
        self.next_picture += 1;
        let path = folder.join(format!("snap-{}.png", self.next_picture));
        let bytes = png_encode(frame).map_err(io::Error::other)?;
        let mut file = std::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .mode(0o400)
            .open(&path)?;
        file.write_all(&bytes)?;
        std::os::unix::fs::fchown(&file, Some(uid), None)?;
        Ok((self.next_picture, path))
    }

    fn read(&self, caller: &Caller, name: &str) -> Result<serde_json::Value, WireError> {
        let no_such = || WireError::new(ErrorKind::Invalid, "There is no such picture.");
        let name = name.rsplit_once('/').map_or(Some(name), |(folder, file)| {
            // The full path `observe` returned is accepted; any other path is not.
            (Path::new(folder) == self.dirs.pictures.join(caller.uid.to_string())).then_some(file)
        });
        let name = name.filter(|n| picture_number(n).is_some()).ok_or_else(no_such)?;
        let path = self.dirs.pictures.join(caller.uid.to_string()).join(name);
        let bytes = std::fs::read(path).map_err(|_| no_such())?;
        Ok(serde_json::json!({ "data_base64": base64::engine::general_purpose::STANDARD.encode(bytes) }))
    }

    fn device(&mut self) -> Result<&mut (Box<dyn Device>, Instant), WireError> {
        if self.device.is_none() {
            let made = (self.make_device)().map_err(|e| failed(format!("no virtual device: {e}")))?;
            self.device = Some((made, Instant::now()));
        }
        self.device.as_mut().ok_or_else(|| failed("no virtual device"))
    }

    fn act(&mut self, caller: &Caller, screen: &Screen, args: ActArgs) -> Result<serde_json::Value, WireError> {
        let positional = args.x.is_some() || args.y.is_some();
        let seen = self.seen.get(&caller.uid);
        if positional && seen.is_none() {
            return Err(WireError::new(
                ErrorKind::Invalid,
                "Observe first, so there is a picture to point at.",
            ));
        }
        let seen = seen
            .filter(|(session, _, _)| *session == screen.session)
            .map(|&(_, w, h)| (w, h));
        if positional && seen.is_none() {
            return Err(WireError::new(
                ErrorKind::Stale,
                "That picture was of another session. Observe again.",
            ));
        }
        if args.kind == ActKind::WaitSettled {
            let outcome = self.settle(screen, false)?;
            return to_value(&ActResult {
                resolved_x: 0,
                resolved_y: 0,
                settled: outcome.settled,
                frame_change: outcome.last_change,
                no_effect: false,
                modifiers: vec![],
            });
        }
        if args.kind == ActKind::Password {
            // the name (for the audit) and the value the screen tools looked up in the wallet (N-706), and nothing else
            let only_these = ActArgs {
                name: args.name.clone(),
                secret: args.secret.clone(),
                ..ActArgs::new(ActKind::Password)
            };
            let has_value = args.secret.as_ref().is_some_and(|s| !s.reveal().is_empty());
            // a name that is not one may be a value put in the wrong place: refused, and not written down
            let named = args.name.as_deref().is_some_and(|n| nisse_secrets::valid_name(n).is_ok());
            if !named || !has_value || args != only_these {
                let message = "A password action takes a name and its value and nothing else.";
                return Err(WireError::new(ErrorKind::Invalid, message));
            }
        } else if args.secret.is_some() {
            let message = "Only a password action carries a secret.";
            return Err(WireError::new(ErrorKind::Invalid, message));
        }
        if args.kind == ActKind::Press {
            // a control's name (N-612), and nothing else: the service presses nothing itself
            let only_this = ActArgs {
                control: args.control.clone(),
                ..ActArgs::new(ActKind::Press)
            };
            let good = args.control.as_deref().is_some_and(|c| {
                (1..=100).contains(&c.chars().count()) && !c.chars().any(char::is_control)
            });
            if !good || args != only_this {
                let message = "A press action takes a control's name (at most 100 characters) and nothing else.";
                return Err(WireError::new(ErrorKind::Invalid, message));
            }
        } else if args.control.is_some() {
            let message = "Only a press action names a control.";
            return Err(WireError::new(ErrorKind::Invalid, message));
        }
        self.person.refresh();
        if person_here(self.person.as_mut()) {
            return Err(person_active());
        }
        if password_box_up(&self.dirs.processes) {
            return Err(password_box());
        }
        if args.kind == ActKind::Press {
            // allowed: the screen tools press it through the accessibility tree (N-612). Marked like any act, so that the
            // daemon refuses a person-only method the press may reach (N-812d).
            mark_active(&self.dirs.active, screen.uid);
            return to_value(&ActResult {
                resolved_x: 0,
                resolved_y: 0,
                settled: true,
                frame_change: 0.0,
                no_effect: false,
                modifiers: vec![],
            });
        }
        if matches!(args.kind, ActKind::Type | ActKind::Password) && caps_lock_on(&self.dirs.leds) {
            let message = "Caps Lock is on, so nothing was typed. Press the Caps_Lock key first.";
            return Err(WireError::new(ErrorKind::Invalid, message));
        }
        // The value came with the act, from the person's wallet (N-706).
        let secret = match args.kind {
            ActKind::Password => args.secret.clone(),
            _ => None,
        };
        // The indicator is part of the screen: it has to be up before the picture the action is judged against, or its
        // coming would look like the action's effect.
        let shown = marked_within(&self.dirs.active, screen.uid, STILL_SHOWN);
        mark_active(&self.dirs.active, screen.uid);
        if !shown {
            std::thread::sleep(TO_SHOW);
        }
        let before = self.picture(screen).map_err(failed)?;
        let size = (before.w, before.h);
        let layout = match args.kind {
            ActKind::Type | ActKind::Key | ActKind::Password => live_keys(self.system.as_ref(), screen).ok(),
            _ => None,
        };
        // The screen may have changed hands while the picture was taken.
        let now = active_screen(self.system.as_ref()).map_err(|e| failed(format!("No screen: {e}.")))?;
        if (now.session, now.uid) != (screen.session.clone(), screen.uid) {
            let message = "Another session took the screen, so nothing was done. Observe again.";
            return Err(WireError::new(ErrorKind::Stale, message));
        }
        let stop = self.dirs.stop.clone();
        self.device()?;
        let (device, used) = self.device.as_mut().ok_or_else(|| failed("no virtual device"))?;
        let mut guarded = Guarded {
            inner: device.as_mut(),
            stop: &stop,
            approvals: &self.dirs.approvals,
            person: self.person.as_mut(),
            active: &self.dirs.active,
            processes: &self.dirs.processes,
            uid: screen.uid,
            marked: None,
            box_checked: None,
        };
        let done = match &secret {
            // The keys and Return go out together; the next picture is taken after them.
            Some(secret) => type_password(&mut guarded, secret.reveal(), layout.as_ref()).map(|()| (0, 0)),
            None => perform(&mut guarded, &args, size, seen.unwrap_or(size), layout.as_ref()),
        };
        *used = Instant::now();
        let (x, y) = match done {
            Ok(point) => point,
            Err(error) => {
                if any_file(&stop) {
                    self.device = None;
                    return Err(WireError::new(ErrorKind::Stopped, "All AI activity is stopped."));
                }
                if any_file(&self.dirs.approvals) {
                    return Err(approval_waiting());
                }
                if person_here(self.person.as_mut()) {
                    return Err(person_active());
                }
                if error.kind == ErrorKind::Failed {
                    self.device = None;
                }
                return Err(error);
            }
        };
        std::thread::sleep(AFTER_ACT);
        let after = self.settle(screen, true)?;
        let changed = changed_fraction(&before, &after.frame);
        to_value(&ActResult {
            resolved_x: x,
            resolved_y: y,
            settled: after.settled,
            frame_change: changed,
            no_effect: changed == 0.0,
            modifiers: args.modifiers,
        })
    }
}

/// Keeps the newest `keep` pictures of a folder, and none older than the limit.
fn prune(folder: &Path, keep: usize) {
    let mut pictures: Vec<(u64, PathBuf)> = std::fs::read_dir(folder)
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|e| Some((picture_number(e.file_name().to_str()?)?, e.path())))
        .collect();
    pictures.sort_by_key(|(number, _)| std::cmp::Reverse(*number));
    for (index, (_, path)) in pictures.iter().enumerate() {
        let old = std::fs::metadata(path)
            .and_then(|m| m.modified())
            .is_ok_and(|at| at.elapsed().is_ok_and(|age| age > KEEP_FOR));
        if index >= keep || old {
            let _ = std::fs::remove_file(path);
        }
    }
}
