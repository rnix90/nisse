// SPDX-License-Identifier: GPL-2.0-or-later
//! N-706: nisse's own secrets in the wallet, the ledger of every secret by area, and the masking of a value in output. The
//! programs (secret-tool, busctl, nmcli, gpg, python3) are faked; the folders are real.

use std::fs;
use std::path::PathBuf;

use nisse_mcp_core::{FakeRunner, Output, Runner};
use nisse_secrets::{ledger, lookup, mask, remove, store, valid_name};

const SECRETS: &str = "busctl --user --json=short get-property org.freedesktop.secrets /org/freedesktop/secrets \
                       org.freedesktop.Secret.Service Collections";
const ITEMS: &str = "busctl --user --json=short get-property org.freedesktop.secrets /org/freedesktop/secrets/collection/kdewallet \
                     org.freedesktop.Secret.Collection Items";

fn home(test: &str) -> PathBuf {
    let h = std::env::temp_dir().join(format!("nisse-secrets-{test}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&h);
    fs::create_dir_all(&h).unwrap();
    h
}

fn item(fake: &mut FakeRunner, n: u32, label: &str, attrs: &str) {
    let path = format!("/org/freedesktop/secrets/collection/kdewallet/{n}");
    fake.answer(
        &format!("busctl --user --json=short get-property org.freedesktop.secrets {path} org.freedesktop.Secret.Item Label"),
        0,
        &format!(r#"{{"type":"s","data":"{label}"}}"#),
        "",
    );
    fake.answer(
        &format!("busctl --user --json=short get-property org.freedesktop.secrets {path} org.freedesktop.Secret.Item Attributes"),
        0,
        &format!(r#"{{"type":"a{{ss}}","data":{attrs}}}"#),
        "",
    );
}

#[test]
fn names_are_plain_words() {
    for ok in ["wifi-home", "github-token", "a"] {
        assert!(valid_name(ok).is_ok(), "{ok}");
    }
    for bad in ["", "Has Space", "../x", "UPPER", "-lead", &"a".repeat(41)] {
        assert!(valid_name(bad).is_err(), "{bad:?}");
    }
}

#[test]
fn a_value_goes_to_the_wallet_on_stdin_never_on_the_command_line() {
    let mut fake = FakeRunner::default();
    fake.answer("secret-tool store", 0, "", "");
    store(&mut fake, "github-token", b"ghp_s3cret").unwrap();
    let ran = fake.ran().join("\n");
    assert_eq!(ran, "secret-tool store --label nisse: github-token nisse-secret github-token");
    assert!(!ran.contains("ghp_s3cret"));
    assert_eq!(fake.stdin.iter().flatten().next().unwrap().as_slice(), b"ghp_s3cret");
    assert!(store(&mut FakeRunner::default(), "Bad Name", b"x").is_err());
    assert!(store(&mut fake, "empty", b"").is_err());
}

#[test]
fn a_secret_is_looked_up_and_removed_by_name() {
    let mut fake = FakeRunner::default();
    fake.answer("secret-tool lookup nisse-secret github-token", 0, "ghp_s3cret", "");
    fake.answer("secret-tool lookup nisse-secret nobody", 1, "", "");
    fake.answer("secret-tool clear", 0, "", "");
    assert_eq!(lookup(&mut fake, "github-token").unwrap(), b"ghp_s3cret");
    let err = lookup(&mut fake, "nobody").unwrap_err();
    assert!(err.contains("nobody"), "{err}");
    remove(&mut fake, "github-token").unwrap();
    assert!(remove(&mut fake, "nobody").is_err());
    assert!(fake.ran().contains(&"secret-tool clear nisse-secret github-token".to_string()));
}

#[test]
fn the_ledger_lists_every_area_without_a_value() {
    let h = home("ledger");
    fs::create_dir_all(h.join(".ssh")).unwrap();
    fs::write(h.join(".ssh/id_ed25519"), "-----BEGIN OPENSSH PRIVATE KEY-----\nAAAA\n").unwrap();
    fs::write(h.join(".ssh/id_ed25519.pub"), "ssh-ed25519 AAAA me@x\n").unwrap();
    fs::write(h.join(".ssh/known_hosts"), "host ssh-ed25519 AAAA\n").unwrap();
    // second review of Milestone 2 (M3): a named pipe in the key folder must not hang the listing (reading it blocks for ever)
    #[cfg(unix)]
    assert!(std::process::Command::new("mkfifo").arg(h.join(".ssh/agent-pipe")).status().unwrap().success());
    fs::create_dir_all(h.join(".config/chromium/Default")).unwrap();
    fs::write(h.join(".config/chromium/Default/Login Data"), "sqlite").unwrap();

    let mut fake = FakeRunner::default();
    fake.answer(SECRETS, 0, r#"{"type":"ao","data":["/org/freedesktop/secrets/collection/kdewallet"]}"#, "");
    fake.answer(
        ITEMS,
        0,
        r#"{"type":"ao","data":["/org/freedesktop/secrets/collection/kdewallet/1","/org/freedesktop/secrets/collection/kdewallet/2"]}"#,
        "",
    );
    item(&mut fake, 1, "nisse: github-token", r#"{"nisse-secret":"github-token"}"#);
    item(&mut fake, 2, "Chromium Safe Storage", r#"{"application":"chromium"}"#);
    fake.answer("nmcli -t -f NAME,TYPE connection show", 0, "Home\\:5G:802-11-wireless\nWired connection 1:802-3-ethernet\nCafe:802-11-wireless\n", "");
    fake.answer("nmcli -g 802-11-wireless-security.psk-flags connection show id Home:5G", 0, "1\n", "");
    fake.answer("nmcli -g 802-11-wireless-security.psk-flags connection show id Cafe", 0, "0\n", "");
    fake.answer("gpg --list-secret-keys --with-colons", 0, "sec:u:255:22:ABCD:1:::u:::scESC:::+:::23::0:\nuid:u::::1::X::Ana <ana@example.org>::::::::::0:\n", "");
    fake.answer("python3", 0, "12\n", "");

    let l = ledger(&mut fake, &h);
    assert_eq!(l["nisse"], serde_json::json!(["github-token"]));
    assert_eq!(l["wallet"][0]["label"], "Chromium Safe Storage");
    assert_eq!(l["wallet"].as_array().unwrap().len(), 1, "nisse's own are not listed twice");
    assert_eq!(l["wifi"][0]["name"], "Home:5G");
    assert_eq!(l["wifi"][0]["kept"], "wallet");
    assert_eq!(l["wifi"][1]["kept"], "computer");
    assert_eq!(l["keys"]["ssh"], serde_json::json!(["id_ed25519"]));
    assert_eq!(l["keys"]["gpg"], serde_json::json!(["Ana <ana@example.org>"]));
    assert_eq!(l["browser"]["chromium_logins"], 12);
    let text = l.to_string();
    for value in ["AAAA", "ghp_"] {
        assert!(!text.contains(value), "a value reached the ledger: {text}");
    }
}

#[test]
fn an_area_that_cannot_be_read_says_so_and_the_rest_is_listed() {
    let h = home("partial");
    let mut fake = FakeRunner::default();
    fake.answer(SECRETS, 1, "", "Failed to get property: Connection reset by peer");
    fake.answer("nmcli -t -f NAME,TYPE connection show", 0, "", "");
    fake.answer("gpg", 2, "", "gpg: not found");
    let l = ledger(&mut fake, &h);
    assert!(l["errors"]["wallet"].as_str().unwrap().contains("reset by peer"));
    assert_eq!(l["wifi"], serde_json::json!([]));
    assert_eq!(l["keys"]["ssh"], serde_json::json!([]));
}

#[test]
fn every_copy_of_the_value_is_masked() {
    assert_eq!(mask("token=ghp_s3cret ok ghp_s3cret", b"ghp_s3cret"), "token=[secret] ok [secret]");
    assert_eq!(mask("pw is hunter2\n", b"hunter2\n"), "pw is [secret]\n");
    assert_eq!(mask("nothing here", b""), "nothing here");
}

const START: &str = "busctl --user call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus StartServiceByName su \
                     org.kde.secretservicecompat 0";
const ASLEEP: &str = "secret-tool: The name is not activatable";

/// A wallet service that is not running: nothing answers until it is started, and never when the wallet is switched off.
struct Asleep {
    awake: FakeRunner,
    on: bool,
    started: bool,
    ran: Vec<String>,
}

impl Asleep {
    fn new(on: bool, awake: FakeRunner) -> Self {
        Asleep { awake, on, started: false, ran: Vec::new() }
    }

    fn starts(&self) -> usize {
        self.ran.iter().filter(|l| l.as_str() == START).count()
    }
}

impl Runner for Asleep {
    fn run(&mut self, argv: &[String], stdin: Option<&[u8]>) -> Result<Output, String> {
        let line = argv.join(" ");
        self.ran.push(line.clone());
        if line == START {
            self.started = self.on;
            return Ok(Output { status: 0, stdout: "u 1\n".into(), stderr: String::new() });
        }
        if !self.started && (line.starts_with("secret-tool ") || line.contains("org.freedesktop.secrets")) {
            return Ok(Output { status: 1, stdout: String::new(), stderr: ASLEEP.into() });
        }
        self.awake.run(argv, stdin)
    }
}

// Found on the trial image of 2026-12-25: only a sign-in with the password starts KDE's wallet service, and no D-Bus file starts
// it for the name the Secret Service is asked by. After an automatic or fingerprint sign-in every one of these failed.
#[test]
fn a_wallet_service_that_is_not_running_is_started() {
    let awake = || {
        let mut f = FakeRunner::default();
        f.answer("secret-tool store", 0, "", "");
        f.answer("secret-tool lookup nisse-secret github-token", 0, "ghp_s3cret", "");
        f.answer("secret-tool lookup nisse-secret nobody", 1, "", "");
        f.answer("secret-tool clear", 0, "", "");
        f.answer(SECRETS, 0, r#"{"type":"ao","data":["/org/freedesktop/secrets/collection/kdewallet"]}"#, "");
        f.answer(ITEMS, 0, r#"{"type":"ao","data":["/org/freedesktop/secrets/collection/kdewallet/1"]}"#, "");
        item(&mut f, 1, "nisse: github-token", r#"{"nisse-secret":"github-token"}"#);
        f
    };
    let mut w = Asleep::new(true, awake());
    store(&mut w, "github-token", b"ghp_s3cret").unwrap();
    assert_eq!(w.awake.stdin.last().unwrap().as_deref(), Some(&b"ghp_s3cret"[..]), "the value goes along again");
    assert_eq!(w.starts(), 1);
    let mut w = Asleep::new(true, awake());
    assert_eq!(lookup(&mut w, "github-token").unwrap(), b"ghp_s3cret");
    let mut w = Asleep::new(true, awake());
    remove(&mut w, "github-token").unwrap();
    let mut w = Asleep::new(true, awake());
    let l = ledger(&mut w, &home("asleep"));
    assert_eq!(l["nisse"], serde_json::json!(["github-token"]));
    assert!(l["errors"].get("wallet").is_none(), "{l}");
    // one that answers is not asked to start, and a name it does not have is no reason to
    let mut w = Asleep { started: true, ..Asleep::new(true, awake()) };
    assert!(lookup(&mut w, "nobody").is_err());
    assert_eq!(w.starts(), 0);
}

#[test]
fn a_wallet_that_is_switched_off_is_said_in_plain_words() {
    let mut w = Asleep::new(false, FakeRunner::default());
    let l = ledger(&mut w, &home("off"));
    assert_eq!(l["errors"]["wallet"], "The wallet is switched off.");
    assert_eq!(w.starts(), 1, "asked once, not for every item");
    let said = store(&mut Asleep::new(false, FakeRunner::default()), "github-token", b"x").unwrap_err();
    assert_eq!(said, "The wallet is switched off, so github-token was not saved.");
    let said = lookup(&mut Asleep::new(false, FakeRunner::default()), "github-token").unwrap_err();
    assert_eq!(said, "The wallet is switched off, so github-token could not be read.");
}
