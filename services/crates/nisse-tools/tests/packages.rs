// SPDX-License-Identifier: GPL-2.0-or-later
//! N-603: the package tools against a fake runner: what they run, that names cannot act as options, that none is held (they
//! are local and every dnf transaction gets its own snapshot pair, N-305), and that an update goes through safe-apply.

use nisse_mcp_core::{FakeRunner, Guard};
use nisse_tools::registry;
use serde_json::json;

fn call(name: &str, input: serde_json::Value, fake: &mut FakeRunner) -> Result<serde_json::Value, String> {
    registry().find(name).unwrap_or_else(|| panic!("no tool {name}")).call(&input, fake)
}

#[test]
fn search_lists_names_and_summaries() {
    let mut fake = FakeRunner::default();
    // dnf5's own output, as seen on a real machine: a tab between the name and the summary
    fake.answer(
        "dnf search",
        0,
        "Matched fields: name (exact)\n htop.x86_64\tInteractive process viewer\nMatched fields: name, summary\n btop.x86_64\tMonitor of resources\n",
        "",
    );
    let out = call("search_packages", json!({"query": "top"}), &mut fake).unwrap();
    assert_eq!(out["packages"][0]["name"], "htop");
    assert_eq!(out["packages"][0]["summary"], "Interactive process viewer");
    assert_eq!(out["packages"].as_array().unwrap().len(), 2);
    assert_eq!(fake.ran(), ["dnf search --quiet top"]);
    // the image's dnf5 refuses "--" (found by tools_check on a real machine), so a query that could be an option is refused
    assert!(call("search_packages", json!({"query": "--help"}), &mut FakeRunner::default()).is_err());
}

#[test]
fn install_runs_dnf_through_sudo_with_plain_names() {
    let mut fake = FakeRunner::default();
    fake.answer("sudo dnf install", 0, "Complete!\n", "");
    let out = call("install_packages", json!({"names": ["htop", "python3-numpy"]}), &mut fake).unwrap();
    assert_eq!(out["installed"], json!(["htop", "python3-numpy"]));
    assert_eq!(fake.ran(), ["sudo dnf install -y htop python3-numpy"]);
}

#[test]
fn a_name_that_could_act_as_an_option_or_a_path_is_refused_before_anything_runs() {
    for bad in ["-y", "--setopt=x", "../x", "a b", "", "x;rm"] {
        let mut fake = FakeRunner::default();
        let err = call("install_packages", json!({"names": [bad]}), &mut fake).unwrap_err();
        assert!(err.contains("not a package name"), "{bad}: {err}");
        assert!(fake.ran().is_empty(), "{bad} ran something");
    }
}

#[test]
fn remove_runs_dnf_remove_and_a_failure_says_what_dnf_said() {
    let mut fake = FakeRunner::default();
    fake.answer("sudo dnf remove", 1, "", "Error: No packages marked for removal.\n");
    let err = call("remove_packages", json!({"names": ["nothere"]}), &mut fake).unwrap_err();
    assert!(err.contains("No packages marked for removal"), "{err}");
    assert_eq!(fake.ran(), ["sudo dnf remove -y nothere"]);
}

#[test]
fn an_update_goes_through_safe_apply() {
    let mut fake = FakeRunner::default();
    fake.answer("sudo nisse-apply-updates run", 0, "pending-verify\n", "");
    let out = call("update_packages", json!({}), &mut fake).unwrap();
    assert_eq!(fake.ran(), ["sudo nisse-apply-updates run"]);
    assert!(out["note"].as_str().unwrap().contains("restart"), "{out}");
}

#[test]
fn no_package_tool_is_held_and_each_says_how_it_is_undone() {
    let reg = registry();
    for name in ["search_packages", "install_packages", "remove_packages", "update_packages"] {
        assert_eq!(reg.guard(name, &json!({"names": ["x"]})), Some(Guard::Free), "{name}");
        let row = reg.catalogue().into_iter().find(|r| r.name == name).unwrap();
        assert!(!row.undo.is_empty() && row.undo.ends_with('.'), "{name}");
    }
}
