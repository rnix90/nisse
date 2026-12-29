// SPDX-License-Identifier: GPL-2.0-or-later
//! Programs their maker gives out as a Windows package (N-927m; Teams is the first): nisse does what the maker's small installer and Windows' package service would do. The package comes from
//! the maker's address, is used only when `nisse-msix` has proven it, and is unpacked where Windows puts it, each version into a folder of its own. While the program runs nisse asks once a
//! day for a newer one, which waits for the next start; the version before stays until the new one has run, and comes back when it does not.
use std::ffi::OsString;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::mpsc;

use nisse_msix::{Identity, Package};
use nisse_prefix::Run;
use serde::{Deserialize, Serialize};

use crate::{menu, recipe, recipe::Recipe, Kind, LaunchError, Launcher, Outcome, Runner};

const STATE: &str = "nisse-package.json";
/// Under `drive_c`, so that the progress in the panel counts what arrives.
const DOWNLOAD: &str = "drive_c/nisse-package";
const APPS: &str = "drive_c/Program Files/WindowsApps";
const DAY: u64 = 24 * 3600;
/// A version that fails so many times in a row goes back; once can be chance.
const CHANCES: u32 = 2;

/// Which version runs, in the program's Windows folder.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub struct Installed {
    /// The folder of the version that is started.
    pub current: String,
    /// The one before, until the current one has run for a while.
    pub previous: Option<String>,
    pub proven: bool,
    /// How often in a row the current one has ended with an error before it was proven.
    pub failures: u32,
    /// Versions that were taken back, and are not fetched again.
    pub refused: Vec<String>,
    /// When the maker's address was asked last, in seconds since 1970.
    pub asked_at: u64,
    /// What it said about when the package was changed.
    pub changed: String,
}

impl Installed {
    pub fn load(dir: &Path) -> Option<Installed> {
        serde_json::from_str(&fs::read_to_string(dir.join(STATE)).ok()?).ok().filter(|i: &Installed| !i.current.is_empty())
    }

    pub fn save(&self, dir: &Path) -> io::Result<()> {
        let tmp = dir.join(format!("{STATE}.tmp"));
        fs::write(&tmp, serde_json::to_string_pretty(self).map_err(io::Error::other)?)?;
        fs::rename(&tmp, dir.join(STATE))
    }
}

/// `$XDG_DATA_HOME`, else `~/.local/share`.
pub(crate) fn data_dir() -> PathBuf {
    let get = |k: &str| std::env::var_os(k).filter(|v| !v.is_empty()).map(PathBuf::from);
    get("XDG_DATA_HOME").unwrap_or_else(|| get("HOME").unwrap_or_default().join(".local/share"))
}

/// The version in a package folder's name (`MSTeams_26334.1708.5530.6563_x64__8wekyb3d8bbwe`).
fn version_of(folder: &str) -> Option<[u16; 4]> {
    let mut parts = folder.split('_').nth(1)?.split('.');
    let mut out = [0u16; 4];
    for v in &mut out {
        *v = parts.next()?.parse().ok()?;
    }
    Some(out)
}

fn newer(a: &str, than: &str) -> bool {
    version_of(a) > version_of(than)
}

/// The two parts of a recipe this is about.
struct App<'a> {
    recipe: &'a Recipe,
    package: &'a recipe::Package,
}

impl<'a> App<'a> {
    fn of(recipe: &'a Recipe) -> Option<App<'a>> {
        recipe.package.as_ref().map(|package| App { recipe, package })
    }

    fn failed(&self, why: impl std::fmt::Display) -> LaunchError {
        LaunchError::Prepare(format!("{} could not be installed. {why}", self.recipe.title))
    }
}

/// Where packages come from and what a new one needs: apart from the launcher, as it is asked while the program runs.
struct Source {
    curl: PathBuf,
    root: Vec<u8>,
    clock: fn() -> u64,
    audit_log: PathBuf,
}

impl Source {
    fn of(l: &Launcher) -> Source {
        Source { curl: l.curl.clone(), root: l.package_root.clone(), clock: l.clock, audit_log: l.audit_log.clone() }
    }

    fn command(&self) -> Command {
        let mut c = Command::new(&self.curl);
        c.args(["-q", "-sSfL", "--retry", "2", "--proto", "=https", "--proto-redir", "=https"]).stdin(Stdio::null()).stderr(Stdio::null());
        c
    }

