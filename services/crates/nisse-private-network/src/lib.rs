// SPDX-License-Identifier: GPL-2.0-or-later
//! N-928: the private network step. Which service the person picked (Tailscale, Cloudflare WARP, a VPN file they bring, or none), whether it is up, and the pieces
//! that go in the setup migration file: the VPN files they imported and their proxy settings. Team names and keys are in the wallet (nisse-secrets), so the
//! wallet part of the migration file already carries them; this crate never keeps a secret in a file of its own beyond the VPN files, which are private keys by nature
//! and are kept readable by the person alone. Programs are run through a `Runner`, so tests use a fake.
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};

use nisse_mcp_core::Runner;
use serde_json::{json, Value};

/// The picks, as written in the pick file.
pub const PICKS: [&str; 4] = ["none", "tailscale", "warp", "vpn"];
/// A VPN file is a few lines; anything bigger is not one.
pub const MAX_FILE: usize = 64 * 1024;

/// The first word of a pick file, when it is one of the picks; "none" otherwise.
pub fn pick_from(text: &str) -> &'static str {
    let word = text.lines().next().unwrap_or("").trim();
    PICKS.iter().find(|p| **p == word).copied().unwrap_or("none")
}

/// Where things are. `config` is the person's `~/.config/nisse`, `system` the pick setup recorded for the whole computer, `kioslaverc` KDE's proxy file.
#[derive(Debug, Clone)]
pub struct Paths {
    pub config: PathBuf,
    pub system: PathBuf,
    pub kioslaverc: PathBuf,
}

impl Paths {
    pub fn from_env() -> Paths {
        let base = std::env::var_os("XDG_CONFIG_HOME").map(PathBuf::from).filter(|p| !p.as_os_str().is_empty()).unwrap_or_else(|| {
            PathBuf::from(std::env::var_os("HOME").unwrap_or_default()).join(".config")
        });
        let system = std::env::var_os("NISSE_PRIVATE_NETWORK_FILE").map(PathBuf::from).unwrap_or_else(|| PathBuf::from("/var/lib/nisse/private-network"));
        Paths { config: base.join("nisse"), system, kioslaverc: base.join("kioslaverc") }
    }

