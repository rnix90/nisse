// SPDX-License-Identifier: GPL-2.0-or-later
//! Noticing the person at the computer, who comes first: input on a real keyboard, mouse, touchpad or touchscreen, read
//! from the input devices. The service's own virtual devices do not count. Input that reaches the desktop without a
//! device (a remote desktop that injects into the compositor) is not seen.

use std::collections::HashMap;
use std::io::Read;
use std::os::unix::fs::OpenOptionsExt;
use std::path::PathBuf;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use crate::hands::{KEYBOARD_NAME, POINTER_NAME};

pub trait Person {
    /// Takes in devices that came or went.
    fn refresh(&mut self) {}
    /// How long ago the person last did something; None if nothing has been seen.
    fn idle(&mut self) -> Option<Duration>;
}

const KEY: u16 = 1;
const REL: u16 = 2;
const ABS: u16 = 3;
/// `struct input_event`: seconds, microseconds, type, code, value.
const EVENT: usize = 24;
/// The buttons that make a device one a person points with: left button, pen, touch.
const POINTING: [usize; 3] = [0x110, 0x140, 0x14a];

struct Watched {
    file: std::fs::File,
    /// Absolute positions from it are a person's pointing (not a sensor's or a drifting stick's).
    pointer: bool,
}

pub struct Evdev {
    dev: PathBuf,
    sys: PathBuf,
    watched: HashMap<String, Watched>,
    last: Option<SystemTime>,
}

/// Whether the kernel's list of a device's keys (hex words, the highest first) holds a pointing button.
fn pointing(keys: &str) -> bool {
    let words: Vec<u64> = keys
        .split_whitespace()
        .rev()
        .map(|w| u64::from_str_radix(w, 16).unwrap_or(0))
        .collect();
    POINTING
        .iter()
        .any(|bit| words.get(bit / 64).is_some_and(|w| w & (1 << (bit % 64)) != 0))
}

/// When this event happened, if it is something a person did.
fn done_by_a_person(event: &[u8], pointer: bool) -> Option<SystemTime> {
    let number = |at: usize| i64::from_ne_bytes(event[at..at + 8].try_into().unwrap_or_default());
    let kind = u16::from_ne_bytes([event[16], event[17]]);
    if !(kind == KEY || kind == REL || (kind == ABS && pointer)) {
        return None;
    }
    let since = Duration::new(number(0).max(0) as u64, (number(8).clamp(0, 999_999) * 1000) as u32);
    Some(UNIX_EPOCH + since)
}

impl Evdev {
    /// `dev` holds the `event*` nodes, `sys` their descriptions.
    pub fn new(dev: PathBuf, sys: PathBuf) -> Evdev {
        Evdev {
            dev,
            sys,
            watched: HashMap::new(),
            last: None,
        }
    }

    pub fn system() -> Evdev {
        Evdev::new("/dev/input".into(), "/sys/class/input".into())
    }

    fn open(&self, name: &str) -> Option<Watched> {
        let described = self.sys.join(name).join("device");
        let read = |what: &str| std::fs::read_to_string(described.join(what)).unwrap_or_default();
        let device = read("name");
        if device.trim() == POINTER_NAME || device.trim() == KEYBOARD_NAME {
            return None;
        }
        let file = std::fs::OpenOptions::new()
            .read(true)
            .custom_flags(libc::O_NONBLOCK)
            .open(self.dev.join(name))
            .ok()?;
        Some(Watched {
            file,
            pointer: pointing(&read("capabilities/key")),
        })
    }
}

impl Person for Evdev {
    fn refresh(&mut self) {
        let present: Vec<String> = std::fs::read_dir(&self.dev)
            .into_iter()
            .flatten()
            .flatten()
            .filter_map(|entry| entry.file_name().into_string().ok())
            .filter(|name| name.starts_with("event"))
            .collect();
        self.watched.retain(|name, _| present.contains(name));
        for name in present {
            if !self.watched.contains_key(&name) {
                if let Some(watched) = self.open(&name) {
                    self.watched.insert(name, watched);
                }
            }
        }
    }

    fn idle(&mut self) -> Option<Duration> {
        let mut last = self.last;
        let mut buffer = [0u8; EVENT * 64];
        // A device that stops answering was unplugged; its number may be given to another, which the next refresh opens.
        self.watched.retain(|_, watched| loop {
            match watched.file.read(&mut buffer) {
                Ok(0) => break true,
                Ok(read) => {
                    for event in buffer[..read].as_chunks::<EVENT>().0 {
                        last = last.max(done_by_a_person(event, watched.pointer));
                    }
                }
                Err(error) => break error.kind() == std::io::ErrorKind::WouldBlock,
            }
        });
        self.last = last;
        // A time ahead of the clock (it was set back) counts as just now.
        last.map(|when| SystemTime::now().duration_since(when).unwrap_or_default())
    }
}
