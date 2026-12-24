// SPDX-License-Identifier: GPL-2.0-or-later
//! Export and import of a machine (N-517b, per N-517a). `gather` collects the parts into a work folder (the person's tmpfs in
//! real use, never the disk) and `seal` packs it with tar and encrypts it with `gpg --symmetric`, the passphrase on stdin;
//! no cryptography of nisse's own. A part that cannot be read is named in the manifest and the rest is kept.
//!
//! Parts: `manifest.json`; `choices.json` (nisse-choices export); `settings/` (the panel and AI settings, the setup
//! description); `apps.json` (packages the person installed after setup: user-installed and not in the first-boot baseline,
//! plus Flatpak apps); `wallet.json` (every item of the default collection, secrets in base64); `ssh/`; `gpg/` (the secret
//! keys and the ownertrust); `chromium/` (logins and cookies; their key travels in the wallet).

use std::collections::BTreeMap;
use std::fs;
use std::path::{Path, PathBuf};

use nisse_mcp_core::Runner;
use serde_json::{json, Map, Value};

mod session;
pub use session::SessionWallet;

/// The format of the packed folder; an import refuses a newer one.
pub const FORMAT: u64 = 1;

/// One wallet item, with its secret.
#[derive(Debug, Clone, PartialEq, serde::Serialize, serde::Deserialize)]
pub struct Item {
    pub label: String,
    pub attributes: BTreeMap<String, String>,
    #[serde(with = "b64")]
    pub secret: Vec<u8>,
    pub content_type: String,
}

mod b64 {
    use base64::Engine as _;
    pub fn serialize<S: serde::Serializer>(v: &[u8], s: S) -> Result<S::Ok, S::Error> {
        s.serialize_str(&base64::engine::general_purpose::STANDARD.encode(v))
    }
    pub fn deserialize<'d, D: serde::Deserializer<'d>>(d: D) -> Result<Vec<u8>, D::Error> {
        let text: String = serde::Deserialize::deserialize(d)?;
        base64::engine::general_purpose::STANDARD.decode(text).map_err(serde::de::Error::custom)
    }
}

/// The person's wallet (the Secret Service's default collection).
pub trait Wallet {
    fn items(&mut self) -> Result<Vec<Item>, String>;
    fn create(&mut self, item: &Item) -> Result<(), String>;
}

/// Where the parts come from.
pub struct Sources {
    pub home: PathBuf,
    /// The packages the image came with, one name a line (written at the first boot).
    pub baseline: PathBuf,
}

fn argv(items: &[&str]) -> Vec<String> {
    items.iter().map(|s| s.to_string()).collect()
}

fn write(path: &Path, data: &[u8]) -> Result<(), String> {
    if let Some(dir) = path.parent() {
        fs::create_dir_all(dir).map_err(|e| format!("could not make {}: {e}", dir.display()))?;
    }
    fs::write(path, data).map_err(|e| format!("could not write {}: {e}", path.display()))
}

/// Copies a folder's regular files, keeping the tree (no links followed).
fn copy_tree(from: &Path, to: &Path) -> Result<usize, String> {
    let mut n = 0;
    let entries = fs::read_dir(from).map_err(|e| format!("could not read {}: {e}", from.display()))?;
    for entry in entries.filter_map(Result::ok) {
        let kind = entry.file_type().map_err(|e| e.to_string())?;
        let target = to.join(entry.file_name());
        if kind.is_dir() {
            n += copy_tree(&entry.path(), &target)?;
        } else if kind.is_file() {
            write(&target, &fs::read(entry.path()).map_err(|e| e.to_string())?)?;
            n += 1;
        }
    }
    Ok(n)
}

fn choices(work: &Path, run: &mut dyn Runner) -> Result<(), String> {
    let out = run.run(&argv(&["nisse-choices", "export"]), None)?;
    if out.status != 0 {
        return Err(out.stderr.trim().to_string());
    }
    write(&work.join("choices.json"), out.stdout.as_bytes())
}

