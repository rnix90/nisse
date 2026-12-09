// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-machine: export this machine to one encrypted file, and import one (N-517b).
//!
//!   nisse-machine export --out FILE      as the person; the passphrase on stdin. Settings' "Export This Machine".
//!   nisse-machine stage --file FILE      root, at setup; the passphrase on stdin: check it, unpack into RAM, apply the choices
//!   nisse-machine finish --user NAME     root, at the end of setup: the apps, the home files, the GPG keys, and the wallet
//!                                        part sealed for the first login; the unpacked copy is wiped
//!   nisse-machine first-login            in the person's session: start the wallet import if one waits
//!   nisse-machine fill-wallet            inside nisse-import-wallet@NAME.service: the unsealed part into the wallet
//!
//! Every command prints one line of JSON: what was done, and what was not, in words.

use std::io::Read;
use std::path::{Path, PathBuf};
use std::process::ExitCode;

use nisse_mcp_core::{Runner, SystemRunner};
use nisse_transfer::{fill_wallet, gather, install_apps, open, place_home, seal, seal_wallet, SessionWallet, Sources};
use serde_json::json;

const STAGE: &str = "/run/nisse-import";
const SEALED: &str = "/var/lib/nisse/import";
const BASELINE: &str = "/var/lib/nisse/baseline-packages";

fn passphrase() -> Result<String, String> {
    let mut text = String::new();
    std::io::stdin().read_to_string(&mut text).map_err(|e| format!("could not read the passphrase: {e}"))?;
    Ok(text.trim_end_matches(['\r', '\n']).to_string())
}

fn runtime_dir() -> PathBuf {
    std::env::var("XDG_RUNTIME_DIR").map(PathBuf::from).unwrap_or_else(|_| std::env::temp_dir())
}

fn run_ok(run: &mut dyn Runner, argv: &[&str], stdin: Option<&[u8]>) -> Result<String, String> {
    let out = run.run(&argv.iter().map(|s| s.to_string()).collect::<Vec<_>>(), stdin)?;
    if out.status != 0 {
        return Err(format!("{} failed: {}", argv[0], out.stderr.trim()));
    }
    Ok(out.stdout)
}

