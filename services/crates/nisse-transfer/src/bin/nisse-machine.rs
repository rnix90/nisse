// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-machine: export this machine to one encrypted file, and import one (N-517b).
//!
//!   nisse-machine export --out FILE      as the person; the passphrase on stdin. Settings' "Export This Machine".
//!   nisse-machine stage --file FILE      root, at setup's import page; the passphrase on stdin: check it, apply the choices,
//!                                        keep the file and seal its passphrase for the first login (nothing is unpacked to
//!                                        the disk, and no account is needed: setup makes it only when it ends)
//!   nisse-machine finish --user NAME     root, inside nisse-import@NAME.service at the person's first login: unpack into
//!                                        memory, the apps, the home files, the GPG keys and the wallet (as the person);
//!                                        what was kept is deleted only when that succeeds, so it resumes at the next login
//!   nisse-machine retry-apps --user NAME root, inside nisse-import-apps@NAME.service at a later login: the apps that
//!                                        failed for a passing reason, tried again (N-517c)
//!   nisse-machine first-login            in the person's session (autostart): start their import if one waits, or the
//!                                        apps kept to try again
//!   nisse-machine fill-wallet            as the person: the wallet part on stdin into their wallet
//!   nisse-machine place-home             as the person: the home parts, a tar on stdin, put in place (root never writes
//!                                        in the person's folders)
//!
//! Every command prints one line of JSON: what was done, and what was not, in words.

use std::io::Read;
use std::path::{Path, PathBuf};
use std::process::ExitCode;

use nisse_mcp_core::{Runner, SystemRunner};
use nisse_transfer::{
    fill_wallet, fill_wallet_as, first_person, gather, hand_home_as, hand_report_as, import_drives, import_gpg_as, import_network_as, import_words, install_apps,
    keep_for_first_login, next_retry, open, place_home, retry_list, seal, wallet_was_locked, SessionWallet, Sources, KEPT_FILE,
    KEPT_PASSPHRASE, MAX_TRIES, REPORT_FILE,
};
use serde_json::json;

const STAGE: &str = "/run/nisse-import";
const KEPT: &str = "/var/lib/nisse/import";
const BASELINE: &str = "/var/lib/nisse/baseline-packages";
/// the apps that failed for a passing reason, kept for the next login (N-517c)
const RETRY: &str = "retry-apps.json";

fn stdin_text() -> Result<String, String> {
    let mut text = String::new();
    std::io::stdin().read_to_string(&mut text).map_err(|e| format!("could not read standard input: {e}"))?;
    Ok(text)
}

fn passphrase() -> Result<String, String> {
    Ok(stdin_text()?.trim_end_matches(['\r', '\n']).to_string())
}

/// The person's runtime folder; never a guessable folder in /tmp that another account could make first (review finding 13).
fn runtime_dir() -> Result<PathBuf, String> {
    std::env::var("XDG_RUNTIME_DIR").map(PathBuf::from).map_err(|_| "No runtime folder is set (XDG_RUNTIME_DIR).".to_string())
}

fn run_ok(run: &mut dyn Runner, argv: &[&str], stdin: Option<&[u8]>) -> Result<String, String> {
    let out = run.run(&argv.iter().map(|s| s.to_string()).collect::<Vec<_>>(), stdin)?;
    if out.status != 0 {
        return Err(format!("{} failed: {}", argv[0], out.stderr.trim()));
    }
    Ok(out.stdout)
}

fn notify(run: &mut dyn Runner, title: &str, body: &str) {
    let _ = run_ok(run, &["notify-send", "--app-name=nisse", title, body], None);
}

fn export(out: &Path) -> Result<serde_json::Value, String> {
    let pass = passphrase()?;
    if pass.chars().count() < 8 {
        return Err("Use a passphrase of at least 8 characters.".into());
    }
    let home = PathBuf::from(std::env::var("HOME").unwrap_or_default());
    let work = runtime_dir()?.join(format!("nisse-export-{}", std::process::id()));
    let mut run = SystemRunner;
    let mut wallet_runner = SystemRunner;
    let result = (|| {
        let manifest = gather(
            &Sources { home, baseline: PathBuf::from(BASELINE) },
            &work,
            &mut run,
            &mut SessionWallet { run: &mut wallet_runner },
        )?;
        seal(&work, out, &pass, &mut run)?;
        Ok(manifest)
    })();
    let _ = std::fs::remove_dir_all(&work);
    result
}

