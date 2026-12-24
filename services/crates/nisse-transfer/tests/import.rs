// SPDX-License-Identifier: GPL-2.0-or-later
//! N-517b: importing a machine at setup. `open` checks the passphrase and unpacks; the choices, the apps, the home files and
//! the wallet part each go to their place, and a part that fails says so in words while the rest goes on.

use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;

use nisse_mcp_core::FakeRunner;
use nisse_transfer::{
    fill_wallet, fill_wallet_as, import_drives, import_words, install_apps, keep_for_first_login, next_retry, open, place_home, retry_list, wallet_was_locked,
    Item, Wallet,
};

fn place(test: &str) -> PathBuf {
    let p = std::env::temp_dir().join(format!("nisse-import-{test}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&p);
    fs::create_dir_all(&p).unwrap();
    p
}

#[derive(Default)]
struct Kept(Vec<Item>);
impl Wallet for Kept {
    fn items(&mut self) -> Result<Vec<Item>, String> {
        Ok(self.0.clone())
    }
    fn create(&mut self, item: &Item) -> Result<(), String> {
        if item.label == "refused" {
            return Err("the wallet said no".into());
        }
        self.0.push(item.clone());
        Ok(())
    }
}

#[test]
fn a_wrong_passphrase_or_a_damaged_file_says_so_and_unpacks_nothing() {
    let root = place("open");
    let file = root.join("machine.nisse");
    fs::write(&file, b"x").unwrap();
    let mut f = FakeRunner::default();
    f.answer("sh -c umask 077 && exec gpg", 2, "", "gpg: decryption failed: Bad session key\n");
    let err = open(&file, "wrong", &root.join("into"), &mut f).unwrap_err();
    assert!(err.contains("passphrase"), "{err}");
    assert!(!root.join("into/manifest.json").exists());
    let mut f = FakeRunner::default();
    f.answer("sh -c umask 077 && exec gpg", 2, "", "gpg: no valid OpenPGP data found.\n");
    let err = open(&file, "x", &root.join("into"), &mut f).unwrap_err();
    assert!(err.contains("damaged"), "{err}");
    assert_eq!(f.stdin.iter().flatten().last().unwrap().as_slice(), b"x", "the passphrase goes on stdin");
}

#[test]
fn a_good_file_is_unpacked_and_a_newer_format_refused() {
    let root = place("good");
    let into = root.join("into");
    let file = root.join("machine.nisse");
    fs::write(&file, b"x").unwrap();
    let mut f = FakeRunner::default();
    f.answer("sh -c umask 077 && exec gpg", 0, "", "");
    f.answer("sh -c umask 077 && exec tar", 0, "", "");
    // tar is faked: put what it would have unpacked
    fs::create_dir_all(&into).unwrap();
    fs::write(into.join("manifest.json"), r#"{"format":1,"parts":["apps"],"skipped":{}}"#).unwrap();
    let manifest = open(&file, "right", &into, &mut f).unwrap();
    assert_eq!(manifest["parts"][0], "apps");
    fs::write(into.join("manifest.json"), r#"{"format":99,"parts":[],"skipped":{}}"#).unwrap();
    let err = open(&file, "right", &into, &mut f).unwrap_err();
    assert!(err.contains("newer"), "{err}");
}

#[test]
fn every_app_is_tried_and_one_that_is_gone_is_named() {
    let root = place("apps");
    fs::write(root.join("apps.json"), r#"{"packages":["htop","gone-app","bash"],"flatpaks":[{"id":"org.gimp.GIMP","origin":"flathub"}]}"#).unwrap();
    let mut f = FakeRunner::default();
    // a package already on the new computer is not asked for again (an export from a computer with no first-boot list
    // names every package; seen on an upgraded test disk, 2026-12-09)
    f.answer("rpm -qa", 0, "bash\nkernel\n", "");
    f.answer("dnf install -y htop", 0, "", "");
    f.answer("dnf install -y gone-app", 1, "", "No match for argument: gone-app");
    f.answer("flatpak install", 0, "", "");
    let report = install_apps(&root, &mut f).unwrap();
    assert_eq!(report.installed, ["htop", "org.gimp.GIMP"]);
    assert_eq!(report.missing.len(), 1);
    assert!(report.missing[0].contains("gone-app"), "{:?}", report.missing);
    assert!(f.ran().iter().any(|l| l == "flatpak install -y --noninteractive flathub org.gimp.GIMP"), "{:?}", f.ran());
    assert!(!f.ran().iter().any(|l| l == "dnf install -y bash"), "{:?}", f.ran());
}

#[test]
fn home_files_go_to_their_places_with_private_modes() {
    let root = place("home");
    let from = root.join("unpacked");
    fs::create_dir_all(from.join("ssh")).unwrap();
    fs::write(from.join("ssh/id_ed25519"), "KEY").unwrap();
    fs::create_dir_all(from.join("settings")).unwrap();
    fs::write(from.join("settings/backends.toml"), "x").unwrap();
    fs::create_dir_all(from.join("chromium/Default")).unwrap();
    fs::write(from.join("chromium/Default/Login Data"), "db").unwrap();
    let home = root.join("home");
    fs::create_dir_all(&home).unwrap();
    // run as the person (nisse-machine place-home): their own files, no change of owner, private modes
    place_home(&from, &home).unwrap();
    assert_eq!(fs::read_to_string(home.join(".ssh/id_ed25519")).unwrap(), "KEY");
    assert_eq!(fs::metadata(home.join(".ssh")).unwrap().permissions().mode() & 0o777, 0o700);
    assert_eq!(fs::metadata(home.join(".ssh/id_ed25519")).unwrap().permissions().mode() & 0o777, 0o600);
    assert_eq!(fs::read_to_string(home.join(".config/nisse/backends.toml")).unwrap(), "x");
    assert_eq!(fs::read_to_string(home.join(".config/chromium/Default/Login Data")).unwrap(), "db");
}


fn mode(p: &std::path::Path) -> u32 {
    fs::metadata(p).unwrap().permissions().mode() & 0o777
}

// Setup creates the person's account only when it ends, so its import page needs none: it keeps the file (already encrypted)
// root-only and seals just the passphrase; nothing is unpacked to the disk (ruling 2026-12-09).
#[test]
fn setup_keeps_the_encrypted_file_and_seals_only_its_passphrase() {
    let root = place("keep");
    fs::write(root.join("laptop.nisse"), b"already encrypted").unwrap();
    let dir = root.join("import");
    let mut f = FakeRunner::default();
    f.answer("systemd-creds encrypt", 0, "", "");
    // what systemd-creds leaves: a file anyone may read (seen on the installed disk, 2026-12-09)
    fs::create_dir_all(&dir).unwrap();
    fs::write(dir.join("passphrase.cred"), b"sealed").unwrap();
    fs::set_permissions(dir.join("passphrase.cred"), fs::Permissions::from_mode(0o644)).unwrap();
    keep_for_first_login(&root.join("laptop.nisse"), &dir, "correct horse", &mut f).unwrap();
    // the passphrase goes on standard input, never on a command line
    assert_eq!(
        f.ran(),
        [format!("systemd-creds encrypt --name=passphrase --with-key=auto - {}", dir.join("passphrase.cred").display())]
    );
    assert_eq!(f.stdin[0].as_deref(), Some(&b"correct horse"[..]));
    assert_eq!(fs::read(dir.join("machine.nisse")).unwrap(), b"already encrypted");
    // both root's alone; the folder may be entered but not listed, so the person's autostart can find what waits
    assert_eq!(mode(&dir.join("machine.nisse")), 0o600);
    assert_eq!(mode(&dir.join("passphrase.cred")), 0o600);
    assert_eq!(mode(&dir), 0o711);
}

#[test]
fn a_passphrase_that_cannot_be_sealed_keeps_nothing() {
    let root = place("keep-fail");
    fs::write(root.join("laptop.nisse"), b"already encrypted").unwrap();
    let dir = root.join("import");
    let mut f = FakeRunner::default();
    f.answer("systemd-creds encrypt", 1, "", "no key");
    let e = keep_for_first_login(&root.join("laptop.nisse"), &dir, "correct horse", &mut f).unwrap_err();
    assert!(e.contains("could not be kept"), "{e}");
    assert!(!dir.join("machine.nisse").exists());
}

// At the first login, root unpacks into memory and the wallet part goes into the person's wallet as the person, over their
// session bus, on standard input.
#[test]
fn the_wallet_part_is_filled_as_the_person_over_their_session_bus() {
    let root = place("wallet");
    let part = r#"[{"label":"a","attributes":{"k":"v"},"secret":"czNjcjN0","content_type":"text/plain"},{"label":"refused","attributes":{},"secret":"eA==","content_type":"text/plain"}]"#;
    fs::write(root.join("wallet.json"), part).unwrap();
    let mut f = FakeRunner::default();
    f.answer("runuser", 0, "{\"installed\":[\"a\"],\"missing\":[]}\n", "");
    let said = fill_wallet_as(&root, "ana", 1000, &mut f).unwrap();
    assert!(said.contains("installed"), "{said}");
    assert_eq!(
        f.ran(),
        ["runuser -u ana -- env DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus XDG_RUNTIME_DIR=/run/user/1000 /usr/bin/nisse-machine fill-wallet"]
    );
    assert_eq!(f.stdin[0].as_deref(), Some(part.as_bytes()));
    f.answer("runuser", 1, "", "the wallet is locked");
    assert!(fill_wallet_as(&root, "ana", 1000, &mut f).unwrap_err().contains("the wallet is locked"));
    // and fill-wallet, as the person, puts each item in and names one the wallet refuses
    let mut w = Kept::default();
    let report = fill_wallet(part.as_bytes(), &mut w).unwrap();
    assert_eq!(w.0.len(), 1);
    assert_eq!(w.0[0].secret, b"s3cr3t");
    assert_eq!(report.missing.len(), 1);
    assert!(report.missing[0].contains("refused"));
}

#[test]
fn the_first_login_says_what_came_over_and_what_did_not() {
    use serde_json::json;
    let all = json!({ "apps": { "installed": ["htop"], "missing": [] }, "home": "done", "gpg": "done",
                      "wallet": { "installed": ["a"], "missing": [] } });
    assert_eq!(import_words(&all), "Everything from your other computer is here.");
    let some = json!({ "apps": { "installed": [], "missing": ["gone-app: No match for argument: gone-app"] },
                       "home": "could not give it to the person", "wallet": { "error": "The wallet is locked." } });
    assert_eq!(import_words(&some), "Not brought over: gone-app, the settings and keys, the passwords.");
    let one = json!({ "apps": "The export has no list of apps.", "wallet": { "installed": [], "missing": ["Mail: refused"] } });
    assert_eq!(import_words(&one), "Not brought over: the apps, 1 password.");
}

// The first VM run of the new flow: the import ran 20 seconds after login, the wallet was still locked, every item failed, and
// the kept files were deleted anyway. A locked wallet is tried again at the next login; another refusal is only reported.
#[test]
fn a_locked_wallet_is_tried_again_at_the_next_login() {
    use serde_json::json;
    let locked = json!({ "installed": [], "missing": ["Example Site: secret-error: Collection /org/freedesktop/secrets/collection/kdewallet is locked (2)"] });
    assert!(wallet_was_locked(&locked));
    assert!(!wallet_was_locked(&json!({ "installed": ["a"], "missing": ["b: not text: libsecret's bindings carry text secrets only"] })));
    assert!(!wallet_was_locked(&json!({ "installed": ["a"], "missing": [] })));
}

// GATE 5: at a first login dnf failed to read its own metadata cache (the system was refreshing it at the same moment) and
// the app was lost. A failure that is not "no such package" is tried once more after dnf's generated cache is dropped; a
// gone app is not.
#[test]
fn an_app_that_failed_on_the_cache_is_tried_once_more_with_fresh_metadata() {
    let root = place("apps-retry");
    fs::write(root.join("apps.json"), r#"{"packages":["cowsay","gone-app"],"flatpaks":[]}"#).unwrap();
    let mut f = FakeRunner::default();
    f.answer("rpm -qa", 0, "bash\n", "");
    f.answer(
        "dnf install -y cowsay",
        1,
        "",
        "Failed to load updateinfo cache for repo \"updates\": repopagestore setup failed",
    );
    f.answer("dnf clean dbcache", 0, "", "");
    f.answer("dnf install -y --refresh cowsay", 0, "", "");
    f.answer("dnf install -y gone-app", 1, "", "No match for argument: gone-app");
    let report = install_apps(&root, &mut f).unwrap();
    assert_eq!(report.installed, ["cowsay"]);
    assert_eq!(report.missing.len(), 1);
    // --refresh alone keeps the damaged file dnf made (tools/vm/faults/dnf-cache-damaged.toml): the generated cache goes first
    let ran = f.ran();
    let clean = ran.iter().position(|l| l == "dnf clean dbcache").expect("the generated cache was not dropped");
    let again = ran.iter().position(|l| l == "dnf install -y --refresh cowsay").expect("cowsay was not tried again");
    assert!(clean < again, "{ran:?}");
    assert!(!ran.iter().any(|l| l == "dnf install -y --refresh gone-app"), "{ran:?}");
}

#[test]
fn the_generated_cache_is_dropped_once_however_many_apps_fail() {
    let root = place("apps-once");
    fs::write(root.join("apps.json"), r#"{"packages":["a","b"],"flatpaks":[]}"#).unwrap();
    let mut f = FakeRunner::default();
    f.answer("rpm -qa", 0, "", "");
    f.answer("dnf install -y", 1, "", "Curl error (6): Could not resolve host");
    f.answer("dnf clean dbcache", 0, "", "");
    let report = install_apps(&root, &mut f).unwrap();
    assert_eq!(report.missing.len(), 2);
    assert_eq!(f.ran().iter().filter(|l| *l == "dnf clean dbcache").count(), 1, "{:?}", f.ran());
}

// N-517c: an app that failed for a passing reason (no network at the first login, a mirror down) is kept for the next login;
// one that is gone from the repositories is not.
#[test]
fn apps_that_failed_for_a_passing_reason_are_kept_for_the_next_login() {
    use serde_json::json;
    let apps = json!({ "packages": ["cowsay", "gone-app", "htop"],
                       "flatpaks": [{ "id": "org.gimp.GIMP", "origin": "flathub" }, { "id": "org.gone.App", "origin": "flathub" }] });
    let report = nisse_transfer::Report {
        installed: vec!["htop".into()],
        missing: vec![
            "cowsay: Curl error (6): Could not resolve host: mirrors.fedoraproject.org".into(),
            "gone-app: No match for argument: gone-app".into(),
            "org.gimp.GIMP: Unable to load summary from remote flathub: Could not resolve hostname".into(),
            "org.gone.App: Nothing matches org.gone.App in remote flathub".into(),
        ],
    };
    assert_eq!(
        retry_list(&apps, &report),
        json!({ "packages": ["cowsay"], "flatpaks": [{ "id": "org.gimp.GIMP", "origin": "flathub" }] })
    );
    let all_in = nisse_transfer::Report { installed: vec!["cowsay".into()], missing: vec!["gone-app: No match for argument: gone-app".into()] };
    assert_eq!(retry_list(&apps, &all_in), json!({ "packages": [], "flatpaks": [] }));
}

#[test]
fn the_retry_list_counts_the_logins_and_gives_up_after_five() {
    use serde_json::json;
    let left = json!({ "packages": ["cowsay"], "flatpaks": [] });
    assert_eq!(next_retry(left.clone(), 1).unwrap(), json!({ "packages": ["cowsay"], "flatpaks": [], "tries": 1 }));
    assert_eq!(next_retry(left.clone(), 4).unwrap()["tries"], 4);
    assert!(next_retry(left, 5).is_none(), "the fifth failed login ends it");
    assert!(next_retry(json!({ "packages": [], "flatpaks": [] }), 1).is_none(), "nothing left, nothing kept");
}

// N-929: the drives part is made for the person at the first login (root, inside nisse-import@NAME.service).
#[test]
fn the_drives_part_is_handed_to_nisse_mounts_for_the_person_and_its_answer_comes_back() {
    let root = place("drives-in");
    let from = root.join("unpacked");
    fs::create_dir_all(&from).unwrap();
    fs::write(from.join("drives.json"), r#"[{"name":"photos","kind":"smb","server":"files.lan","share":"Photos"}]"#).unwrap();
    let mut f = FakeRunner::default();
    f.answer("nisse-mounts import --uid 1000 --gid 1000", 0, r#"{"imported":["photos"],"skipped":[],"failed":[]}"#, "");
    let report = import_drives(&from, 1000, 1000, &mut f).unwrap();
    assert_eq!(report["imported"][0], "photos");
    let at = f.ran().iter().position(|c| c.starts_with("nisse-mounts import")).unwrap();
    assert!(String::from_utf8_lossy(f.stdin[at].as_deref().unwrap()).contains("files.lan"), "the part is the command's standard input, never an argument");
    assert!(!f.ran()[at].contains("files.lan"));
}

#[test]
fn a_missing_drives_part_is_not_an_error_and_a_failed_command_is_in_words() {
    let root = place("drives-none");
    let from = root.join("unpacked");
    fs::create_dir_all(&from).unwrap();
    let mut f = FakeRunner::default();
    assert!(import_drives(&from, 1000, 1000, &mut f).unwrap().is_null());
    fs::write(from.join("drives.json"), "[]").unwrap();
    f.answer("nisse-mounts import", 1, "", "nisse-mounts: that is not a list of drives");
    let e = import_drives(&from, 1000, 1000, &mut f).unwrap_err();
    assert!(e.contains("network drives"), "{e}");
}

#[test]
fn the_first_login_words_name_a_drive_that_did_not_come_over() {
    use serde_json::json;
    let ok = json!({ "apps": { "installed": [], "missing": [] }, "drives": { "imported": ["photos"], "skipped": [], "failed": [] } });
    assert_eq!(import_words(&ok), "Everything from your other computer is here.");
    let bad = json!({ "apps": { "installed": [], "missing": [] }, "drives": { "imported": [], "skipped": [], "failed": [{"name": "docs", "why": "x"}] } });
    assert_eq!(import_words(&bad), "Not brought over: 1 network drive.");
    let err = json!({ "apps": { "installed": [], "missing": [] }, "drives": "the network drives could not be made" });
    assert_eq!(import_words(&err), "Not brought over: the network drives.");
}

// N-928: the network part is put in place AS the person (their NetworkManager profiles, their proxy file), the bundle on standard input.
#[test]
fn the_network_part_is_put_in_place_as_the_person_with_the_bundle_on_standard_input() {
    let root = place("network-in");
    let from = root.join("unpacked");
    fs::create_dir_all(&from).unwrap();
    fs::write(from.join("network.json"), r#"{"pick":"vpn","files":[{"name":"office","text":"[Interface]"}]}"#).unwrap();
    let mut f = FakeRunner::default();
    f.answer("runuser -u anna --", 0, r#"{"imported":["office"],"skipped":[],"failed":[]}"#, "");
    let report = nisse_transfer::import_network_as(&from, "anna", std::path::Path::new("/home/anna"), &mut f).unwrap();
    assert_eq!(report["imported"][0], "office");
    let at = f.ran().iter().position(|c| c.contains("nisse-private-network import")).unwrap();
    assert!(String::from_utf8_lossy(f.stdin[at].as_deref().unwrap()).contains("[Interface]"), "the bundle is standard input");
    assert!(f.ran()[at].starts_with("runuser -u anna --") && f.ran()[at].contains("HOME=/home/anna") && f.ran()[at].contains("XDG_CONFIG_HOME=/home/anna/.config"), "{}", f.ran()[at]);
    // no part: nothing to do; a failed command: said in words
    let empty = root.join("none");
    fs::create_dir_all(&empty).unwrap();
    assert!(nisse_transfer::import_network_as(&empty, "anna", std::path::Path::new("/home/anna"), &mut f).unwrap().is_null());
    let mut bad = FakeRunner::default();
    bad.answer("runuser", 1, "", "nisse-private-network: that is not a private network bundle");
    assert!(nisse_transfer::import_network_as(&from, "anna", std::path::Path::new("/home/anna"), &mut bad).unwrap_err().contains("private network"));
}

#[test]
fn the_first_login_words_name_a_private_network_that_did_not_come_over() {
    use serde_json::json;
    let bad = json!({ "apps": { "installed": [], "missing": [] }, "network": { "imported": [], "skipped": [], "failed": [{"name": "office", "why": "x"}] } });
    assert_eq!(import_words(&bad), "Not brought over: 1 VPN file.");
    let err = json!({ "apps": { "installed": [], "missing": [] }, "network": "the private network could not be put in place" });
    assert_eq!(import_words(&err), "Not brought over: the private network.");
}
