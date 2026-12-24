// SPDX-License-Identifier: GPL-2.0-or-later
//! N-606 to N-611: the network, hardware, KDE settings, windows, dev and device tools against a fake runner: what each runs,
//! what is refused before anything runs, and which calls are held (only an outbound git push or mail).

use nisse_mcp_core::{FakeRunner, Guard};
use nisse_tools::registry;
use serde_json::{json, Value};

fn call(name: &str, input: Value, fake: &mut FakeRunner) -> Result<Value, String> {
    registry().find(name).unwrap_or_else(|| panic!("no tool {name}")).call(&input, fake)
}

fn guard(name: &str, input: Value) -> Guard {
    registry().guard(name, &input).unwrap_or_else(|| panic!("no tool {name}"))
}

// ---- network (N-606)

#[test]
fn wifi_scan_reads_nmcli_terse_output() {
    let mut fake = FakeRunner::default();
    fake.answer("nmcli", 0, "Home:82:WPA2:*\nCafe\\: Guest:40::\n", "");
    let out = call("scan_wifi", json!({}), &mut fake).unwrap();
    assert_eq!(out["networks"][0]["ssid"], "Home");
    assert_eq!(out["networks"][0]["in_use"], true);
    assert_eq!(out["networks"][1]["ssid"], "Cafe: Guest");
    assert_eq!(out["networks"][1]["signal"], 40);
    assert_eq!(fake.ran(), ["nmcli -t -f SSID,SIGNAL,SECURITY,IN-USE device wifi list --rescan yes"]);
}

