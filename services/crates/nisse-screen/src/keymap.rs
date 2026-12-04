// SPDX-License-Identifier: GPL-2.0-or-later
//! Text to key strokes in the layout that is live (design section 6). The key codes are Linux input event codes, which is
//! what a virtual keyboard sends; the compositor turns them into characters with the same layout.

use std::collections::HashMap;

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

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Layout {
    pub layout: String,
    pub variant: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Stroke {
    /// Held while `key` is pressed, in the order they go down.
    pub mods: Vec<u16>,
    pub key: u16,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum PlanError {
    /// Characters no key of this layout produces (dead keys and compose are not used).
    Unreachable(Vec<char>),
    Layout(String),
}

/// Every character the layout produces, with the fewest modifiers that produce it.
fn table(layout: &Layout) -> Result<HashMap<char, Stroke>, PlanError> {
    let context = xkb::Context::new(xkb::CONTEXT_NO_FLAGS);
    let keymap = xkb::Keymap::new_from_names(
        &context,
        "evdev",
        "pc105",
        &layout.layout,
        &layout.variant,
        None,
        xkb::KEYMAP_COMPILE_NO_FLAGS,
    )
    .ok_or_else(|| PlanError::Layout(format!("the keyboard layout \"{}\" is not known", layout.layout)))?;
    let mut table = HashMap::new();
    for mods in [
        &[][..],
        &[KEY_LEFTSHIFT],
        &[KEY_RIGHTALT],
        &[KEY_LEFTSHIFT, KEY_RIGHTALT],
    ] {
        let mut state = xkb::State::new(&keymap);
        for &held in mods {
            state.update_key(xkb::Keycode::new(u32::from(held) + XKB_OFFSET), xkb::KeyDirection::Down);
        }
        for code in (1u16..120).filter(|c| !KEYPAD.contains(c)) {
            let produced = state.key_get_utf32(xkb::Keycode::new(u32::from(code) + XKB_OFFSET));
            if let Some(c) = char::from_u32(produced).filter(|c| !c.is_control()) {
                table.entry(c).or_insert_with(|| Stroke {
                    mods: mods.to_vec(),
                    key: code,
                });
            }
        }
    }
    Ok(table)
}

/// The strokes that type `text`, or why it cannot be typed. All or nothing.
pub fn plan_text(layout: &Layout, text: &str) -> Result<Vec<Stroke>, PlanError> {
    let table = table(layout)?;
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
            _ => match table.get(&c) {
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
pub fn plan_key(layout: &Layout, chord: &str) -> Result<Stroke, PlanError> {
    let unknown = || PlanError::Layout("that is not a key".into());
    if let Some(stroke) = plan_named(chord) {
        return Ok(stroke);
    }
    let (mut mods, last) = split_chord(chord).ok_or_else(unknown)?;
    let mut chars = last.chars();
    let (Some(c), None) = (chars.next(), chars.next()) else {
        return Err(unknown());
    };
    let found = table(layout)?
        .remove(&c)
        .ok_or_else(|| PlanError::Unreachable(vec![c]))?;
    for needed in found.mods {
        if !mods.contains(&needed) {
            mods.push(needed);
        }
    }
    Ok(Stroke { mods, key: found.key })
}
