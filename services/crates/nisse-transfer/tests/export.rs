// SPDX-License-Identifier: GPL-2.0-or-later
//! N-517b: exporting a machine. The parts are gathered in a work folder (the person's tmpfs in real use), packed with tar and
//! encrypted with gpg, the passphrase on stdin. The programs are faked; the folders are real.

use std::fs;
use std::path::{Path, PathBuf};

use nisse_mcp_core::FakeRunner;
use nisse_transfer::{gather, seal, Item, Sources, Wallet};

struct FakeWallet(Vec<Item>);
impl Wallet for FakeWallet {
    fn items(&mut self) -> Result<Vec<Item>, String> {
        Ok(self.0.clone())
    }
    fn create(&mut self, _item: &Item) -> Result<(), String> {
        Ok(())
    }
}

fn place(test: &str) -> PathBuf {
    let p = std::env::temp_dir().join(format!("nisse-transfer-{test}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&p);
    fs::create_dir_all(&p).unwrap();
    p
}

fn home(root: &Path) -> PathBuf {
    let h = root.join("home");
    fs::create_dir_all(h.join(".ssh")).unwrap();
    fs::write(h.join(".ssh/id_ed25519"), "-----BEGIN OPENSSH PRIVATE KEY-----\nAAAA\n").unwrap();
    fs::write(h.join(".ssh/config"), "Host x\n").unwrap();
    fs::create_dir_all(h.join(".config/nisse")).unwrap();
    fs::write(h.join(".config/nisse/backends.toml"), "[backends.max]\nkind = \"max\"\n").unwrap();
    fs::write(h.join(".config/nisse/setup-prompt.md"), "Install htop.").unwrap();
    h
}

fn runner() -> FakeRunner {
    let mut f = FakeRunner::default();
    f.answer("nisse-choices export", 0, r#"{"ssh":"off"}"#, "");
    f.answer("dnf repoquery --userinstalled", 0, "bash\nhtop\nkrita\n", "");
    f.answer("flatpak list", 0, "org.gimp.GIMP\tflathub\n", "");
    f.answer("gpg --export-secret-keys", 0, "-----BEGIN PGP PRIVATE KEY BLOCK-----\n", "");
    f.answer("gpg --export-ownertrust", 0, "ABCD:6:\n", "");
    f
}

fn wallet() -> FakeWallet {
    FakeWallet(vec![Item {
        label: "Chromium Safe Storage".into(),
        attributes: [("application".to_string(), "chromium".to_string())].into_iter().collect(),
        secret: b"k3y".to_vec(),
        content_type: "text/plain".into(),
    }])
}

#[test]
fn every_part_is_gathered_into_the_work_folder() {
    let root = place("gather");
    let h = home(&root);
    let baseline = root.join("baseline");
    fs::write(&baseline, "bash\nkrita-libs\n").unwrap();
    let work = root.join("work");
    let sources = Sources { home: h.clone(), baseline: baseline.clone() };
    let manifest = gather(&sources, &work, &mut runner(), &mut wallet()).unwrap();

    assert_eq!(fs::read_to_string(work.join("choices.json")).unwrap(), r#"{"ssh":"off"}"#);
    let apps: serde_json::Value = serde_json::from_str(&fs::read_to_string(work.join("apps.json")).unwrap()).unwrap();
    assert_eq!(apps["packages"], serde_json::json!(["htop", "krita"]), "bash came with the image");
    assert_eq!(apps["flatpaks"][0]["id"], "org.gimp.GIMP");
    let w: serde_json::Value = serde_json::from_str(&fs::read_to_string(work.join("wallet.json")).unwrap()).unwrap();
    assert_eq!(w[0]["label"], "Chromium Safe Storage");
    assert_eq!(fs::read_to_string(work.join("ssh/id_ed25519")).unwrap().lines().next().unwrap(), "-----BEGIN OPENSSH PRIVATE KEY-----");
    assert!(work.join("gpg/secret-keys.asc").exists() && work.join("gpg/ownertrust.txt").exists());
    assert_eq!(fs::read_to_string(work.join("settings/backends.toml")).unwrap(), "[backends.max]\nkind = \"max\"\n");
    assert_eq!(fs::read_to_string(work.join("settings/setup-prompt.md")).unwrap(), "Install htop.");
    assert!(manifest["parts"].as_array().unwrap().iter().any(|p| p == "wallet"));
    assert_eq!(manifest["format"], 1);
}

#[test]
fn a_part_that_cannot_be_read_is_named_and_the_rest_is_kept() {
    let root = place("partial");
    let h = home(&root);
    let mut f = runner();
    f.answer("gpg --export-secret-keys", 2, "", "gpg: no secret keys");
    let sources = Sources { home: h, baseline: root.join("no-baseline") };
    let manifest = gather(&sources, &root.join("work"), &mut f, &mut wallet()).unwrap();
    assert!(manifest["skipped"]["gpg"].as_str().unwrap().contains("no secret keys"));
    assert!(root.join("work/wallet.json").exists());
}

#[test]
fn the_file_is_packed_then_encrypted_with_the_passphrase_on_stdin() {
    let root = place("seal");
    let work = root.join("work");
    fs::create_dir_all(&work).unwrap();
    fs::write(work.join("manifest.json"), "{}").unwrap();
    let out = root.join("machine.nisse");
    let mut f = FakeRunner::default();
    f.answer("tar", 0, "", "");
    f.answer("gpg", 0, "", "");
    seal(&work, &out, "correct horse", &mut f).unwrap();
    let ran = f.ran();
    assert!(ran[0].starts_with("tar --create --file"), "{ran:?}");
    assert!(ran[1].starts_with("gpg --batch --yes --symmetric --cipher-algo AES256 --pinentry-mode loopback --passphrase-fd 0"), "{ran:?}");
    assert!(ran[1].contains(&format!("--output {}", out.display())), "{ran:?}");
    assert!(!ran.join(" ").contains("correct horse"), "the passphrase was on a command line");
    assert_eq!(f.stdin.iter().flatten().last().unwrap().as_slice(), b"correct horse");
    assert!(seal(&work, &out, "", &mut FakeRunner::default()).is_err(), "an empty passphrase");
}

// N-929: network drives travel in the file (their logins inside the encrypted part, like the wallet).
#[test]
fn the_network_drives_are_gathered_with_their_logins() {
    let root = place("drives");
    let h = home(&root);
    let mut f = runner();
    f.answer("nisse-mounts export", 0, r#"[{"name":"photos","kind":"smb","server":"files.lan","share":"Photos","letter":"P","username":"anna","password":"pw"}]"#, "");
    let sources = Sources { home: h, baseline: root.join("no-baseline") };
    let manifest = gather(&sources, &root.join("work"), &mut f, &mut wallet()).unwrap();
    let d: serde_json::Value = serde_json::from_str(&fs::read_to_string(root.join("work/drives.json")).unwrap()).unwrap();
    assert_eq!(d[0]["name"], "photos");
    assert_eq!(d[0]["password"], "pw");
    assert!(manifest["parts"].as_array().unwrap().iter().any(|p| p == "drives"), "{manifest}");
}

#[test]
fn no_drives_or_a_refused_password_prompt_is_named_and_the_rest_is_kept() {
    let root = place("nodrives");
    let h = home(&root);
    let mut f = runner();
    f.answer("nisse-mounts export", 0, "[]", "");
    let sources = Sources { home: h.clone(), baseline: root.join("no-baseline") };
    let manifest = gather(&sources, &root.join("work"), &mut f, &mut wallet()).unwrap();
    assert!(manifest["skipped"]["drives"].as_str().unwrap().contains("no network drives"), "{manifest}");
    assert!(!root.join("work/drives.json").exists());
    let mut g = runner();
    g.answer("nisse-mounts export", 1, "", "nisse-mounts: the password was not given, so nothing was changed.");
    let manifest = gather(&sources, &root.join("work2"), &mut g, &mut wallet()).unwrap();
    assert!(manifest["skipped"]["drives"].as_str().unwrap().contains("password was not given"), "{manifest}");
    assert!(root.join("work2/wallet.json").exists());
}

// N-928: the private network (the pick, the VPN files, the proxy settings) is a part of the file; the team and key are in the wallet part already.
#[test]
fn the_private_network_is_gathered_when_there_is_something_to_carry() {
    let root = place("network");
    let h = home(&root);
    let mut f = runner();
    f.answer("nisse-private-network export", 0, r#"{"pick":"vpn","files":[{"name":"office","kind":"wireguard","text":"[Interface]\n[Peer]\n"}]}"#, "");
    let sources = Sources { home: h.clone(), baseline: root.join("no-baseline") };
    let manifest = gather(&sources, &root.join("work"), &mut f, &mut wallet()).unwrap();
    let n: serde_json::Value = serde_json::from_str(&fs::read_to_string(root.join("work/network.json")).unwrap()).unwrap();
    assert_eq!(n["files"][0]["name"], "office");
    assert!(manifest["parts"].as_array().unwrap().iter().any(|p| p == "network"), "{manifest}");
    // nothing picked, no files and no proxy: nothing to carry, said in words
    let mut g = runner();
    g.answer("nisse-private-network export", 0, r#"{"pick":"none","files":[]}"#, "");
    let manifest = gather(&sources, &root.join("work2"), &mut g, &mut wallet()).unwrap();
    assert!(manifest["skipped"]["network"].as_str().unwrap().contains("no private network"), "{manifest}");
    assert!(!root.join("work2/network.json").exists());
}