fn apps(s: &Sources, work: &Path, run: &mut dyn Runner) -> Result<(), String> {
    let baseline: std::collections::HashSet<String> =
        fs::read_to_string(&s.baseline).unwrap_or_default().lines().map(|l| l.trim().to_string()).collect();
    let out = run.run(&argv(&["dnf", "repoquery", "--userinstalled", "--queryformat", "%{name}\\n"]), None)?;
    if out.status != 0 {
        return Err(out.stderr.trim().to_string());
    }
    let mut packages: Vec<String> = out
        .stdout
        .lines()
        .map(str::trim)
        .filter(|n| !n.is_empty() && !baseline.contains(*n))
        .map(String::from)
        .collect();
    packages.sort();
    packages.dedup();
    let flat = run.run(&argv(&["flatpak", "list", "--app", "--columns=application,origin"]), None);
    let flatpaks: Vec<Value> = match flat {
        Ok(o) if o.status == 0 => o
            .stdout
            .lines()
            .filter_map(|l| {
                let mut f = l.split('\t');
                let id = f.next()?.trim();
                (!id.is_empty()).then(|| json!({ "id": id, "origin": f.next().unwrap_or("").trim() }))
            })
            .collect(),
        _ => Vec::new(),
    };
    write(&work.join("apps.json"), json!({ "packages": packages, "flatpaks": flatpaks }).to_string().as_bytes())
}

fn wallet_part(work: &Path, wallet: &mut dyn Wallet) -> Result<(), String> {
    let items = wallet.items()?;
    write(&work.join("wallet.json"), serde_json::to_string(&items).map_err(|e| e.to_string())?.as_bytes())
}

/// The network drives with their logins (N-929), from `nisse-mounts export` (it asks for the person's password through pkexec, because the logins are in
/// root's files). They sit in the part that is encrypted as a whole, like the wallet.
fn drives(work: &Path, run: &mut dyn Runner) -> Result<(), String> {
    let out = run.run(&argv(&["nisse-mounts", "export"]), None)?;
    if out.status != 0 {
        return Err(if out.stderr.trim().is_empty() { "the network drives could not be read".into() } else { out.stderr.trim().to_string() });
    }
    let list: Value = serde_json::from_str(out.stdout.trim()).map_err(|_| "the network drives could not be read".to_string())?;
    if list.as_array().is_some_and(Vec::is_empty) {
        return Err("there are no network drives".into());
    }
    write(&work.join("drives.json"), list.to_string().as_bytes())
}

/// The first login (root): the drives part is made for the person by `nisse-mounts import`, the part on its standard input (it holds logins, so never an
/// argument). Null when the export had none; the command's own report otherwise.
pub fn import_drives(from: &Path, uid: u32, gid: u32, run: &mut dyn Runner) -> Result<Value, String> {
    let Ok(text) = fs::read(from.join("drives.json")) else { return Ok(Value::Null) };
    let out = run.run(&argv(&["nisse-mounts", "import", "--uid", &uid.to_string(), "--gid", &gid.to_string()]), Some(&text))?;
    if out.status != 0 {
        return Err(format!("the network drives could not be made: {}", out.stderr.trim()));
    }
    serde_json::from_str(out.stdout.trim()).map_err(|_| "the network drives could not be made".to_string())
}

/// The private network (N-928): the pick, the VPN files the person imported and the proxy settings, from `nisse-private-network export`. The team name and key
/// are in the wallet, so the wallet part carries them.
fn network(work: &Path, run: &mut dyn Runner) -> Result<(), String> {
    let out = run.run(&argv(&["nisse-private-network", "export"]), None)?;
    if out.status != 0 {
        return Err(if out.stderr.trim().is_empty() { "the private network could not be read".into() } else { out.stderr.trim().to_string() });
    }
    let bundle: Value = serde_json::from_str(out.stdout.trim()).map_err(|_| "the private network could not be read".to_string())?;
    let nothing = bundle["pick"].as_str().unwrap_or("none") == "none" && bundle["files"].as_array().is_none_or(Vec::is_empty) && bundle["proxy"].is_null();
    if nothing {
        return Err("there is no private network to carry".into());
    }
    write(&work.join("network.json"), bundle.to_string().as_bytes())
}

