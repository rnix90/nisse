// SPDX-License-Identifier: GPL-2.0-or-later
//! The launcher for Windows programs (N-927c, docs/windows-compat.md): what a double-click on a .exe, .msi, .lnk or .bat starts.
//!
//! The person is asked nothing. The file gets its own prefix (nisse-prefix: a copy of one clean template, made the first time), is run in it through the runner
//! that the program's record picks (the one that worked last) or else the rule (Wine), and the run is noted for next time. What the runner printed is kept in a log
//! that the compatibility doctor (N-927e) reads. While the template is made, a one-word status file says so, for the panel (N-927g).
use std::ffi::OsString;
use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

mod advisor;
pub mod menu;
pub mod graphics;
pub mod package;
pub mod recipe;
pub use advisor::{build_prompt, local_proposer_from, parse_answer, ClaudeProposer, Consent, KdialogConsent, OllamaProposer, Proposer, CLOUD_NOTICE, LOG_TAIL_BYTES};

use nisse_prefix::{PrefixError, Run, Store, TemplateMaker, WineBoot};
use serde::Deserialize;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Exe,
    Msi,
    Lnk,
    Bat,
    /// A Windows package (N-927m): installed, not started
    Msix,
}

impl Kind {
    pub fn of(path: &Path) -> Option<Kind> {
        match path.extension()?.to_string_lossy().to_ascii_lowercase().as_str() {
            "exe" => Some(Kind::Exe),
            "msi" => Some(Kind::Msi),
            "lnk" => Some(Kind::Lnk),
            "bat" | "cmd" => Some(Kind::Bat),
            "msix" => Some(Kind::Msix),
            _ => None,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Runner {
    /// nisse's own Wine, in a folder of its own beside Fedora's (N-927k).
    NisseWine,
    Wine,
    ProtonGe,
}

impl Runner {
    pub fn name(self) -> &'static str {
        match self {
            Runner::NisseWine => nisse_prefix::OWN_WINE,
            Runner::Wine => "wine",
            Runner::ProtonGe => "proton-ge",
        }
    }

    pub fn from_name(name: &str) -> Option<Runner> {
        match name {
            nisse_prefix::OWN_WINE => Some(Runner::NisseWine),
            "wine" => Some(Runner::Wine),
            "proton-ge" => Some(Runner::ProtonGe),
            _ => None,
        }
    }
}

/// Said when a Windows program stopped with an error and no entry of the list explains it (Bert, 2026-12-22): a hint, not a claim about any program.
pub const GENERAL_FAILURE_NOTICE: &str = "The program stopped with an error. If it is an online game, its anti-cheat may be the reason: many anti-cheat systems do not work on Linux, and areweanticheatyet.com lists them game by game.";

/// What `notify-send` is given. Critical: the person has just double-clicked something and it did not work, and AI Native holds ordinary notices back.
pub fn notice_args(title: &str, message: &str) -> Vec<String> {
    ["--app-name=nisse", "--icon=nisse-assistant", "--urgency=critical", title, message].map(String::from).to_vec()
}

/// Where Fedora keeps the 64-bit and the 32-bit libraries below. Wine does not look there, so .NET (Wine Mono) could not start a program.
pub const LIBRARIES_64: &str = "/usr/x86_64-w64-mingw32/sys-root/mingw/bin";
pub const LIBRARIES_32: &str = "/usr/i686-w64-mingw32/sys-root/mingw/bin";
/// What Wine Mono's own libraries ask for.
const NET_LIBRARIES: &[&str] = &["iconv.dll", "libgcc_s_seh-1.dll", "libgcc_s_dw2-1.dll", "libwinpthread-1.dll", "zlib1.dll"];

/// Every message is a plain sentence a person can read.
#[derive(Debug)]
pub enum LaunchError {
    NotAProgram(String),
    Missing(String),
    Prepare(String),
    NoRoom(String),
    Runner(String),
    /// A program that cannot work here (N-927f): the list's own title and sentence.
    CannotWork { title: String, notice: String },
}

impl std::fmt::Display for LaunchError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            LaunchError::NotAProgram(m) | LaunchError::Missing(m) | LaunchError::Prepare(m) | LaunchError::NoRoom(m) | LaunchError::Runner(m) => f.write_str(m),
            LaunchError::CannotWork { notice, .. } => f.write_str(notice),
        }
    }
}

impl std::error::Error for LaunchError {}

#[derive(Debug)]
pub struct Outcome {
    /// The runner of the last try.
    pub runner: Runner,
    /// Every runner tried for this launch, in order (two when the first one failed and the other was tried).
    pub tried: Vec<Runner>,
    pub ok: bool,
    pub exit_code: Option<i32>,
    pub prefix_created: bool,
    pub log: PathBuf,
    /// What cannot work, said plainly, when an advisory entry of the list matched the program and it failed (N-927f).
    pub notice: Option<String>,
    /// The fixes of the doctor that were made and kept for this launch (verbs).
    pub fixed: Vec<String>,
}

/// How a runner is called: the program, its arguments and the variables that point it at the prefix.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Plan {
    pub program: PathBuf,
    pub args: Vec<OsString>,
    pub env: Vec<(String, String)>,
}

/// One entry of `windows-cannot-work.toml`: what a program cannot do here, found by a file or folder name next to it.
#[derive(Debug, Clone, Deserialize)]
pub struct Entry {
    pub id: String,
    #[serde(default)]
    pub title: String,
    pub markers: Vec<String>,
    /// A blocking entry refuses the program; an advisory one only explains a failure.
    #[serde(default)]
    pub blocks: bool,
    pub notice: String,
}

#[derive(Deserialize, Default)]
struct CannotFile {
    #[serde(default)]
    entry: Vec<Entry>,
}

/// The list of what cannot work here (N-927f).
#[derive(Debug, Default)]
pub struct Cannot {
    entries: Vec<Entry>,
}

const SCAN_FILES: usize = 2000;
const SCAN_FOLDERS: usize = 50;

