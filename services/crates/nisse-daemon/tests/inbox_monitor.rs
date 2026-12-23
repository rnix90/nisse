// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 6: the bus messages the inbox monitor reads. Built with zbus itself; the monitor on a real bus is checked in the live session (tools/vm/shell_check.py).
use nisse_daemon::inbox::{parse_notify, parse_reply};
use std::collections::HashMap;
use zbus::zvariant::OwnedValue;

fn notify(sender: &str, replaces: u32, summary: &str, body: &str) -> zbus::Message {
    zbus::Message::method_call("/org/freedesktop/Notifications", "Notify")
        .unwrap()
        .interface("org.freedesktop.Notifications")
        .unwrap()
        .destination("org.freedesktop.Notifications")
        .unwrap()
        .sender(sender)
        .unwrap()
        .build(&("Teams", replaces, "", summary, body, Vec::<String>::new(), HashMap::<String, OwnedValue>::new(), -1i32))
        .unwrap()
}

#[test]
fn a_notify_call_is_read() {
    let msg = notify(":1.42", 0, "Dana", "<html>Standup</html>");
    let (sender, serial, n) = parse_notify(&msg).expect("a Notify call");
    assert_eq!(sender, ":1.42");
    assert_eq!(serial, msg.header().primary().serial_num().get());
    assert_eq!((n.app.as_str(), n.replaces_id, n.summary.as_str(), n.body.as_str()), ("Teams", 0, "Dana", "<html>Standup</html>"));
}

#[test]
fn other_calls_are_not_notifications() {
    let other = zbus::Message::method_call("/org/freedesktop/Notifications", "GetCapabilities")
        .unwrap()
        .interface("org.freedesktop.Notifications")
        .unwrap()
        .sender(":1.42")
        .unwrap()
        .build(&())
        .unwrap();
    assert!(parse_notify(&other).is_none());
    let wrong_interface = zbus::Message::method_call("/x", "Notify").unwrap().interface("org.example.Other").unwrap().sender(":1.42").unwrap().build(&()).unwrap();
    assert!(parse_notify(&wrong_interface).is_none());
}

#[test]
fn a_reply_names_its_caller_the_call_and_the_number() {
    let call = notify(":1.42", 0, "Dana", "hi");
    let reply = zbus::Message::method_return(&call.header()).unwrap().sender(":1.7").unwrap().build(&(7u32,)).unwrap();
    let (to, serial, id) = parse_reply(&reply).expect("a reply");
    assert_eq!(to, ":1.42");
    assert_eq!(serial, call.header().primary().serial_num().get());
    assert_eq!(id, 7);
}

#[test]
fn a_reply_that_is_not_a_single_number_is_ignored() {
    let call = notify(":1.42", 0, "Dana", "hi");
    let reply = zbus::Message::method_return(&call.header()).unwrap().sender(":1.7").unwrap().build(&("text",)).unwrap();
    assert!(parse_reply(&reply).is_none());
}

#[test]
fn the_ai_native_flag_is_looked_up_at_most_once_per_interval() {
    use nisse_daemon::inbox::CachedFlag;
    use std::sync::atomic::{AtomicUsize, Ordering};
    use std::sync::Arc;
    use std::time::Duration;
    let calls = Arc::new(AtomicUsize::new(0));
    let seen = Arc::clone(&calls);
    let flag = CachedFlag::new(Duration::from_millis(80), move || {
        seen.fetch_add(1, Ordering::SeqCst);
        true
    });
    assert!(flag.get() && flag.get() && flag.get());
    assert_eq!(calls.load(Ordering::SeqCst), 1, "three reads inside the interval look up once");
    std::thread::sleep(Duration::from_millis(120));
    assert!(flag.get());
    assert_eq!(calls.load(Ordering::SeqCst), 2, "after the interval it looks again");
}