    /// The person's own pick, else what setup recorded.
    pub fn pick(&self) -> &'static str {
        if let Ok(mine) = fs::read_to_string(self.config.join("private-network")) {
            return pick_from(&mine);
        }
        fs::read_to_string(&self.system).map(|t| pick_from(&t)).unwrap_or("none")
    }

    fn vpn_dir(&self) -> PathBuf {
        self.config.join("vpn")
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Status {
    pub pick: String,
    /// connected, starting, signed-out, stopped, not-installed or not-picked
    pub state: String,
    pub detail: String,
}

fn argv(items: &[&str]) -> Vec<String> {
    items.iter().map(|s| s.to_string()).collect()
}

/// Whether the picked network is up. Read-only: nothing is started or changed.
pub fn status(pick: &str, run: &mut dyn Runner) -> Status {
    let (state, detail) = match pick {
        "tailscale" => match run.run(&argv(&["tailscale", "status", "--json"]), None) {
            Err(_) => ("not-installed", "Tailscale is not installed."),
            Ok(o) if o.status != 0 => ("stopped", "Tailscale is not running."),
            Ok(o) => match serde_json::from_str::<Value>(&o.stdout).ok().and_then(|v| v["BackendState"].as_str().map(String::from)).as_deref() {
                Some("Running") => ("connected", "Tailscale is connected."),
                Some("NeedsLogin") | Some("NeedsMachineAuth") => ("signed-out", "Tailscale needs you to sign in."),
                Some("Starting") => ("starting", "Tailscale is starting."),
                _ => ("stopped", "Tailscale is stopped."),
            },
        },
        "warp" => match run.run(&argv(&["warp-cli", "--accept-tos", "status"]), None) {
            Err(_) => ("not-installed", "Cloudflare WARP is not installed."),
            Ok(o) => {
                let said = o.stdout.to_lowercase();
                if said.contains("registration missing") {
                    ("signed-out", "Cloudflare WARP needs you to sign in.")
                } else if said.contains("disconnected") {
                    ("stopped", "Cloudflare WARP is not connected.")
                } else if said.contains("connecting") {
                    ("starting", "Cloudflare WARP is connecting.")
                } else if said.contains("connected") {
                    ("connected", "Cloudflare WARP is connected.")
                } else {
                    ("stopped", "Cloudflare WARP is not connected.")
                }
            }
        },
        "vpn" => {
            let has = |text: &str| text.lines().any(|l| matches!(l.rsplit_once(':').map(|x| x.1), Some("wireguard") | Some("vpn")));
            let active = run.run(&argv(&["nmcli", "-t", "-f", "NAME,TYPE", "connection", "show", "--active"]), None).map(|o| o.stdout).unwrap_or_default();
            if has(&active) {
                ("connected", "The VPN is connected.")
            } else {
                let all = run.run(&argv(&["nmcli", "-t", "-f", "NAME,TYPE", "connection", "show"]), None).map(|o| o.stdout).unwrap_or_default();
                if has(&all) {
                    ("stopped", "The VPN is not connected.")
                } else {
                    ("signed-out", "No VPN file has been imported yet.")
                }
            }
        }
        _ => ("not-picked", "No private network was picked."),
    };
    Status { pick: pick.into(), state: state.into(), detail: detail.into() }
}

/// Whether WARP is registered, which is what being signed in means to it. Just after its service starts it says no for a moment whatever the truth is ("Daemon Startup"),
/// so a no then is asked again, `tries` times, with `pause` between.
pub fn warp_signed_in(run: &mut dyn Runner, tries: u32, mut pause: impl FnMut()) -> bool {
    for left in (0..tries.max(1)).rev() {
        if run.run(&argv(&["warp-cli", "--accept-tos", "registration", "show"]), None).is_ok_and(|o| o.status == 0) {
            return true;
        }
        let said = run.run(&argv(&["warp-cli", "--accept-tos", "status"]), None).map(|o| (o.stdout + &o.stderr).to_lowercase()).unwrap_or_default();
        if left == 0 || !(said.contains("daemon startup") || said.contains("unable to connect")) {
            return false;
        }
        pause();
    }
    false
}

/// A Zero Trust team name: letters, digits and dashes, as in TEAM.cloudflareaccess.com.
pub fn valid_team(name: &str) -> bool {
    !name.is_empty() && name.len() <= 63 && !name.starts_with('-') && name.bytes().all(|c| c.is_ascii_alphanumeric() || c == b'-')
}

/// What kind of VPN file this is, from what is in it: "wireguard", "openvpn", or none.
pub fn kind_of(file_name: &str, text: &str) -> Option<&'static str> {
    let lines: Vec<&str> = text.lines().map(str::trim).collect();
    let has = |s: &str| lines.iter().any(|l| l.eq_ignore_ascii_case(s));
    if has("[Interface]") && has("[Peer]") {
        return Some("wireguard");
    }
    let remote = lines.iter().any(|l| l.starts_with("remote "));
    if remote && (lines.iter().any(|l| *l == "client" || l.starts_with("dev ")) || file_name.ends_with(".ovpn")) {
        return Some("openvpn");
    }
    None
}

fn valid_name(name: &str) -> bool {
    !name.is_empty() && name.len() <= 40 && !name.starts_with('.') && name.bytes().all(|c| c.is_ascii_alphanumeric() || matches!(c, b'.' | b'_' | b'-'))
}

fn extension(kind: &str) -> &'static str {
    if kind == "wireguard" {
        "conf"
    } else {
        "ovpn"
    }
}