impl Cannot {
    /// A list that is missing or cannot be read is empty: it must never stop a program from starting.
    pub fn load(path: &Path) -> Cannot {
        fs::read_to_string(path).ok().and_then(|t| Cannot::from_text(&t).ok()).unwrap_or_default()
    }

    pub fn from_text(text: &str) -> Result<Cannot, String> {
        let file: CannotFile = toml::from_str(text).map_err(|e| e.to_string())?;
        let entries = file
            .entry
            .into_iter()
            .map(|mut e| {
                if e.title.is_empty() {
                    e.title = "Not Supported Here".into();
                }
                e
            })
            .collect();
        Ok(Cannot { entries })
    }

    pub fn entries(&self) -> &[Entry] {
        &self.entries
    }

    /// The first entry with a marker in the program's own folder or one folder down (any case).
    pub fn find(&self, exe: &Path) -> Option<&Entry> {
        if self.entries.is_empty() {
            return None;
        }
        let dir = exe.parent()?;
        let mut names: std::collections::HashSet<String> = std::collections::HashSet::new();
        let mut folders = Vec::new();
        for e in fs::read_dir(dir).ok()?.filter_map(|e| e.ok()).take(SCAN_FILES) {
            names.insert(e.file_name().to_string_lossy().to_lowercase());
            if e.path().is_dir() && folders.len() < SCAN_FOLDERS {
                folders.push(e.path());
            }
        }
        for f in folders {
            if let Ok(rd) = fs::read_dir(f) {
                for e in rd.filter_map(|e| e.ok()).take(SCAN_FILES) {
                    names.insert(e.file_name().to_string_lossy().to_lowercase());
                }
            }
        }
        self.entries.iter().find(|e| e.markers.iter().any(|m| names.contains(&m.to_lowercase())))
    }
}

pub struct Launcher {
    store: Store,
    wine: PathBuf,
    umu: PathBuf,
    proton: Option<PathBuf>,
    /// nisse's own Wine, where it is installed.
    engine: Option<PathBuf>,
    state_dir: PathBuf,
    maker: Box<dyn TemplateMaker>,
    engine_maker: Box<dyn TemplateMaker>,
    recipes: PathBuf,
    vulkaninfo: PathBuf,
    software_vulkan: PathBuf,
    dxvk: PathBuf,
    curl: PathBuf,
    progress_every: Duration,
    clock: fn() -> u64,
    retry: bool,
    quick_fail: Duration,
    cannot_list: PathBuf,
    fixes: PathBuf,
    doctor: bool,
    fix_runner: Box<dyn FixRunner>,
    audit_log: PathBuf,
    /// The Local Model and a cloud AI, asked in that order when no rule fits (N-927i); neither is set unless the caller says so.
    local: Option<Box<dyn Proposer>>,
    cloud: Option<Box<dyn Proposer>>,
    consent: Option<Box<dyn Consent>>,
    home: Option<PathBuf>,
    /// Where the 64-bit and 32-bit libraries for .NET are taken from.
    libraries: (PathBuf, PathBuf),
    /// The root a package's signature has to lead to.
    package_root: Vec<u8>,
    /// The person's data folder, for the menu entry of a package.
    data: PathBuf,
    /// How long a version of a package has to run to be trusted; only then is a newer one looked for.
    settled_after: Duration,
}

/// One entry of `windows-fixes.toml` (N-927e): a log line that names one of `needles` and says "not found" means the prefix lacks something that `verb` installs.
#[derive(Debug, Clone, Deserialize)]
pub struct FixEntry {
    pub id: String,
    /// A `winetricks` verb: one word.
    pub verb: String,
    /// Lower case; looked for in the lines of the launch log.
    pub needles: Vec<String>,
    /// Said in the audit log and kept in the program's record.
    pub why: String,
}

#[derive(Deserialize, Default)]
struct FixFile {
    #[serde(default)]
    fix: Vec<FixEntry>,
}

/// What a log line must also say for a needle to count: the library was asked for and was not there, or Wine's own version of it lacks what the program calls.
const SIGNALS: &[&str] = &["not found", "could not load", "failed to load", "cannot find", "unimplemented function"];

/// The compatibility doctor (N-927e): reads a failed launch's log and names the fixes from the fixed list that fit. It decides nothing by itself beyond that: the
/// launcher makes the fix, inside the program's own prefix and as the person, starts the program again and keeps the fix only if that worked.
#[derive(Debug, Default)]
pub struct Doctor {
    fixes: Vec<FixEntry>,
}

impl Doctor {
    /// A list that is missing or damaged is empty: the doctor then does nothing.
    pub fn load(path: &Path) -> Doctor {
        fs::read_to_string(path).ok().and_then(|t| Doctor::from_text(&t).ok()).unwrap_or_default()
    }

    pub fn from_text(text: &str) -> Result<Doctor, String> {
        let file: FixFile = toml::from_str(text).map_err(|e| e.to_string())?;
        Ok(Doctor { fixes: file.fix })
    }

    pub fn fixes(&self) -> &[FixEntry] {
        &self.fixes
    }

    /// The fixes that fit the log, in the list's order, each verb once, leaving out those already made or tried (`already` holds their verbs).
    pub fn diagnose(&self, log: &str, already: &[String]) -> Vec<&FixEntry> {
        let lines: Vec<String> = log.lines().map(|l| l.to_lowercase()).collect();
        let mut out: Vec<&FixEntry> = Vec::new();
        for f in &self.fixes {
            if already.iter().any(|a| *a == f.verb) || out.iter().any(|o| o.verb == f.verb) {
                continue;
            }
            let hit = lines.iter().any(|l| SIGNALS.iter().any(|s| l.contains(s)) && f.needles.iter().any(|n| l.contains(n.as_str())));
            if hit {
                out.push(f);
            }
        }
        out
    }
}

/// Makes a fix in a prefix. `Winetricks` is the real one; tests use a stand-in.
pub trait FixRunner {
    /// `wine` is the Wine whose folder it is.
    fn apply(&self, prefix: &Path, verb: &str, wine: &Path) -> Result<(), String>;
}

