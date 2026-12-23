// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 1: which shell a person gets (docs/superpowers/specs/2026-12-23-ai-native-shell-design.md, "Modes").
use nisse_shellmode::{decide, parse_choice, Base, Choice, Shell, MIN_WIDTH};

fn ai(base: Base) -> Choice {
    Choice { base, ai_native: true }
}

#[test]
fn ai_native_needs_1080() {
    assert_eq!(MIN_WIDTH, 1080);
    assert_eq!(decide(&ai(Base::Traditional), Some(1080)), Shell::AiNative);
    assert_eq!(decide(&ai(Base::Traditional), Some(1920)), Shell::AiNative);
    assert_eq!(decide(&ai(Base::Traditional), Some(1079)), Shell::Traditional);
    assert_eq!(decide(&ai(Base::Traditional), Some(1024)), Shell::Traditional);
}

#[test]
fn unknown_width_never_ai_native() {
    assert_eq!(decide(&ai(Base::Traditional), None), Shell::Traditional);
    assert_eq!(decide(&ai(Base::Handheld), None), Shell::Handheld);
}

#[test]
fn handheld_base_falls_back_to_handheld() {
    assert_eq!(decide(&ai(Base::Handheld), Some(800)), Shell::Handheld);
    assert_eq!(decide(&ai(Base::Handheld), Some(1920)), Shell::AiNative);
}

#[test]
fn preference_off_is_the_base() {
    let off = |base| Choice { base, ai_native: false };
    assert_eq!(decide(&off(Base::Traditional), Some(3840)), Shell::Traditional);
    assert_eq!(decide(&off(Base::Handheld), Some(3840)), Shell::Handheld);
}

#[test]
fn install_answers_map() {
    assert_eq!(parse_choice("ai-native"), Some(Choice { base: Base::Traditional, ai_native: true }));
    assert_eq!(parse_choice("traditional"), Some(Choice { base: Base::Traditional, ai_native: false }));
    assert_eq!(parse_choice("handheld"), Some(Choice { base: Base::Handheld, ai_native: false }));
    assert_eq!(parse_choice(" ai-native\n"), Some(Choice { base: Base::Traditional, ai_native: true }));
    assert_eq!(parse_choice("junk"), None);
    assert_eq!(parse_choice(""), None);
}

#[test]
fn packages_are_the_ids() {
    assert_eq!(Shell::AiNative.package(), "org.nisse.shell");
    assert_eq!(Shell::Traditional.package(), "org.kde.plasma.desktop");
    // Handheld has no shell package of its own until its plan; it runs the traditional one when the Steam session is not the one in use
    assert_eq!(Shell::Handheld.package(), "org.kde.plasma.desktop");
}