/// The first login (root): the network part is put in place AS the person (their NetworkManager profiles and proxy file), the bundle on standard input. Null when
/// the export had none.
pub fn import_network_as(from: &Path, user: &str, home: &Path, run: &mut dyn Runner) -> Result<Value, String> {
    let Ok(text) = fs::read(from.join("network.json")) else { return Ok(Value::Null) };
    let home_env = format!("HOME={}", home.display());
    let config_env = format!("XDG_CONFIG_HOME={}/.config", home.display());
    let cmd = as_person(user, &["env", &home_env, &config_env, "nisse-private-network", "import"]);
    let out = run.run(&cmd, Some(&text))?;
    if out.status != 0 {
        return Err(format!("the private network could not be put in place: {}", out.stderr.trim().lines().last().unwrap_or("failed")));
    }
    serde_json::from_str(out.stdout.trim()).map_err(|_| "the private network could not be put in place".to_string())
}

fn ssh(s: &Sources, work: &Path) -> Result<(), String> {
    let dir = s.home.join(".ssh");
    if !dir.is_dir() {
        return Err("there is no .ssh folder".into());
    }
    copy_tree(&dir, &work.join("ssh")).map(|_| ())
}

fn gpg(work: &Path, run: &mut dyn Runner) -> Result<(), String> {
    let keys = run.run(&argv(&["gpg", "--export-secret-keys", "--armor"]), None)?;
    if keys.status != 0 || keys.stdout.trim().is_empty() {
        return Err(if keys.stderr.trim().is_empty() { "no secret keys".into() } else { keys.stderr.trim().to_string() });
    }
    write(&work.join("gpg/secret-keys.asc"), keys.stdout.as_bytes())?;
    let trust = run.run(&argv(&["gpg", "--export-ownertrust"]), None)?;
    write(&work.join("gpg/ownertrust.txt"), trust.stdout.as_bytes())
}

fn settings(s: &Sources, work: &Path) -> Result<(), String> {
    let mut n = 0;
    for name in ["backends.toml", "setup-prompt.md"] {
        let from = s.home.join(".config/nisse").join(name);
        if from.is_file() {
            write(&work.join("settings").join(name), &fs::read(&from).map_err(|e| e.to_string())?)?;
            n += 1;
        }
    }
    if n == 0 {
        return Err("no panel or AI settings yet".into());
    }
    Ok(())
}

const CHROMIUM_COPY: &str = "import shutil, sqlite3, sys, os
src, dst = sys.argv[1], sys.argv[2]
os.makedirs(os.path.dirname(dst), exist_ok=True)
if sys.argv[3] == 'db':
    s = sqlite3.connect('file:' + src + '?mode=ro', uri=True)
    d = sqlite3.connect(dst)
    s.backup(d)
    d.close(); s.close()
else:
    shutil.copyfile(src, dst)
";

fn chromium(s: &Sources, work: &Path, run: &mut dyn Runner) -> Result<(), String> {
    let base = s.home.join(".config/chromium");
    if !base.is_dir() {
        return Err("no Chromium profile".into());
    }
    let mut n = 0;
    for (rel, kind) in [
        ("Local State", "file"),
        ("Default/Login Data", "db"),
        ("Default/Network/Cookies", "db"),
        ("Default/Cookies", "db"),
        ("Default/Bookmarks", "file"),
    ] {
        let from = base.join(rel);
        if !from.is_file() {
            continue;
        }
        let to = work.join("chromium").join(rel);
        let out = run.run(
            &argv(&["python3", "-c", CHROMIUM_COPY, &from.to_string_lossy(), &to.to_string_lossy(), kind]),
            None,
        )?;
        if out.status != 0 {
            return Err(format!("could not copy {rel}: {}", out.stderr.trim()));
        }
        n += 1;
    }
    if n == 0 {
        return Err("no Chromium logins or cookies".into());
    }
    Ok(())
}