/// `winetricks -q VERB` in the prefix, as the person (never root). It downloads what it installs from Microsoft, so it needs the network.
pub struct Winetricks {
    program: PathBuf,
}

impl Winetricks {
    pub fn new() -> Winetricks {
        Winetricks { program: PathBuf::from("winetricks") }
    }
}

impl Default for Winetricks {
    fn default() -> Self {
        Winetricks::new()
    }
}

impl FixRunner for Winetricks {
    fn apply(&self, prefix: &Path, verb: &str, wine: &Path) -> Result<(), String> {
        let server = wine.parent().filter(|d| !d.as_os_str().is_empty()).map(|d| d.join("wineserver")).unwrap_or_else(|| "wineserver".into());
        let out = Command::new(&self.program)
            .args(["-q", verb])
            .env("WINEPREFIX", prefix)
            .env("WINE", wine)
            .env("WINESERVER", server)
            .env("WINEDEBUG", "-all")
            .stdin(Stdio::null())
            .output()
            .map_err(|e| format!("winetricks could not start: {e}"))?;
        if out.status.success() {
            Ok(())
        } else {
            let tail: String = String::from_utf8_lossy(&out.stderr).lines().rev().take(3).collect::<Vec<_>>().into_iter().rev().collect::<Vec<_>>().join(" ");
            Err(format!("winetricks {verb} failed: {tail}"))
        }
    }
}

/// Where nisse's own Wine is (package nisse-wine-engine).
pub const ENGINE: &str = "/opt/nisse/wine";
/// Where the package puts the fixed list.
pub const FIX_LIST: &str = "/usr/share/nisse/windows-fixes.toml";
/// How many fixes one launch may try.
pub const MAX_FIXES: usize = 2;

/// Where the package puts the list of what cannot work here.
pub const CANNOT_LIST: &str = "/usr/share/nisse/windows-cannot-work.toml";

/// A run that fails within this long counts as a program that would not start; one that ran longer was used, and its error is the person's own business.
pub const QUICK_FAIL: Duration = Duration::from_secs(30);

/// The runner for a program from its last runs (the feedback loop of N-927d). The newest run that worked decides, as long as that runner has not failed twice in a
/// row since; then another one is tried. A run that lasted a while counts as one that worked, whatever its end: somebody closed an installer, or an old program has an odd exit code. A runner that has never worked and has failed gives way to one not tried yet. With nothing to go on the rule is nisse's own
/// Wine, or Fedora's where ours is not installed. `runners` are the ones on this computer; a run of another one is ignored.
pub fn choose(runs: &[Run], runners: &[Runner]) -> Runner {
    let known: Vec<(&Run, Runner)> = runs.iter().filter_map(|r| Runner::from_name(&r.runner).filter(|k| runners.contains(k)).map(|k| (r, k))).collect();
    // failures of a runner since its newest success (all of them when it never worked)
    let fails_since_ok = |who: Runner| -> usize {
        let mine: Vec<&Run> = known.iter().filter(|(_, k)| *k == who).map(|(r, _)| *r).collect();
        let last_ok = mine.iter().rposition(|r| r.started());
        mine[last_ok.map_or(0, |i| i + 1)..].len()
    };
    let newest_ok = |who: Runner| known.iter().filter(|(r, k)| *k == who && r.started()).map(|(r, _)| r.at).max();
    // the runner that worked most recently, if it has not failed twice in a row since
    let best = runners.iter().copied().filter(|r| newest_ok(*r).is_some() && fails_since_ok(*r) < 2).max_by_key(|r| newest_ok(*r));
    if let Some(r) = best {
        return r;
    }
    // otherwise the runner with the fewest failures since it last worked; a tie goes in the order of the enum but Proton is no first choice where ours is missing
    let place = |r: Runner| match r {
        Runner::NisseWine => 0,
        Runner::ProtonGe if runners.contains(&Runner::NisseWine) => 1,
        Runner::Wine => 2,
        Runner::ProtonGe => 3,
    };
    runners.iter().copied().min_by_key(|r| (fails_since_ok(*r), place(*r))).unwrap_or(Runner::Wine)
}

fn now() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

/// The Proton-GE build the image carries (`/opt/nisse/proton/GE-Proton...`), the newest if there are several. Not under /usr: Proton runs in a container that has
/// a /usr of its own and does not see the computer's, so it could not find itself there (2026-12-26).
fn shipped_proton() -> Option<PathBuf> {
    let mut found: Vec<PathBuf> = fs::read_dir("/opt/nisse/proton")
        .ok()?
        .filter_map(|e| e.ok())
        .map(|e| e.path())
        .filter(|p| p.is_dir() && p.file_name().is_some_and(|n| n.to_string_lossy().starts_with("GE-Proton")))
        .collect();
    found.sort();
    found.pop()
}

fn default_state_dir() -> PathBuf {
    match (std::env::var("XDG_STATE_HOME").ok().filter(|v| !v.is_empty()), std::env::var("HOME").ok().filter(|v| !v.is_empty())) {
        (Some(x), _) => PathBuf::from(x).join("nisse/windows"),
        (None, Some(h)) => PathBuf::from(h).join(".local/state/nisse/windows"),
        _ => PathBuf::from(".local/state/nisse/windows"),
    }
}

