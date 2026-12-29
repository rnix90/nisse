// SPDX-License-Identifier: GPL-2.0-or-later
//! The prefix store for Windows programs (N-927b, docs/windows-compat.md).
//!
//! Wine keeps each program's Windows world in a "prefix": a folder of about 1.5 GB that it fills with its own files. nisse gives every program its own, made by
//! copying one clean TEMPLATE prefix (the template is made once, by `wineboot`, in about a minute). On btrfs the copy is a reflink: it takes a fraction of a
//! second and adds almost no disk space. On a file system without reflinks every copy is the full size, so the number of prefixes is capped and the person is
//! told in a plain sentence. The prefixes always live in the person's home (Wine refuses one under `/tmp` that the person does not own).
//!
//! Next to each prefix is a small RECORD of what happened to the program: its last runs (which runner, did it work) and the fixes that were kept. The runner
//! rule (N-927d) and the compatibility doctor (N-927e) read and write it; the launcher (N-927c) asks this crate for the prefix and notes each run.
use std::collections::BTreeMap;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant, SystemTime};

use serde::{Deserialize, Serialize};

/// The name of nisse's own Wine in a record (N-927k).
pub const OWN_WINE: &str = "nisse-wine";
/// How many of a program's last runs the record keeps.
pub const MAX_RUNS: usize = 20;
/// How many prefixes are kept on a file system without reflinks (each is a full copy).
pub const DEFAULT_MAX_PLAIN: usize = 3;

#[derive(Debug, thiserror::Error)]
pub enum PrefixError {
    #[error("there is no template prefix yet")]
    NoTemplate,
    #[error("the template could not be made: {0}")]
    Template(String),
    #[error("{notice}")]
    TooManyPlainCopies { notice: String, max: usize },
    #[error("the prefix could not be copied: {0}")]
    Copy(String),
    #[error(transparent)]
    Io(#[from] io::Error),
}

/// Makes a template prefix in an empty folder. `WineBoot` is the real one; tests use a stand-in.
pub trait TemplateMaker {
    fn make(&self, dir: &Path) -> Result<(), String>;
}

/// How long a folder may take to be made. It is about a minute, and more on a slow computer.
const LIMIT: Duration = Duration::from_secs(5 * 60);
/// No desktop entries or menu items from a program that is only being prepared.
const QUIET: &str = "winemenubuilder.exe=d";
/// And without .NET and Wine's own browser: what Wine asks about when it does not find the ones it wants.
const NO_QUESTIONS: &str = "winemenubuilder.exe=d;mscoree,mshtml=";

/// `wineboot -u` into the folder, then wait for its wineserver to finish.
pub struct WineBoot {
    wineboot: String,
    wineserver: String,
    limit: Duration,
}

impl WineBoot {
    pub fn new() -> WineBoot {
        WineBoot { wineboot: "wineboot".into(), wineserver: "wineserver".into(), limit: LIMIT }
    }

    /// The one of a Wine in a folder of its own.
    pub fn of(engine: &Path) -> WineBoot {
        let at = |name: &str| engine.join("bin").join(name).display().to_string();
        WineBoot { wineboot: at("wineboot"), wineserver: at("wineserver"), limit: LIMIT }
    }

    pub fn with_limit(mut self, limit: Duration) -> WineBoot {
        self.limit = limit;
        self
    }

    fn server(&self, dir: &Path, what: &str) {
        let _ = Command::new(&self.wineserver).arg(what).env("WINEPREFIX", dir).stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).status();
    }

    /// Whether it came to its end within the limit; one that did not is ended.
    fn run(&self, dir: &Path, overrides: &str) -> Result<bool, String> {
        let mut child = Command::new(&self.wineboot)
            .arg("-u")
            .env("WINEPREFIX", dir)
            .env("WINESERVER", &self.wineserver)
            .env("WINEDEBUG", "-all")
            .env("WINEDLLOVERRIDES", overrides)
            .stdin(Stdio::null())
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .spawn()
            .map_err(|e| format!("wineboot could not start: {e}"))?;
        let end = Instant::now() + self.limit;
        let status = loop {
            match child.try_wait().map_err(|e| e.to_string())? {
                Some(status) => break status,
                None if Instant::now() < end => std::thread::sleep(Duration::from_millis(100)),
                None => {
                    self.server(dir, "-k");
                    let _ = child.kill();
                    let _ = child.wait();
                    return Ok(false);
                }
            }
        };
        // wineboot hands over to a wineserver that lingers for a few seconds: the folder is moved only after it is gone
        self.server(dir, "-w");
        if status.success() { Ok(true) } else { Err(format!("wineboot exited with {status}")) }
    }
}

