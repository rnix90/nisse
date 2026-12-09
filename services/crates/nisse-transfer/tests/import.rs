// SPDX-License-Identifier: GPL-2.0-or-later
//! N-517b: importing a machine at setup. `open` checks the passphrase and unpacks; the choices, the apps, the home files and
//! the sealed wallet part each go to their place, and a part that fails says so in words while the rest goes on.

use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;

use nisse_mcp_core::FakeRunner;
use nisse_transfer::{fill_wallet, install_apps, open, place_home, seal_wallet, Item, Wallet};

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
    f.answer("gpg", 2, "", "gpg: decryption failed: Bad session key\n");
    let err = open(&file, "wrong", &root.join("into"), &mut f).unwrap_err();
    assert!(err.contains("passphrase"), "{err}");
    assert!(!root.join("into/manifest.json").exists());
    let mut f = FakeRunner::default();
    f.answer("gpg", 2, "", "gpg: no valid OpenPGP data found.\n");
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
    f.answer("gpg", 0, "", "");
    f.answer("tar", 0, "", "");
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
    let me = (unsafe { libc_getuid() }, unsafe { libc_getgid() });
    place_home(&from, &home, me.0, me.1).unwrap();
    assert_eq!(fs::read_to_string(home.join(".ssh/id_ed25519")).unwrap(), "KEY");
    assert_eq!(fs::metadata(home.join(".ssh")).unwrap().permissions().mode() & 0o777, 0o700);
    assert_eq!(fs::metadata(home.join(".ssh/id_ed25519")).unwrap().permissions().mode() & 0o777, 0o600);
    assert_eq!(fs::read_to_string(home.join(".config/nisse/backends.toml")).unwrap(), "x");
    assert_eq!(fs::read_to_string(home.join(".config/chromium/Default/Login Data")).unwrap(), "db");
}

extern "C" {
    #[link_name = "getuid"]
    fn libc_getuid() -> u32;
    #[link_name = "getgid"]
    fn libc_getgid() -> u32;
}

#[test]
fn the_wallet_part_is_sealed_and_then_filled_from_the_unsealed_copy() {
    let root = place("wallet");
    fs::write(root.join("wallet.json"), r#"[{"label":"a","attributes":{"k":"v"},"secret":"czNjcjN0","content_type":"text/plain"},{"label":"refused","attributes":{},"secret":"eA==","content_type":"text/plain"}]"#).unwrap();
    let mut f = FakeRunner::default();
    f.answer("systemd-creds encrypt", 0, "", "");
    let cred = root.join("import/wallet.cred");
    // what systemd-creds leaves: a file anyone may read (seen on the installed disk, 2026-12-09)
    use std::os::unix::fs::PermissionsExt;
    fs::create_dir_all(cred.parent().unwrap()).unwrap();
    fs::write(&cred, b"sealed").unwrap();
    fs::set_permissions(&cred, fs::Permissions::from_mode(0o644)).unwrap();
    fs::set_permissions(cred.parent().unwrap(), fs::Permissions::from_mode(0o700)).unwrap();
    seal_wallet(&root, &cred, &mut f).unwrap();
    assert_eq!(
        f.ran()[0],
        format!("systemd-creds encrypt --name=wallet --with-key=auto {} {}", root.join("wallet.json").display(), cred.display())
    );
    // the sealed file is root's alone; the folder may be entered but not listed, so the person's first-login autostart can
    // find their own file
    assert_eq!(fs::metadata(&cred).unwrap().permissions().mode() & 0o777, 0o600);
    assert_eq!(fs::metadata(cred.parent().unwrap()).unwrap().permissions().mode() & 0o777, 0o711);
    // the first login: the unsealed copy (in memory, $CREDENTIALS_DIRECTORY in real use) fills the wallet
    let text = fs::read(root.join("wallet.json")).unwrap();
    let mut w = Kept::default();
    let report = fill_wallet(&text, &mut w).unwrap();
    assert_eq!(w.0.len(), 1);
    assert_eq!(w.0[0].secret, b"s3cr3t");
    assert_eq!(report.missing.len(), 1);
    assert!(report.missing[0].contains("refused"));
}