/// Unpacks `file` into the root-only folder in memory; a wrong passphrase or a damaged file leaves nothing there.
fn unpack(file: &Path, pass: &str, run: &mut dyn Runner) -> Result<serde_json::Value, String> {
    let into = Path::new(STAGE);
    let _ = std::fs::remove_dir_all(into);
    std::fs::create_dir_all(into).map_err(|e| e.to_string())?;
    use std::os::unix::fs::PermissionsExt;
    std::fs::set_permissions(into, std::fs::Permissions::from_mode(0o700)).map_err(|e| e.to_string())?;
    match open(file, pass, into, run) {
        Ok(m) => Ok(json!(m)),
        Err(e) => {
            let _ = std::fs::remove_dir_all(into);
            Err(e)
        }
    }
}

fn stage(file: &Path) -> Result<serde_json::Value, String> {
    let pass = passphrase()?;
    let mut run = SystemRunner;
    let manifest = unpack(file, &pass, &mut run)?;
    let into = Path::new(STAGE);
    let choices = if into.join("choices.json").exists() {
        match run_ok(&mut run, &["nisse-choices", "import", &into.join("choices.json").to_string_lossy()], None) {
            Ok(said) => json!(said.trim()),
            Err(e) => json!(format!("not applied: {e}")),
        }
    } else {
        json!("none in the file")
    };
    let _ = std::fs::remove_dir_all(into);
    keep_for_first_login(file, Path::new(KEPT), &pass, &mut run)?;
    Ok(json!({ "manifest": manifest, "choices": choices, "rest": "at the first login" }))
}

/// The account an import may go to (review of Milestone 2, finding 2): the first person account, and nobody else.
fn account(user: &str, run: &mut dyn Runner) -> Result<(u32, u32, PathBuf), String> {
    if user.is_empty() || user.starts_with('-') || user.contains('/') {
        return Err(format!("{user:?} is not an account name."));
    }
    let passwd = run_ok(run, &["getent", "passwd"], None)?;
    match first_person(&passwd) {
        Some(first) if first == user => {}
        Some(first) => return Err(format!("This import belongs to {first}, the first account on this computer.")),
        None => return Err("There is no person account on this computer yet.".into()),
    }
    let uid: u32 = run_ok(run, &["id", "-u", user], None)?.trim().parse().map_err(|_| "no such account".to_string())?;
    let gid: u32 = run_ok(run, &["id", "-g", user], None)?.trim().parse().map_err(|_| "no such account".to_string())?;
    let home = PathBuf::from(run_ok(run, &["getent", "passwd", user], None)?.trim().split(':').nth(5).unwrap_or("").to_string());
    Ok((uid, gid, home))
}

/// Keeps the apps that failed for a passing reason for the next login (N-517c), or removes the list when none is left or
/// the last try is spent. Returns whether a list is kept.
fn keep_retry(list: serde_json::Value, tries: u64) -> bool {
    let path = Path::new(KEPT).join(RETRY);
    match next_retry(list, tries) {
        Some(retry) => {
            // written whole or not at all: a power cut must not leave a list that can never be read
            use std::io::Write;
            use std::os::unix::fs::OpenOptionsExt;
            let next = path.with_extension("json.new");
            let written = std::fs::OpenOptions::new()
                .write(true)
                .create(true)
                .truncate(true)
                .mode(0o600)
                .open(&next)
                .and_then(|mut f| f.write_all(retry.to_string().as_bytes()).and_then(|_| f.sync_all()));
            written.is_ok() && std::fs::rename(&next, &path).is_ok()
        }
        None => {
            let _ = std::fs::remove_file(&path);
            false
        }
    }
}

