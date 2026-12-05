// SPDX-License-Identifier: GPL-2.0-or-later
//! Codes are Linux input event codes: 30 is the A key position, 42 left Shift, 100 AltGr, 29 left Ctrl.
use nisse_screen::keymap::*;

fn us() -> KeyTable {
    KeyTable::from_names("us", "").unwrap()
}

fn de() -> KeyTable {
    KeyTable::from_names("de", "").unwrap()
}

/// A keymap as a compositor sends it to a program: one text with every layout in it.
fn sent(layouts: &str, variants: &str, options: Option<&str>) -> String {
    use xkbcommon::xkb;
    let context = xkb::Context::new(xkb::CONTEXT_NO_FLAGS);
    xkb::Keymap::new_from_names(
        &context,
        "evdev",
        "pc105",
        layouts,
        variants,
        options.map(str::to_string),
        xkb::KEYMAP_COMPILE_NO_FLAGS,
    )
    .unwrap()
    .get_as_string(xkb::KEYMAP_FORMAT_TEXT_V1)
}

fn stroke(mods: &[u16], key: u16) -> Stroke {
    Stroke {
        mods: mods.to_vec(),
        key,
    }
}

#[test]
fn text_uses_shift_where_the_layout_needs_it() {
    assert_eq!(
        plan_text(&us(), "aA1!").unwrap(),
        [stroke(&[], 30), stroke(&[42], 30), stroke(&[], 2), stroke(&[42], 2)]
    );
}

#[test]
fn the_german_layout_moves_keys() {
    assert_eq!(
        plan_text(&de(), "yz@").unwrap(),
        [stroke(&[], 44), stroke(&[], 21), stroke(&[100], 16)]
    );
}

#[test]
fn newline_and_tab_are_keys() {
    assert_eq!(
        plan_text(&us(), "a\r\n\t").unwrap(),
        [stroke(&[], 30), stroke(&[], 28), stroke(&[], 15)]
    );
}

#[test]
fn the_main_keys_are_used_not_the_number_pad() {
    assert_eq!(
        plan_text(&us(), "+*/7").unwrap(),
        [stroke(&[42], 13), stroke(&[42], 9), stroke(&[], 53), stroke(&[], 8)]
    );
}

#[test]
fn unreachable_characters_are_all_listed_once_and_nothing_is_planned() {
    let snowman = '\u{2603}';
    let sun = '\u{2600}';
    let text: String = ['a', snowman, sun, snowman].iter().collect();
    assert_eq!(plan_text(&us(), &text), Err(PlanError::Unreachable(vec![snowman, sun])));
}

#[test]
fn an_unknown_layout_is_an_error_not_us() {
    assert!(matches!(
        KeyTable::from_names("nosuchlayout", ""),
        Err(PlanError::Layout(_))
    ));
    assert!(matches!(
        KeyTable::from_keymap("not a keymap", 0),
        Err(PlanError::Layout(_))
    ));
}

#[test]
fn a_variant_moves_the_keys() {
    let dvorak = KeyTable::from_names("us", "dvorak").unwrap();
    assert_eq!(plan_text(&dvorak, "os").unwrap(), [stroke(&[], 31), stroke(&[], 39)]);
}

#[test]
fn the_compositors_keymap_gives_the_layout_that_is_chosen() {
    let text = sent("us,de", ",nodeadkeys", None);
    let first = KeyTable::from_keymap(&text, 0).unwrap();
    let second = KeyTable::from_keymap(&text, 1).unwrap();
    assert_eq!(plan_text(&first, "y").unwrap(), [stroke(&[], 21)]);
    assert_eq!(plan_text(&second, "y").unwrap(), [stroke(&[], 44)]);
    // the text may end in the zero byte it is sent with
    assert_eq!(KeyTable::from_keymap(&format!("{text}\0"), 0).unwrap(), first);
    assert!(matches!(KeyTable::from_keymap(&text, 2), Err(PlanError::Layout(_))));
}

#[test]
fn a_modifier_that_changes_the_layout_is_not_used_to_type() {
    let text = sent("us,de", ",", Some("grp:ralt_toggle"));
    let first = KeyTable::from_keymap(&text, 0).unwrap();
    // only the German layout has it: holding AltGr here would change layouts, not type it
    let sharp_s = '\u{df}';
    assert_eq!(
        plan_text(&first, &sharp_s.to_string()),
        Err(PlanError::Unreachable(vec![sharp_s]))
    );
}

#[test]
fn a_table_passed_between_programs_is_checked() {
    let table = us();
    assert_eq!(KeyTable::from_json(&table.to_json()).unwrap(), table);
    for bad in [
        r#"{"a":{"mods":[],"key":116}}"#,
        r#"{"a":{"mods":[],"key":0}}"#,
        r#"{"a":{"mods":[29],"key":30}}"#,
        r#"{"a":{"mods":[],"key":79}}"#,
        "{}",
        "nonsense",
    ] {
        assert!(KeyTable::from_json(bad).is_err(), "{bad}");
    }
}

#[test]
fn chords_name_keys() {
    assert_eq!(plan_key(&us(), "Return").unwrap(), stroke(&[], 28));
    assert_eq!(plan_key(&us(), "escape").unwrap(), stroke(&[], 1));
    assert_eq!(plan_key(&us(), "ctrl+a").unwrap(), stroke(&[29], 30));
    assert_eq!(plan_key(&us(), "alt+F4").unwrap(), stroke(&[56], 62));
    assert_eq!(plan_key(&us(), "ctrl+shift+Tab").unwrap(), stroke(&[29, 42], 15));
    assert_eq!(plan_key(&us(), "super").unwrap(), stroke(&[], 125));
    assert_eq!(plan_key(&us(), "ctrl++").unwrap(), stroke(&[29, 42], 13));
    assert_eq!(plan_key(&de(), "ctrl+z").unwrap(), stroke(&[29], 21));
}

#[test]
fn a_chord_that_means_nothing_is_refused() {
    for chord in ["", "ctrl+", "hyper+a", "Retrun", "ab"] {
        assert!(plan_key(&us(), chord).is_err(), "{chord:?}");
    }
}

#[test]
fn named_keys_need_no_layout() {
    assert_eq!(plan_named("ctrl+Return"), Some(stroke(&[29], 28)));
    assert_eq!(plan_named("Page_Down"), Some(stroke(&[], 109)));
    assert_eq!(plan_named("ctrl+a"), None, "a letter's key depends on the layout");
}

#[test]
fn the_audit_log_knows_the_same_key_names() {
    let names = [
        "ctrl",
        "control",
        "shift",
        "alt",
        "altgr",
        "super",
        "meta",
        "return",
        "enter",
        "tab",
        "escape",
        "esc",
        "backspace",
        "delete",
        "insert",
        "space",
        "up",
        "down",
        "left",
        "right",
        "home",
        "end",
        "page_up",
        "pageup",
        "prior",
        "page_down",
        "pagedown",
        "next",
        "menu",
        "caps_lock",
        "capslock",
        "f1",
        "f10",
        "f11",
        "f12",
        "f13",
        "a",
        "sesame",
        "ctrl+a",
        "ctrl++",
        "Shift+Tab",
        "tab+ctrl",
        "hunter2+x",
        "ctrl+",
    ];
    for name in names {
        let hidden = nisse_audit::hidden_key(name);
        assert_eq!(plan_named(name).is_none(), hidden.is_some(), "{name}");
        assert_eq!(shown_chord(name), hidden.unwrap_or_else(|| name.to_string()), "{name}");
    }
}
