// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse's secrets ledger (N-706; Bert, 2026-12-09: one ledger of every secret, usable by the automation and exported for a
//! new install). nisse's own secrets are items in the person's wallet (the Secret Service, KDE's `ksecretd`) with the attribute
//! `nisse-secret=NAME`, written and read with `secret-tool`, the value always on stdin. The ledger lists every secret by
//! area (nisse's own, other programs' wallet items, Wi-Fi, SSH and GPG keys, browser logins as a count) and never a value:
//! wallet items are listed through the Secret Service's properties, which carry no secret.
//!
//! There is no command that prints a value: `lookup` is for nisse's own code (the screen tools, `run_with_secret`), so the
//! AI's shell has no route to a value but `secret-tool lookup`, which the guard holds (N-616a).

use std::fs;
use std::path::Path;

use nisse_mcp_core::{Output, Runner};
use serde_json::{json, Map, Value};

/// The wallet attribute that marks nisse's own secrets; its value is the name.
pub const ATTRIBUTE: &str = "nisse-secret";
/// What a masked value reads as.
pub const MASK: &str = "[secret]";
const MAX_VALUE: usize = 64 * 1024;

fn argv(items: &[&str]) -> Vec<String> {
    items.iter().map(|s| s.to_string()).collect()
}

/// A secret's name: 1 to 40 of a-z, 0-9 and '-', not starting with '-' (as the saved passwords were, N-621).
pub fn valid_name(name: &str) -> Result<(), String> {
    let ok = !name.is_empty()
        && name.len() <= 40
        && !name.starts_with('-')
        && name.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-');
    if ok {
        Ok(())
    } else {
        Err(format!("{name:?} is not a secret name: use up to 40 lowercase letters, digits and dashes."))
    }
}

/// What [`ask`] says when nobody answers for the wallet, even after its service was started.
pub const OFF: &str = "The wallet is switched off";

/// Runs a command that asks the Secret Service. KDE's wallet service answers for it but is started only by a sign-in with the
/// password, and no D-Bus file starts it for the Secret Service's own name: after an automatic or a fingerprint sign-in nobody
/// answers. So it is started by the name it does have a file for, and the command runs again. It ends by itself when the
/// person's wallet is switched off; the error is then [`OFF`].
pub fn ask(run: &mut dyn Runner, command: &[String], stdin: Option<&[u8]>) -> Result<Output, String> {
    let asleep = |out: &Output| out.status != 0 && out.stderr.contains("not activatable");
    let mut out = run.run(command, stdin)?;
    if !asleep(&out) {
        return Ok(out);
    }
    let start = [
        "busctl", "--user", "call", "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "StartServiceByName", "su", "org.kde.secretservicecompat", "0",
    ];
    run.run(&argv(&start), None)?;
    // it takes its names one after the other, so the Secret Service's may come a moment later
    for _ in 0..5 {
        out = run.run(command, stdin)?;
        if !asleep(&out) {
            return Ok(out);
        }
        std::thread::sleep(std::time::Duration::from_millis(200));
    }
    Err(OFF.into())
}

/// Saves `value` under `name` in the wallet (replacing one of that name).
pub fn store(run: &mut dyn Runner, name: &str, value: &[u8]) -> Result<(), String> {
    valid_name(name)?;
    if value.is_empty() {
        return Err("A secret cannot be empty.".into());
    }
    if value.len() > MAX_VALUE {
        return Err("That secret is too long.".into());
    }
    let label = format!("nisse: {name}");
    let out = ask(run, &argv(&["secret-tool", "store", "--label", &label, ATTRIBUTE, name]), Some(value))
        .map_err(|e| if e == OFF { format!("{OFF}, so {name} was not saved.") } else { e })?;
    if out.status == 0 {
        Ok(())
    } else {
        Err(format!("The wallet did not take the secret {name} ({}).", out.stderr.trim()))
    }
}

/// The value of nisse's secret `name`. For nisse's own code only: never hand it to the model.
pub fn lookup(run: &mut dyn Runner, name: &str) -> Result<Vec<u8>, String> {
    valid_name(name)?;
    let out = ask(run, &argv(&["secret-tool", "lookup", ATTRIBUTE, name]), None)
        .map_err(|e| if e == OFF { format!("{OFF}, so {name} could not be read.") } else { e })?;
    if out.status == 0 && !out.stdout.is_empty() {
        Ok(out.stdout.into_bytes())
    } else {
        Err(format!("There is no secret called {name}."))
    }
}