fn finish(user: &str) -> Result<serde_json::Value, String> {
    let kept = Path::new(KEPT).join(KEPT_FILE);
    if !kept.exists() {
        return Err("No import waits.".into());
    }
    let mut run = SystemRunner;
    let (uid, gid, home) = account(user, &mut run)?;
    // the sealed passphrase, unsealed by systemd into this service's own memory-backed folder; by hand, on standard input
    let pass = match std::env::var("CREDENTIALS_DIRECTORY") {
        Ok(dir) => std::fs::read_to_string(Path::new(&dir).join("passphrase"))
            .map_err(|e| format!("could not read the sealed passphrase: {e}"))?
            .trim_end_matches(['\r', '\n'])
            .to_string(),
        Err(_) => passphrase()?,
    };
    unpack(&kept, &pass, &mut run)?;
    let from = Path::new(STAGE);
    let mut said = serde_json::Map::new();
    // the person's own things first, each by a process running as them (review finding 1), and then out of memory before
    // the long app installs (review finding 3)
    said.insert("home".into(), json!(hand_home_as(from, user, uid, &home, &mut run).err().unwrap_or_else(|| "done".into())));
    if from.join("gpg/secret-keys.asc").exists() {
        said.insert("gpg".into(), json!(import_gpg_as(from, user, &mut run).err().unwrap_or_else(|| "done".into())));
    }
    // the network drives are root's to make (their mount files and credentials are root's), for this person
    if from.join("drives.json").exists() {
        said.insert("drives".into(), import_drives(from, uid, gid, &mut run).unwrap_or_else(|e| json!(e)));
    }
    // the private network is the person's own (their NetworkManager profiles and proxy file): put in place as them
    if from.join("network.json").exists() {
        said.insert("network".into(), import_network_as(from, user, &home, &mut run).unwrap_or_else(|e| json!(e)));
    }
    // this runs from the person's own session; a wallet still locked (seen at the first VM run) is tried again next login
    let mut done = true;
    if from.join("wallet.json").exists() {
        let wallet = match fill_wallet_as(from, user, uid, &mut run) {
            Ok(report) => serde_json::from_str(&report).unwrap_or_else(|_| json!(report)),
            Err(e) => json!({ "error": e }),
        };
        done = !wallet["error"].is_string() && !wallet_was_locked(&wallet);
        said.insert("wallet".into(), wallet);
    }
    for secret in ["ssh", "gpg", "chromium", "settings"] {
        let _ = std::fs::remove_dir_all(from.join(secret));
    }
    let _ = std::fs::remove_file(from.join("wallet.json"));
    let _ = std::fs::remove_file(from.join("drives.json"));
    let _ = std::fs::remove_file(from.join("network.json"));
    let apps_list: serde_json::Value =
        std::fs::read_to_string(from.join("apps.json")).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default();
    let mut retry = false;
    said.insert("apps".into(), match install_apps(from, &mut run) {
        Ok(r) => {
            retry = keep_retry(retry_list(&apps_list, &r), 1);
            json!(r)
        }
        Err(e) => json!(e),
    });
    let _ = std::fs::remove_dir_all(from);
    if done {
        let _ = std::fs::remove_file(&kept);
        let _ = std::fs::remove_file(Path::new(KEPT).join(KEPT_PASSPHRASE));
    }
    // the file is kept when the wallet must be tried again; a short list when only some apps must be
    said.insert("kept".into(), json!(if done && !retry { "deleted" } else { "kept for the next login" }));
    let report = serde_json::Value::Object(said);
    let _ = hand_report_as(&report.to_string(), user, uid, &mut run);
    Ok(report)
}

/// A later login (N-517c), inside nisse-import-apps@NAME.service (no sealed passphrase is needed or left by then): the apps
/// that failed for a passing reason, tried again until they install, are gone from their source, or the last of MAX_TRIES
/// logins is spent.
fn retry_apps(user: &str) -> Result<serde_json::Value, String> {
    let mut run = SystemRunner;
    let (uid, _gid, _) = account(user, &mut run)?;
    let path = Path::new(KEPT).join(RETRY);
    let list: serde_json::Value = match std::fs::read_to_string(&path).ok().and_then(|t| serde_json::from_str(&t).ok()) {
        Some(list) => list,
        None => {
            // dropped once, so a damaged list does not fail every login
            let _ = std::fs::remove_file(&path);
            return Err("The list of apps to try again was damaged, so it was dropped.".into());
        }
    };
    let tries = list["tries"].as_u64().unwrap_or(1) + 1;
    let into = Path::new(STAGE);
    let _ = std::fs::remove_dir_all(into);
    std::fs::create_dir_all(into).map_err(|e| e.to_string())?;
    std::fs::write(into.join("apps.json"), list.to_string()).map_err(|e| e.to_string())?;
    let result = install_apps(into, &mut run);
    let _ = std::fs::remove_dir_all(into);
    let report = result?;
    let left = retry_list(&list, &report);
    let more = keep_retry(left.clone(), tries);
    let mut said = serde_json::Map::new();
    said.insert("apps".into(), json!(report));
    if !more && tries >= MAX_TRIES && left != json!({ "packages": [], "flatpaks": [] }) {
        said.insert("gave_up".into(), left);
    }
    said.insert("kept".into(), json!(if more { "kept for the next login" } else { "deleted" }));
    let report = serde_json::Value::Object(said);
    let _ = hand_report_as(&report.to_string(), user, uid, &mut run);
    Ok(report)
}