fn keep(paths: &Paths, name: &str, kind: &str, text: &str) -> Result<PathBuf, String> {
    let dir = paths.vpn_dir();
    fs::create_dir_all(&dir).map_err(|e| format!("could not make {}: {e}", dir.display()))?;
    let _ = fs::set_permissions(&dir, fs::Permissions::from_mode(0o700));
    let path = dir.join(format!("{name}.{}", extension(kind)));
    let tmp = dir.join(format!(".{name}.tmp"));
    let _ = fs::remove_file(&tmp);
    {
        use std::io::Write;
        let mut f = fs::OpenOptions::new().write(true).create_new(true).mode_private().open(&tmp).map_err(|e| format!("could not keep the file: {e}"))?;
        f.write_all(text.as_bytes()).map_err(|e| format!("could not keep the file: {e}"))?;
    }
    fs::rename(&tmp, &path).map_err(|e| format!("could not keep the file: {e}"))?;
    Ok(path)
}

trait Private {
    fn mode_private(&mut self) -> &mut Self;
}
impl Private for fs::OpenOptions {
    fn mode_private(&mut self) -> &mut Self {
        use std::os::unix::fs::OpenOptionsExt;
        self.mode(0o600)
    }
}

/// Imports a VPN file the person brought: a private copy is kept (a WireGuard profile cannot be exported from NetworkManager, so the copy is what travels) and
/// NetworkManager gets the file. Returns the profile's name. Nothing is left behind when it is refused.
pub fn import_file(paths: &Paths, src: &Path, name: Option<&str>, run: &mut dyn Runner) -> Result<String, String> {
    let meta = fs::metadata(src).map_err(|e| format!("cannot read {}: {e}", src.display()))?;
    if meta.len() as usize > MAX_FILE {
        return Err("That file is too big to be a VPN file.".into());
    }
    let text = fs::read_to_string(src).map_err(|_| "That is not a text file, so it is not a VPN file.".to_string())?;
    let file_name = src.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    let Some(kind) = kind_of(&file_name, &text) else { return Err("That is not a WireGuard or OpenVPN file.".into()) };
    let name = match name {
        Some(n) => n.to_string(),
        None => src.file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default(),
    };
    if !valid_name(&name) {
        return Err(format!("{name:?} is not a name a VPN can have (letters, digits, dots, dashes and underscores)."));
    }
    let kept = keep(paths, &name, kind, &text)?;
    let out = run.run(&argv(&["nmcli", "connection", "import", "type", kind, "file", &kept.to_string_lossy()]), None);
    match out {
        Ok(o) if o.status == 0 => Ok(name),
        Ok(o) => {
            let _ = fs::remove_file(&kept);
            let said = if o.stderr.trim().is_empty() { o.stdout.trim().to_string() } else { o.stderr.trim().to_string() };
            Err(format!("NetworkManager did not take the file ({said})."))
        }
        Err(e) => {
            let _ = fs::remove_file(&kept);
            Err(format!("NetworkManager could not be asked ({e})."))
        }
    }
}

/// The lines of `[group]` in an ini file (without the header), or none.
pub fn extract_group(text: &str, group: &str) -> Option<String> {
    let header = format!("[{group}]");
    let mut lines = text.lines();
    lines.find(|l| l.trim() == header)?;
    let mut out = String::new();
    for l in lines {
        if l.trim_start().starts_with('[') {
            break;
        }
        out.push_str(l);
        out.push('\n');
    }
    Some(out.trim_end_matches('\n').to_string() + "\n")
}

/// `text` with `[group]` holding `body`: its old lines replaced in place, or the group added at the end.
pub fn replace_group(text: &str, group: &str, body: &str) -> String {
    let header = format!("[{group}]");
    let mut out = String::new();
    let mut lines = text.lines().peekable();
    let mut done = false;
    while let Some(l) = lines.next() {
        if !done && l.trim() == header {
            done = true;
            out.push_str(&header);
            out.push('\n');
            out.push_str(body);
            while lines.peek().is_some_and(|n| !n.trim_start().starts_with('[')) {
                lines.next();
            }
            // a blank line before the next group, as the file had
            if lines.peek().is_some() {
                out.push('\n');
            }
            continue;
        }
        out.push_str(l);
        out.push('\n');
    }
    if !done {
        if !out.is_empty() && !out.ends_with("\n\n") {
            out.push('\n');
        }
        out.push_str(&header);
        out.push('\n');
        out.push_str(body);
    }
    out
}

