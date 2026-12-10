// SPDX-License-Identifier: GPL-2.0-or-later
//! Review N-812d (the third whole-branch review of Milestone 2): holes in the file tools' path classes and in how they read and
//! write. Each test names the finding it covers.

use nisse_mcp_core::Guard;
use nisse_tools::files::{classify, PathClass};
use nisse_tools::registry;
use serde_json::json;

fn scratch(name: &str) -> std::path::PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-third-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();
    dir
}

// S2: the kernel follows a link before it takes `..`, so /tmp/l/../.ssh, with /tmp/l a link to ~/Documents, is ~/.ssh
#[test]
fn dot_dot_after_a_link_is_judged_where_the_kernel_goes() {
    let dir = scratch("dotdot");
    let home = dir.join("home");
    std::fs::create_dir_all(home.join(".ssh")).unwrap();
    std::fs::create_dir_all(home.join("Documents")).unwrap();
    std::fs::write(home.join(".ssh/id_ed25519"), "key").unwrap();
    let home_s = home.to_str().unwrap();
    let link = dir.join("l");
    std::os::unix::fs::symlink(home.join("Documents"), &link).unwrap();
    let through = format!("{}/../.ssh/id_ed25519", link.display());
    assert_eq!(classify(&through, home_s), PathClass::Secret, "{through}");
    let pictures = format!("{}/../Pictures", link.display());
    assert_eq!(classify(&pictures, home_s), PathClass::Home, "{pictures}");
    std::fs::remove_dir_all(&dir).ok();
}

// S2: a path with a colon in it is a relative path like any other, not an absolute one that is never looked at
#[test]
fn a_colon_does_not_make_a_path_absolute() {
    let dir = scratch("colon");
    let home = dir.join("home");
    std::fs::create_dir_all(home.join(".ssh")).unwrap();
    std::fs::create_dir_all(home.join("x:")).unwrap();
    std::fs::write(home.join(".ssh/id_ed25519"), "key").unwrap();
    std::env::set_current_dir(&home).unwrap();
    assert_eq!(classify("x:/../.ssh/id_ed25519", home.to_str().unwrap()), PathClass::Secret);
    std::fs::remove_dir_all(&dir).ok();
}

// S3: a folder moved out of the home is as gone as a deleted one (/tmp is emptied at every start, and a later delete there is free)
#[test]
fn moving_something_out_of_the_home_is_held() {
    let home = std::env::var("HOME").unwrap();
    let tools = registry();
    let out = json!({"from": format!("{home}/Documents"), "to": "/tmp/d"});
    assert!(matches!(tools.guard("move_path", &out), Some(Guard::Held { class: "delete", .. })), "{out}");
    let within = json!({"from": format!("{home}/Documents/a"), "to": format!("{home}/Documents/b")});
    assert!(matches!(tools.guard("move_path", &within), Some(Guard::Free)), "{within}");
    let into = json!({"from": "/tmp/a", "to": format!("{home}/new-folder-that-is-not-there")});
    assert!(matches!(tools.guard("move_path", &into), Some(Guard::Free)), "{into}");
}

// S9: read_file reads at most max_bytes, so an endless device does not fill the memory, and a pipe or device is refused
#[test]
fn read_file_reads_no_more_than_it_returns_and_refuses_what_is_not_a_file() {
    let tools = registry();
    let mut run = nisse_mcp_core::FakeRunner::default();
    let got = tools.find("read_file").unwrap().call(&json!({"path": "/dev/zero", "max_bytes": 16}), &mut run);
    assert!(got.is_err(), "a device was read: {got:?}");
    let dir = scratch("read");
    let file = dir.join("big.txt");
    std::fs::write(&file, "a".repeat(5000)).unwrap();
    let got = tools.find("read_file").unwrap().call(&json!({"path": file.to_str().unwrap(), "max_bytes": 10}), &mut run).unwrap();
    assert_eq!(got["text"], "aaaaaaaaaa");
    assert_eq!(got["cut_off"], true);
    std::fs::remove_dir_all(&dir).ok();
}

