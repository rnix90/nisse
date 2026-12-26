// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940 task 13: what the window reader collects from an application's accessibility tree, and which accessible application is the watched one.
use nisse_daemon::atspi::{app_matches, collect, find_app, A11yTree, Node};

/// A small in-memory tree: (id, name, text, children).
struct Tree(Vec<(u32, &'static str, Option<&'static str>, Vec<u32>)>);

fn node(id: u32) -> Node {
    Node { bus: ":1.1".into(), path: format!("/n/{id}") }
}

fn id_of(n: &Node) -> u32 {
    n.path.trim_start_matches("/n/").parse().unwrap()
}

impl A11yTree for Tree {
    fn children(&self, n: &Node) -> Vec<Node> {
        self.0.iter().find(|e| e.0 == id_of(n)).map(|e| e.3.iter().map(|c| node(*c)).collect()).unwrap_or_default()
    }
    fn name(&self, n: &Node) -> String {
        self.0.iter().find(|e| e.0 == id_of(n)).map(|e| e.1.to_string()).unwrap_or_default()
    }
    fn text(&self, n: &Node) -> Option<String> {
        self.0.iter().find(|e| e.0 == id_of(n)).and_then(|e| e.2.map(String::from))
    }
}

/// Applications whose accessible name is empty (Qt apps often are) but whose process says what they are: the labels are what find_app matches.
struct Apps(Vec<(u32, Vec<&'static str>)>);

impl A11yTree for Apps {
    fn children(&self, _: &Node) -> Vec<Node> {
        self.0.iter().map(|e| node(e.0)).collect()
    }
    fn name(&self, _: &Node) -> String {
        String::new()
    }
    fn text(&self, _: &Node) -> Option<String> {
        None
    }
    fn app_labels(&self, n: &Node) -> Vec<String> {
        self.0.iter().find(|e| e.0 == id_of(n)).map(|e| e.1.iter().map(|s| s.to_string()).collect()).unwrap_or_default()
    }
}

fn mail() -> Tree {
    Tree(vec![
        (0, "KMail", None, vec![1, 2]),
        (1, "Inbox", None, vec![3, 4]),
        (2, "Send", None, vec![]),
        (3, "", Some("Dana: can you review the deck by 3?"), vec![]),
        (4, "Standup in 10 minutes", None, vec![]),
    ])
}

#[test]
fn text_and_names_are_collected_in_reading_order() {
    let out = collect(&mail(), &node(0), 12, 1000, 8000);
    assert_eq!(out, "KMail\nInbox\nDana: can you review the deck by 3?\nStandup in 10 minutes\nSend");
}

#[test]
fn what_a_part_repeats_of_its_whole_is_left_out_and_what_two_parts_say_is_kept() {
    let t = Tree(vec![(0, "App", None, vec![1, 2, 4]), (1, "OK", None, vec![]), (2, "OK", None, vec![3]), (3, "OK", None, vec![]), (4, "Cancel", None, vec![])]);
    assert_eq!(collect(&t, &node(0), 12, 1000, 8000), "App\nOK\nOK\nCancel");
}

#[test]
fn a_calendar_keeps_the_time_of_every_event() {
    let t = Tree(vec![(0, "Calendar", None, vec![1, 2, 3, 4, 5, 6]), (1, "Mon 28", None, vec![]), (2, "9:00 AM", None, vec![]), (3, "Standup", None, vec![]), (4, "Tue 29", None, vec![]), (5, "9:00 AM", None, vec![]), (6, "Standup", None, vec![])]);
    assert_eq!(collect(&t, &node(0), 12, 1000, 8000), "Calendar\nMon 28\n9:00 AM\nStandup\nTue 29\n9:00 AM\nStandup");
}

#[test]
fn a_text_keeps_the_lines_it_repeats_and_is_there_once_when_it_is_also_the_name() {
    let t = Tree(vec![(0, "Plan", None, vec![1, 2]), (1, "", Some("Mon 28\nAll day\nTrip\nTue 29\nAll day\nFair"), vec![]), (2, "Notes", Some("Notes"), vec![])]);
    assert_eq!(collect(&t, &node(0), 12, 1000, 8000), "Plan\nMon 28\nAll day\nTrip\nTue 29\nAll day\nFair\nNotes");
}

/// The tree with some parts of it menus or tool bars.
struct Furnished(Tree, Vec<u32>);
impl A11yTree for Furnished {
    fn children(&self, n: &Node) -> Vec<Node> {
        self.0.children(n)
    }
    fn name(&self, n: &Node) -> String {
        self.0.name(n)
    }
    fn text(&self, n: &Node) -> Option<String> {
        self.0.text(n)
    }
    fn is_furniture(&self, n: &Node) -> bool {
        self.1.contains(&id_of(n))
    }
}

#[test]
fn menus_and_tool_bars_are_not_what_a_window_shows() {
    let t = Tree(vec![(0, "Calendar", None, vec![1, 3]), (1, "Main Toolbar", None, vec![2]), (2, "Today", None, vec![]), (3, "Mon 28", None, vec![])]);
    assert_eq!(collect(&Furnished(t, vec![1]), &node(0), 12, 1000, 8000), "Calendar\nMon 28");
}

#[test]
fn the_walk_stops_at_the_limits() {
    let deep = Tree((0..30u32).map(|i| (i, "x", None, if i < 29 { vec![i + 1] } else { vec![] })).collect());
    let by_depth = collect(&deep, &node(0), 5, 1000, 8000);
    assert!(by_depth.len() <= 12, "depth is limited: {by_depth:?}");
    let wide = Tree(std::iter::once((0, "root", None, (1..200).collect())).chain((1..200u32).map(|i| (i, Box::leak(format!("item{i}").into_boxed_str()) as &'static str, None, vec![]))).collect());
    let by_nodes = collect(&wide, &node(0), 12, 50, 8000);
    assert!(by_nodes.lines().count() <= 50, "node count is limited");
    let by_chars = collect(&wide, &node(0), 12, 1000, 100);
    assert!(by_chars.len() <= 100, "length is limited: {}", by_chars.len());
}

#[test]
fn an_empty_tree_reads_as_nothing() {
    let t = Tree(vec![(0, "", None, vec![])]);
    assert_eq!(collect(&t, &node(0), 12, 1000, 8000), "");
}

#[test]
fn an_accessible_application_is_matched_to_a_desktop_id() {
    assert!(app_matches("org.kde.kmail2", "kmail2"));
    assert!(app_matches("org.kde.kmail2", "KMail"));
    assert!(app_matches("com.microsoft.teams", "Teams"));
    assert!(app_matches("thunderbird", "Thunderbird"));
    assert!(app_matches("org.mozilla.firefox", "firefox"));
}

#[test]
fn an_application_is_not_matched_to_a_different_one() {
    assert!(!app_matches("org.kde.kmail2", "konsole"));
    assert!(!app_matches("org.kde.kmail2", ""));
    assert!(!app_matches("", "kmail2"));
    assert!(!app_matches("org.kde.kate", "kdeconnect"), "a shared prefix is not a match");
}

#[test]
fn an_app_with_an_empty_accessible_name_is_found_by_its_process() {
    let apps = Apps(vec![(1, vec!["", "plasmashell"]), (2, vec!["", "konsole", "konsole"]), (3, vec!["xdg-desktop-portal-gtk"])]);
    let all = apps.children(&node(0));
    assert_eq!(find_app(&apps, &all, "org.kde.konsole"), Some(node(2)));
    assert_eq!(find_app(&apps, &all, "org.kde.dolphin"), None);
    assert_eq!(find_app(&apps, &all, ""), None);
}

#[test]
fn the_first_matching_application_wins() {
    let apps = Apps(vec![(5, vec!["kmail2"]), (6, vec!["kmail2"])]);
    assert_eq!(find_app(&apps, &apps.children(&node(0)), "org.kde.kmail2"), Some(node(5)));
}
