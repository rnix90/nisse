// SPDX-License-Identifier: GPL-2.0-or-later
//! The launcher for Windows programs (N-927c, docs/windows-compat.md): what a double-click on a .exe, .msi, .lnk or .bat starts.
//!
//! The person is asked nothing. The file gets its own prefix (nisse-prefix: a copy of one clean template, made the first time), is run in it through the runner
//! that the program's record picks (the one that worked last) or else the rule (Wine), and the run is noted for next time. What the runner printed is kept in a log
//! that the compatibility doctor (N-927e) reads. While the template is made, a one-word status file says so, for the panel (N-927g).
use std::ffi::OsString;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use nisse_prefix::{PrefixError, Store, TemplateMaker, WineBoot};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Exe,
    Msi,
    Lnk,
    Bat,
}

impl Kind {
    pub fn of(path: &Path) -> Option<Kind> {
        match path.extension()?.to_string_lossy().to_ascii_lowercase().as_str() {
            "exe" => Some(Kind::Exe),
            "msi" => Some(Kind::Msi),
            "lnk" => Some(Kind::Lnk),
            "bat" | "cmd" => Some(Kind::Bat),
            _ => None,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Runner {
    Wine,
    ProtonGe,
}

impl Runner {
    pub fn name(self) -> &'static str {
        match self {
            Runner::Wine => "wine",
            Runner::ProtonGe => "proton-ge",
        }
    }

    pub fn from_name(name: &str) -> Option<Runner> {
        match name {
            "wine" => Some(Runner::Wine),
            "proton-ge" => Some(Runner::ProtonGe),
            _ => None,
        }
    }
}

/// Every message is a plain sentence a person can read.
#[derive(Debug)]
pub enum LaunchError {
    NotAProgram(String),
    Missing(String),
    Prepare(String),
    NoRoom(String),
    Runner(String),
}

impl std::fmt::Display for LaunchError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            LaunchError::NotAProgram(m) | LaunchError::Missing(m) | LaunchError::Prepare(m) | LaunchError::NoRoom(m) | LaunchError::Runner(m) => f.write_str(m),
        }
    }
}

impl std::error::Error for LaunchError {}

#[derive(Debug)]
pub struct Outcome {
    pub runner: Runner,
    pub ok: bool,
    pub exit_code: Option<i32>,
    pub prefix_created: bool,
    pub log: PathBuf,
}

/// How a runner is called: the program, its arguments and the variables that point it at the prefix.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Plan {
    pub program: PathBuf,
    pub args: Vec<OsString>,
    pub env: Vec<(String, String)>,
}

pub struct Launcher {
    store: Store,
    wine: PathBuf,
    umu: PathBuf,
    proton: Option<PathBuf>,
    state_dir: PathBuf,
    maker: Box<dyn TemplateMaker>,
    clock: fn() -> u64,
}

fn now() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

/// The Proton-GE build the image carries (`/usr/share/nisse/proton/GE-Proton...`), the newest if there are several.
fn shipped_proton() -> Option<PathBuf> {
    let mut found: Vec<PathBuf> = fs::read_dir("/usr/share/nisse/proton")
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
            clock: now,
        }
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

    pub fn store(&self) -> &Store {
        &self.store
    }

    /// The runner for a program: the one that worked last, else the rule. The rule is Wine until N-927d gives it more to go on, and a runner this build does not
    /// know by name is ignored.
    pub fn runner_for(&self, exe: &Path) -> Runner {
        self.store.last_worked(exe).and_then(|r| Runner::from_name(&r.runner)).unwrap_or(Runner::Wine)
    }

    /// How `runner` is called for `file` in `prefix`.
    pub fn plan(&self, runner: Runner, kind: Kind, file: &Path, prefix: &Path) -> Plan {
        let mut args: Vec<OsString> = Vec::new();
        match kind {
            Kind::Exe => {}
            Kind::Msi => args.extend(["msiexec".into(), "/i".into()]),
            Kind::Lnk => args.extend(["start".into(), "/unix".into()]),
            Kind::Bat => args.extend(["cmd".into(), "/c".into()]),
        }
        args.push(file.as_os_str().to_owned());
        let mut env = vec![("WINEPREFIX".to_string(), prefix.display().to_string())];
        match runner {
            Runner::Wine => Plan { program: self.wine.clone(), args, env },
            Runner::ProtonGe => {
                env.push(("PROTONPATH".into(), self.proton.clone().unwrap_or_default().display().to_string()));
                // a program that is not a game in umu's database
                env.push(("GAMEID".into(), "umu-0".into()));
                // the runtime that ships in the image is used as it is: a launch never goes looking for a newer one
                env.push(("UMU_RUNTIME_UPDATE".into(), "0".into()));
                Plan { program: self.umu.clone(), args, env }
            }
        }
    }

    fn status_path(&self) -> PathBuf {
        self.state_dir.join("windows.status")
    }

    /// Runs the file the way a double-click does. Blocks until the program ends.
    pub fn run(&self, file: &Path) -> Result<Outcome, LaunchError> {
        let canon = file.canonicalize().map_err(|_| LaunchError::Missing("That file is not there any more.".into()))?;
        let kind = Kind::of(&canon).ok_or_else(|| LaunchError::NotAProgram("nisse can only start Windows programs: .exe, .msi, .lnk and .bat files.".into()))?;

        if !self.store.has_template() {
            let _ = fs::create_dir_all(&self.state_dir);
            let _ = fs::write(self.status_path(), "preparing\n");
        }
        let made = self.store.ensure_template(self.maker.as_ref());
        let _ = fs::remove_file(self.status_path());
        made.map_err(|e| LaunchError::Prepare(format!("Windows programs could not be set up on this computer: {}.", e.to_string().trim_end_matches('.'))))?;

        let prefix = self.store.prefix_for(&canon).map_err(|e| match e {
            PrefixError::TooManyPlainCopies { notice, .. } => LaunchError::NoRoom(notice),
            other => LaunchError::Prepare(format!("This program's Windows folder could not be made: {}.", other.to_string().trim_end_matches('.'))),
        })?;

        let mut runner = self.runner_for(&canon);
        if runner == Runner::ProtonGe && self.proton.is_none() {
            runner = Runner::Wine;
        }
        let plan = self.plan(runner, kind, &canon, &prefix.dir);

        let id = Store::program_id(&canon);
        let log_dir = self.state_dir.join("logs");
        let _ = fs::create_dir_all(&log_dir);
        let log = log_dir.join(format!("{id}.log"));
        let log_out = fs::File::create(&log).ok();
        let log_err = log_out.as_ref().and_then(|f| f.try_clone().ok());

        let mut cmd = Command::new(&plan.program);
        cmd.args(&plan.args).stdin(Stdio::null());
        for (k, v) in &plan.env {
            cmd.env(k, v);
        }
        match (log_out, log_err) {
            (Some(o), Some(e)) => {
                cmd.stdout(o).stderr(e);
            }
            _ => {
                cmd.stdout(Stdio::null()).stderr(Stdio::null());
            }
        }
        let at = (self.clock)();
        let status = match cmd.status() {
            Ok(s) => s,
            Err(_) => {
                let _ = self.store.note_run(&canon, runner.name(), false, at);
                let who = if runner == Runner::Wine { "Wine" } else { "Proton-GE" };
                return Err(LaunchError::Runner(format!("{who} could not be started.")));
            }
        };
        let ok = status.success();
        let _ = self.store.note_run(&canon, runner.name(), ok, at);
        Ok(Outcome { runner, ok, exit_code: status.code(), prefix_created: prefix.created, log })
    }
}
