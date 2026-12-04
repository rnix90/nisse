// SPDX-License-Identifier: GPL-2.0-or-later
use nisse_screen::frame::*;

fn solid(w: u32, h: u32, value: u8) -> Frame {
    Frame {
        w,
        h,
        rgb: vec![value; (w * h * 3) as usize],
    }
}

#[test]
fn a_black_picture_is_blank_and_a_desktop_is_not() {
    assert!(is_blank(&solid(1280, 800, 0)));
    let mut one_dot = solid(1280, 800, 0);
    one_dot.rgb[..3].copy_from_slice(&[255, 255, 255]);
    assert!(is_blank(&one_dot), "a stray pixel is still a blanked display");
    assert!(!is_blank(&solid(1280, 800, 60)));
}

#[test]
fn change_is_the_share_of_pixels_that_differ() {
    let before = solid(10, 10, 0);
    let mut after = before.clone();
    for pixel in after.rgb.as_chunks_mut::<3>().0.iter_mut().take(5) {
        pixel[0] = 200;
    }
    assert!((changed_fraction(&before, &after) - 0.05).abs() < 1e-9);
    assert_eq!(changed_fraction(&before, &solid(10, 11, 0)), 1.0);
}

#[test]
fn png_round_trips() {
    let mut frame = solid(3, 2, 10);
    frame.rgb[4] = 250;
    let back = png_decode(&png_encode(&frame).unwrap()).unwrap();
    assert_eq!((back.w, back.h, back.rgb), (3, 2, frame.rgb));
    assert!(png_decode(b"not a picture").is_err());
}

#[test]
fn settling_waits_for_the_screen_to_stop_changing() {
    let mut shade = 0u8;
    let mut next = || {
        // Changes three times, then holds still.
        shade = (shade + 1).min(3);
        Ok(solid(4, 4, shade * 60))
    };
    let outcome = settle_loop(&mut next, &mut |_| {}, &SettleCfg::default()).unwrap();
    assert!(outcome.settled);
    assert_eq!(outcome.frame.rgb[0], 180);
}

#[test]
fn a_screen_that_never_stops_is_returned_unsettled() {
    let mut shade = 0u8;
    let mut next = || {
        shade = shade.wrapping_add(60);
        Ok(solid(4, 4, shade))
    };
    let outcome = settle_loop(&mut next, &mut |_| {}, &SettleCfg::default()).unwrap();
    assert!(!outcome.settled);
}

#[test]
fn a_capture_that_keeps_failing_is_an_error() {
    let mut next = || Err::<Frame, String>("no screen".into());
    let error = settle_loop(&mut next, &mut |_| {}, &SettleCfg::default())
        .err()
        .unwrap();
    assert!(error.contains("no screen"), "{error}");
}