// N-928: the private network the person picked at setup, asked about in words (Bert: "quiet badge plus a sentence on ask")
#[test]
fn the_private_network_status_tool_reads_the_command_and_is_never_held() {
    let mut fake = FakeRunner::default();
    fake.answer("nisse-private-network status", 0, r#"{"pick":"tailscale","state":"signed-out","detail":"Tailscale needs you to sign in."}"#, "");
    let out = call("private_network_status", json!({}), &mut fake).unwrap();
    assert_eq!(out["pick"], "tailscale");
    assert_eq!(out["state"], "signed-out");
    assert_eq!(out["detail"], "Tailscale needs you to sign in.");
    assert_eq!(fake.ran(), ["nisse-private-network status"]);
    assert_eq!(guard("private_network_status", json!({})), Guard::Free);
    // the command missing or answering nonsense is said in words, not a crash
    let mut bad = FakeRunner::default();
    bad.answer("nisse-private-network status", 0, "nonsense", "");
    assert!(call("private_network_status", json!({}), &mut bad).unwrap_err().contains("private network"));
}

#[test]
fn wifi_connect_hands_the_password_on_standard_input_not_the_command_line() {
    let mut fake = FakeRunner::default();
    fake.answer("sudo nmcli", 0, "", "");
    // the known profiles (none here)
    fake.answer("nmcli", 0, "", "");
    call("connect_wifi", json!({"ssid": "Home", "password": "hunter2!"}), &mut fake).unwrap();
    let ran = fake.ran().join("\n");
    assert!(!ran.contains("hunter2"), "{ran}");
    assert!(ran.contains("passwd-file /dev/stdin"), "{ran}");
    assert!(fake.stdin.iter().flatten().any(|s| String::from_utf8_lossy(s).contains("psk:hunter2!")));
}

#[test]
fn dns_is_set_on_a_connection_and_bad_addresses_are_refused() {
    let mut fake = FakeRunner::default();
    fake.answer("sudo nmcli", 0, "", "");
    call("set_dns", json!({"connection": "Home", "servers": ["1.1.1.1", "2606:4700::1111"]}), &mut fake).unwrap();
    assert_eq!(
        fake.ran()[0],
        "sudo nmcli connection modify id Home ipv4.dns 1.1.1.1 ipv6.dns 2606:4700::1111 ipv4.ignore-auto-dns yes ipv6.ignore-auto-dns yes"
    );
    let mut fake = FakeRunner::default();
    assert!(call("set_dns", json!({"connection": "Home", "servers": ["1.1.1.1; rm -rf /"]}), &mut fake).is_err());
    assert!(fake.ran().is_empty());
}

// ---- hardware (N-607)

#[test]
fn volume_is_set_through_wireplumber_within_bounds() {
    let mut fake = FakeRunner::default();
    fake.answer("wpctl", 0, "", "");
    call("set_volume", json!({"percent": 35}), &mut fake).unwrap();
    assert_eq!(fake.ran(), ["wpctl set-volume @DEFAULT_AUDIO_SINK@ 35%"]);
    assert!(call("set_volume", json!({"percent": 300}), &mut FakeRunner::default()).is_err());
}

#[test]
fn the_power_profile_must_be_a_known_one() {
    // through the power-profiles D-Bus interface: Fedora KDE ships tuned's service, not powerprofilesctl (found by tools_check)
    let mut fake = FakeRunner::default();
    fake.answer("gdbus", 0, "()\n", "");
    call("set_power_profile", json!({"profile": "power-saver"}), &mut fake).unwrap();
    assert_eq!(
        fake.ran(),
        ["gdbus call --system --dest org.freedesktop.UPower.PowerProfiles --object-path /org/freedesktop/UPower/PowerProfiles \
          --method org.freedesktop.DBus.Properties.Set org.freedesktop.UPower.PowerProfiles ActiveProfile <'power-saver'>"]
    );
    assert!(call("set_power_profile", json!({"profile": "turbo"}), &mut FakeRunner::default()).is_err());
}

#[test]
fn bluetooth_takes_only_known_actions_and_a_proper_address() {
    let mut fake = FakeRunner::default();
    fake.answer("bluetoothctl", 0, "Connection successful\n", "");
    call("bluetooth", json!({"action": "connect", "address": "AA:BB:CC:DD:EE:FF"}), &mut fake).unwrap();
    assert_eq!(fake.ran(), ["bluetoothctl connect AA:BB:CC:DD:EE:FF"]);
    assert!(call("bluetooth", json!({"action": "connect", "address": "x; reboot"}), &mut FakeRunner::default()).is_err());
}

// ---- KDE settings (N-608)

#[test]
fn a_kde_setting_change_records_the_old_value_and_can_be_put_back() {
    let state = std::env::temp_dir().join(format!("nisse-kde-{}", std::process::id()));
    std::env::set_var("XDG_STATE_HOME", &state);
    // the person's own file sets it (review N-812d: a value only the defaults give is deleted on restore instead)
    std::env::set_var("XDG_CONFIG_HOME", state.join("config"));
    std::fs::create_dir_all(state.join("config")).unwrap();
    std::fs::write(state.join("config/kdeglobals"), "[General]\nColorScheme=BreezeDark\n").unwrap();
    let mut fake = FakeRunner::default();
    fake.answer("kreadconfig6", 0, "BreezeDark\n", "");
    fake.answer("kwriteconfig6", 0, "", "");
    let out = call(
        "set_kde_setting",
        json!({"file": "kdeglobals", "group": "General", "key": "ColorScheme", "value": "NisseEmberLight"}),
        &mut fake,
    )
    .unwrap();
    assert_eq!(out["old"], "BreezeDark");
    assert_eq!(
        fake.ran(),
        [
            "kreadconfig6 --file kdeglobals --group General --key ColorScheme",
            "kwriteconfig6 --file kdeglobals --group General --key ColorScheme -- NisseEmberLight"
        ]
    );
    let mut fake = FakeRunner::default();
    fake.answer("kreadconfig6", 0, "NisseEmberLight\n", "");
    fake.answer("kwriteconfig6", 0, "", "");
    call("restore_kde_setting", json!({}), &mut fake).unwrap();
    assert_eq!(fake.ran().last().unwrap(), "kwriteconfig6 --file kdeglobals --group General --key ColorScheme -- BreezeDark");
    std::fs::remove_dir_all(&state).ok();
}

#[test]
fn a_kde_config_file_name_cannot_be_a_path() {
    for file in ["../.bashrc", "/etc/passwd", "a/b"] {
        assert!(call("get_kde_setting", json!({"file": file, "group": "G", "key": "K"}), &mut FakeRunner::default()).is_err(), "{file}");
    }
}

// ---- windows (N-609)

#[test]
fn an_app_is_launched_by_its_desktop_id() {
    let mut fake = FakeRunner::default();
    fake.answer("gtk-launch", 0, "", "");
    call("launch_app", json!({"app": "org.kde.kate"}), &mut fake).unwrap();
    assert_eq!(fake.ran(), ["gtk-launch org.kde.kate"]);
    assert!(call("launch_app", json!({"app": "--help"}), &mut FakeRunner::default()).is_err());
}

#[test]
fn a_window_action_is_a_known_one() {
    for bad in ["explode", ""] {
        assert!(call("window_action", json!({"window": "Kate", "action": bad}), &mut FakeRunner::default()).is_err());
    }
}

// ---- dev (N-610)

#[test]
fn git_push_is_held_as_outbound_and_local_git_is_free() {
    match guard("git", json!({"repo": "/home/p/src", "args": ["push", "origin", "main"]})) {
        Guard::Held { class, .. } => assert_eq!(class, "outbound"),
        g => panic!("{g:?}"),
    }
    assert!(matches!(guard("git", json!({"repo": "/home/p/src", "args": ["send-email", "x.patch"]})), Guard::Held { .. }));
    assert_eq!(guard("git", json!({"repo": "/home/p/src", "args": ["commit", "-m", "x"]})), Guard::Free);
    assert_eq!(guard("git", json!({"repo": "/home/p/src", "args": ["pull"]})), Guard::Free);
    // the subcommand is found after git's own options
    assert!(matches!(guard("git", json!({"repo": "/r", "args": ["-c", "a=b", "push"]})), Guard::Held { .. }));
}

#[test]
fn git_runs_in_the_repository() {
    let mut fake = FakeRunner::default();
    fake.answer("git", 0, "On branch main\n", "");
    let out = call("git", json!({"repo": "/home/p/src", "args": ["status"]}), &mut fake).unwrap();
    assert_eq!(fake.ran(), ["git -C /home/p/src status"]);
    assert!(out["output"].as_str().unwrap().contains("On branch"));
}

// ---- devices (N-611)

#[test]
fn flashing_a_board_is_a_normal_action() {
    assert_eq!(guard("flash_board", json!({"port": "/dev/ttyUSB0", "file": "/home/p/fw.bin"})), Guard::Free);
    let mut fake = FakeRunner::default();
    fake.answer("esptool", 0, "Hash of data verified.\n", "");
    call("flash_board", json!({"port": "/dev/ttyUSB0", "file": "/home/p/fw.bin", "address": "0x10000"}), &mut fake).unwrap();
    assert_eq!(fake.ran(), ["esptool --port /dev/ttyUSB0 write_flash 0x10000 /home/p/fw.bin"]);
}

#[test]
fn a_serial_port_must_be_a_serial_device() {
    for bad in ["/etc/passwd", "/dev/sda", "ttyUSB0"] {
        assert!(call("read_serial", json!({"port": bad}), &mut FakeRunner::default()).is_err(), "{bad}");
    }
}

#[test]
fn every_tool_has_a_one_sentence_undo_story() {
    for row in registry().catalogue() {
        assert!(row.undo.ends_with('.') && row.undo.len() > 10, "{}: {:?}", row.name, row.undo);
    }
}

#[test]
fn the_network_changes_go_through_sudo_since_a_daemon_session_has_no_seat() {
    // NetworkManager lets only an active local session change a system connection; Claude sessions started by the daemon have
    // none ("Insufficient privileges" on a real machine), so the changes take the one root route
    let mut fake = FakeRunner::default();
    fake.answer("sudo nmcli", 0, "", "");
    call("vpn", json!({"action": "import", "file": "/tmp/w.conf", "kind": "wireguard"}), &mut fake).unwrap();
    call("vpn", json!({"action": "up", "connection": "w"}), &mut fake).unwrap();
    assert!(fake.ran().iter().all(|l| l.starts_with("sudo nmcli ")), "{:?}", fake.ran());
}

#[test]
fn power_status_says_unknown_when_there_is_no_profile_service() {
    let mut fake = FakeRunner::default();
    fake.answer("upower", 0, "Device: /org/freedesktop/UPower/devices/DisplayDevice\n", "");
    fake.answer("gdbus", 1, "", "Error: GDBus.Error:org.freedesktop.DBus.Error.ServiceUnknown\n");
    let out = call("power_status", json!({}), &mut fake).unwrap();
    assert_eq!(out["profile"], "unknown");
}
