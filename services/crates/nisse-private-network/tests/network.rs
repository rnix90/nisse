// SPDX-License-Identifier: GPL-2.0-or-later
//! N-928: the private network step. What the person picked, whether it is up, the VPN files and proxy settings that travel in the setup migration file. The programs
//! (tailscale, warp-cli, nmcli) are faked; the folders are real.
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;

use nisse_mcp_core::FakeRunner;
use nisse_private_network::{extract_group, import_bundle, kind_of, pick_from, replace_group, status, export_bundle, import_file, Paths};
use serde_json::json;

fn scratch(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("nisse-pn-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&d);
    fs::create_dir_all(&d).unwrap();
    d
}

fn paths(root: &PathBuf) -> Paths {
    Paths { config: root.join("config/nisse"), system: root.join("var/nisse/private-network"), kioslaverc: root.join("config/kioslaverc") }
}

const WG: &str = "[Interface]\nPrivateKey = AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=\nAddress = 10.0.0.2/32\n\n[Peer]\nPublicKey = BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB=\nAllowedIPs = 10.0.0.0/24\nEndpoint = 203.0.113.5:51820\n";
const OVPN: &str = "client\ndev tun\nremote vpn.example.com 1194\n";

#[test]
fn the_pick_is_one_of_four_and_the_persons_own_beats_the_systems() {
    assert_eq!(pick_from("tailscale\n"), "tailscale");
    assert_eq!(pick_from("  warp \n"), "warp");
    assert_eq!(pick_from("vpn"), "vpn");
    assert_eq!(pick_from("none"), "none");
    assert_eq!(pick_from("nonsense; rm -rf"), "none");
    assert_eq!(pick_from(""), "none");
    let r = scratch("pick");
    let p = paths(&r);
    fs::create_dir_all(p.system.parent().unwrap()).unwrap();
    fs::write(&p.system, "tailscale\n").unwrap();
    assert_eq!(p.pick(), "tailscale");
    fs::create_dir_all(&p.config).unwrap();
    fs::write(p.config.join("private-network"), "warp\n").unwrap();
    assert_eq!(p.pick(), "warp");
}

#[test]
fn tailscale_is_connected_signed_out_stopped_or_not_installed() {
    for (json, want) in [(r#"{"BackendState":"Running"}"#, "connected"), (r#"{"BackendState":"NeedsLogin"}"#, "signed-out"), (r#"{"BackendState":"Stopped"}"#, "stopped"), (r#"{"BackendState":"Starting"}"#, "starting")] {
        let mut f = FakeRunner::default();
        f.answer("tailscale status --json", 0, json, "");
        let s = status("tailscale", &mut f);
        assert_eq!((s.state.as_str(), s.pick.as_str()), (want, "tailscale"), "{json}");
    }
    let mut none = FakeRunner::default(); // the program is not there: the fake does not know it
    assert_eq!(status("tailscale", &mut none).state, "not-installed");
    let mut down = FakeRunner::default();
    down.answer("tailscale status --json", 1, "", "failed to connect to local tailscaled");
    assert_eq!(status("tailscale", &mut down).state, "stopped");
}

#[test]
fn warp_is_read_from_its_own_status_words() {
    for (said, want) in [("Status update: Connected\n", "connected"), ("Status update: Disconnected. Reason: Manual Disconnection\n", "stopped"), ("Status update: Registration Missing\n", "signed-out"), ("Status update: Unable\nReason: Registration Missing due to: Daemon Startup\n", "signed-out"), ("Status update: Connecting\n", "starting")] {
        let mut f = FakeRunner::default();
        f.answer("warp-cli --accept-tos status", 0, said, "");
        assert_eq!(status("warp", &mut f).state, want, "{said}");
    }
    assert_eq!(status("warp", &mut FakeRunner::default()).state, "not-installed");
}

#[test]
fn a_vpn_is_connected_when_one_of_its_profiles_is_active_and_signed_out_with_none() {
    let mut f = FakeRunner::default();
    f.answer("nmcli -t -f NAME,TYPE connection show --active", 0, "Wired:802-3-ethernet\nwork:wireguard\n", "");
    f.answer("nmcli -t -f NAME,TYPE connection show", 0, "Wired:802-3-ethernet\nwork:wireguard\n", "");
    assert_eq!(status("vpn", &mut f).state, "connected");
    let mut off = FakeRunner::default();
    off.answer("nmcli -t -f NAME,TYPE connection show --active", 0, "Wired:802-3-ethernet\n", "");
    off.answer("nmcli -t -f NAME,TYPE connection show", 0, "Wired:802-3-ethernet\nwork:wireguard\nhome:vpn\n", "");
    assert_eq!(status("vpn", &mut off).state, "stopped");
    let mut none = FakeRunner::default();
    none.answer("nmcli -t -f NAME,TYPE connection show --active", 0, "Wired:802-3-ethernet\n", "");
    none.answer("nmcli -t -f NAME,TYPE connection show", 0, "Wired:802-3-ethernet\n", "");
    assert_eq!(status("vpn", &mut none).state, "signed-out");
    assert_eq!(status("none", &mut FakeRunner::default()).state, "not-picked");
}

#[test]
fn the_kind_of_a_vpn_file_is_read_from_what_is_in_it() {
    assert_eq!(kind_of("work.conf", WG), Some("wireguard"));
    assert_eq!(kind_of("anything", WG), Some("wireguard"));
    assert_eq!(kind_of("home.ovpn", OVPN), Some("openvpn"));
    assert_eq!(kind_of("home.conf", OVPN), Some("openvpn"));
    assert_eq!(kind_of("notes.txt", "hello"), None);
    assert_eq!(kind_of("x.conf", "[Interface]\nonly this"), None);
}

#[test]
fn importing_a_vpn_file_keeps_a_private_copy_and_hands_it_to_networkmanager() {
    let r = scratch("import-file");
    let p = paths(&r);
    let src = r.join("work.conf");
    fs::write(&src, WG).unwrap();
    let mut f = FakeRunner::default();
    f.answer("nmcli connection import type wireguard file", 0, "Connection 'work' (abc) successfully added.\n", "");
    let name = import_file(&p, &src, None, &mut f).unwrap();
    assert_eq!(name, "work");
    let kept = p.config.join("vpn/work.conf");
    assert_eq!(fs::read_to_string(&kept).unwrap(), WG);
    assert_eq!(fs::metadata(&kept).unwrap().permissions().mode() & 0o777, 0o600, "it holds a private key");
    assert!(f.ran()[0].starts_with("nmcli connection import type wireguard file "), "{:?}", f.ran());
    // a file that is not a VPN file, or is huge, or is refused by NetworkManager leaves nothing behind
    let junk = r.join("junk.txt");
    fs::write(&junk, "hello").unwrap();
    assert!(import_file(&p, &junk, None, &mut f).unwrap_err().contains("WireGuard or OpenVPN"));
    let big = r.join("big.conf");
    fs::write(&big, "[Interface]\n[Peer]\n".to_string() + &"x".repeat(200_000)).unwrap();
    assert!(import_file(&p, &big, None, &mut f).unwrap_err().contains("too big"));
    let mut bad = FakeRunner::default();
    bad.answer("nmcli connection import", 1, "", "Error: failed to import: invalid secret");
    let again = r.join("again.conf");
    fs::write(&again, WG).unwrap();
    assert!(import_file(&p, &again, None, &mut bad).unwrap_err().contains("invalid secret"));
    assert!(!p.config.join("vpn/again.conf").exists());
}

#[test]
fn a_name_that_could_climb_out_of_the_folder_is_refused() {
    let r = scratch("name");
    let p = paths(&r);
    let src = r.join("a.conf");
    fs::write(&src, WG).unwrap();
    let mut f = FakeRunner::default();
    f.answer("nmcli connection import", 0, "ok", "");
    for bad in ["../x", "a/b", "", ".hidden", "x y; rm"] {
        assert!(import_file(&p, &src, Some(bad), &mut f).is_err(), "{bad}");
    }
    assert_eq!(import_file(&p, &src, Some("office-2"), &mut f).unwrap(), "office-2");
}

#[test]
fn the_proxy_group_is_read_and_put_back_without_touching_the_rest_of_the_file() {
    let rc = "[General]\nfoo=1\n\n[Proxy Settings]\nProxyType=1\nhttpProxy=http://proxy.example.com:3128\nNoProxyFor=localhost\n\n[Other]\nbar=2\n";
    let group = extract_group(rc, "Proxy Settings").unwrap();
    assert_eq!(group, "ProxyType=1\nhttpProxy=http://proxy.example.com:3128\nNoProxyFor=localhost\n");
    assert_eq!(extract_group("[General]\nfoo=1\n", "Proxy Settings"), None);
    let moved = replace_group("[General]\nfoo=1\n\n[Proxy Settings]\nProxyType=0\n\n[Other]\nbar=2\n", "Proxy Settings", &group);
    assert_eq!(moved, "[General]\nfoo=1\n\n[Proxy Settings]\nProxyType=1\nhttpProxy=http://proxy.example.com:3128\nNoProxyFor=localhost\n\n[Other]\nbar=2\n");
    let added = replace_group("[General]\nfoo=1\n", "Proxy Settings", &group);
    assert!(added.starts_with("[General]\nfoo=1\n") && added.ends_with("[Proxy Settings]\nProxyType=1\nhttpProxy=http://proxy.example.com:3128\nNoProxyFor=localhost\n"), "{added}");
}

#[test]
fn everything_travels_in_one_bundle_and_comes_back_on_another_computer() {
    let a = scratch("from");
    let pa = paths(&a);
    fs::create_dir_all(pa.config.join("vpn")).unwrap();
    fs::write(pa.config.join("private-network"), "vpn\n").unwrap();
    fs::write(pa.config.join("vpn/work.conf"), WG).unwrap();
    fs::write(pa.config.join("vpn/home.ovpn"), OVPN).unwrap();
    fs::write(&pa.kioslaverc, "[Proxy Settings]\nProxyType=1\nhttpProxy=http://proxy.example.com:3128\n").unwrap();
    let bundle = export_bundle(&pa).unwrap();
    assert_eq!(bundle["pick"], "vpn");
    assert_eq!(bundle["files"].as_array().unwrap().len(), 2);
    assert!(bundle["proxy"].as_str().unwrap().contains("httpProxy=http://proxy.example.com:3128"));

    let b = scratch("to");
    let pb = paths(&b);
    fs::create_dir_all(pb.kioslaverc.parent().unwrap()).unwrap();
    fs::write(&pb.kioslaverc, "[General]\nfoo=1\n").unwrap();
    let mut f = FakeRunner::default();
    f.answer("nmcli -t -f NAME connection show", 0, "Wired\n", "");
    f.answer("nmcli connection import", 0, "ok", "");
    let report = import_bundle(&pb, &bundle, &mut f);
    assert_eq!(report.failed, Vec::<(String, String)>::new());
    assert_eq!(report.imported.len(), 2, "{report:?}");
    assert_eq!(fs::read_to_string(pb.config.join("private-network")).unwrap(), "vpn\n");
    assert_eq!(fs::read_to_string(pb.config.join("vpn/work.conf")).unwrap(), WG);
    assert_eq!(fs::metadata(pb.config.join("vpn/work.conf")).unwrap().permissions().mode() & 0o777, 0o600);
    let rc = fs::read_to_string(&pb.kioslaverc).unwrap();
    assert!(rc.contains("[General]\nfoo=1") && rc.contains("httpProxy=http://proxy.example.com:3128"), "{rc}");
    // the same bundle again changes nothing and says so: a profile NetworkManager already has is skipped
    let mut g = FakeRunner::default();
    g.answer("nmcli -t -f NAME connection show", 0, "Wired\nwork\nhome\n", "");
    g.answer("nmcli connection import", 0, "ok", "");
    let again = import_bundle(&pb, &bundle, &mut g);
    assert_eq!(again.skipped.len(), 2, "{again:?}");
    assert!(!g.ran().iter().any(|c| c.starts_with("nmcli connection import")));
}

#[test]
fn a_bundle_with_odd_names_or_unknown_kinds_is_refused_item_by_item() {
    let b = scratch("odd");
    let pb = paths(&b);
    let bundle = json!({"pick": "tailscale; x", "files": [
        {"name": "../evil", "text": WG},
        {"name": "fine", "text": "just words"},
        {"name": "ok", "text": WG}
    ]});
    let mut f = FakeRunner::default();
    f.answer("nmcli -t -f NAME connection show", 0, "", "");
    f.answer("nmcli connection import", 0, "ok", "");
    let r = import_bundle(&pb, &bundle, &mut f);
    assert_eq!(r.imported, vec!["ok".to_string()], "{r:?}");
    assert_eq!(r.failed.len(), 2, "{r:?}");
    assert!(!b.join("evil.conf").exists() && !pb.config.join("evil.conf").exists());
    assert_eq!(fs::read_to_string(pb.config.join("private-network")).unwrap_or_default(), "", "an unknown pick is not written");
}