impl Default for WineBoot {
    fn default() -> Self {
        WineBoot::new()
    }
}

impl TemplateMaker for WineBoot {
    fn make(&self, dir: &Path) -> Result<(), String> {
        if !self.run(dir, QUIET)? {
            // Most likely it waits for an answer to a question nobody sees. Once more from nothing, so that it has none.
            fs::remove_dir_all(dir).and_then(|_| fs::create_dir_all(dir)).map_err(|e| e.to_string())?;
            if !self.run(dir, NO_QUESTIONS)? {
                return Err("wineboot did not finish".into());
            }
        }
        if !dir.join("system.reg").is_file() {
            return Err("wineboot left no registry in the prefix".into());
        }
        Ok(())
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CopyKind {
    Reflink,
    Plain,
}

/// A program's prefix: where it is, whether this call made it, and how it was copied (None when it was already there).
#[derive(Debug, Clone)]
pub struct Prefix {
    pub dir: PathBuf,
    pub created: bool,
    pub copy: Option<CopyKind>,
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
pub struct Run {
    /// Seconds since the Unix epoch.
    pub at: u64,
    /// `wine` or `proton-ge`, as the runner rule names them.
    pub runner: String,
    pub ok: bool,
    /// It ran for a while, however it ended: the program starts with this engine (N-927k).
    #[serde(default)]
    pub lasted: bool,
}

impl Run {
    /// Whether the program could be used in this run, or at least got going.
    pub fn started(&self) -> bool {
        self.ok || self.lasted
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
pub struct Fix {
    pub what: String,
    pub why: String,
    pub at: u64,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize, PartialEq, Eq)]
pub struct Record {
    /// The program's path, as the person's launcher gave it.
    #[serde(default)]
    pub program: String,
    #[serde(default)]
    pub id: String,
    /// Oldest first, at most `MAX_RUNS`.
    #[serde(default)]
    pub runs: Vec<Run>,
    #[serde(default)]
    pub fixes: Vec<Fix>,
    /// Fixes that were made and did not help: not made again for this program.
    #[serde(default)]
    pub tried: Vec<String>,
    /// Which folder each engine has for the program (names under `prefixes`). An engine changes a folder when it opens it, so none opens another's (N-927k).
    #[serde(default)]
    pub engine_dirs: BTreeMap<String, String>,
}

pub struct Store {
    root: PathBuf,
    max_plain: usize,
    lock_stale: Duration,
}

impl Store {
    pub fn new(root: PathBuf) -> Store {
        Store { root, max_plain: DEFAULT_MAX_PLAIN, lock_stale: Duration::from_secs(20 * 60) }
    }

    /// The store in the person's home.
    pub fn in_home() -> Store {
        Store::new(Store::root_from(std::env::var("XDG_DATA_HOME").ok().as_deref(), std::env::var("HOME").ok().as_deref()))
    }

    /// `$XDG_DATA_HOME/nisse/windows`, else `$HOME/.local/share/nisse/windows`. Never `/tmp`: Wine refuses a prefix there that the person does not own.
    pub fn root_from(xdg_data: Option<&str>, home: Option<&str>) -> PathBuf {
        let base = match (xdg_data.filter(|v| !v.is_empty()), home.filter(|v| !v.is_empty())) {
            (Some(x), _) => PathBuf::from(x),
            (None, Some(h)) => PathBuf::from(h).join(".local/share"),
            (None, None) => PathBuf::from(".local/share"),
        };
        base.join("nisse").join("windows")
    }

    pub fn with_max_plain(mut self, max: usize) -> Store {
        self.max_plain = max;
        self
    }

    /// How old the template's lock must be before it is taken for one that a crashed run left behind (the template takes about a minute to make).
    pub fn with_lock_stale(mut self, stale: Duration) -> Store {
        self.lock_stale = stale;
        self
    }

    pub fn root(&self) -> &Path {
        &self.root
    }

    /// A stable name for a program: a readable start from its file name, then a hash of its whole path (FNV-1a, which does not change between Rust versions),
    /// so two programs called Setup.exe in different folders get different prefixes.
    pub fn program_id(exe: &Path) -> String {
        let stem = exe.file_stem().map(|s| s.to_string_lossy().to_string()).unwrap_or_default();
        let mut slug = String::new();
        for c in stem.chars() {
            if c.is_ascii_alphanumeric() {
                slug.push(c.to_ascii_lowercase());
            } else if !slug.ends_with('-') {
                slug.push('-');
            }
        }
        let slug: String = slug.trim_matches('-').chars().take(24).collect();
        let slug = slug.trim_matches('-');
        let slug = if slug.is_empty() { "program" } else { slug };
        let mut hash: u64 = 0xcbf29ce484222325;
        for b in exe.to_string_lossy().as_bytes() {
            hash ^= u64::from(*b);
            hash = hash.wrapping_mul(0x100000001b3);
        }
        format!("{slug}-{hash:016x}")
    }

    /// nisse's own Wine makes a template of its own; Fedora's Wine and Proton share the one they always had.
    fn template_name(engine: &str) -> &'static str {
        if engine == OWN_WINE {
            "template@nisse-wine"
        } else {
            "template"
        }
    }

    fn template_dir(&self, engine: &str) -> PathBuf {
        self.root.join(Store::template_name(engine))
    }

    fn template_mark(&self, engine: &str) -> PathBuf {
        self.root.join(format!("{}.done", Store::template_name(engine)))
    }

    fn prefixes_dir(&self) -> PathBuf {
        self.root.join("prefixes")
    }

    /// Where the programs' folders are.
    pub fn folders(&self) -> PathBuf {
        self.prefixes_dir()
    }

    /// The engine a program's folder belongs to, from the record of its program; None when no record names it.
    pub fn engine_of(&self, folder: &str) -> Option<String> {
        let id = folder.split('@').next()?;
        let text = fs::read_to_string(self.records_dir().join(format!("{id}.json"))).ok()?;
        let rec: Record = serde_json::from_str(&text).ok()?;
        rec.engine_dirs.iter().find(|(_, dir)| *dir == folder).map(|(engine, _)| engine.clone()).or_else(|| rec.runs.iter().filter(|r| r.started()).max_by_key(|r| r.at).map(|r| r.runner.clone()))
    }

    fn records_dir(&self) -> PathBuf {
        self.root.join("records")
    }

    pub fn record_path(&self, exe: &Path) -> PathBuf {
        self.records_dir().join(format!("{}.json", Store::program_id(exe)))
    }

    pub fn has_template(&self) -> bool {
        self.has_template_for("wine")
    }

    pub fn has_template_for(&self, engine: &str) -> bool {
        self.template_mark(engine).is_file() && self.template_dir(engine).is_dir()
    }

    /// Makes the template if it is not there. It is made in a folder of its own and moved into place, so a template that failed or was cut short is never used.
    /// Only one caller makes it: a second double-click on a fresh computer waits for the first one's template instead of building another.
    pub fn ensure_template(&self, maker: &dyn TemplateMaker) -> Result<(), PrefixError> {
        self.ensure_template_for("wine", maker)
    }

    pub fn ensure_template_for(&self, engine: &str, maker: &dyn TemplateMaker) -> Result<(), PrefixError> {
        fs::create_dir_all(&self.root)?;
        let lock = self.root.join("template.lock");
        loop {
            if self.has_template_for(engine) {
                return Ok(());
            }
            match fs::create_dir(&lock) {
                Ok(()) => break,
                Err(e) if e.kind() == io::ErrorKind::AlreadyExists => {
                    let age = fs::metadata(&lock).and_then(|m| m.modified()).ok().and_then(|t| SystemTime::now().duration_since(t).ok());
                    if age.is_some_and(|a| a >= self.lock_stale) {
                        let _ = fs::remove_dir(&lock);
                    } else {
                        std::thread::sleep(Duration::from_millis(100));
                    }
                }
                Err(e) => return Err(e.into()),
            }
        }
        let made = self.make_template(engine, maker);
        let _ = fs::remove_dir(&lock);
        made
    }

    fn make_template(&self, engine: &str, maker: &dyn TemplateMaker) -> Result<(), PrefixError> {
        // another caller may have finished while this one waited for the lock
        if self.has_template_for(engine) {
            return Ok(());
        }
        let tmp = self.root.join("template.tmp");
        let _ = fs::remove_dir_all(&tmp);
        let _ = fs::remove_dir_all(self.template_dir(engine));
        let _ = fs::remove_file(self.template_mark(engine));
        fs::create_dir_all(&tmp)?;
        if let Err(why) = maker.make(&tmp) {
            let _ = fs::remove_dir_all(&tmp);
            return Err(PrefixError::Template(why));
        }
        fs::rename(&tmp, self.template_dir(engine))?;
        fs::write(self.template_mark(engine), "ok\n")?;
        Ok(())
    }

    /// Whether this file system copies by reflink: tried with a small file in the store itself.
    pub fn reflinks(&self) -> bool {
        if fs::create_dir_all(&self.root).is_err() {
            return false;
        }
        let (src, dst) = (self.root.join(".probe-src"), self.root.join(".probe-dst"));
        let _ = fs::remove_file(&dst);
        if fs::write(&src, b"nisse").is_err() {
            return false;
        }
        let ok = Command::new("cp")
            .args(["--reflink=always"])
            .arg(&src)
            .arg(&dst)
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .status()
            .map(|s| s.success())
            .unwrap_or(false);
        let _ = fs::remove_file(&src);
        let _ = fs::remove_file(&dst);
        ok
    }

    fn finished_prefixes(&self) -> Vec<PathBuf> {
        let Ok(rd) = fs::read_dir(self.prefixes_dir()) else { return Vec::new() };
        rd.filter_map(|e| e.ok())
            .map(|e| e.path())
            .filter(|p| p.is_dir() && !p.extension().is_some_and(|x| x == "tmp"))
            .collect()
    }

    /// The program's prefix, made from the template on first use. A program that has one keeps it.
    pub fn prefix_for(&self, exe: &Path) -> Result<Prefix, PrefixError> {
        self.make_prefix(exe, &Store::program_id(exe), &self.template_dir("wine"))
    }

    /// The folder `engine` uses for the program. The first engine has the program's own; another one gets a copy of what the program works in, or a clean one when it
    /// never worked (what a failed try left is no start for the next). A folder from before there were engines belongs to the engine the program worked with.
    pub fn prefix_for_engine(&self, exe: &Path, engine: &str) -> Result<Prefix, PrefixError> {
        let id = Store::program_id(exe);
        let mut rec = self.record(exe);
        if rec.engine_dirs.is_empty() && self.prefixes_dir().join(&id).is_dir() {
            let worked = rec.runs.iter().filter(|r| r.started()).max_by_key(|r| r.at).or(rec.runs.last());
            rec.engine_dirs.insert(worked.map_or(engine, |r| r.runner.as_str()).to_string(), id.clone());
        }
        let name = match rec.engine_dirs.get(engine) {
            Some(name) => name.clone(),
            None if rec.engine_dirs.is_empty() => id,
            None => format!("{id}@{engine}"),
        };
        let works_in = rec.runs.iter().filter(|r| r.started()).max_by_key(|r| r.at).and_then(|r| rec.engine_dirs.get(&r.runner)).map(|n| self.prefixes_dir().join(n)).filter(|d| d.is_dir());
        let made = self.make_prefix(exe, &name, &works_in.unwrap_or_else(|| self.template_dir(engine)))?;
        // read again: making the first folder writes the record
        let mut now = self.record(exe);
        rec.engine_dirs.insert(engine.to_string(), name);
        if now.engine_dirs != rec.engine_dirs {
            now.engine_dirs = rec.engine_dirs;
            self.save(exe, &now)?;
        }
        Ok(made)
    }

    fn make_prefix(&self, exe: &Path, id: &str, from: &Path) -> Result<Prefix, PrefixError> {
        let dir = self.prefixes_dir().join(id);
        if dir.is_dir() {
            return Ok(Prefix { dir, created: false, copy: None });
        }
        if !from.is_dir() {
            return Err(PrefixError::NoTemplate);
        }
        fs::create_dir_all(self.prefixes_dir())?;
        let reflink = self.reflinks();
        if !reflink && self.finished_prefixes().len() >= self.max_plain {
            return Err(PrefixError::TooManyPlainCopies {
                notice: format!("Windows programs take about 1.5 GB each on this disk. nisse keeps at most {} of them.", self.max_plain),
                max: self.max_plain,
            });
        }
        // copied beside its final place and moved in whole: a copy that was cut short is never taken for a prefix
        let tmp = self.prefixes_dir().join(format!("{id}.tmp"));
        let _ = fs::remove_dir_all(&tmp);
        let out = Command::new("cp")
            .arg("-a")
            .arg(if reflink { "--reflink=always" } else { "--reflink=never" })
            .arg(from)
            .arg(&tmp)
            .stdout(Stdio::null())
            .output()?;
        if !out.status.success() {
            let _ = fs::remove_dir_all(&tmp);
            return Err(PrefixError::Copy(String::from_utf8_lossy(&out.stderr).trim().to_string()));
        }
        fs::rename(&tmp, &dir)?;
        // the record names the program from the start, so a list of programs can say what each prefix is for
        if !self.record_path(exe).exists() {
            self.save(exe, &self.record(exe))?;
        }
        Ok(Prefix { dir, created: true, copy: Some(if reflink { CopyKind::Reflink } else { CopyKind::Plain }) })
    }

    /// The program's record. One that is missing is empty; one that cannot be read is set aside as `.bad` and counts as empty, so a damaged file never stops a
    /// program from starting.
    pub fn record(&self, exe: &Path) -> Record {
        let path = self.record_path(exe);
        let empty = Record { program: exe.display().to_string(), id: Store::program_id(exe), ..Record::default() };
        let Ok(text) = fs::read_to_string(&path) else { return empty };
        match serde_json::from_str::<Record>(&text) {
            Ok(mut r) => {
                if r.program.is_empty() {
                    r.program = empty.program;
                    r.id = empty.id;
                }
                r
            }
            Err(_) => {
                let _ = fs::rename(&path, path.with_extension("json.bad"));
                empty
            }
        }
    }

    fn save(&self, exe: &Path, record: &Record) -> Result<(), PrefixError> {
        let path = self.record_path(exe);
        fs::create_dir_all(self.records_dir())?;
        let tmp = path.with_extension("json.tmp");
        let text = serde_json::to_string_pretty(record).map_err(|e| PrefixError::Io(io::Error::other(e)))?;
        fs::write(&tmp, text)?;
        fs::rename(&tmp, &path)?;
        Ok(())
    }

    /// Notes one run: which runner, and whether the program worked. The newest `MAX_RUNS` are kept.
    pub fn note_run(&self, exe: &Path, runner: &str, ok: bool, at: u64) -> Result<(), PrefixError> {
        self.note(exe, Run { at, runner: runner.to_string(), ok, lasted: false })
    }

    pub fn note(&self, exe: &Path, run: Run) -> Result<(), PrefixError> {
        let mut r = self.record(exe);
        r.runs.push(run);
        if r.runs.len() > MAX_RUNS {
            let cut = r.runs.len() - MAX_RUNS;
            r.runs.drain(..cut);
        }
        self.save(exe, &r)
    }

    /// Notes a fix that was kept (what was done, and why). The same fix is kept once.
    pub fn note_fix(&self, exe: &Path, what: &str, why: &str, at: u64) -> Result<(), PrefixError> {
        let mut r = self.record(exe);
        if r.fixes.iter().any(|f| f.what == what) {
            return Ok(());
        }
        r.fixes.push(Fix { what: what.to_string(), why: why.to_string(), at });
        self.save(exe, &r)
    }

    /// Notes a fix that was made and did not help, so that it is not made again.
    pub fn note_tried(&self, exe: &Path, what: &str) -> Result<(), PrefixError> {
        let mut r = self.record(exe);
        if r.tried.iter().any(|t| t == what) {
            return Ok(());
        }
        r.tried.push(what.to_string());
        self.save(exe, &r)
    }

    /// The newest run that worked (not the newest run).
    pub fn last_worked(&self, exe: &Path) -> Option<Run> {
        self.record(exe).runs.into_iter().filter(|r| r.ok).max_by_key(|r| r.at)
    }

    /// Takes the program's prefix and record away. What is not there is fine.
    pub fn remove(&self, exe: &Path) -> Result<(), PrefixError> {
        let id = Store::program_id(exe);
        for name in self.record(exe).engine_dirs.values() {
            let _ = fs::remove_dir_all(self.prefixes_dir().join(name));
        }
        let _ = fs::remove_dir_all(self.prefixes_dir().join(&id));
        let _ = fs::remove_dir_all(self.prefixes_dir().join(format!("{id}.tmp")));
        for p in [self.record_path(exe), self.record_path(exe).with_extension("json.bad")] {
            match fs::remove_file(&p) {
                Ok(()) => {}
                Err(e) if e.kind() == io::ErrorKind::NotFound => {}
                Err(e) => return Err(e.into()),
            }
        }
        Ok(())
    }

    /// The records of every program that has a prefix.
    pub fn programs(&self) -> Vec<Record> {
        let mut out = Vec::new();
        for dir in self.finished_prefixes() {
            let Some(id) = dir.file_name().map(|n| n.to_string_lossy().to_string()) else { continue };
            let path = self.records_dir().join(format!("{id}.json"));
            if let Ok(text) = fs::read_to_string(path) {
                if let Ok(r) = serde_json::from_str::<Record>(&text) {
                    out.push(r);
                }
            }
        }
        out
    }
}