impl Launcher {
    /// The launcher as the desktop uses it: the person's store, `wine` and `umu-run` from the path, the Proton-GE of the image, the real `wineboot` for the template.
    pub fn new(store: Store) -> Launcher {
        Launcher {
            store,
            wine: PathBuf::from("wine"),
            umu: PathBuf::from("umu-run"),
            proton: shipped_proton(),
            state_dir: default_state_dir(),
            maker: Box::new(WineBoot::new()),
            engine: Some(PathBuf::from(ENGINE)).filter(|e| e.join("bin/wine").is_file()),
            engine_maker: Box::new(WineBoot::of(Path::new(ENGINE))),
            recipes: PathBuf::from(recipe::RECIPE_LIST),
            vulkaninfo: PathBuf::from("vulkaninfo"),
            software_vulkan: PathBuf::from(graphics::SOFTWARE),
            dxvk: PathBuf::from(graphics::DXVK),
            curl: PathBuf::from("curl"),
            progress_every: Duration::from_secs(10),
            clock: now,
            retry: true,
            quick_fail: QUICK_FAIL,
            cannot_list: PathBuf::from(CANNOT_LIST),
            fixes: PathBuf::from(FIX_LIST),
            doctor: true,
            fix_runner: Box::new(Winetricks::new()),
            audit_log: nisse_audit::default_log_path(),
            local: None,
            cloud: None,
            consent: None,
            home: std::env::var_os("HOME").map(PathBuf::from),
            libraries: (LIBRARIES_64.into(), LIBRARIES_32.into()),
            package_root: nisse_msix::MICROSOFT_ROOT.to_vec(),
            data: package::data_dir(),
            settled_after: Duration::from_secs(60),
        }
    }

    pub fn with_library_folders(mut self, for64: PathBuf, for32: PathBuf) -> Launcher {
        self.libraries = (for64, for32);
        self
    }

    /// Puts the libraries .NET needs into a program's Windows folder, where the ones it starts later (from a menu entry of its own) find them too. One that is there stays.
    fn add_net_libraries(&self, prefix: &Path) {
        for (from, to) in [(&self.libraries.0, "system32"), (&self.libraries.1, "syswow64")] {
            let to = prefix.join("drive_c/windows").join(to);
            for name in NET_LIBRARIES {
                if from.join(name).is_file() && !to.join(name).exists() {
                    let _ = fs::copy(from.join(name), to.join(name));
                }
            }
        }
    }

    /// The Local Model: asked first when no rule fits; its answer stays on this computer.
    pub fn with_local_proposer(mut self, p: Box<dyn Proposer>) -> Launcher {
        self.local = Some(p);
        self
    }

    /// A cloud AI: asked only after `with_consent` says yes. Without a way to ask, it is never reached.
    pub fn with_cloud_proposer(mut self, p: Box<dyn Proposer>) -> Launcher {
        self.cloud = Some(p);
        self
    }

    pub fn with_consent(mut self, c: Box<dyn Consent>) -> Launcher {
        self.consent = Some(c);
        self
    }

    /// The person's home folder, left out of what a model is sent.
    pub fn with_home(mut self, home: PathBuf) -> Launcher {
        self.home = Some(home);
        self
    }

    pub fn with_package_root(mut self, root: Vec<u8>) -> Launcher {
        self.package_root = root;
        self
    }

    pub fn with_data_dir(mut self, dir: PathBuf) -> Launcher {
        self.data = dir;
        self
    }

    pub fn with_settled_after(mut self, after: Duration) -> Launcher {
        self.settled_after = after;
        self
    }

    pub fn with_wine(mut self, wine: PathBuf) -> Launcher {
        self.wine = wine;
        self
    }

    pub fn with_umu(mut self, umu: PathBuf) -> Launcher {
        self.umu = umu;
        self
    }

    pub fn with_proton(mut self, proton: PathBuf) -> Launcher {
        self.proton = Some(proton);
        self
    }

    pub fn with_engine(mut self, engine: PathBuf) -> Launcher {
        self.engine_maker = Box::new(WineBoot::of(&engine));
        self.engine = Some(engine);
        self
    }

    pub fn without_engine(mut self) -> Launcher {
        self.engine = None;
        self
    }

    pub fn with_vulkaninfo(mut self, vulkaninfo: PathBuf) -> Launcher {
        self.vulkaninfo = vulkaninfo;
        self
    }

    pub fn with_dxvk(mut self, folder: PathBuf) -> Launcher {
        self.dxvk = folder;
        self
    }

    pub fn with_software_vulkan(mut self, driver: PathBuf) -> Launcher {
        self.software_vulkan = driver;
        self
    }

    pub fn with_recipes(mut self, list: &Path) -> Launcher {
        self.recipes = list.to_path_buf();
        self
    }

    pub fn with_curl(mut self, curl: PathBuf) -> Launcher {
        self.curl = curl;
        self
    }

    pub fn with_progress_every(mut self, every: Duration) -> Launcher {
        self.progress_every = every;
        self
    }

    pub fn with_engine_maker(mut self, maker: Box<dyn TemplateMaker>) -> Launcher {
        self.engine_maker = maker;
        self
    }

    pub fn with_state_dir(mut self, dir: PathBuf) -> Launcher {
        self.state_dir = dir;
        self
    }

    pub fn with_maker(mut self, maker: Box<dyn TemplateMaker>) -> Launcher {
        self.maker = maker;
        self
    }

    pub fn with_clock(mut self, clock: fn() -> u64) -> Launcher {
        self.clock = clock;
        self
    }

    /// Another list of what cannot work here (the default is `CANNOT_LIST`).
    pub fn with_cannot_list(mut self, path: PathBuf) -> Launcher {
        self.cannot_list = path;
        self
    }

    /// Another fixed list for the doctor (the default is `FIX_LIST`).
    pub fn with_fixes(mut self, path: &Path) -> Launcher {
        self.fixes = path.to_path_buf();
        self
    }

    pub fn without_doctor(mut self) -> Launcher {
        self.doctor = false;
        self
    }

    pub fn with_fix_runner(mut self, runner: Box<dyn FixRunner>) -> Launcher {
        self.fix_runner = runner;
        self
    }

    /// Where the doctor's audit lines go (the default is the audit log of this person's nisse).
    pub fn with_audit_log(mut self, path: PathBuf) -> Launcher {
        self.audit_log = path;
        self
    }

    /// A launch that fails is not started again under the other runner.
    pub fn without_retry(mut self) -> Launcher {
        self.retry = false;
        self
    }

    /// How long a run may last and still count as one that would not start.
    pub fn with_quick_fail(mut self, within: Duration) -> Launcher {
        self.quick_fail = within;
        self
    }

