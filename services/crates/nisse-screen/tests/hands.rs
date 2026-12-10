// SPDX-License-Identifier: GPL-2.0-or-later
use std::io;

use nisse_screen::hands::*;
use nisse_screen::keymap::KeyTable;
use nisse_screen::proto::*;

const SCREEN: (u32, u32) = (1280, 800);
const LEFT: u16 = 0x110;
const RIGHT: u16 = 0x111;

/// Records every event; fails the ones `breaks` picks out (a failed event is not recorded).
struct Fake {
    seen: Vec<Event>,
    breaks: fn(&Event) -> bool,
    /// (how many events had gone out, how long the pause was)
    pauses: Vec<(usize, u64)>,
}

impl Fake {
    fn new() -> Fake {
        Fake {
            seen: vec![],
            breaks: |_| false,
            pauses: vec![],
        }
    }
}

impl Device for Fake {
    fn emit(&mut self, event: Event) -> io::Result<()> {
        if (self.breaks)(&event) {
            return Err(io::Error::other("the device went away"));
        }
        self.seen.push(event);
        Ok(())
    }

    fn pause(&mut self, ms: u64) {
        self.pauses.push((self.seen.len(), ms));
    }
}

fn us() -> KeyTable {
    KeyTable::from_names("us", "").unwrap()
}

fn at(kind: ActKind, x: i32, y: i32) -> ActArgs {
    ActArgs {
        x: Some(x),
        y: Some(y),
        ..ActArgs::new(kind)
    }
}

fn typing(text: &str) -> ActArgs {
    ActArgs {
        text: Some(text.into()),
        ..ActArgs::new(ActKind::Type)
    }
}

fn run(fake: &mut Fake, args: &ActArgs) -> Result<(i32, i32), WireError> {
    perform(fake, args, SCREEN, SCREEN, Some(&us()))
}

#[test]
fn a_click_goes_to_the_pixel_of_the_picture() {
    let mut fake = Fake::new();
    assert_eq!(run(&mut fake, &at(ActKind::Click, 640, 397)), Ok((640, 397)));
    assert_eq!(
        fake.seen,
        [
            Event::Move(16396, 16281),
            Event::Button(LEFT, true),
            Event::Button(LEFT, false)
        ]
    );
}

#[test]
fn double_and_right_clicks() {
    let mut fake = Fake::new();
    run(&mut fake, &at(ActKind::DoubleClick, 0, 0)).unwrap();
    let pair = [Event::Button(LEFT, true), Event::Button(LEFT, false)];
    assert_eq!(fake.seen[1..], [pair, pair].concat());
    let mut fake = Fake::new();
    run(&mut fake, &at(ActKind::RightClick, 0, 0)).unwrap();
    assert_eq!(
        fake.seen[1..],
        [Event::Button(RIGHT, true), Event::Button(RIGHT, false)]
    );
}

#[test]
fn a_drag_releases_the_button_even_when_a_move_fails() {
    let mut fake = Fake::new();
    // Every move after the first one fails.
    fake.breaks = |e| matches!(e, Event::Move(x, _) if *x > 20_000);
    let drag = ActArgs {
        x2: Some(1200),
        y2: Some(10),
        ..at(ActKind::Drag, 10, 10)
    };
    assert_eq!(run(&mut fake, &drag).unwrap_err().kind, ErrorKind::Failed);
    assert_eq!(fake.seen.last(), Some(&Event::Button(LEFT, false)));
}

#[test]
fn held_keys_are_released_in_reverse_order_whatever_happens() {
    let mut fake = Fake::new();
    let click = ActArgs {
        modifiers: vec![Modifier::Ctrl, Modifier::Shift],
        ..at(ActKind::Click, 5, 5)
    };
    run(&mut fake, &click).unwrap();
    assert_eq!(fake.seen[..2], [Event::Key(29, true), Event::Key(42, true)]);
    assert_eq!(
        fake.seen[fake.seen.len() - 2..],
        [Event::Key(42, false), Event::Key(29, false)]
    );

    let mut fake = Fake::new();
    fake.breaks = |e| matches!(e, Event::Button(_, true));
    assert!(run(&mut fake, &click).is_err());
    assert_eq!(
        fake.seen[fake.seen.len() - 2..],
        [Event::Key(42, false), Event::Key(29, false)]
    );
}

#[test]
fn a_changed_screen_size_is_stale_and_outside_is_invalid() {
    let mut fake = Fake::new();
    let click = at(ActKind::Click, 5, 5);
    let stale = perform(&mut fake, &click, (1920, 1080), SCREEN, Some(&us())).unwrap_err();
    assert_eq!(stale.kind, ErrorKind::Stale);
    for args in [
        at(ActKind::Click, 1280, 5),
        at(ActKind::Click, -1, 5),
        ActArgs {
            x2: Some(5),
            y2: Some(800),
            ..at(ActKind::Drag, 5, 5)
        },
        ActArgs::new(ActKind::Click),
    ] {
        assert_eq!(run(&mut fake, &args).unwrap_err().kind, ErrorKind::Invalid, "{args:?}");
    }
    assert_eq!(fake.seen, [], "nothing was pressed or moved");
}

