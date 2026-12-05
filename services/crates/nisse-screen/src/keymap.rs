// SPDX-License-Identifier: GPL-2.0-or-later
//! Text to key strokes in the layout that is live (design section 6). The key codes are Linux input event codes, which is
//! what a virtual keyboard sends; the compositor turns them into characters with the same layout. The keys are worked out
//! from the compositor's own keymap, so that variants and options count.

use std::collections::BTreeMap;

use serde::{Deserialize, Serialize};
use xkbcommon::xkb;

const KEY_ENTER: u16 = 28;
const KEY_TAB: u16 = 15;
const KEY_LEFTCTRL: u16 = 29;
const KEY_LEFTSHIFT: u16 = 42;
const KEY_LEFTALT: u16 = 56;
const KEY_RIGHTALT: u16 = 100;
const KEY_LEFTMETA: u16 = 125;
/// XKB key codes are the event codes plus 8.
const XKB_OFFSET: u32 = 8;
/// The number pad, left out so that typing uses the main keys.
const KEYPAD: [u16; 16] = [55, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 98, 117];
/// SysRq and Power: never typed with, whatever a keymap says.
const NEVER: [u16; 2] = [99, 116];

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Stroke {
    /// Held while `key` is pressed, in the order they go down.
    pub mods: Vec<u16>,
    pub key: u16,
}

fn typing_key(code: u16) -> bool {
    (1..120).contains(&code) && !KEYPAD.contains(&code) && !NEVER.contains(&code)
}

/// Which key, with which modifiers, types each character of one layout.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct KeyTable(BTreeMap<char, Stroke>);

fn unreadable() -> PlanError {
    PlanError::Layout("the keyboard layout could not be read".into())
}

impl KeyTable {
    /// The layout by its XKB names.
    pub fn from_names(layout: &str, variant: &str) -> Result<KeyTable, PlanError> {
        let context = xkb::Context::new(xkb::CONTEXT_NO_FLAGS);
        let keymap = xkb::Keymap::new_from_names(
            &context,
            "evdev",
            "pc105",
            layout,
            variant,
            None,
            xkb::KEYMAP_COMPILE_NO_FLAGS,
        )
        .ok_or_else(|| PlanError::Layout(format!("the keyboard layout \"{layout}\" is not known")))?;
        Ok(KeyTable::of(&keymap, 0))
    }

    /// Layout number `group` of a keymap as a compositor sends it.
    pub fn from_keymap(text: &str, group: u32) -> Result<KeyTable, PlanError> {
        let context = xkb::Context::new(xkb::CONTEXT_NO_FLAGS);
        let keymap = xkb::Keymap::new_from_string(
            &context,
            text.trim_end_matches('\0').to_string(),
            xkb::KEYMAP_FORMAT_TEXT_V1,
            xkb::KEYMAP_COMPILE_NO_FLAGS,
        )
        .ok_or_else(unreadable)?;
        if group >= keymap.num_layouts() {
            return Err(unreadable());
        }
        Ok(KeyTable::of(&keymap, group))
    }

    /// Every character the layout produces, with the fewest modifiers that produce it.
    fn of(keymap: &xkb::Keymap, group: u32) -> KeyTable {
        let mut table = BTreeMap::new();
        for mods in [
            &[][..],
            &[KEY_LEFTSHIFT],
            &[KEY_RIGHTALT],
            &[KEY_LEFTSHIFT, KEY_RIGHTALT],
        ] {
            let mut state = xkb::State::new(keymap);
            state.update_mask(0, 0, 0, 0, 0, group);
            for &held in mods {
                state.update_key(xkb::Keycode::new(u32::from(held) + XKB_OFFSET), xkb::KeyDirection::Down);
            }
            // a key that switches layouts when held cannot be used to type in this one
            if state.serialize_layout(xkb::STATE_LAYOUT_EFFECTIVE) != group {
                continue;
            }
            for code in (1u16..120).filter(|c| typing_key(*c)) {
                let produced = state.key_get_utf32(xkb::Keycode::new(u32::from(code) + XKB_OFFSET));
                if let Some(c) = char::from_u32(produced).filter(|c| !c.is_control()) {
                    table.entry(c).or_insert_with(|| Stroke {
                        mods: mods.to_vec(),
                        key: code,
                    });
                }
            }
        }
        KeyTable(table)
    }

    pub fn to_json(&self) -> String {
        serde_json::to_string(&self.0).unwrap_or_default()
    }

