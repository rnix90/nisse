// SPDX-License-Identifier: GPL-2.0-or-later
//! Second review of Milestone 2 (I5): the kill switch also stops what the AI detached. A process started with setsid or
//! double-forked is no longer a child of anything the daemon knows, but it stays in the daemon's unit.
use nisse_daemon::runner::orphan_pids;

#[test]
fn a_detached_process_in_the_daemons_unit_is_found_and_the_daemons_own_tree_is_not() {
    // (pid, parent): 100 is the daemon, 101 a helper it started, 200 the CLI's tool tree is not in the unit's list any more,
    // 300 was started with setsid and now has the user manager (1) as its parent, 301 is its child.
    let parents = [(100, 1), (101, 100), (300, 1), (301, 300), (900, 1)];
    // the unit holds the daemon, its helper, and the detached pair; 900 is elsewhere
    let in_unit = [100, 101, 300, 301];
    let mut got = orphan_pids(&in_unit, &parents, 100);
    got.sort();
    assert_eq!(got, vec![300, 301]);
    // nothing detached: nothing to kill
    assert!(orphan_pids(&[100, 101], &parents, 100).is_empty());
}