fn held_service(unit: &str, action: &str, scope: &str) -> bool {
    let input = json!({"unit": unit, "action": action, "scope": scope});
    matches!(registry().guard("change_service", &input), Some(Guard::Held { .. }))
}

// S5: in the person's own scope a unit can run any command outside the AI's watch (a unit file written with write_file, then
// started); the shell holds every changing `systemctl --user`, and so does the tool
#[test]
fn every_change_to_the_persons_own_services_is_held() {
    for action in ["start", "enable", "unmask", "restart", "stop"] {
        assert!(held_service("x.service", action, "user"), "{action}");
    }
}

// S12: starting a target that shuts the computer down or leaves the session, or stopping one everything stands on, is held
#[test]
fn shutdown_targets_and_the_foundations_are_protected() {
    for unit in ["poweroff.target", "reboot.target", "halt.target", "rescue.target", "emergency.target", "runlevel0.target"] {
        assert!(held_service(unit, "start", "system"), "start {unit}");
    }
    for unit in ["sysinit.target", "basic.target", "local-fs.target", "multi-user.target", "graphical.target"] {
        assert!(held_service(unit, "stop", "system"), "stop {unit}");
    }
    assert!(!held_service("sshd.service", "start", "system"));
    assert!(!held_service("bluetooth.target", "start", "system"));
}

// S7: the file tools are held on nisse's state and the person's own units, as the shell and the built-in editors are
#[test]
fn the_file_tools_are_held_on_nisses_state() {
    let home = std::env::var("HOME").unwrap();
    let tools = registry();
    for path in [".config/nisse/jobs/tidy.json", ".local/state/nisse/killswitch.json", ".config/systemd/user/x.service"] {
        let p = format!("{home}/{path}");
        for (tool, input) in [
            ("write_file", json!({"path": p, "content": "x"})),
            ("delete_path", json!({"path": p})),
            ("move_path", json!({"from": format!("{home}/x"), "to": p})),
            ("move_path", json!({"from": p, "to": format!("{home}/x")})),
        ] {
            assert!(matches!(tools.guard(tool, &input), Some(Guard::Held { class: "protected", .. })), "{tool} {input}");
        }
    }
}

// S10: a pseudo-terminal is the person's own terminal, not a board: reading it breaks the terminal and hands over what is typed there
#[test]
fn a_terminal_is_not_a_serial_port() {
    let mut run = nisse_mcp_core::FakeRunner::default();
    let got = registry().find("read_serial").unwrap().call(&json!({"port": "/dev/pts/0"}), &mut run);
    assert!(got.is_err(), "{got:?}");
    assert!(run.ran().is_empty(), "{:?}", run.ran());
}

// S21: a private key written to a board leaves the computer as surely as one sent over the network
#[test]
fn flashing_a_secret_to_a_board_is_held() {
    let home = std::env::var("HOME").unwrap();
    let key = json!({"port": "/dev/ttyUSB0", "file": format!("{home}/.ssh/id_ed25519")});
    assert!(matches!(registry().guard("flash_board", &key), Some(Guard::Held { class: "secret", .. })), "{key}");
    let firmware = json!({"port": "/dev/ttyUSB0", "file": format!("{home}/fw.bin")});
    assert!(matches!(registry().guard("flash_board", &firmware), Some(Guard::Free)));
}