/// Everything the migration file carries from this part: the pick, the VPN files the person imported, and the proxy group of KDE's settings.
pub fn export_bundle(paths: &Paths) -> Result<Value, String> {
    let mut files = Vec::new();
    if let Ok(rd) = fs::read_dir(paths.vpn_dir()) {
        let mut entries: Vec<_> = rd.flatten().collect();
        entries.sort_by_key(|e| e.file_name());
        for e in entries {
            let file = e.file_name().to_string_lossy().into_owned();
            if file.starts_with('.') {
                continue;
            }
            let Some((stem, _)) = file.rsplit_once('.') else { continue };
            let Ok(text) = fs::read_to_string(e.path()) else { continue };
            if let Some(kind) = kind_of(&file, &text) {
                files.push(json!({"name": stem, "kind": kind, "text": text}));
            }
        }
    }
    let mut bundle = json!({"pick": paths.pick(), "files": files});
    if let Some(group) = fs::read_to_string(&paths.kioslaverc).ok().and_then(|t| extract_group(&t, "Proxy Settings")) {
        bundle["proxy"] = json!(group);
    }
    Ok(bundle)
}

#[derive(Debug, Default, Clone, PartialEq, Eq)]
pub struct Report {
    pub imported: Vec<String>,
    pub skipped: Vec<String>,
    pub failed: Vec<(String, String)>,
}

/// Puts an exported bundle in place for the person: the pick, each VPN file (skipped when NetworkManager already has a profile of that name, refused item by item
/// when its name or content is not right) and the proxy group.
pub fn import_bundle(paths: &Paths, bundle: &Value, run: &mut dyn Runner) -> Report {
    let mut report = Report::default();
    if let Some(pick) = bundle["pick"].as_str().filter(|p| PICKS.contains(p) && *p != "none") {
        if fs::create_dir_all(&paths.config).is_ok() {
            let _ = fs::write(paths.config.join("private-network"), format!("{pick}\n"));
        }
    }
    let existing = run.run(&argv(&["nmcli", "-t", "-f", "NAME", "connection", "show"]), None).map(|o| o.stdout).unwrap_or_default();
    for f in bundle["files"].as_array().into_iter().flatten() {
        let name = f["name"].as_str().unwrap_or("").to_string();
        let text = f["text"].as_str().unwrap_or("");
        if !valid_name(&name) {
            report.failed.push((name, "That is not a name a VPN can have.".into()));
            continue;
        }
        let Some(kind) = kind_of(&name, text) else {
            report.failed.push((name, "That is not a WireGuard or OpenVPN file.".into()));
            continue;
        };
        if text.len() > MAX_FILE {
            report.failed.push((name, "That file is too big to be a VPN file.".into()));
            continue;
        }
        if existing.lines().any(|l| l == name) {
            report.skipped.push(name);
            continue;
        }
        match keep(paths, &name, kind, text) {
            Err(e) => report.failed.push((name, e)),
            Ok(path) => match run.run(&argv(&["nmcli", "connection", "import", "type", kind, "file", &path.to_string_lossy()]), None) {
                Ok(o) if o.status == 0 => report.imported.push(name),
                Ok(o) => report.failed.push((name, o.stderr.trim().to_string())),
                Err(e) => report.failed.push((name, e)),
            },
        }
    }
    if let Some(group) = bundle["proxy"].as_str().filter(|g| !g.trim().is_empty()) {
        let old = fs::read_to_string(&paths.kioslaverc).unwrap_or_default();
        let new = replace_group(&old, "Proxy Settings", &(group.trim_end_matches('\n').to_string() + "\n"));
        if let Some(dir) = paths.kioslaverc.parent() {
            let _ = fs::create_dir_all(dir);
        }
        if fs::write(&paths.kioslaverc, new).is_err() {
            report.failed.push(("proxy".into(), "The proxy settings could not be written.".into()));
        }
    }
    report
}