/// Deletes nisse's secret `name` from the wallet.
pub fn remove(run: &mut dyn Runner, name: &str) -> Result<(), String> {
    lookup(run, name)?;
    let out = run.run(&argv(&["secret-tool", "clear", ATTRIBUTE, name]), None)?;
    if out.status == 0 {
        Ok(())
    } else {
        Err(format!("The wallet did not remove {name} ({}).", out.stderr.trim()))
    }
}

/// `text` with every copy of `value` replaced by [`MASK`] (a value read from a terminal may end in a newline; it is masked
/// without it).
pub fn mask(text: &str, value: &[u8]) -> String {
    let value = String::from_utf8_lossy(value);
    let value = value.trim_end_matches(['\r', '\n']);
    if value.is_empty() {
        text.to_string()
    } else {
        text.replace(value, MASK)
    }
}

// ---- the ledger

/// A Secret Service property, through busctl's JSON: `{"type": ..., "data": ...}`.
fn property(run: &mut dyn Runner, path: &str, interface: &str, name: &str) -> Result<Value, String> {
    let out = ask(
        run,
        &argv(&["busctl", "--user", "--json=short", "get-property", "org.freedesktop.secrets", path, interface, name]),
        None,
    )
    .map_err(|e| if e == OFF { format!("{OFF}.") } else { e })?;
    if out.status != 0 {
        return Err(out.stderr.trim().to_string());
    }
    let v: Value = serde_json::from_str(out.stdout.trim()).map_err(|e| format!("busctl's answer was not JSON: {e}"))?;
    Ok(v.get("data").cloned().unwrap_or(Value::Null))
}

fn paths(v: &Value) -> Vec<String> {
    v.as_array().map(|a| a.iter().filter_map(|p| p.as_str().map(String::from)).collect()).unwrap_or_default()
}

/// nisse's own names and every other wallet item's label (and application, when it says).
fn wallet(run: &mut dyn Runner) -> Result<(Vec<String>, Vec<Value>), String> {
    let mut own = Vec::new();
    let mut others = Vec::new();
    let collections = paths(&property(run, "/org/freedesktop/secrets", "org.freedesktop.Secret.Service", "Collections")?);
    for collection in collections {
        let items = paths(&property(run, &collection, "org.freedesktop.Secret.Collection", "Items")?);
        for item in items {
            let attrs = property(run, &item, "org.freedesktop.Secret.Item", "Attributes").unwrap_or(Value::Null);
            if let Some(name) = attrs.get(ATTRIBUTE).and_then(Value::as_str) {
                own.push(name.to_string());
                continue;
            }
            let label = property(run, &item, "org.freedesktop.Secret.Item", "Label").unwrap_or(Value::Null);
            let mut entry = json!({ "label": label.as_str().unwrap_or("") });
            if let Some(app) = attrs.get("application").and_then(Value::as_str) {
                entry["application"] = json!(app);
            }
            others.push(entry);
        }
    }
    own.sort();
    own.dedup();
    Ok((own, others))
}

/// nmcli's terse fields: split on ':', where a ':' inside a field is written "\:".
fn terse(line: &str) -> Vec<String> {
    let mut fields = vec![String::new()];
    let mut chars = line.chars().peekable();
    while let Some(c) = chars.next() {
        match c {
            '\\' if chars.peek().is_some() => fields.last_mut().unwrap().push(chars.next().unwrap()),
            ':' => fields.push(String::new()),
            c => fields.last_mut().unwrap().push(c),
        }
    }
    fields
}

/// Each Wi-Fi connection and where its password is kept: the computer (NetworkManager's own root-only file, flags 0), the
/// wallet (plasma-nm's agent, flags 1) or not saved (asked each time, flags 2).
fn wifi(run: &mut dyn Runner) -> Result<Vec<Value>, String> {
    let out = run.run(&argv(&["nmcli", "-t", "-f", "NAME,TYPE", "connection", "show"]), None)?;
    if out.status != 0 {
        return Err(out.stderr.trim().to_string());
    }
    let mut list = Vec::new();
    for line in out.stdout.lines() {
        let f = terse(line);
        if f.len() != 2 || f[1] != "802-11-wireless" {
            continue;
        }
        let flags = run
            .run(&argv(&["nmcli", "-g", "802-11-wireless-security.psk-flags", "connection", "show", "id", &f[0]]), None)
            .map(|o| o.stdout.trim().chars().take_while(char::is_ascii_digit).collect::<String>())
            .unwrap_or_default();
        let kept = match flags.as_str() {
            "0" => "computer",
            "1" => "wallet",
            "2" => "not saved",
            _ => "unknown",
        };
        list.push(json!({ "name": f[0], "kept": kept }));
    }
    Ok(list)
}