    /// When the maker's package was changed last, as its server says; None without internet.
    fn changed_at(&self, app: &App) -> Option<String> {
        let out = self.command().args(["--head", &app.package.url]).output().ok().filter(|o| o.status.success())?;
        // each address on the way there answers; the last one is the package's
        String::from_utf8_lossy(&out.stdout).lines().filter_map(|l| l.split_once(':')).filter(|(k, _)| k.eq_ignore_ascii_case("last-modified")).next_back().map(|(_, v)| v.trim().to_string())
    }

    fn fetch(&self, app: &App, to: &Path) -> Result<(), LaunchError> {
        let ready = to.parent().is_some_and(|d| fs::create_dir_all(d).is_ok());
        let got = ready && self.command().arg("-o").arg(to).arg(&app.package.url).stdout(Stdio::null()).status().is_ok_and(|s| s.success());
        if got {
            Ok(())
        } else {
            Err(LaunchError::Prepare(format!("{} could not be downloaded. Is this computer online?", app.recipe.title)))
        }
    }

    /// Proves a package and unpacks it when `wanted` says so; the name of its folder.
    fn unpack(&self, app: &App, from: &Path, dir: &Path, wanted: impl Fn(&str) -> bool) -> Result<Option<String>, LaunchError> {
        let mut package = Package::open_with_root(from, &self.root).map_err(|e| app.failed(e))?;
        if package.identity().name != app.package.name {
            return Err(app.failed("The package is for another program."));
        }
        let folder = package.identity().folder();
        if !wanted(&folder) {
            return Ok(None);
        }
        package.unpack(&dir.join(APPS)).map_err(|e| app.failed(e))?;
        Ok(Some(folder))
    }

    /// Asks for a newer version; true when one was unpacked for the next start. What goes wrong leaves the version that is there.
    fn update(&self, app: &App, dir: &Path) -> Result<bool, LaunchError> {
        let load = || Installed::load(dir).ok_or_else(|| app.failed("Its Windows folder is damaged."));
        let mut state = load()?;
        state.asked_at = (self.clock)();
        let changed = self.changed_at(app).filter(|c| !c.is_empty() && *c != state.changed);
        let _ = state.save(dir);
        let Some(changed) = changed else { return Ok(false) };
        let file = dir.join(DOWNLOAD).join("newer.msix");
        let new = self.fetch(app, &file).and_then(|()| self.unpack(app, &file, dir, |folder| newer(folder, &state.current) && !state.refused.iter().any(|r| r == folder)));
        let _ = fs::remove_dir_all(dir.join(DOWNLOAD));
        // the fetching took a while
        let mut state = load()?;
        let new = match new {
            Ok(new) => new,
            Err(e) => {
                note(&self.audit_log, app, dir, "not updated", &e.to_string());
                return Err(e);
            }
        };
        state.changed = changed;
        if let Some(folder) = &new {
            let old = std::mem::replace(&mut state.current, folder.clone());
            if state.proven {
                state.previous = Some(old);
            }
            (state.proven, state.failures) = (false, 0);
            note(&self.audit_log, app, dir, "updated", &format!("{folder} is used from the next start on"));
        }
        state.save(dir).map_err(|e| app.failed(e))?;
        Ok(new.is_some())
    }
}

/// Takes away the versions that are neither the current one nor the one before.
fn tidy(dir: &Path, state: &Installed) {
    for e in fs::read_dir(dir.join(APPS)).into_iter().flatten().flatten() {
        let name = e.file_name().to_string_lossy().to_string();
        if name != state.current && state.previous.as_deref() != Some(name.as_str()) {
            let _ = fs::remove_dir_all(e.path());
        }
    }
}

impl Launcher {
    /// The path a package program's Windows folder and record are named after, whatever file was opened.
    pub fn app_path(&self, name: &str) -> PathBuf {
        self.store.root().join("packages").join(name)
    }

    /// For a double-click: None when the file has nothing to do with a package. Otherwise the program is installed, unless it is there already, and opened.
    pub(crate) fn package_of(&self, canon: &Path, kind: Kind) -> Option<Result<Outcome, LaunchError>> {
        let list = recipe::Recipes::load(&self.recipes);
        let (app, file) = match kind {
            Kind::Msix => {
                let known = nisse_msix::peek(canon).and_then(|i| list.for_package(&i.name).map(|r| (r, i)));
                match known {
                    Some((r, identity)) => (App::of(r)?, Some((canon, identity))),
                    None => return Some(Err(LaunchError::NotAProgram("nisse can only install packages it knows, and this is not one of them.".into()))),
                }
            }
            Kind::Exe => (App::of(list.find(canon)?)?, None),
            _ => return None,
        };
        Some(self.open_package(&app, file))
    }

