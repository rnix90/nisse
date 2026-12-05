// SPDX-License-Identifier: GPL-2.0-or-later
//! The eye: a vision model behind Ollama that describes a picture of the screen and finds things on it.

mod common;

use base64::Engine;
use common::{dead_url, said, stand_in};
use nisse_screen::eye::{parse_box, LocateError, OllamaEye};

#[test]
fn a_box_on_the_thousand_grid_becomes_pixels_and_its_center() {
    assert_eq!(parse_box("[400, 450, 600, 550]", 1280, 800), Some((512, 360, 768, 440)));
    for shape in [
        "400,450,600,550",
        "{\"bbox_2d\": [400, 450, 600, 550]}",
        "```json\n[400, 450, 600, 550]\n```",
        "<think>maybe 1 2</think>\n[400, 450, 600, 550]",
        "hm</think>[400, 450, 600, 550]",
    ] {
        assert_eq!(parse_box(shape, 1280, 800), Some((512, 360, 768, 440)), "{shape:?}");
    }
    // the far edge stays on the picture
    assert_eq!(
        parse_box("[900, 900, 1000, 1000]", 1280, 800),
        Some((1152, 720, 1279, 799))
    );
}

#[test]
fn what_is_not_a_box_is_refused() {
    for answer in [
        "",
        "none",
        "There is no such button.",
        "I see 2 buttons at 400, 450, 600, 550",
        "400, 450",
        "[400, 450, 600]",
        "[600, 450, 400, 550]",
        "[400, 450, 600, 1200]",
        "[0, 0, 1000, 900]", // most of the screen: too vague to click
        "<think>400 450 600 550",
    ] {
        assert_eq!(parse_box(answer, 1280, 800), None, "{answer:?}");
    }
}

fn eye(url: &str) -> OllamaEye {
    OllamaEye::new(url.to_string(), "seeing:8b".to_string())
}

#[test]
fn describe_sends_the_picture_to_the_model_and_returns_what_it_says() {
    let server = stand_in(|_| said("<think>x</think> A settings window. "));
    // larger than the size at which curl would ask first before sending
    let png = vec![7u8; 2 * 1024 * 1024];
    assert_eq!(eye(&server.url).describe(&png).unwrap(), "A settings window.");
    let seen = server.seen.lock().unwrap();
    assert_eq!(seen.len(), 1);
    assert_eq!(seen[0].line, "POST /api/chat HTTP/1.1");
    let body = &seen[0].body;
    assert_eq!(body["model"], "seeing:8b");
    assert_eq!(body["stream"], false);
    assert_eq!(body["think"], false);
    let sent = body["messages"][0]["images"][0].as_str().unwrap();
    assert_eq!(base64::engine::general_purpose::STANDARD.decode(sent).unwrap(), png);
}

#[test]
fn locate_names_what_is_looked_for_and_gives_a_point() {
    let server = stand_in(|_| said("[400, 450, 600, 550]"));
    let found = eye(&server.url)
        .locate(b"png", 1280, 800, "the \"Next\" button\n")
        .unwrap();
    assert_eq!((found.x, found.y), (640, 400));
    assert_eq!(found.bbox, (512, 360, 768, 440));
    let prompt = server.seen.lock().unwrap()[0].body["messages"][0]["content"]
        .as_str()
        .unwrap()
        .to_string();
    assert!(prompt.contains("the 'Next' button"), "{prompt}");
}

/// Some vision models a person may point the eye at think before they answer, even when asked not to, and the thinking
/// counts against the answer's budget: with a small one the answer comes back empty.
#[test]
fn a_model_that_thinks_first_is_given_room_to_answer() {
    let server = stand_in(|_| said("[400, 450, 600, 550]"));
    eye(&server.url).locate(b"png", 1280, 800, "x").unwrap();
    eye(&server.url).describe(b"png").unwrap();
    for request in server.seen.lock().unwrap().iter() {
        assert!(request.body["options"]["num_predict"].as_u64().unwrap() >= 2000);
    }
}

#[test]
fn not_there_and_not_reachable_are_told_apart() {
    let server = stand_in(|_| said("none"));
    assert!(matches!(
        eye(&server.url).locate(b"png", 1280, 800, "x"),
        Err(LocateError::NotFound(_))
    ));
    assert!(matches!(
        eye(&dead_url()).locate(b"png", 1280, 800, "x"),
        Err(LocateError::Unavailable(_))
    ));
    let refused = stand_in(|_| (500, r#"{"error":"unable to load model"}"#.to_string()));
    let said = eye(&refused.url).describe(b"png").unwrap_err();
    assert!(said.contains("unable to load model"), "{said}");
    let nonsense = stand_in(|_| (200, "<html>".to_string()));
    assert!(eye(&nonsense.url).describe(b"png").is_err());
    let empty = stand_in(|_| common::said(""));
    assert!(eye(&empty.url).describe(b"png").is_err());
}

#[test]
fn an_address_that_is_not_the_web_is_never_asked() {
    assert!(eye("file:///etc/hostname#").describe(b"png").is_err());
}