/// Collects every part into `work`. Returns the manifest (also written as `manifest.json`): the format, the parts
/// gathered and, for each part that could not be, why.
pub fn gather(s: &Sources, work: &Path, run: &mut dyn Runner, wallet: &mut dyn Wallet) -> Result<Value, String> {
    fs::create_dir_all(work).map_err(|e| format!("could not make the work folder: {e}"))?;
    let mut parts = Vec::new();
    let mut skipped = Map::new();
    let results: Vec<(&str, Result<(), String>)> = vec![
        ("choices", choices(work, run)),
        ("settings", settings(s, work)),
        ("apps", apps(s, work, run)),
        ("wallet", wallet_part(work, wallet)),
        ("ssh", ssh(s, work)),
        ("gpg", gpg(work, run)),
        ("chromium", chromium(s, work, run)),
        ("drives", drives(work, run)),
        ("network", network(work, run)),
    ];
    for (name, result) in results {
        match result {
            Ok(()) => parts.push(name),
            Err(why) => {
                skipped.insert(name.into(), json!(why));
            }
        }
    }
    let manifest = json!({ "format": FORMAT, "parts": parts, "skipped": skipped });
    write(&work.join("manifest.json"), manifest.to_string().as_bytes())?;
    Ok(manifest)
}

/// Packs `work` with tar and encrypts it with gpg into `out`; the passphrase goes to gpg on stdin, never a command line.
pub fn seal(work: &Path, out: &Path, passphrase: &str, run: &mut dyn Runner) -> Result<(), String> {
    if passphrase.is_empty() {
        return Err("The passphrase cannot be empty.".into());
    }
    let tarball = work.with_extension("tar");
    let t = run.run(
        &argv(&["tar", "--create", "--file", &tarball.to_string_lossy(), "--directory", &work.to_string_lossy(), "."]),
        None,
    )?;
    if t.status != 0 {
        return Err(format!("could not pack the export: {}", t.stderr.trim()));
    }
    let g = run.run(
        &argv(&[
            "gpg", "--batch", "--yes", "--symmetric", "--cipher-algo", "AES256", "--pinentry-mode", "loopback", "--passphrase-fd",
            "0", "--output", &out.to_string_lossy(), &tarball.to_string_lossy(),
        ]),
        Some(passphrase.as_bytes()),
    );
    let _ = fs::remove_file(&tarball);
    let g = g?;
    if g.status != 0 {
        return Err(format!("could not encrypt the export: {}", g.stderr.trim()));
    }
    Ok(())
}

// ---- import

/// What an import step did: what went in, and what did not, in words.
#[derive(Debug, Default, Clone, PartialEq, serde::Serialize)]
pub struct Report {
    pub installed: Vec<String>,
    pub missing: Vec<String>,
}

/// Checks the passphrase and unpacks `file` into `into` (a root-only tmpfs in real use). A wrong passphrase and a damaged
/// file each say so and unpack nothing; a file from a newer nisse is refused. Returns the manifest.
pub fn open(file: &Path, passphrase: &str, into: &Path, run: &mut dyn Runner) -> Result<Value, String> {
    fs::create_dir_all(into).map_err(|e| format!("could not make the import folder: {e}"))?;
    // decrypted inside the private folder, root's alone (umask 077): never beside it in /run (review of Milestone 2)
    let tarball = into.join(".decrypted.tar");
    let g = run.run(
        &argv(&[
            "sh",
            "-c",
            r#"umask 077 && exec gpg --batch --yes --pinentry-mode loopback --passphrase-fd 0 --decrypt --output "$1" "$2""#,
            "sh",
            &tarball.to_string_lossy(),
            &file.to_string_lossy(),
        ]),
        Some(passphrase.as_bytes()),
    )?;
    if g.status != 0 {
        let _ = fs::remove_file(&tarball);
        let said = g.stderr.to_lowercase();
        if said.contains("bad session key") || (said.contains("decryption failed") && !said.contains("no valid openpgp")) {
            return Err("The passphrase is wrong, so nothing was imported.".into());
        }
        return Err("The file is damaged or is not a nisse export, so nothing was imported.".into());
    }
    // not the archive's owners, modes or folder metadata: its "./" would make the private folder the exporter's, 0755
    let t = run.run(
        &argv(&[
            "sh",
            "-c",
            r#"umask 077 && exec tar --extract --no-same-owner --no-same-permissions --no-overwrite-dir --file "$1" --directory "$2""#,
            "sh",
            &tarball.to_string_lossy(),
            &into.to_string_lossy(),
        ]),
        None,
    );
    let _ = fs::remove_file(&tarball);
    let t = t?;
    if t.status != 0 {
        return Err("The file is damaged or is not a nisse export, so nothing was imported.".into());
    }
    let manifest: Value = fs::read_to_string(into.join("manifest.json"))
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .ok_or("The file is damaged or is not a nisse export, so nothing was imported.")?;
    if manifest["format"].as_u64().unwrap_or(u64::MAX) > FORMAT {
        return Err("The file was made by a newer nisse; update this one first.".into());
    }
    Ok(manifest)
}