    fn open_package(&self, app: &App, file: Option<(&Path, Identity)>) -> Result<Outcome, LaunchError> {
        if self.engine.is_none() {
            return Err(LaunchError::CannotWork { title: app.recipe.title.clone(), notice: format!("{} needs a newer nisse.", app.recipe.title) });
        }
        let there = self.installed(app);
        let wanted = match (&there, &file) {
            (None, _) => true,
            // a newer one that the person fetched is taken at once
            (Some((_, state)), Some((_, identity))) => newer(&identity.folder(), &state.current),
            (Some(_), None) => false,
        };
        if wanted {
            self.install_package(app, file.map(|(path, _)| path))?;
        }
        self.run_app(&app.package.name, &[])
    }

    /// The program's Windows folder and what is in it, when it is installed.
    fn installed(&self, app: &App) -> Option<(PathBuf, Installed)> {
        let record = self.store.record(&self.app_path(&app.package.name));
        let dir = self.store.folders().join(record.engine_dirs.get(Runner::NisseWine.name())?);
        let state = Installed::load(&dir)?;
        dir.join(APPS).join(&state.current).join(&app.package.program).is_file().then_some((dir, state))
    }

    fn install_package(&self, app: &App, file: Option<&Path>) -> Result<(), LaunchError> {
        let path = self.app_path(&app.package.name);
        let dir = self.folder(&path, Runner::NisseWine)?.dir;
        self.follow_recipe(app.recipe, &path, Runner::NisseWine, &dir);
        let source = Source::of(self);
        let done: Result<Installed, LaunchError> = self.with_progress(&dir, || {
            let changed = if file.is_none() { source.changed_at(app).unwrap_or_default() } else { String::new() };
            let fetched = dir.join(DOWNLOAD).join("package.msix");
            let from = match file {
                Some(f) => f,
                None => {
                    source.fetch(app, &fetched)?;
                    &fetched
                }
            };
            let folder = source.unpack(app, from, &dir, |_| true)?.unwrap_or_default();
            let old = Installed::load(&dir).filter(|s| s.current != folder);
            let state = Installed {
                previous: old.as_ref().and_then(|s| if s.proven { Some(s.current.clone()) } else { s.previous.clone() }),
                refused: old.map(|s| s.refused).unwrap_or_default().into_iter().filter(|r| *r != folder).collect(),
                current: folder,
                asked_at: (self.clock)(),
                changed,
                ..Installed::default()
            };
            state.save(&dir).map_err(|e| app.failed(format!("{}.", e.to_string().trim_end_matches('.'))))?;
            Ok(state)
        });
        let _ = fs::remove_dir_all(dir.join(DOWNLOAD));
        let state = match done {
            Ok(state) => state,
            Err(e) => {
                note(&self.audit_log, app, &dir, "not installed", &e.to_string());
                return Err(e);
            }
        };
        note(&self.audit_log, app, &dir, "installed", &state.current);
        self.app_entry(app, &dir, &state);
        Ok(())
    }

    fn app_entry(&self, app: &App, dir: &Path, state: &Installed) {
        if let Err(e) = menu::write_app_entry(&self.data, &app.recipe.title, app.package, &dir.join(APPS).join(&state.current)) {
            eprintln!("nisse-win-run: the menu entry of {} could not be written: {e}", app.recipe.title);
        }
    }

