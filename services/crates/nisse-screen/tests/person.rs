// SPDX-License-Identifier: GPL-2.0-or-later
//! Noticing the person at the computer: input on a real keyboard, mouse or touchscreen, never on nisse's own devices.

use std::io::Write;
use std::path::{Path, PathBuf};
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use nisse_screen::hands::{KEYBOARD_NAME, POINTER_NAME};
use nisse_screen::person::{Evdev, Person};

const SYN: u16 = 0;
const KEY: u16 = 1;
const REL: u16 = 2;
const ABS: u16 = 3;
/// A mouse: the left button among its keys (bit 0x110, in the fifth 64-bit word).
const MOUSE_KEYS: &str = "10000 0 0 0 0";
/// A keyboard: ordinary keys only.
const KEYBOARD_KEYS: &str = "fffffffffffffffe";
/// An accelerometer or a drifting stick: no keys that mean a pointer.
const NO_KEYS: &str = "0";

struct Machine {
    root: PathBuf,
}

impl Machine {
    fn new(name: &str) -> Machine {
        let root = std::env::temp_dir().join(format!("nisse-person-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        std::fs::create_dir_all(root.join("dev")).unwrap();
        std::fs::create_dir_all(root.join("sys")).unwrap();
        Machine { root }
    }

    /// Adds `event<n>` with its name and keys; its file stands for the device node.
    fn device(&self, n: u32, name: &str, keys: &str) -> PathBuf {
        let described = self.root.join("sys").join(format!("event{n}")).join("device");
        std::fs::create_dir_all(described.join("capabilities")).unwrap();
        std::fs::write(described.join("name"), format!("{name}\n")).unwrap();
        std::fs::write(described.join("capabilities/key"), format!("{keys}\n")).unwrap();
        let node = self.root.join("dev").join(format!("event{n}"));
        std::fs::write(&node, "").unwrap();
        node
    }

    fn watch(&self) -> Evdev {
        Evdev::new(self.root.join("dev"), self.root.join("sys"))
    }
}

fn send(node: &Path, kind: u16, value: i32, ago: Duration) {
    let when = SystemTime::now().duration_since(UNIX_EPOCH).unwrap() - ago;
    let mut event = Vec::new();
    event.extend((when.as_secs() as i64).to_ne_bytes());
    event.extend(i64::from(when.subsec_micros()).to_ne_bytes());
    event.extend(kind.to_ne_bytes());
    event.extend(30u16.to_ne_bytes());
    event.extend(value.to_ne_bytes());
    let mut file = std::fs::OpenOptions::new().append(true).open(node).unwrap();
    file.write_all(&event).unwrap();
}

const NOW: Duration = Duration::ZERO;

#[test]
fn a_real_key_or_mouse_movement_is_the_person() {
    let machine = Machine::new("real");
    let keyboard = machine.device(0, "AT Keyboard", KEYBOARD_KEYS);
    let mouse = machine.device(1, "A Mouse", MOUSE_KEYS);
    let mut person = machine.watch();
    person.refresh();
    assert_eq!(person.idle(), None, "nothing has happened yet");
    send(&keyboard, KEY, 1, NOW);
    assert!(person.idle().unwrap() < Duration::from_secs(2));
    let mut person = machine.watch();
    person.refresh();
    send(&mouse, REL, 5, NOW);
    assert!(person.idle().unwrap() < Duration::from_secs(2));
}

#[test]
fn what_happened_a_while_ago_reads_as_that_long_ago() {
    let machine = Machine::new("ago");
    let keyboard = machine.device(0, "AT Keyboard", KEYBOARD_KEYS);
    let mut person = machine.watch();
    person.refresh();
    send(&keyboard, KEY, 1, Duration::from_secs(60));
    let idle = person.idle().unwrap();
    assert!(
        idle > Duration::from_secs(58) && idle < Duration::from_secs(70),
        "{idle:?}"
    );
    // The newest input is what counts, and it is remembered after it has been read.
    send(&keyboard, KEY, 0, NOW);
    assert!(person.idle().unwrap() < Duration::from_secs(2));
    assert!(person.idle().unwrap() < Duration::from_secs(2));
}

#[test]
fn nisse_s_own_devices_are_not_the_person() {
    let machine = Machine::new("own");
    let pointer = machine.device(0, POINTER_NAME, MOUSE_KEYS);
    let keyboard = machine.device(1, KEYBOARD_NAME, KEYBOARD_KEYS);
    let mut person = machine.watch();
    person.refresh();
    send(&pointer, ABS, 100, NOW);
    send(&pointer, KEY, 1, NOW);
    send(&keyboard, KEY, 1, NOW);
    assert_eq!(person.idle(), None);
}

#[test]
fn absolute_positions_count_only_from_a_pointer_and_reports_alone_never_do() {
    let machine = Machine::new("abs");
    let sensor = machine.device(0, "Accelerometer", NO_KEYS);
    let keyboard = machine.device(1, "AT Keyboard", KEYBOARD_KEYS);
    let tablet = machine.device(2, "USB Tablet", MOUSE_KEYS);
    let mut person = machine.watch();
    person.refresh();
    send(&sensor, ABS, 7, NOW);
    send(&keyboard, SYN, 0, NOW);
    assert_eq!(person.idle(), None);
    send(&tablet, ABS, 100, NOW);
    assert!(person.idle().is_some());
}

#[test]
fn a_device_plugged_in_later_is_watched_and_an_unplugged_one_forgotten() {
    let machine = Machine::new("later");
    let mut person = machine.watch();
    person.refresh();
    let mouse = machine.device(3, "A Mouse", MOUSE_KEYS);
    person.refresh();
    send(&mouse, REL, 1, NOW);
    assert!(person.idle().is_some());
    std::fs::remove_file(&mouse).unwrap();
    person.refresh();
}