/// Installs the exported apps, one at a time so that one that is gone from its source is named and the rest still go in.
pub fn install_apps(from: &Path, run: &mut dyn Runner) -> Result<Report, String> {
    let text = fs::read_to_string(from.join("apps.json")).map_err(|_| "The export has no list of apps.".to_string())?;
    let apps: Value = serde_json::from_str(&text).map_err(|_| "The list of apps is damaged.".to_string())?;
    let mut report = Report::default();
    // a package already here is not asked for again (an export from a computer with no first-boot list names them all)
    let here: std::collections::BTreeSet<String> = match run.run(&argv(&["rpm", "-qa", "--qf", "%{NAME}\n"]), None) {
        Ok(o) if o.status == 0 => o.stdout.lines().map(str::to_string).collect(),
        _ => Default::default(),
    };
    let mut cleaned = false;
    for name in apps["packages"].as_array().into_iter().flatten().filter_map(Value::as_str) {
        if name.starts_with('-') || here.contains(name) {
            continue;
        }
        let tried = match run.run(&argv(&["dnf", "install", "-y", name]), None) {
            // dnf's own cache failed to load (GATE 5, at a first login): drop the files dnf made from the metadata, once,
            // and try again with fresh metadata (--refresh alone keeps a damaged file: tools/vm/faults/dnf-cache-damaged.toml);
            // a package that is gone is not tried again
            Ok(o) if o.status != 0 && !o.stderr.contains("No match for argument") => {
                if !cleaned {
                    let _ = run.run(&argv(&["dnf", "clean", "dbcache"]), None);
                    cleaned = true;
                }
                run.run(&argv(&["dnf", "install", "-y", "--refresh", name]), None)
            }
            other => other,
        };
        match tried {
            Ok(o) if o.status == 0 => report.installed.push(name.to_string()),
            Ok(o) => report.missing.push(format!("{name}: {}", o.stderr.trim().lines().last().unwrap_or("could not be installed"))),
            Err(e) => report.missing.push(format!("{name}: {e}")),
        }
    }
    for app in apps["flatpaks"].as_array().into_iter().flatten() {
        let (Some(id), origin) = (app["id"].as_str(), app["origin"].as_str().unwrap_or("flathub")) else { continue };
        if id.starts_with('-') || origin.starts_with('-') {
            continue;
        }
        match run.run(&argv(&["flatpak", "install", "-y", "--noninteractive", origin, id]), None) {
            Ok(o) if o.status == 0 => report.installed.push(id.to_string()),
            Ok(o) => report.missing.push(format!("{id}: {}", o.stderr.trim().lines().last().unwrap_or("could not be installed"))),
            Err(e) => report.missing.push(format!("{id}: {e}")),
        }
    }
    Ok(report)
}

fn private(path: &Path, mode: u32) -> Result<(), String> {
    use std::os::unix::fs::PermissionsExt;
    fs::set_permissions(path, fs::Permissions::from_mode(mode)).map_err(|e| e.to_string())
}

/// Copies a tree into the home, folders `dir_mode`, files `file_mode`.
fn place_tree(from: &Path, to: &Path, dir_mode: u32, file_mode: u32) -> Result<(), String> {
    fs::create_dir_all(to).map_err(|e| e.to_string())?;
    private(to, dir_mode)?;
    for entry in fs::read_dir(from).map_err(|e| e.to_string())?.filter_map(Result::ok) {
        let kind = entry.file_type().map_err(|e| e.to_string())?;
        let target = to.join(entry.file_name());
        if kind.is_dir() {
            place_tree(&entry.path(), &target, dir_mode, file_mode)?;
        } else if kind.is_file() {
            fs::copy(entry.path(), &target).map_err(|e| e.to_string())?;
            private(&target, file_mode)?;
        }
    }
    Ok(())
}