    /// A table made by another program: only the keys and modifiers `of` could have put in it are taken.
    pub fn from_json(text: &str) -> Result<KeyTable, PlanError> {
        let table: BTreeMap<char, Stroke> = serde_json::from_str(text.trim()).map_err(|_| unreadable())?;
        let sound = !table.is_empty()
            && table.values().all(|stroke| {
                typing_key(stroke.key) && stroke.mods.iter().all(|m| *m == KEY_LEFTSHIFT || *m == KEY_RIGHTALT)
            });
        sound.then_some(KeyTable(table)).ok_or_else(unreadable)
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum PlanError {
    /// Characters no key of this layout produces (dead keys and compose are not used).
    Unreachable(Vec<char>),
    Layout(String),
}

/// The strokes that type `text`, or why it cannot be typed. All or nothing.
pub fn plan_text(table: &KeyTable, text: &str) -> Result<Vec<Stroke>, PlanError> {
    let mut strokes = Vec::new();
    let mut missing: Vec<char> = Vec::new();
    for c in text.chars() {
        match c {
            '\r' => {}
            '\n' => strokes.push(Stroke {
                mods: vec![],
                key: KEY_ENTER,
            }),
            '\t' => strokes.push(Stroke {
                mods: vec![],
                key: KEY_TAB,
            }),
            _ => match table.0.get(&c) {
                Some(stroke) => strokes.push(stroke.clone()),
                None if !missing.contains(&c) => missing.push(c),
                None => {}
            },
        }
    }
    if missing.is_empty() {
        Ok(strokes)
    } else {
        Err(PlanError::Unreachable(missing))
    }
}

/// A chord as it may be written down: a chord of named keys whole, and otherwise only the modifiers it names. What is not
/// a key may be something typed in the wrong place.
pub fn shown_chord(chord: &str) -> String {
    if plan_named(chord).is_some() {
        return chord.to_string();
    }
    let head = chord.rsplit_once('+').map_or("", |(head, _)| head);
    let mut parts: Vec<&str> = head
        .split('+')
        .filter(|part| !part.is_empty())
        .map(|part| if modifier_code(part).is_some() { part } else { "<other>" })
        .collect();
    parts.push("<char>");
    parts.join("+")
}

fn modifier_code(name: &str) -> Option<u16> {
    match name.to_ascii_lowercase().as_str() {
        "ctrl" | "control" => Some(KEY_LEFTCTRL),
        "shift" => Some(KEY_LEFTSHIFT),
        "alt" => Some(KEY_LEFTALT),
        "altgr" => Some(KEY_RIGHTALT),
        "super" | "meta" => Some(KEY_LEFTMETA),
        _ => None,
    }
}

/// Keys that sit in the same place whatever the layout.
fn named_code(name: &str) -> Option<u16> {
    let name = name.to_ascii_lowercase();
    if let Some(number) = name.strip_prefix('f').and_then(|n| n.parse::<u16>().ok()) {
        return match number {
            1..=10 => Some(58 + number),
            11 => Some(87),
            12 => Some(88),
            _ => None,
        };
    }
    match name.as_str() {
        "return" | "enter" => Some(KEY_ENTER),
        "tab" => Some(KEY_TAB),
        "escape" | "esc" => Some(1),
        "backspace" => Some(14),
        "delete" => Some(111),
        "insert" => Some(110),
        "space" => Some(57),
        "up" => Some(103),
        "down" => Some(108),
        "left" => Some(105),
        "right" => Some(106),
        "home" => Some(102),
        "end" => Some(107),
        "page_up" | "pageup" | "prior" => Some(104),
        "page_down" | "pagedown" | "next" => Some(109),
        "menu" => Some(127),
        "caps_lock" | "capslock" => Some(58),
        other => modifier_code(other),
    }
}

/// `"ctrl+shift+Tab"` as the modifiers and the name of the last key. `"+"` is the plus key.
fn split_chord(chord: &str) -> Option<(Vec<u16>, &str)> {
    let (head, last) = if chord == "+" {
        ("", "+")
    } else if let Some(head) = chord.strip_suffix("++") {
        (head, "+")
    } else {
        chord.rsplit_once('+').unwrap_or(("", chord))
    };
    if last.is_empty() {
        return None;
    }
    let mods = head
        .split('+')
        .filter(|_| !head.is_empty())
        .map(modifier_code)
        .collect::<Option<Vec<_>>>()?;
    Some((mods, last))
}

/// A chord of named keys only, which needs no layout.
pub fn plan_named(chord: &str) -> Option<Stroke> {
    let (mods, last) = split_chord(chord)?;
    Some(Stroke {
        mods,
        key: named_code(last)?,
    })
}

/// A chord such as `Return`, `ctrl+a` or `alt+F4`.
pub fn plan_key(table: &KeyTable, chord: &str) -> Result<Stroke, PlanError> {
    let unknown = || PlanError::Layout("that is not a key".into());
    if let Some(stroke) = plan_named(chord) {
        return Ok(stroke);
    }
    let (mut mods, last) = split_chord(chord).ok_or_else(unknown)?;
    let mut chars = last.chars();
    let (Some(c), None) = (chars.next(), chars.next()) else {
        return Err(unknown());
    };
    let found = table.0.get(&c).ok_or_else(|| PlanError::Unreachable(vec![c]))?;
    for &needed in &found.mods {
        if !mods.contains(&needed) {
            mods.push(needed);
        }
    }
    Ok(Stroke { mods, key: found.key })
}
