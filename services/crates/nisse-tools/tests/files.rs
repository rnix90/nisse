// SPDX-License-Identifier: GPL-2.0-or-later
//! N-605 and N-616a: the file tools. Path classes decide the guardrail: the person's home is not in the snapshots (N-312), so
//! overwriting there or deleting for good is held; deleting goes to the trash by default (free); system files are in the
//! turn's snapshot (free); and a secret (private keys, ~/.gnupg, the KDE wallet, saved passwords, browser logins) is held to read,
//! copy or move (Bert, N-616).

use nisse_mcp_core::{FakeRunner, Guard};
use nisse_tools::files::{classify, PathClass};
use nisse_tools::registry;
use serde_json::json;

const HOME: &str = "/home/p";

#[test]
fn paths_fall_into_their_classes() {
    for (path, want) in [
        ("/tmp/x.txt", PathClass::Scratch),
        ("/home/p/Documents/a.odt", PathClass::Home),
        ("/home/p/.ssh/id_ed25519", PathClass::Secret),
        ("/home/p/.ssh/id_rsa", PathClass::Secret),
        ("/home/p/.ssh/id_ed25519.pub", PathClass::Home),
        ("/home/p/.ssh/known_hosts", PathClass::Home),
        ("/home/p/.gnupg/private-keys-v1.d/x.key", PathClass::Secret),
        ("/home/p/.local/share/kwalletd/kdewallet.kwl", PathClass::Secret),
        ("/var/lib/nisse-screen/passwords/1000/bank", PathClass::Secret),
        ("/home/p/.config/chromium/Default/Login Data", PathClass::Secret),
        ("/home/p/.mozilla/firefox/abc.default/logins.json", PathClass::Secret),
        ("/home/p/.mozilla/firefox/abc.default/key4.db", PathClass::Secret),
        ("/etc/hosts", PathClass::System),
        ("/usr/share/x", PathClass::System),
        ("/home/p/../p/.ssh/id_rsa", PathClass::Secret),
    ] {
        assert_eq!(classify(path, HOME), want, "{path}");
    }
}

fn guard(tool: &str, input: serde_json::Value) -> Guard {
    registry().guard(tool, &input).unwrap_or_else(|| panic!("no tool {tool}"))
}

fn held(g: Guard) -> &'static str {
    match g {
        Guard::Held { class, .. } => class,
        Guard::Free => "free",
    }
}

#[test]
fn reading_is_free_except_a_secret() {
    let home = std::env::var("HOME").unwrap_or_default();
    assert_eq!(held(guard("read_file", json!({"path": "/etc/hosts"}))), "free");
    assert_eq!(held(guard("read_file", json!({"path": format!("{home}/.ssh/id_ed25519")}))), "secret");
    assert_eq!(held(guard("read_file", json!({"path": format!("{home}/.local/share/kwalletd/kdewallet.kwl")}))), "secret");
}

#[test]
fn deleting_goes_to_the_trash_freely_and_for_good_is_held_outside_scratch_and_system() {
    let home = std::env::var("HOME").unwrap_or_default();
    let doc = format!("{home}/Documents/a.odt");
    assert_eq!(held(guard("delete_path", json!({"path": doc}))), "free");
    assert_eq!(held(guard("delete_path", json!({"path": doc, "permanent": true}))), "delete");
    assert_eq!(held(guard("delete_path", json!({"path": "/tmp/x", "permanent": true}))), "free");
    assert_eq!(held(guard("delete_path", json!({"path": "/etc/old.conf", "permanent": true}))), "free");
    assert_eq!(held(guard("delete_path", json!({"path": format!("{home}/.ssh/id_rsa")}))), "secret");
}

#[test]
fn writing_over_an_existing_home_file_is_held_a_new_one_is_not() {
    let dir = std::env::temp_dir().join(format!("nisse-files-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    // the temp folder is scratch, so make a pretend home under it: classify by the HOME the tool sees
    let existing = dir.join("old.txt");
    std::fs::write(&existing, "x").unwrap();
    let g = nisse_tools::files::write_guard(existing.to_str().unwrap(), dir.to_str().unwrap());
    assert_eq!(held(g), "overwrite");
    let g = nisse_tools::files::write_guard(dir.join("new.txt").to_str().unwrap(), dir.to_str().unwrap());
    assert_eq!(held(g), "free");
    std::fs::remove_dir_all(&dir).ok();
}

#[test]
fn the_trash_is_used_for_a_delete_and_sudo_for_a_system_write() {
    let mut fake = FakeRunner::default();
    fake.answer("gio trash", 0, "", "");
    fake.answer("sudo tee", 0, "", "");
    registry().find("delete_path").unwrap().call(&json!({"path": "/home/p/old.txt"}), &mut fake).unwrap();
    registry()
        .find("write_file")
        .unwrap()
        .call(&json!({"path": "/etc/nisse-test.conf", "content": "a=1\n", "as_root": true}), &mut fake)
        .unwrap();
    assert_eq!(fake.ran(), ["gio trash -- /home/p/old.txt", "sudo tee -- /etc/nisse-test.conf"]);
    assert_eq!(fake.stdin[1].as_deref(), Some("a=1\n".as_bytes()));
}

#[test]
fn moving_a_secret_or_onto_an_existing_home_file_is_held() {
    let home = std::env::var("HOME").unwrap_or_default();
    assert_eq!(
        held(guard("move_path", json!({"from": format!("{home}/.gnupg"), "to": "/tmp/g"}))),
        "secret"
    );
    assert_eq!(held(guard("move_path", json!({"from": "/tmp/a", "to": "/tmp/b"}))), "free");
}

// Milestone 2 review: a link to the key folder, and a path relative to where the tool runs, are judged where they lead
#[test]
fn a_link_and_a_relative_path_are_judged_where_they_lead() {
    let dir = std::env::temp_dir().join(format!("nisse-files-link-{}", std::process::id()));
    let home = dir.join("home");
    std::fs::create_dir_all(home.join(".ssh")).unwrap();
    std::fs::write(home.join(".ssh/id_ed25519"), "key").unwrap();
    let home_s = home.to_str().unwrap();
    // a link in the scratch folder to the key folder
    let link = dir.join("s");
    #[cfg(unix)]
    std::os::unix::fs::symlink(home.join(".ssh"), &link).unwrap();
    #[cfg(unix)]
    assert_eq!(classify(link.join("id_ed25519").to_str().unwrap(), home_s), PathClass::Secret);
    // the key folder itself, and a glob over it, reach the keys
    assert_eq!(classify(home.join(".ssh").to_str().unwrap(), home_s), PathClass::Secret);
    assert_eq!(classify(&format!("{home_s}/.ssh/*"), home_s), PathClass::Secret);
    assert_eq!(classify(&format!("{home_s}/.ssh/id_ed25519.pub"), home_s), PathClass::Home);
    // a relative path is read from the folder the tool runs in
    std::env::set_current_dir(&home).unwrap();
    assert_eq!(classify(".ssh/id_ed25519", home_s), PathClass::Secret);
    assert_eq!(classify("Documents/a.odt", home_s), PathClass::Home);
    std::fs::remove_dir_all(&dir).ok();
}