/// Puts the home parts (SSH keys, the panel and AI settings, Chromium's logins and cookies) in the person's home, readable by
/// them alone. Runs AS the person (`nisse-machine place-home`, fed by `hand_home_as`): root never follows a link in the
/// person's folders (review of Milestone 2, finding 1). The GPG keys and the wallet need the person's own tools and session.
pub fn place_home(from: &Path, home: &Path) -> Result<(), String> {
    let config = home.join(".config");
    if !config.exists() {
        fs::create_dir_all(&config).map_err(|e| e.to_string())?;
        private(&config, 0o700)?;
    }
    if from.join("ssh").is_dir() {
        place_tree(&from.join("ssh"), &home.join(".ssh"), 0o700, 0o600)?;
    }
    if from.join("settings").is_dir() {
        place_tree(&from.join("settings"), &home.join(".config/nisse"), 0o700, 0o600)?;
    }
    if from.join("chromium").is_dir() {
        place_tree(&from.join("chromium"), &home.join(".config/chromium"), 0o700, 0o600)?;
    }
    Ok(())
}

/// The home parts of the unpacked import an import hands to the person.
const HOME_PARTS: [&str; 3] = ["ssh", "settings", "chromium"];

/// The report of an import for the person's notification, in their runtime folder.
pub const REPORT_FILE: &str = "nisse-import.json";

/// The first person account in `getent passwd` text: the lowest uid from 1000 below 60000 with a login shell (the account
/// setup or the installer made). An import belongs to it alone (review of Milestone 2, finding 2).
pub fn first_person(passwd: &str) -> Option<String> {
    passwd
        .lines()
        .filter_map(|line| {
            let f: Vec<&str> = line.split(':').collect();
            let uid: u32 = f.get(2)?.parse().ok()?;
            let shell = f.get(6)?.trim();
            ((1000..60000).contains(&uid) && !shell.ends_with("nologin") && !shell.ends_with("false")).then(|| (uid, f[0].to_string()))
        })
        .min()
        .map(|(_, name)| name)
}

fn as_person(user: &str, rest: &[&str]) -> Vec<String> {
    let mut v = argv(&["runuser", "-u", user, "--"]);
    v.extend(rest.iter().map(|s| s.to_string()));
    v
}

fn ok_or_words(out: Result<nisse_mcp_core::Output, String>, what: &str) -> Result<(), String> {
    match out {
        Ok(o) if o.status == 0 => Ok(()),
        Ok(o) => Err(format!("{what}: {}", o.stderr.trim().lines().last().unwrap_or("failed"))),
        Err(e) => Err(format!("{what}: {e}")),
    }
}

/// Root's side of the home parts (finding 1): packs them from the private folder and hands them, on standard input, to
/// `nisse-machine place-home` running as the person, which puts them in place with private modes.
pub fn hand_home_as(from: &Path, user: &str, uid: u32, home: &Path, run: &mut dyn Runner) -> Result<(), String> {
    let parts: Vec<&str> = HOME_PARTS.iter().copied().filter(|p| from.join(p).is_dir()).collect();
    if parts.is_empty() {
        return Ok(());
    }
    let tar = from.join(".home.tar");
    let mut pack = argv(&["tar", "--create", "--file", &tar.to_string_lossy(), "--directory", &from.to_string_lossy()]);
    pack.extend(parts.iter().map(|p| p.to_string()));
    ok_or_words(run.run(&pack, None), "the keys and settings could not be packed")?;
    let bytes = fs::read(&tar).map_err(|e| format!("the keys and settings could not be read back: {e}"));
    let _ = fs::remove_file(&tar);
    let bytes = bytes?;
    let home_env = format!("HOME={}", home.display());
    let runtime = format!("XDG_RUNTIME_DIR=/run/user/{uid}");
    let cmd = as_person(user, &["env", &home_env, &runtime, "/usr/bin/nisse-machine", "place-home"]);
    ok_or_words(run.run(&cmd, Some(&bytes)), "the keys and settings could not be put in place")
}