fn export(out: &Path) -> Result<serde_json::Value, String> {
    let pass = passphrase()?;
    if pass.chars().count() < 8 {
        return Err("Use a passphrase of at least 8 characters.".into());
    }
    let home = PathBuf::from(std::env::var("HOME").unwrap_or_default());
    let work = runtime_dir().join(format!("nisse-export-{}", std::process::id()));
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

fn stage(file: &Path) -> Result<serde_json::Value, String> {
    let pass = passphrase()?;
    let into = Path::new(STAGE);
    let _ = std::fs::remove_dir_all(into);
    std::fs::create_dir_all(into).map_err(|e| e.to_string())?;
    use std::os::unix::fs::PermissionsExt;
    std::fs::set_permissions(into, std::fs::Permissions::from_mode(0o700)).map_err(|e| e.to_string())?;
    let mut run = SystemRunner;
    let manifest = match open(file, &pass, into, &mut run) {
        Ok(m) => m,
        Err(e) => {
            let _ = std::fs::remove_dir_all(into);
            return Err(e);
        }
    };
    let choices = if into.join("choices.json").exists() {
        match run_ok(&mut run, &["nisse-choices", "import", &into.join("choices.json").to_string_lossy()], None) {
            Ok(said) => json!(said.trim()),
            Err(e) => json!(format!("not applied: {e}")),
        }
    } else {
        json!("none in the file")
    };
    Ok(json!({ "manifest": manifest, "choices": choices }))
}

fn finish(user: &str) -> Result<serde_json::Value, String> {
    if user.is_empty() || user.starts_with('-') || user.contains('/') {
        return Err(format!("{user:?} is not an account name."));
    }
    let from = Path::new(STAGE);
    if !from.join("manifest.json").exists() {
        return Err("No import is staged.".into());
    }
    let mut run = SystemRunner;
    let uid: u32 = run_ok(&mut run, &["id", "-u", user], None)?.trim().parse().map_err(|_| "no such account".to_string())?;
    let gid: u32 = run_ok(&mut run, &["id", "-g", user], None)?.trim().parse().map_err(|_| "no such account".to_string())?;
    let home = PathBuf::from(run_ok(&mut run, &["getent", "passwd", user], None)?.trim().split(':').nth(5).unwrap_or("").to_string());
    let mut said = serde_json::Map::new();
    said.insert("apps".into(), match install_apps(from, &mut run) {
        Ok(r) => json!(r),
        Err(e) => json!(e),
    });
    said.insert("home".into(), json!(place_home(from, &home, uid, gid).err().unwrap_or_else(|| "done".into())));
    if from.join("gpg/secret-keys.asc").exists() {
        let keys = from.join("gpg/secret-keys.asc").to_string_lossy().into_owned();
        let r = run_ok(&mut run, &["runuser", "-u", user, "--", "gpg", "--batch", "--import", &keys], None);
        let trust = std::fs::read(from.join("gpg/ownertrust.txt")).unwrap_or_default();
        let _ = run_ok(&mut run, &["runuser", "-u", user, "--", "gpg", "--import-ownertrust"], Some(&trust));
        said.insert("gpg".into(), json!(r.err().unwrap_or_else(|| "done".into())));
    }
    if from.join("wallet.json").exists() {
        let cred = Path::new(SEALED).join(format!("{user}.cred"));
        said.insert("wallet".into(), json!(seal_wallet(from, &cred, &mut run).err().unwrap_or_else(|| "sealed for the first login".into())));
    }
    let _ = std::fs::remove_dir_all(from);
    Ok(serde_json::Value::Object(said))
}

fn first_login() -> Result<serde_json::Value, String> {
    let mut run = SystemRunner;
    let user = run_ok(&mut run, &["id", "-un"], None)?.trim().to_string();
    if !Path::new(SEALED).join(format!("{user}.cred")).exists() {
        return Ok(json!({ "wallet": "nothing waits" }));
    }
    run_ok(&mut run, &["systemctl", "start", &format!("nisse-import-wallet@{user}.service")], None)?;
    let _ = run_ok(
        &mut run,
        &["notify-send", "--app-name=nisse", "Passwords Imported", "The passwords from your other computer are in your wallet now."],
        None,
    );
    Ok(json!({ "wallet": "imported" }))
}

fn fill() -> Result<serde_json::Value, String> {
    let dir = std::env::var("CREDENTIALS_DIRECTORY").map_err(|_| "No sealed passwords were handed over.".to_string())?;
    let text = std::fs::read(Path::new(&dir).join("wallet")).map_err(|e| format!("could not read the passwords: {e}"))?;
    if std::env::var_os("DBUS_SESSION_BUS_ADDRESS").is_none() {
        let mut run = SystemRunner;
        let uid = run_ok(&mut run, &["id", "-u"], None)?.trim().to_string();
        std::env::set_var("DBUS_SESSION_BUS_ADDRESS", format!("unix:path=/run/user/{uid}/bus"));
    }
    let mut run = SystemRunner;
    let report = fill_wallet(&text, &mut SessionWallet { run: &mut run })?;
    Ok(json!(report))
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let result = match args.iter().map(String::as_str).collect::<Vec<_>>().as_slice() {
        ["export", "--out", file] => export(Path::new(file)),
        ["stage", "--file", file] => stage(Path::new(file)),
        ["finish", "--user", user] => finish(user),
        ["first-login"] => first_login(),
        ["fill-wallet"] => fill(),
        _ => {
            eprintln!("usage: nisse-machine export --out FILE | stage --file FILE | finish --user NAME | first-login | fill-wallet");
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