// S16: kreadconfig6 reads the merged value, nisse's shipped defaults included. Putting that back wrote the default into the
// person's own file, where it no longer followed later updates. A key the person's file did not set is deleted on restore.
#[test]
fn restoring_a_setting_the_person_never_set_deletes_it_from_their_file() {
    let root = scratch("kde");
    std::env::set_var("XDG_STATE_HOME", root.join("state"));
    std::env::set_var("XDG_CONFIG_HOME", root.join("config"));
    std::fs::create_dir_all(root.join("config")).unwrap();
    std::fs::write(root.join("config/kwinrc"), "[Plugins]\nslideEnabled=false\n\n[Other]\nblurEnabled=true\n").unwrap();
    let tools = registry();
    let set = |key: &str| {
        let mut run = nisse_mcp_core::FakeRunner::default();
        run.answer("kreadconfig6", 0, "false\n", "");
        run.answer("kwriteconfig6", 0, "", "");
        let input = json!({"file": "kwinrc", "group": "Plugins", "key": key, "value": "true"});
        tools.find("set_kde_setting").unwrap().call(&input, &mut run).unwrap();
    };
    let restore = || {
        let mut run = nisse_mcp_core::FakeRunner::default();
        run.answer("kwriteconfig6", 0, "", "");
        tools.find("restore_kde_setting").unwrap().call(&json!({}), &mut run).unwrap();
        run.ran().last().unwrap().clone()
    };
    set("blurEnabled");
    assert_eq!(restore(), "kwriteconfig6 --file kwinrc --group Plugins --key blurEnabled --delete");
    set("slideEnabled");
    assert_eq!(restore(), "kwriteconfig6 --file kwinrc --group Plugins --key slideEnabled -- false");
    std::fs::remove_dir_all(&root).ok();
}

// S17: KWin's loadScript answers -1 when a script of that name is already loaded (left by a failed call, or another session's);
// the digits of "(-1,)" read as 1 and the call said it had worked. The name is now the call's own, and -1 is a failure.
#[test]
fn a_window_script_kwin_did_not_load_is_a_failure() {
    let tools = registry();
    let input = json!({"window": "Kate", "action": "minimize"});
    let mut run = nisse_mcp_core::FakeRunner::default();
    run.answer("gdbus", 0, "(-1,)\n", "");
    assert!(tools.find("window_action").unwrap().call(&input, &mut run).is_err());
    assert!(!run.ran().iter().any(|line| line.contains("Scripting.start")), "{:?}", run.ran());
    let mut run = nisse_mcp_core::FakeRunner::default();
    run.answer("gdbus", 0, "(7,)\n", "");
    tools.find("window_action").unwrap().call(&input, &mut run).unwrap();
    let ran = run.ran();
    let name = |line: &String| line.rsplit(' ').next().unwrap().to_string();
    let loaded = ran.iter().find(|l| l.contains("loadScript")).map(name).unwrap();
    let unloaded = ran.iter().find(|l| l.contains("unloadScript")).map(name).unwrap();
    assert!(loaded.starts_with("nisse-window-"), "{loaded}");
    assert_eq!(loaded, unloaded);
}

// S19: every call with a password added another profile named after the network, so a retry made duplicates and `up id` could pick
// the stale one; a line end in the password added lines to the passwd-file. A profile of that name is changed instead, and a
// password with a control character is refused before anything runs.
#[test]
fn joining_a_known_network_again_changes_its_profile_and_a_password_is_one_line() {
    let tools = registry();
    let join = |ssid: &str, password: &str| {
        let mut run = nisse_mcp_core::FakeRunner::default();
        run.answer("nmcli", 0, "Home\nCafe\\: Guest\n", "");
        run.answer("sudo nmcli", 0, "", "");
        let got = tools.find("connect_wifi").unwrap().call(&json!({"ssid": ssid, "password": password}), &mut run);
        (got, run.ran().join("\n"))
    };
    let (got, ran) = join("Home", "hunter2!");
    got.unwrap();
    assert!(ran.contains("connection modify id Home") && !ran.contains("connection add"), "{ran}");
    let (got, ran) = join("Cafe: Guest", "hunter2!");
    got.unwrap();
    assert!(ran.contains("connection modify id Cafe: Guest") && !ran.contains("connection add"), "{ran}");
    let (got, ran) = join("New", "hunter2!");
    got.unwrap();
    assert!(ran.contains("connection add"), "{ran}");
    for bad in ["a\nb", "a\rb", "a\u{0}b"] {
        let (got, ran) = join("New", bad);
        assert!(got.is_err(), "{bad:?}");
        assert!(!ran.contains("sudo"), "{ran}");
    }
}