/// The GPG keys and their trust into the person's own keyring, by gpg running as them, the keys on standard input.
pub fn import_gpg_as(from: &Path, user: &str, run: &mut dyn Runner) -> Result<(), String> {
    let keys = fs::read(from.join("gpg/secret-keys.asc")).map_err(|_| "The GPG keys part is missing.".to_string())?;
    ok_or_words(run.run(&as_person(user, &["gpg", "--batch", "--import"]), Some(&keys)), "the GPG keys were not imported")?;
    if let Ok(trust) = fs::read(from.join("gpg/ownertrust.txt")) {
        let _ = run.run(&as_person(user, &["gpg", "--batch", "--import-ownertrust"]), Some(&trust));
    }
    Ok(())
}

/// The import's report into the person's runtime folder, written by them (root never follows a link there).
pub fn hand_report_as(report: &str, user: &str, uid: u32, run: &mut dyn Runner) -> Result<(), String> {
    let path = format!("/run/user/{uid}/{REPORT_FILE}");
    let cmd = as_person(user, &["sh", "-c", r#"umask 077 && cat > "$1""#, "sh", &path]);
    ok_or_words(run.run(&cmd, Some(report.as_bytes())), "the report could not be handed over")
}

/// The file setup's import page keeps for the person's first login (`machine.nisse`), and its sealed passphrase.
pub const KEPT_FILE: &str = "machine.nisse";
pub const KEPT_PASSPHRASE: &str = "passphrase.cred";

/// Setup's import page (root, before the person's account exists): keeps the file, already encrypted, in `dir` for the
/// first login and seals its passphrase to this computer with systemd-creds (the TPM too when there is one), the passphrase
/// on standard input. Nothing is unpacked to the disk (ruling 2026-12-09). Both files are root's alone; the folder may be
/// entered but not listed, so the person's autostart can find what waits.
pub fn keep_for_first_login(file: &Path, dir: &Path, passphrase: &str, run: &mut dyn Runner) -> Result<(), String> {
    use std::os::unix::fs::PermissionsExt;
    let private = |p: &Path| fs::set_permissions(p, fs::Permissions::from_mode(0o600)).map_err(|e| e.to_string());
    fs::create_dir_all(dir).map_err(|e| format!("could not make {}: {e}", dir.display()))?;
    fs::set_permissions(dir, fs::Permissions::from_mode(0o711)).map_err(|e| e.to_string())?;
    let kept = dir.join(KEPT_FILE);
    let cred = dir.join(KEPT_PASSPHRASE);
    fs::copy(file, &kept).map_err(|e| format!("The file could not be kept for the first login ({e})."))?;
    private(&kept)?;
    let sealed = run.run(
        &argv(&["systemd-creds", "encrypt", "--name=passphrase", "--with-key=auto", "-", &cred.to_string_lossy()]),
        Some(passphrase.as_bytes()),
    );
    match sealed {
        Ok(o) if o.status == 0 => private(&cred),
        failed => {
            let why = match failed {
                Ok(o) => o.stderr.trim().to_string(),
                Err(e) => e,
            };
            let _ = fs::remove_file(&kept);
            let _ = fs::remove_file(&cred);
            Err(format!("The file could not be kept for the first login ({why})."))
        }
    }
}

/// How many logins an app that failed for a passing reason is tried at (N-517c).
pub const MAX_TRIES: u64 = 5;

/// The apps of `apps` (an apps.json) that `report` lists as failed for a passing reason, in the same shape (N-517c): no
/// network, a mirror down. One gone from its source (dnf's "No match for argument", flatpak's "Nothing matches" or "No remote
/// refs") is not kept.
pub fn retry_list(apps: &Value, report: &Report) -> Value {
    let passing = |name: &str| {
        report.missing.iter().any(|m| {
            m.split_once(':').is_some_and(|(n, why)| {
                n.trim() == name
                    && !["No match for argument", "Nothing matches", "No remote refs"].iter().any(|gone| why.contains(gone))
            })
        })
    };
    let packages: Vec<Value> = apps["packages"].as_array().into_iter().flatten().filter(|p| p.as_str().is_some_and(passing)).cloned().collect();
    let flatpaks: Vec<Value> = apps["flatpaks"].as_array().into_iter().flatten().filter(|f| f["id"].as_str().is_some_and(passing)).cloned().collect();
    serde_json::json!({ "packages": packages, "flatpaks": flatpaks })
}

/// The retry list to keep after the `tries`-th login that tried it, or None when nothing is left or the last try is spent.
pub fn next_retry(mut retry: Value, tries: u64) -> Option<Value> {
    let empty = |key: &str| retry[key].as_array().is_none_or(Vec::is_empty);
    if (empty("packages") && empty("flatpaks")) || tries >= MAX_TRIES {
        return None;
    }
    retry["tries"] = serde_json::json!(tries);
    Some(retry)
}

/// Whether `fill-wallet`'s report says the wallet was locked: the import is then tried again at the next login (another
/// refusal is only reported, so one item that can never go in does not repeat the import at every login).
pub fn wallet_was_locked(report: &Value) -> bool {
    report["missing"].as_array().into_iter().flatten().filter_map(Value::as_str).any(|m| m.contains(" is locked"))
}

/// What `finish` did, in words for the person's notification: everything, or what did not come over.
pub fn import_words(report: &Value) -> String {
    let mut not: Vec<String> = Vec::new();
    match &report["apps"] {
        Value::String(_) => not.push("the apps".into()),
        apps => {
            for m in apps["missing"].as_array().into_iter().flatten().filter_map(Value::as_str) {
                not.push(m.split(':').next().unwrap_or(m).trim().to_string());
            }
        }
    }
    for (key, what) in [("home", "the settings and keys"), ("gpg", "the GPG keys")] {
        if report[key].as_str().is_some_and(|s| s != "done") {
            not.push(what.into());
        }
    }
    if report["drives"].is_string() {
        not.push("the network drives".into());
    } else if let Some(n) = report["drives"]["failed"].as_array().map(Vec::len).filter(|n| *n > 0) {
        not.push(if n == 1 { "1 network drive".into() } else { format!("{n} network drives") });
    }
    if report["network"].is_string() {
        not.push("the private network".into());
    } else if let Some(n) = report["network"]["failed"].as_array().map(Vec::len).filter(|n| *n > 0) {
        not.push(if n == 1 { "1 VPN file".into() } else { format!("{n} VPN files") });
    }
    if report["wallet"]["error"].is_string() {
        not.push("the passwords".into());
    } else if let Some(n) = report["wallet"]["missing"].as_array().map(Vec::len).filter(|n| *n > 0) {
        not.push(if n == 1 { "1 password".into() } else { format!("{n} passwords") });
    }
    if not.is_empty() {
        return "Everything from your other computer is here.".into();
    }
    format!("Not brought over: {}.", not.join(", "))
}

/// The first login (root, inside nisse-import@NAME.service): the wallet part goes into the person's wallet as the person,
/// over their session bus, on standard input (`nisse-machine fill-wallet`). Returns its report.
pub fn fill_wallet_as(from: &Path, user: &str, uid: u32, run: &mut dyn Runner) -> Result<String, String> {
    let part = fs::read(from.join("wallet.json")).map_err(|_| "The passwords part is missing.".to_string())?;
    let bus = format!("DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/{uid}/bus");
    let runtime = format!("XDG_RUNTIME_DIR=/run/user/{uid}");
    let out = run.run(
        &argv(&["runuser", "-u", user, "--", "env", &bus, &runtime, "/usr/bin/nisse-machine", "fill-wallet"]),
        Some(&part),
    )?;
    if out.status != 0 {
        let said = if out.stderr.trim().is_empty() { out.stdout.trim() } else { out.stderr.trim() };
        return Err(format!("The passwords did not go into the wallet ({said})."));
    }
    Ok(out.stdout.trim().to_string())
}

/// Fills the person's wallet from the unsealed wallet part; an item the wallet refuses is named and the rest go in.
pub fn fill_wallet(json_text: &[u8], wallet: &mut dyn Wallet) -> Result<Report, String> {
    let items: Vec<Item> = serde_json::from_slice(json_text).map_err(|_| "The passwords part is damaged.".to_string())?;
    let mut report = Report::default();
    for item in &items {
        match wallet.create(item) {
            Ok(()) => report.installed.push(item.label.clone()),
            Err(e) => report.missing.push(format!("{}: {e}", item.label)),
        }
    }
    Ok(report)
}