    /// This computer has no Proton-GE: Wine is the only runner.
    pub fn without_proton(mut self) -> Launcher {
        self.proton = None;
        self
    }

    pub fn store(&self) -> &Store {
        &self.store
    }

    /// What is said when a program stopped with an error and no list explains it. A program with a recipe is known: it is named, and it is no game.
    pub fn failure_notice(&self, file: &Path) -> String {
        match recipe::Recipes::load(&self.recipes).find(file) {
            Some(r) => format!("{} stopped with an error.", r.title),
            None => GENERAL_FAILURE_NOTICE.to_string(),
        }
    }

    /// The runner for a program (see `choose`).
    pub fn runner_for(&self, exe: &Path) -> Runner {
        choose(&self.store.record(exe).runs, &self.runners())
    }

    /// The runners on this computer, in the order a program that never worked is tried under them.
    fn runners(&self) -> Vec<Runner> {
        let mut out = Vec::new();
        if self.engine.is_some() {
            out.push(Runner::NisseWine);
            if self.proton.is_some() {
                out.push(Runner::ProtonGe);
            }
            out.push(Runner::Wine);
        } else {
            out.push(Runner::Wine);
            if self.proton.is_some() {
                out.push(Runner::ProtonGe);
            }
        }
        out
    }

    /// The Wine that belongs to a runner's folder, for a fix made in it.
    fn wine_of(&self, runner: Runner) -> PathBuf {
        match (&self.engine, runner) {
            (Some(e), Runner::NisseWine) => e.join("bin/wine"),
            _ => self.wine.clone(),
        }
    }

    /// The program's folder for a runner, made if it has none. The status file says so while the template is made, which takes about a minute.
    fn folder(&self, canon: &Path, runner: Runner) -> Result<nisse_prefix::Prefix, LaunchError> {
        let maker = if runner == Runner::NisseWine { &self.engine_maker } else { &self.maker };
        if !self.store.has_template_for(runner.name()) {
            let _ = fs::create_dir_all(&self.state_dir);
            let _ = fs::write(self.status_path(), "preparing\n");
        }
        let made = self.store.ensure_template_for(runner.name(), maker.as_ref());
        let _ = fs::remove_file(self.status_path());
        made.map_err(|e| LaunchError::Prepare(format!("Windows programs could not be set up on this computer: {}.", e.to_string().trim_end_matches('.'))))?;
        let prefix = self.store.prefix_for_engine(canon, runner.name()).map_err(|e| match e {
            PrefixError::TooManyPlainCopies { notice, .. } => LaunchError::NoRoom(notice),
            other => LaunchError::Prepare(format!("This program's Windows folder could not be made: {}.", other.to_string().trim_end_matches('.'))),
        })?;
        self.add_net_libraries(&prefix.dir);
        Ok(prefix)
    }

    /// How `runner` is called for `file` in `prefix`.
    pub fn plan(&self, runner: Runner, kind: Kind, file: &Path, prefix: &Path) -> Plan {
        let mut args: Vec<OsString> = Vec::new();
        match kind {
            Kind::Exe | Kind::Msix => {}
            Kind::Msi => args.extend(["msiexec".into(), "/i".into()]),
            Kind::Lnk => args.extend(["start".into(), "/unix".into()]),
            Kind::Bat => args.extend(["cmd".into(), "/c".into()]),
        }
        args.push(file.as_os_str().to_owned());
        let mut env = vec![("WINEPREFIX".to_string(), prefix.display().to_string())];
        match runner {
            Runner::Wine => Plan { program: self.wine.clone(), args, env },
            Runner::NisseWine => {
                let wine = self.wine_of(runner);
                env.push(("WINESERVER".into(), wine.with_file_name("wineserver").display().to_string()));
                Plan { program: wine, args, env }
            }
            Runner::ProtonGe => {
                env.push(("PROTONPATH".into(), self.proton.clone().unwrap_or_default().display().to_string()));
                // a program that is not a game in umu's database
                env.push(("GAMEID".into(), "umu-0".into()));
                // the Steam Runtime is not on the ISO (Bert, 2026-12-22): umu downloads it on the first Proton launch and keeps it up to date, so umu's own default stays
                Plan { program: self.umu.clone(), args, env }
            }
        }
    }

    fn log_path(&self, canon: &Path) -> PathBuf {
        self.state_dir.join("logs").join(format!("{}.log", Store::program_id(canon)))
    }

    /// What a menu entry of a Windows program starts: Wine's own arguments, in a folder that is there, with the engine it belongs to. It is not noted in the record, which
    /// is about the installer: how a program ends every day says nothing about that.
    pub fn run_in(&self, folder: &str, args: &[OsString]) -> Result<Outcome, LaunchError> {
        let dir = self.store.folders().join(folder);
        if !menu::is_folder_name(folder) || !dir.is_dir() {
            return Err(LaunchError::Missing("This program's Windows folder is gone. Install the program again.".into()));
        }
        let here = self.runners();
        let runner = self.store.engine_of(folder).and_then(|e| Runner::from_name(&e)).filter(|r| here.contains(r)).unwrap_or(Runner::Wine);
        let mut plan = self.plan(runner, Kind::Exe, Path::new(""), &dir);
        plan.args = args.to_vec();
        let log = self.state_dir.join("logs").join(format!("{folder}.menu.log"));
        let _ = fs::remove_file(&log);
        let (status, _) = self.call(&plan, runner, &log)?;
        Ok(Outcome { runner, tried: vec![runner], ok: status.success(), exit_code: status.code(), prefix_created: false, log, notice: None, fixed: Vec::new() })
    }

    fn status_path(&self) -> PathBuf {
        self.state_dir.join("windows.status")
    }