/// As the person, fed by root's `hand_home_as` (review finding 1): the home parts, a tar on standard input, unpacked in
/// the person's own runtime folder and put in place with private modes. Root never touches the person's folders.
fn place_home_here() -> Result<serde_json::Value, String> {
    let mut bytes = Vec::new();
    std::io::stdin().read_to_end(&mut bytes).map_err(|e| format!("could not read the keys and settings: {e}"))?;
    let home = PathBuf::from(std::env::var("HOME").map_err(|_| "No home folder is set.".to_string())?);
    let work = runtime_dir()?.join(format!("nisse-place-{}", std::process::id()));
    let result = (|| {
        use std::os::unix::fs::DirBuilderExt;
        std::fs::DirBuilder::new().recursive(true).mode(0o700).create(work.join("parts")).map_err(|e| e.to_string())?;
        let tar = work.join("home.tar");
        std::fs::write(&tar, &bytes).map_err(|e| e.to_string())?;
        let mut run = SystemRunner;
        run_ok(
            &mut run,
            &[
                "sh",
                "-c",
                r#"umask 077 && exec tar --extract --no-same-owner --no-same-permissions --file "$1" --directory "$2""#,
                "sh",
                &tar.to_string_lossy(),
                &work.join("parts").to_string_lossy(),
            ],
            None,
        )?;
        place_home(&work.join("parts"), &home)
    })();
    let _ = std::fs::remove_dir_all(&work);
    result.map(|_| json!({ "home": "done" }))
}

fn first_login() -> Result<serde_json::Value, String> {
    if !Path::new(KEPT).join(KEPT_FILE).exists() && !Path::new(KEPT).join(RETRY).exists() {
        return Ok(json!({ "import": "nothing waits" }));
    }
    let mut run = SystemRunner;
    let user = run_ok(&mut run, &["id", "-un"], None)?.trim().to_string();
    // the import is the first person's alone (review finding 2): any other account starts nothing
    if first_person(&run_ok(&mut run, &["getent", "passwd"], None)?).as_deref() != Some(user.as_str()) {
        return Ok(json!({ "import": "not this account's" }));
    }
    notify(&mut run, "Import Started", "Its apps, keys, settings and passwords are coming in. This can take a while.");
    // the person's own instance only (the polkit rule); it ends when the import does. Once the file is in, only the apps
    // kept to try again are left (N-517c): their own unit, as the sealed passphrase is gone by then
    let unit = if Path::new(KEPT).join(KEPT_FILE).exists() { "nisse-import" } else { "nisse-import-apps" };
    let started = run_ok(&mut run, &["systemctl", "start", &format!("{unit}@{user}.service")], None);
    let path = runtime_dir()?.join(REPORT_FILE);
    let report: serde_json::Value = std::fs::read_to_string(&path).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default();
    let _ = std::fs::remove_file(&path);
    match started {
        Ok(_) if report["kept"] == "deleted" && report["gave_up"].is_object() => {
            let words = format!("{} It stopped trying after {MAX_TRIES} logins.", import_words(&report));
            notify(&mut run, "Import Finished", &words);
            Ok(report)
        }
        Ok(_) if report["kept"] == "deleted" => {
            notify(&mut run, "Import Finished", &import_words(&report));
            Ok(report)
        }
        Ok(_) if report.is_object() => {
            let words = format!("{} It will try again at your next login.", import_words(&report));
            notify(&mut run, "Import Not Finished", &words);
            Ok(report)
        }
        result => {
            notify(&mut run, "Import Not Finished", "It will try again at your next login.");
            Err(result.err().unwrap_or_else(|| "the import left no report".into()))
        }
    }
}

fn fill() -> Result<serde_json::Value, String> {
    let text = stdin_text()?;
    if std::env::var_os("DBUS_SESSION_BUS_ADDRESS").is_none() {
        let mut run = SystemRunner;
        let uid = run_ok(&mut run, &["id", "-u"], None)?.trim().to_string();
        std::env::set_var("DBUS_SESSION_BUS_ADDRESS", format!("unix:path=/run/user/{uid}/bus"));
    }
    let mut run = SystemRunner;
    let report = fill_wallet(text.as_bytes(), &mut SessionWallet { run: &mut run })?;
    Ok(json!(report))
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let result = match args.iter().map(String::as_str).collect::<Vec<_>>().as_slice() {
        ["export", "--out", file] => export(Path::new(file)),
        ["stage", "--file", file] => stage(Path::new(file)),
        ["finish", "--user", user] => finish(user),
        ["retry-apps", "--user", user] => retry_apps(user),
        ["place-home"] => place_home_here(),
        ["first-login"] => first_login(),
        ["fill-wallet"] => fill(),
        _ => {
            eprintln!(
                "usage: nisse-machine export --out FILE | stage --file FILE | finish --user NAME | retry-apps --user NAME | first-login | fill-wallet | place-home"
            );
            return ExitCode::from(2);
        }
    };
    match result {
        Ok(v) => {
            println!("{v}");
            ExitCode::SUCCESS
        }
        Err(e) => {
            println!("{}", json!({ "error": e }));
            ExitCode::from(1)
        }
    }
}