/// The SSH private keys in ~/.ssh (by file name; a file counts when its first line says PRIVATE KEY).
fn ssh_keys(home: &Path) -> Vec<String> {
    let mut keys: Vec<String> = fs::read_dir(home.join(".ssh"))
        .map(|dir| {
            dir.filter_map(Result::ok)
                .filter(|e| {
                    // only a regular file, and only its first 80 bytes: a named pipe would block the read for ever
                    use std::io::Read;
                    if !fs::metadata(e.path()).map(|m| m.is_file()).unwrap_or(false) {
                        return false;
                    }
                    let mut head = Vec::new();
                    fs::File::open(e.path())
                        .and_then(|f| f.take(80).read_to_end(&mut head))
                        .map(|_| String::from_utf8_lossy(&head).contains("PRIVATE KEY"))
                        .unwrap_or(false)
                })
                .filter_map(|e| e.file_name().to_str().map(String::from))
                .collect()
        })
        .unwrap_or_default();
    keys.sort();
    keys
}

/// The user ids of the GPG secret keys.
fn gpg_keys(run: &mut dyn Runner) -> Result<Vec<String>, String> {
    let out = run.run(&argv(&["gpg", "--list-secret-keys", "--with-colons"]), None)?;
    if out.status != 0 {
        return Err(out.stderr.trim().to_string());
    }
    Ok(out.stdout.lines().filter(|l| l.starts_with("uid:")).filter_map(|l| l.split(':').nth(9)).map(String::from).collect())
}

const CHROMIUM_COUNT: &str = "import os, shutil, sqlite3, sys, tempfile
n = 0
for p in sys.argv[1:]:
    with tempfile.TemporaryDirectory() as d:
        c = os.path.join(d, 'logins')
        shutil.copy(p, c)
        try:
            n += sqlite3.connect(c).execute('SELECT COUNT(*) FROM logins WHERE blacklisted_by_user = 0').fetchone()[0]
        except Exception:
            pass
print(n)
";

/// How many logins Chromium keeps (its Default profile and the numbered ones); a copy is counted, Chromium may hold the file.
fn chromium_logins(run: &mut dyn Runner, home: &Path) -> Result<u64, String> {
    let base = home.join(".config/chromium");
    let mut files: Vec<String> = fs::read_dir(&base)
        .map(|dir| {
            dir.filter_map(Result::ok)
                .filter(|e| {
                    let n = e.file_name();
                    let n = n.to_string_lossy();
                    n == "Default" || n.starts_with("Profile ")
                })
                .map(|e| e.path().join("Login Data"))
                .filter(|p| p.exists())
                .map(|p| p.to_string_lossy().into_owned())
                .collect()
        })
        .unwrap_or_default();
    if files.is_empty() {
        return Ok(0);
    }
    files.sort();
    let mut args = argv(&["python3", "-c", CHROMIUM_COUNT]);
    args.extend(files);
    let out = run.run(&args, None)?;
    out.stdout.trim().parse().map_err(|_| format!("could not count Chromium's logins: {}", out.stderr.trim()))
}

/// Every secret this computer keeps, by area, without a value: `nisse` (names), `wallet` (other items' labels), `wifi`
/// (name and where it is kept), `keys` (`ssh` file names, `gpg` user ids), `browser` (`chromium_logins`, a count) and
/// `errors` (an area that could not be read, in words; the rest is still listed).
pub fn ledger(run: &mut dyn Runner, home: &Path) -> Value {
    let mut errors = Map::new();
    let (own, others) = wallet(run).unwrap_or_else(|e| {
        errors.insert("wallet".into(), json!(e));
        (Vec::new(), Vec::new())
    });
    let wifi = wifi(run).unwrap_or_else(|e| {
        errors.insert("wifi".into(), json!(e));
        Vec::new()
    });
    let gpg = gpg_keys(run).unwrap_or_else(|e| {
        errors.insert("gpg".into(), json!(e));
        Vec::new()
    });
    let logins = chromium_logins(run, home).unwrap_or_else(|e| {
        errors.insert("browser".into(), json!(e));
        0
    });
    json!({
        "nisse": own,
        "wallet": others,
        "wifi": wifi,
        "keys": { "ssh": ssh_keys(home), "gpg": gpg },
        "browser": { "chromium_logins": logins },
        "errors": errors,
    })
}
