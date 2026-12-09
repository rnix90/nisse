// SPDX-License-Identifier: GPL-2.0-or-later
//! N-618: docs/ai-tools.md lists every registered tool, with when it is held and how it is undone, and nothing else.

use std::collections::BTreeSet;

use nisse_tools::registry;

fn catalogue_rows() -> BTreeSet<String> {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../docs/ai-tools.md");
    let text = std::fs::read_to_string(&path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    text.lines()
        .filter_map(|l| l.strip_prefix("| `"))
        .filter_map(|l| l.split_once('`'))
        .map(|(name, _)| name.to_string())
        .collect()
}

#[test]
fn every_registered_tool_is_in_the_catalogue_and_nothing_else_is() {
    let registered: BTreeSet<String> = registry().catalogue().into_iter().map(|r| r.name.to_string()).collect();
    let listed = catalogue_rows();
    let missing: Vec<_> = registered.difference(&listed).collect();
    let extra: Vec<_> = listed.difference(&registered).collect();
    assert!(missing.is_empty(), "tools missing from docs/ai-tools.md: {missing:?}");
    assert!(extra.is_empty(), "docs/ai-tools.md lists tools that do not exist: {extra:?}");
}

#[test]
fn each_row_says_when_it_is_held_and_how_it_is_undone() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../docs/ai-tools.md");
    let text = std::fs::read_to_string(path).unwrap();
    for line in text.lines().filter(|l| l.starts_with("| `")) {
        let cells: Vec<&str> = line.split('|').map(str::trim).filter(|c| !c.is_empty()).collect();
        assert_eq!(cells.len(), 4, "a row needs tool, what, held, undo: {line}");
        assert!(cells.iter().all(|c| !c.is_empty()), "{line}");
    }
}