    /// Runs the file the way a double-click does. Blocks until the program ends.
    pub fn run(&self, file: &Path) -> Result<Outcome, LaunchError> {
        let canon = file.canonicalize().map_err(|_| LaunchError::Missing("That file is not there any more.".into()))?;
        let kind = Kind::of(&canon).ok_or_else(|| LaunchError::NotAProgram("nisse can only start Windows programs: .exe, .msi, .msix, .lnk and .bat files.".into()))?;

        // what cannot work here is said before anything is prepared or started
        let cannot = Cannot::load(&self.cannot_list);
        let found = cannot.find(&canon);
        if let Some(e) = found.filter(|e| e.blocks) {
            return Err(LaunchError::CannotWork { title: e.title.clone(), notice: e.notice.clone() });
        }
        let advisory = found.map(|e| e.notice.clone());

        // what its maker gives out as a package is installed and opened, whichever of the two files the person has (N-927m)
        if let Some(done) = self.package_of(&canon, kind) {
            return done;
        }

        let first = self.runner_for(&canon);
        let mut prefix = self.folder(&canon, first)?;
        let created = prefix.created;
        // every try of this launch writes to the one log, so that a second try does not hide why the first one failed
        let _ = fs::remove_file(self.log_path(&canon));

        let mut tried = vec![first];
        let mut last = self.attempt(&canon, kind, &prefix.dir, first)?;
        // A program that has never worked under this runner and ended quickly with an error is started again under the others, once each. One that worked here before,
        // or that ran for a while, is left alone: its error is the person's own business, not a reason to open a second window.
        for other in self.runners() {
            if last.ok || !last.started || !self.retry || last.elapsed > self.quick_fail || self.worked_before(&canon, *tried.last().unwrap_or(&first)) {
                break;
            }
            if tried.contains(&other) {
                continue;
            }
            // no room for another copy on this disk: the first try's answer stands
            let Ok(folder) = self.folder(&canon, other) else { break };
            tried.push(other);
            prefix = folder;
            if let Ok(next) = self.attempt(&canon, kind, &prefix.dir, other) {
                last = next;
            }
        }
        let mut fixed = Vec::new();
        if !last.ok && self.doctor {
            let runner = *tried.last().unwrap_or(&first);
            if let Some(again) = self.doctor_pass(&canon, kind, &prefix.dir, runner, &last.log, last.elapsed, &mut fixed) {
                last = again;
            }
        }
        let notice = if last.ok { None } else { advisory };
        Ok(Outcome { runner: *tried.last().unwrap_or(&first), tried, ok: last.ok, exit_code: last.exit_code, prefix_created: created, log: last.log, notice, fixed })
    }

    /// The doctor (N-927e): for a launch that failed, the fixes from the fixed list that the log points to, made one at a time inside the program's own prefix, with the
    /// program started again after each; a fix is kept only if the program then worked. Every step is a line in the audit log. At most `MAX_FIXES` are tried.
    fn doctor_pass(&self, canon: &Path, kind: Kind, prefix: &Path, runner: Runner, log: &Path, elapsed: Duration, fixed: &mut Vec<String>) -> Option<Attempt> {
        let list = Doctor::load(&self.fixes);
        if list.fixes().is_empty() {
            return None;
        }
        let text = fs::read_to_string(log).unwrap_or_default();
        let rec = self.store.record(canon);
        let mut done: Vec<String> = rec.fixes.iter().map(|f| f.what.clone()).collect();
        done.extend(rec.tried.iter().cloned());
        let mut candidates: Vec<(FixEntry, &'static str)> = list.diagnose(&text, &done).into_iter().take(MAX_FIXES).map(|f| (f.clone(), "rule")).collect();
        // No rule fits: a program that ended quickly may be read by a model (N-927i). One that ran for a while was used, and its error is the person's own business.
        if candidates.is_empty() && elapsed <= self.quick_fail {
            candidates.extend(self.ask_models(canon, prefix, &list, &text, &done));
        }
        let mut result = None;
        for (fix, by) in candidates {
            let _ = fs::create_dir_all(&self.state_dir);
            let _ = fs::write(self.status_path(), "fixing\n");
            self.audit(canon, prefix, Some(&fix), by, "apply", None);
            let made = self.fix_runner.apply(prefix, &fix.verb, &self.wine_of(runner));
            if let Err(why) = made {
                self.audit(canon, prefix, Some(&fix), by, "result", Some(("could not be made", &why)));
                continue;
            }
            match self.attempt(canon, kind, prefix, runner) {
                Ok(again) if again.ok => {
                    let _ = self.store.note_fix(canon, &fix.verb, &fix.why, (self.clock)());
                    self.audit(canon, prefix, Some(&fix), by, "result", Some(("kept", "the program worked after it")));
                    fixed.push(fix.verb.clone());
                    result = Some(again);
                    break;
                }
                Ok(again) => {
                    let _ = self.store.note_tried(canon, &fix.verb);
                    self.audit(canon, prefix, Some(&fix), by, "result", Some(("did not help", "the program still failed")));
                    result = Some(again);
                }
                Err(_) => {
                    self.audit(canon, prefix, Some(&fix), by, "result", Some(("could not be made", "the program could not be started again")));
                }
            }
        }
        let _ = fs::remove_file(self.status_path());
        result
    }

    /// One line of the audit log for a step of the doctor. Fixes of the fixed list are inside the program's own prefix, as the person: allowed by rule, so they are
    /// recorded, not asked about (anything outside the prefix would be asked, and the list has none).
    fn audit(&self, canon: &Path, prefix: &Path, fix: Option<&FixEntry>, by: &str, step: &str, result: Option<(&str, &str)>) {
        let mut detail = serde_json::json!({
            "program": canon.display().to_string(),
            "prefix": prefix.display().to_string(),
            "proposed_by": by,
            "step": step,
            "guard": "allowed: inside the program's own prefix, as the person",
        });
        if let Some(fix) = fix {
            detail["verb"] = serde_json::json!(fix.verb);
            detail["fix"] = serde_json::json!(fix.id);
            detail["why"] = serde_json::json!(fix.why);
        }
        if let Some((what, more)) = result {
            detail["result"] = serde_json::json!(what);
            detail["note"] = serde_json::json!(more);
        }
        let rec = nisse_audit::AuditRecord {
            ts: nisse_audit::now_rfc3339(),
            session: None,
            actor: "nisse-windows".into(),
            kind: "windows-fix".into(),
            source: Some("windows".into()),
            detail,
            changed: None,
        };
        if let Ok(log) = nisse_audit::AuditLog::open(self.audit_log.clone()) {
            let _ = log.append(&rec);
        }
    }

    /// The models (N-927i), for a failure no rule fits: the Local Model first, then a cloud AI if the person says yes to sending the log. Each may name one fix of the list;
    /// whatever else it says is "no fix". Every step is a line in the audit log, with who proposed it.
    fn ask_models(&self, canon: &Path, prefix: &Path, list: &Doctor, text: &str, done: &[String]) -> Option<(FixEntry, &'static str)> {
        let prompt = build_prompt(list.fixes(), text, self.home.as_deref());
        let taken = |answer: Result<String, String>, by: &'static str| -> Option<(FixEntry, &'static str)> {
            match answer {
                Ok(a) => match parse_answer(&a, list.fixes(), done) {
                    Some(f) => {
                        self.audit(canon, prefix, Some(f), by, "proposed", None);
                        Some((f.clone(), by))
                    }
                    None => {
                        self.audit(canon, prefix, None, by, "no fix", Some(("none", "the answer was none or not a fix of the list, so nothing was made")));
                        None
                    }
                },
                Err(why) => {
                    self.audit(canon, prefix, None, by, "no fix", Some(("none", &format!("it did not answer: {why}"))));
                    None
                }
            }
        };
        if let Some(local) = &self.local {
            if let Some(found) = taken(local.ask(&prompt), "local model") {
                return Some(found);
            }
        }
        if let Some(cloud) = &self.cloud {
            let by = "cloud model";
            if !cloud.available() {
                return None;
            }
            if !self.consent.as_ref().is_some_and(|c| c.allow_cloud(canon)) {
                self.audit(canon, prefix, None, by, "not sent", Some(("none", "the person did not say yes to sending the log, so nothing left the computer")));
                return None;
            }
            self.audit_sent(canon, prefix, by, prompt.len());
            return taken(cloud.ask(&prompt), by);
        }
        None
    }

