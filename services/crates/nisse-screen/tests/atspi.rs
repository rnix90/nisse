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

/// Seen on the installed disk (2026-12-10, Qt 6.10): Qt's tree names a password field's role "text" and says what it is
/// only in the role's number, 40 (ATSPI_ROLE_PASSWORD_TEXT). Going by the name alone refused every saved password.
#[test]
fn a_password_field_is_known_by_its_role_number_not_its_name() {
    let probe = r#"
import ast, sys
tree = ast.parse(sys.argv[1])
keep = [n for n in tree.body if (isinstance(n, ast.FunctionDef) and n.name == "role_of")
        or (isinstance(n, ast.Assign) and any(getattr(t, "id", "") == "PASSWORD_TEXT" for t in n.targets))]
scope = {}
exec(compile(ast.Module(body=keep, type_ignores=[]), "helper", "exec"), scope)
role_of = scope["role_of"]
print(role_of(40, "text"), role_of(61, "text"), role_of(40, "password text"), role_of(43, "push button"), sep="|")
"#;
    let out = std::process::Command::new("python3").args(["-c", probe, HELPER]).output().unwrap();
    assert!(out.status.success(), "{}", String::from_utf8_lossy(&out.stderr));
    assert_eq!(String::from_utf8_lossy(&out.stdout).trim(), "password text|text|password text|push button");
}
