// SPDX-License-Identifier: GPL-2.0-or-later
//! The accessibility helper (N-612) is Python carried in the binary: it must parse, and import only what the package
//! requires (python3 and python3-gobject).
use nisse_screen::atspi::HELPER;

#[test]
fn the_helper_parses_and_needs_only_gobject() {
    let out = std::process::Command::new("python3")
        .args(["-c", "import ast, sys; ast.parse(sys.argv[1])", HELPER])
        .output()
        .unwrap();
    assert!(out.status.success(), "{}", String::from_utf8_lossy(&out.stderr));
    for line in HELPER.lines().filter(|l| l.starts_with("import ") || l.starts_with("from ")) {
        assert!(
            ["import json, sys, time", "from gi.repository import Gio, GLib"].contains(&line),
            "{line}"
        );
    }
}
