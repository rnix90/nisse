// SPDX-License-Identifier: GPL-2.0-or-later
//! The two experiences (N-924, N-925a): "Windows-like Experience" and "Unix-like Experience".
//!
//! The system has an answer (written by the choices engine, `/etc/nisse/experience`); a person may have their own
//! (`~/.config/nisse/experience`), which wins, so two people on one computer can differ. At every login `apply` records the
//! effective experience and runs the hooks the experience's features ship (the drive-letter service and the others of N-925b
//! to N-925f), each told which experience is wanted, so that a hook can switch its feature on or off.

use std::fs;
use std::io::Write;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

/// What a person's computer looks and works like.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Experience {
    WindowsLike,
    UnixLike,
}

impl Experience {
    pub const ALL: [Experience; 2] = [Experience::WindowsLike, Experience::UnixLike];

    pub fn id(self) -> &'static str {
        match self {
            Experience::WindowsLike => "windows-like",
            Experience::UnixLike => "unix-like",
        }
    }

    /// The name a person sees.
    pub fn title(self) -> &'static str {
        match self {
            Experience::WindowsLike => "Windows-like Experience",
            Experience::UnixLike => "Unix-like Experience",
        }
    }

    pub fn parse(word: &str) -> Option<Experience> {
        Experience::ALL.into_iter().find(|e| e.id() == word)
    }
}

/// The line the AI is told about a person's experience (N-925e), or nothing: Unix-like is nisse as it is, so its prompt does not change. The AI always works with the real
/// Linux paths; in the Windows-like experience it also says the Windows-style path to the person (the panel adds those too, see `panel/src/WindowsPaths.h`).
pub fn prompt_line(e: Experience) -> Option<&'static str> {
    match e {
        Experience::UnixLike => None,
        Experience::WindowsLike => Some(
            "The person you are talking with uses nisse's Windows-like Experience: their disks have drive letters (C: is the system disk) and they see their home folder as C:\\Users\\NAME. \
You and your tools always use the real Linux paths. When you tell the person where something is, give both, for example C:\\Users\\you\\Documents, which is /home/you/Documents.",
        ),
    }
}

/// Where an effective experience came from.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Source {
    User,
    System,
    Default,
}

/// The files and folders the experience lives in (tests point them at a scratch folder).
#[derive(Debug, Clone)]
pub struct Paths {
    pub system: PathBuf,
    pub user: PathBuf,
    pub state: PathBuf,
    pub hooks: PathBuf,
}

fn env_path(name: &str) -> Option<PathBuf> {
    std::env::var_os(name).filter(|v| !v.is_empty()).map(PathBuf::from)
}

impl Paths {
    pub fn from_env() -> Paths {
        let home = env_path("HOME");
        let config = env_path("XDG_CONFIG_HOME").or_else(|| home.as_ref().map(|h| h.join(".config"))).unwrap_or_else(|| PathBuf::from(".config"));
        let state = env_path("XDG_STATE_HOME").or_else(|| home.as_ref().map(|h| h.join(".local/state"))).unwrap_or_else(|| PathBuf::from(".local/state"));
        Paths {
            system: env_path("NISSE_EXPERIENCE_SYSTEM").unwrap_or_else(|| PathBuf::from("/etc/nisse/experience")),
            user: env_path("NISSE_EXPERIENCE_USER").unwrap_or_else(|| config.join("nisse/experience")),
            state: env_path("NISSE_EXPERIENCE_STATE").unwrap_or_else(|| state.join("nisse")),
            hooks: env_path("NISSE_EXPERIENCE_HOOKS").unwrap_or_else(|| PathBuf::from("/usr/libexec/nisse/experience.d")),
        }
    }

    fn read(path: &Path) -> Option<Experience> {
        let text = fs::read_to_string(path).ok()?;
        Experience::parse(text.trim())
    }

    /// The system's own answer, if one is written and valid.
    pub fn system_answer(&self) -> Option<Experience> {
        Paths::read(&self.system)
    }

    /// The experience this person has: their own choice, else the system's answer, else Unix-like (what nisse is without the choice).
    pub fn effective(&self) -> (Experience, Source) {
        if let Some(e) = Paths::read(&self.user) {
            return (e, Source::User);
        }
        if let Some(e) = self.system_answer() {
            return (e, Source::System);
        }
        (Experience::UnixLike, Source::Default)
    }

    pub fn set_user(&self, e: Experience) -> std::io::Result<()> {
        write_word(&self.user, e)
    }

    pub fn set_system(&self, e: Experience) -> std::io::Result<()> {
        write_word(&self.system, e)
    }

    /// Records the effective experience for this login and runs every executable hook, in name order, with the experience's id as its
    /// argument and as `NISSE_EXPERIENCE`. A hook that fails is reported; the others still run.
    pub fn apply(&self) -> Applied {
        let (experience, _) = self.effective();
        let _ = fs::create_dir_all(&self.state);
        let _ = write_text(&self.state.join("experience.active"), &format!("{}\n", experience.id()), 0o644);
        let mut ran = Vec::new();
        let mut failed = Vec::new();
        let mut names: Vec<String> = fs::read_dir(&self.hooks)
            .map(|rd| {
                rd.filter_map(|e| e.ok())
                    .filter(|e| e.metadata().map(|m| m.is_file() && m.permissions().mode() & 0o111 != 0).unwrap_or(false))
                    .map(|e| e.file_name().to_string_lossy().to_string())
                    .collect()
            })
            .unwrap_or_default();
        names.sort();
        for name in names {
            let out = Command::new(self.hooks.join(&name))
                .arg(experience.id())
                .env("NISSE_EXPERIENCE", experience.id())
                .stdin(Stdio::null())
                .output();
            match out {
                Ok(o) if o.status.success() => ran.push(name),
                Ok(o) => {
                    let said = String::from_utf8_lossy(&o.stderr).trim().to_string();
                    failed.push((name, if said.is_empty() { format!("exit code {}", o.status.code().unwrap_or(-1)) } else { said }));
                }
                Err(e) => failed.push((name, e.to_string())),
            }
        }
        Applied { experience, ran, failed }
    }
}

/// What `apply` did.
#[derive(Debug)]
pub struct Applied {
    pub experience: Experience,
    pub ran: Vec<String>,
    pub failed: Vec<(String, String)>,
}

fn write_word(path: &Path, e: Experience) -> std::io::Result<()> {
    write_text(path, &format!("{}\n", e.id()), 0o644)
}

/// Writes a whole file at once: a temporary file beside it, then a rename.
fn write_text(path: &Path, text: &str, mode: u32) -> std::io::Result<()> {
    if let Some(dir) = path.parent() {
        fs::create_dir_all(dir)?;
    }
    let tmp = path.with_extension(format!("tmp{}", std::process::id()));
    let result = (|| {
        let mut f = fs::File::create(&tmp)?;
        f.write_all(text.as_bytes())?;
        f.sync_all()?;
        fs::set_permissions(&tmp, fs::Permissions::from_mode(mode))?;
        fs::rename(&tmp, path)
    })();
    if result.is_err() {
        let _ = fs::remove_file(&tmp);
    }
    result
}