    fn audit_sent(&self, canon: &Path, prefix: &Path, by: &str, bytes: usize) {
        let detail = serde_json::json!({
            "program": canon.display().to_string(),
            "prefix": prefix.display().to_string(),
            "proposed_by": by,
            "step": "sent",
            "bytes": bytes,
            "note": "the person said yes to sending the end of the launch log, with the home folder left out",
        });
        let rec = nisse_audit::AuditRecord {
            ts: nisse_audit::now_rfc3339(),
            session: None,
            actor: "nisse-windows".into(),
            kind: "windows-fix".into(),
            source: Some("windows".into()),
            detail,
            changed: None,
        };
        if let Ok(log) = nisse_audit::AuditLog::open(self.audit_log.clone()) {
            let _ = log.append(&rec);
        }
    }

    /// Whether `runner` ever worked for the program before the run just made (which is the newest entry of the record).
    fn worked_before(&self, exe: &Path, runner: Runner) -> bool {
        let runs = self.store.record(exe).runs;
        let upto = runs.len().saturating_sub(1);
        runs[..upto].iter().any(|r| r.ok && r.runner == runner.name())
    }

    /// What the list says this program needs in its folder, made before its first start there. What could not be made (no internet) is tried again at the next start; the program
    /// starts either way.
    fn follow_recipe(&self, r: &recipe::Recipe, canon: &Path, runner: Runner, dir: &Path) {
        let mark = dir.join(r.mark());
        if mark.exists() {
            return;
        }
        let _ = fs::create_dir_all(&self.state_dir);
        let _ = fs::write(self.status_path(), "fixing\n");
        let log = self.log_path(canon);
        let wine = |args: Vec<OsString>| {
            let mut plan = self.plan(runner, Kind::Exe, canon, dir);
            plan.args = args;
            self.call(&plan, runner, &log).is_ok_and(|(status, _)| status.success())
        };
        let work = dir.join("nisse-recipe");
        let _ = fs::create_dir_all(&work);
        let mut done = true;
        for i in &r.install {
            let name = i.url.rsplit('/').next().filter(|n| n.to_lowercase().ends_with(".exe")).unwrap_or("install.exe");
            let file = work.join(name);
            let got = Command::new(&self.curl).args(["-q", "-sSfL", "--retry", "2", "--proto", "=https", "-o"]).arg(&file).arg(&i.url).stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).status();
            let mut args = vec![file.clone().into_os_string()];
            args.extend(i.args.iter().map(OsString::from));
            done &= got.is_ok_and(|s| s.success()) && wine(args);
        }
        let reg = work.join("recipe.reg");
        let written = fs::write(&reg, r.reg_file()).is_ok();
        done &= written && wine(vec!["reg".into(), "import".into(), format!("Z:{}", reg.display()).replace('/', "\\").into()]);
        let _ = fs::remove_dir_all(&work);
        if done {
            let _ = fs::write(&mark, "");
        }
        let _ = fs::remove_file(self.status_path());
        let detail = serde_json::json!({
            "program": canon.display().to_string(),
            "prefix": dir.display().to_string(),
            "step": "recipe",
            "recipe": r.id,
            "title": r.title,
            "result": if done { "made" } else { "could not be made completely; tried again at the next start" },
            "guard": "allowed: inside the program's own prefix, as the person",
        });
        let rec = nisse_audit::AuditRecord { ts: nisse_audit::now_rfc3339(), session: None, actor: "nisse-windows".into(), kind: "windows-fix".into(), source: Some("windows".into()), detail, changed: None };
        if let Ok(log) = nisse_audit::AuditLog::open(self.audit_log.clone()) {
            let _ = log.append(&rec);
        }
    }

    /// Runs `what` and meanwhile keeps the status file saying how many megabytes arrived in the folder, until nothing has come for five minutes.
    fn with_progress<T>(&self, dir: &Path, what: impl FnOnce() -> T) -> T {
        let (stop, stopped) = std::sync::mpsc::channel::<()>();
        let (status, every) = (self.status_path(), self.progress_every);
        std::thread::scope(|scope| {
            scope.spawn(move || {
                let start = recipe::megabytes(&dir.join("drive_c"));
                let (mut last, mut since) = (0, Instant::now());
                while stopped.recv_timeout(every) == Err(std::sync::mpsc::RecvTimeoutError::Timeout) {
                    let now = recipe::megabytes(&dir.join("drive_c")).saturating_sub(start);
                    if now != last {
                        (last, since) = (now, Instant::now());
                    }
                    if now > 0 && since.elapsed() < Duration::from_secs(300) {
                        let _ = fs::write(&status, format!("installing {now}\n"));
                    } else {
                        let _ = fs::remove_file(&status);
                    }
                }
                let _ = fs::remove_file(&status);
            });
            let out = what();
            drop(stop);
            out
        })
    }

    /// The Direct3D of the program's folder, and what the program is told about it. When DXVK cannot be put there the program starts with Wine's own.
    fn graphics(&self, plan: &Plan) -> Vec<(&'static str, String)> {
        let (Some(engine), Some((_, prefix))) = (&self.engine, plan.env.iter().find(|(k, _)| k == "WINEPREFIX")) else { return Vec::new() };
        let prefix = Path::new(prefix);
        let protons = self.proton.as_ref().map(|p| p.join("files/lib/wine/dxvk"));
        let dxvk = std::iter::once(self.dxvk.clone()).chain(protons).find(|d| d.is_dir());
        if let Some(d) = dxvk {
            let card = graphics::real_card(&self.vulkaninfo);
            if (card || self.software_vulkan.is_file()) && graphics::put(prefix, &d).is_ok() {
                let mut told = vec![("WINEDLLOVERRIDES", graphics::OVERRIDES.to_string()), ("DXVK_LOG_LEVEL", "warn".into()), ("DXVK_LOG_PATH", "none".into())];
                if !card {
                    told.push(("VK_DRIVER_FILES", self.software_vulkan.display().to_string()));
                }
                let list = recipe::Recipes::load(&self.recipes);
                if list.recipes().iter().any(|r| !r.composition && prefix.join(r.mark()).exists()) {
                    told.extend([("NISSE_DCOMP", "off".into()), ("DXVK_CONFIG", "dxgi.enableCompositionSwapchain = False".into())]);
                }
                return told;
            }
        }
        let _ = graphics::put(prefix, &engine.join("lib/wine"));
        Vec::new()
    }

    /// Starts what a plan says and waits for its end. What it prints goes to the end of the log.
    fn call(&self, plan: &Plan, runner: Runner, log: &Path) -> Result<(std::process::ExitStatus, Duration), LaunchError> {
        self.call_in(plan, runner, log, None)
    }

    /// The same, started in a folder.
    fn call_in(&self, plan: &Plan, runner: Runner, log: &Path, dir: Option<&Path>) -> Result<(std::process::ExitStatus, Duration), LaunchError> {
        let _ = fs::create_dir_all(self.state_dir.join("logs"));
        let log_out = fs::File::options().create(true).append(true).open(log).ok();
        if let Some(f) = &log_out {
            let _ = writeln!(&mut &*f, "== {}", runner.name());
        }
        let log_err = log_out.as_ref().and_then(|f| f.try_clone().ok());

        let mut cmd = Command::new(&plan.program);
        cmd.args(&plan.args).stdin(Stdio::null());
        if let Some(d) = dir {
            cmd.current_dir(d);
        }
        for (k, v) in &plan.env {
            cmd.env(k, v);
        }
        let mut overrides = Vec::new();
        if runner == Runner::NisseWine {
            for (k, v) in self.graphics(plan) {
                if k == "WINEDLLOVERRIDES" {
                    overrides.push(v);
                } else {
                    cmd.env(k, v);
                }
            }
        }
        // a program in a folder of its own is a package's: nisse has written its menu entry
        if dir.is_some() {
            overrides.push("winemenubuilder.exe=d".to_string());
        }
        if !overrides.is_empty() {
            cmd.env("WINEDLLOVERRIDES", overrides.join(";"));
        }
        match (log_out, log_err) {
            (Some(o), Some(e)) => {
                cmd.stdout(o).stderr(e);
            }
            _ => {
                cmd.stdout(Stdio::null()).stderr(Stdio::null());
            }
        }
        let began = Instant::now();
        let who = if runner == Runner::ProtonGe { "Proton-GE" } else { "Wine" };
        let status = cmd.status().map_err(|_| LaunchError::Runner(format!("{who} could not be started.")))?;
        Ok((status, began.elapsed()))
    }

    /// One try of one runner: the log, the call, the note in the record.
    fn attempt(&self, canon: &Path, kind: Kind, prefix: &Path, runner: Runner) -> Result<Attempt, LaunchError> {
        let log = self.log_path(canon);
        let list = if kind == Kind::Exe { recipe::Recipes::load(&self.recipes) } else { recipe::Recipes::default() };
        let known = list.find(canon);
        if let Some(r) = known {
            self.follow_recipe(r, canon, runner, prefix);
        }
        let at = (self.clock)();
        let plan = self.plan(runner, kind, canon, prefix);
        let done = if known.is_some_and(|r| r.long) { self.with_progress(prefix, || self.call(&plan, runner, &log)) } else { self.call(&plan, runner, &log) };
        let ok = done.as_ref().is_ok_and(|(status, _)| status.success());
        let lasted = done.as_ref().is_ok_and(|(_, elapsed)| *elapsed > self.quick_fail);
        let _ = self.store.note(canon, Run { at, runner: runner.name().to_string(), ok, lasted });
        let (status, elapsed) = done?;
        Ok(Attempt { ok, started: true, exit_code: status.code(), elapsed, log })
    }
}

struct Attempt {
    ok: bool,
    /// Always true for an attempt that returns; a runner that could not start is an error instead.
    started: bool,
    exit_code: Option<i32>,
    elapsed: Duration,
    log: PathBuf,
}