#[test]
fn typing_presses_each_key_with_its_modifiers() {
    let mut fake = Fake::new();
    run(&mut fake, &typing("aA")).unwrap();
    assert_eq!(
        fake.seen,
        [
            Event::Key(30, true),
            Event::Key(30, false),
            Event::Key(42, true),
            Event::Key(30, true),
            Event::Key(30, false),
            Event::Key(42, false),
        ]
    );
}

#[test]
fn text_that_cannot_be_typed_types_nothing() {
    let mut fake = Fake::new();
    let snowman: String = ['a', '\u{2603}'].iter().collect();
    let error = run(&mut fake, &typing(&snowman)).unwrap_err();
    assert_eq!(error.kind, ErrorKind::Invalid);
    assert!(error.message.contains('\u{2603}'), "{}", error.message);
    let long = run(&mut fake, &typing(&"a".repeat(501))).unwrap_err();
    assert_eq!(long.kind, ErrorKind::Invalid);
    assert_eq!(fake.seen, []);
}

#[test]
fn an_unknown_layout_types_nothing_but_named_keys_still_work() {
    let mut fake = Fake::new();
    let refused = perform(&mut fake, &typing("a"), SCREEN, SCREEN, None).unwrap_err();
    assert!(refused.message.contains("layout is unknown"), "{}", refused.message);
    let chord = ActArgs {
        key: Some("ctrl+a".into()),
        ..ActArgs::new(ActKind::Key)
    };
    assert!(perform(&mut fake, &chord, SCREEN, SCREEN, None).is_err());
    assert_eq!(fake.seen, []);
    let enter = ActArgs {
        key: Some("Return".into()),
        ..ActArgs::new(ActKind::Key)
    };
    perform(&mut fake, &enter, SCREEN, SCREEN, None).unwrap();
    assert_eq!(fake.seen, [Event::Key(28, true), Event::Key(28, false)]);
}

#[test]
fn scrolling_down_turns_the_wheel_toward_the_person() {
    let mut fake = Fake::new();
    let down = ActArgs {
        dy: Some(3),
        ..at(ActKind::Scroll, 10, 10)
    };
    run(&mut fake, &down).unwrap();
    assert_eq!(fake.seen[1..], [Event::Wheel(-1), Event::Wheel(-1), Event::Wheel(-1)]);
    let too_far = ActArgs {
        dy: Some(51),
        ..ActArgs::new(ActKind::Scroll)
    };
    assert_eq!(run(&mut fake, &too_far).unwrap_err().kind, ErrorKind::Invalid);
}

#[test]
fn waiting_for_the_screen_presses_nothing() {
    let mut fake = Fake::new();
    run(&mut fake, &ActArgs::new(ActKind::WaitSettled)).unwrap();
    assert_eq!(fake.seen, []);
}

/// Measured on a login screen whose on-screen keyboard passed the physical keys on: without waits Shift landed on the
/// wrong letters. Every change of a held modifier gets a wait on both sides.
#[test]
fn a_change_of_modifier_waits_for_the_keys_before_it_and_before_the_keys_after_it() {
    let mut fake = Fake::new();
    run(&mut fake, &typing("aBCd")).unwrap();
    let shift = [Event::Key(42, true), Event::Key(42, false)];
    for (index, event) in fake.seen.iter().enumerate() {
        if shift.contains(event) {
            for side in [index, index + 1] {
                let waited = fake.pauses.iter().any(|&(after, ms)| after == side && ms >= 20);
                assert!(
                    waited,
                    "no pause around {event:?} (event {index}, side {side}): {:?}",
                    fake.pauses
                );
            }
        }
    }
}

// Review N-812d (S11): `echo pw | nisse-secrets store x` saves the newline too. It was typed as an early Return, and then a second
// Return was pressed, which could answer the next dialog; a tab moved the focus. One line end is dropped; any other control
// character is refused before anything is typed.
#[test]
fn a_saved_password_s_line_end_is_dropped_and_other_control_characters_refused() {
    let us = KeyTable::from_names("us", "").unwrap();
    let mut plain = Fake::new();
    type_password(&mut plain, "pw", Some(&us)).unwrap();
    for saved in ["pw\n", "pw\r\n"] {
        let mut fake = Fake::new();
        type_password(&mut fake, saved, Some(&us)).unwrap();
        assert_eq!(fake.seen, plain.seen, "{saved:?}");
    }
    for bad in ["p\tw", "pw\n\n", "p\u{1b}w"] {
        let mut fake = Fake::new();
        assert!(type_password(&mut fake, bad, Some(&us)).is_err(), "{bad:?}");
        assert!(fake.seen.is_empty(), "{bad:?}");
    }
}