    /// Starts a program that came as a package, with a link or without, and waits for its end.
    pub fn run_app(&self, name: &str, args: &[OsString]) -> Result<Outcome, LaunchError> {
        let list = recipe::Recipes::load(&self.recipes);
        let missing = || LaunchError::Missing("This program is not installed any more. Install it again.".into());
        let app = list.for_package(name).and_then(App::of).ok_or_else(missing)?;
        let (dir, mut state) = self.installed(&app).ok_or_else(missing)?;
        if self.engine.is_none() {
            return Err(LaunchError::CannotWork { title: app.recipe.title.clone(), notice: format!("{} needs a newer nisse.", app.recipe.title) });
        }
        // the first start is the program; one beside it only hands over its link, and says nothing about the version
        let lock = fs::File::options().create(true).truncate(false).write(true).open(dir.join("nisse-package.lock")).ok();
        let first = lock.as_ref().is_some_and(|l| l.try_lock().is_ok());
        let path = self.app_path(name);
        let log = self.log_path(&path);
        if first {
            let _ = fs::remove_file(&log);
        }
        loop {
            let home = dir.join(APPS).join(&state.current);
            let mut plan = self.plan(Runner::NisseWine, Kind::Exe, &home.join(&app.package.program), &dir);
            plan.args.extend(args.iter().cloned());
            let at = (self.clock)();
            let done = if first { self.while_it_runs(&app, &dir, || self.call_in(&plan, Runner::NisseWine, &log, Some(&home))) } else { self.call_in(&plan, Runner::NisseWine, &log, Some(&home)) };
            let (status, lasted) = done?;
            let settled = lasted >= self.settled_after;
            if first {
                let _ = self.store.note(&path, Run { at, runner: Runner::NisseWine.name().to_string(), ok: status.success(), lasted: settled });
                // it may have been proven, or a newer one may have come, while it ran
                state = Installed::load(&dir).unwrap_or(state);
                if !status.success() && !settled && !state.proven && self.went_back(&app, &dir, &mut state) {
                    continue;
                }
            }
            return Ok(Outcome { runner: Runner::NisseWine, tried: vec![Runner::NisseWine], ok: status.success(), exit_code: status.code(), prefix_created: false, log, notice: None, fixed: Vec::new() });
        }
    }

    /// Runs the program, and once it has lasted: it is proven, and the maker is asked for a newer one when the last time was a day ago.
    fn while_it_runs<T>(&self, app: &App, dir: &Path, run: impl FnOnce() -> T) -> T {
        let (ended, end) = mpsc::channel::<()>();
        let (settled_after, source) = (self.settled_after, Source::of(self));
        std::thread::scope(|scope| {
            scope.spawn(move || {
                if end.recv_timeout(settled_after) == Err(mpsc::RecvTimeoutError::Timeout) {
                    let Some(mut state) = Installed::load(dir) else { return };
                    if !state.proven {
                        (state.previous, state.proven, state.failures) = (None, true, 0);
                        let _ = state.save(dir);
                        tidy(dir, &state);
                    }
                    if (source.clock)().saturating_sub(state.asked_at) >= DAY {
                        let _ = source.update(app, dir);
                    }
                }
            });
            let out = run();
            drop(ended);
            out
        })
    }

    /// Counts a failure of a version that never ran for long; true when it was given up and the one before is back.
    fn went_back(&self, app: &App, dir: &Path, state: &mut Installed) -> bool {
        state.failures += 1;
        let before = state.previous.clone().filter(|p| dir.join(APPS).join(p).join(&app.package.program).is_file());
        let back = match before {
            Some(old) if state.failures >= CHANCES => {
                let bad = std::mem::replace(&mut state.current, old);
                let _ = fs::remove_dir_all(dir.join(APPS).join(&bad));
                note(&self.audit_log, app, dir, "went back", &format!("{bad} did not start, so {} is used again", state.current));
                state.refused.push(bad);
                (state.previous, state.proven, state.failures) = (None, true, 0);
                self.app_entry(app, dir, state);
                true
            }
            _ => false,
        };
        let _ = state.save(dir);
        back
    }

    /// Asks the maker for a newer version now; true when one was unpacked for the next start. What goes wrong leaves the version that is there.
    pub fn update_app(&self, name: &str) -> Result<bool, LaunchError> {
        let list = recipe::Recipes::load(&self.recipes);
        let missing = || LaunchError::Missing("This program is not installed any more. Install it again.".into());
        let app = list.for_package(name).and_then(App::of).ok_or_else(missing)?;
        let (dir, _) = self.installed(&app).ok_or_else(missing)?;
        Source::of(self).update(&app, &dir)
    }
}

fn note(log: &Path, app: &App, dir: &Path, step: &str, note: &str) {
    let detail = serde_json::json!({
        "program": app.recipe.title,
        "package": app.package.name,
        "prefix": dir.display().to_string(),
        "step": step,
        "note": note,
        "guard": "allowed: inside the program's own prefix, as the person",
    });
    let rec = nisse_audit::AuditRecord {
        ts: nisse_audit::now_rfc3339(),
        session: None,
        actor: "nisse-windows".into(),
        kind: "windows-package".into(),
        source: Some("windows".into()),
        detail,
        changed: None,
    };
    if let Ok(log) = nisse_audit::AuditLog::open(log.to_path_buf()) {
        let _ = log.append(&rec);
    }
}
