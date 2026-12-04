// SPDX-License-Identifier: GPL-2.0-or-later
//! Codes are Linux input event codes: 30 is the A key position, 42 left Shift, 100 AltGr, 29 left Ctrl.
use nisse_screen::keymap::*;

fn us() -> Layout {
    Layout {
        layout: "us".into(),
        variant: String::new(),
    }
}

fn de() -> Layout {
    Layout {
        layout: "de".into(),
        variant: String::new(),
    }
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
    let nosuch = Layout {
        layout: "nosuchlayout".into(),
        variant: String::new(),
    };
    assert!(matches!(plan_text(&nosuch, "a"), Err(PlanError::Layout(_))));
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
