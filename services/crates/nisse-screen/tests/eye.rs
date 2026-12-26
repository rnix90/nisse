// SPDX-License-Identifier: GPL-2.0-or-later
//! The eye: a vision model behind Ollama that describes a picture of the screen and finds things on it.

mod common;

use base64::Engine;
use common::{dead_url, said, stand_in};
use nisse_screen::eye::{parse_box, LocateError, OllamaEye, Own};
use std::io::{BufRead, BufReader, Read, Write};
use std::net::TcpListener;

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
fn a_question_nobody_waits_for_has_the_context_of_the_text_questions() {
    let server = stand_in(|_| said("NONE"));
    assert_eq!(eye(&server.url).ask("Any events?", b"png").unwrap(), "NONE");
    let seen = server.seen.lock().unwrap();
    assert_eq!(seen[0].body["options"]["num_ctx"], 4096, "another size makes Ollama load the model anew");
    assert_eq!(seen[0].body["messages"][0]["content"], "Any events?");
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

// nisse's own model server (N-621): a port any program can take once the service is down.

fn me() -> u32 {
    // SAFETY: getuid cannot fail and touches nothing.
    unsafe { libc::getuid() }
}

fn port_of(url: &str) -> u16 {
    url.rsplit(':').next().unwrap().parse().unwrap()
}

/// An eye at `url`, told that nisse's own server has this port and belongs to `owner`.
fn own_eye(url: &str, owner: Option<u32>) -> OllamaEye {
    eye(url).holding(Own {
        port: port_of(url),
        owner,
        mark: std::env::current_exe().unwrap(),
    })
}

#[test]
fn nisses_own_model_is_asked_only_while_its_service_account_holds_the_port() {
    let server = stand_in(|_| said("A settings window."));
    assert_eq!(
        own_eye(&server.url, Some(me())).describe(b"png").unwrap(),
        "A settings window."
    );
    for owner in [Some(me() + 1), None] {
        let why = own_eye(&server.url, owner).describe(b"png").unwrap_err();
        assert!(why.contains("another program"), "{why}");
        assert!(matches!(
            own_eye(&server.url, owner).locate(b"png", 1280, 800, "x"),
            Err(LocateError::Unavailable(_))
        ));
    }
    assert_eq!(server.seen.lock().unwrap().len(), 1, "an impostor is sent nothing");
}

#[test]
fn every_name_for_this_computer_means_nisses_own_server() {
    let server = stand_in(|_| said("A settings window."));
    // review N-812d (S14): the short forms, the mapped form, the trailing dot and the computer's own name reach it too
    let mut names: Vec<String> = ["localhost", "LocalHost", "[::1]", "127.0.0.5", "0.0.0.0", "127.1", "[::ffff:127.0.0.1]", "localhost."]
        .iter()
        .map(|s| s.to_string())
        .collect();
    let host = std::fs::read_to_string("/proc/sys/kernel/hostname").unwrap_or_default().trim().to_string();
    if !host.is_empty() && std::net::ToSocketAddrs::to_socket_addrs(&(host.as_str(), 1)).is_ok() {
        names.push(host);
    }
    for name in &names {
        let url = format!("http://{name}:{}", port_of(&server.url));
        let why = own_eye(&url, Some(me() + 1)).describe(b"png").unwrap_err();
        assert!(why.contains("another program"), "{name}: {why}");
        // and with the right account it is asked at the address its service answers on
        let eye = eye(&url).holding(Own {
            port: port_of(&server.url),
            owner: Some(me()),
            mark: std::env::current_exe().unwrap(),
        });
        assert_eq!(eye.describe(b"png").unwrap(), "A settings window.", "{name}");
    }
}

#[test]
fn a_stopped_model_of_nisses_is_said_to_be_stopped() {
    let url = dead_url();
    let why = own_eye(&url, Some(me())).describe(b"png").unwrap_err();
    assert!(why.contains("not running"), "{why}");
}

#[test]
fn without_nisses_server_installed_anyones_may_be_asked() {
    let server = stand_in(|_| said("A settings window."));
    let theirs = eye(&server.url).holding(Own {
        port: port_of(&server.url),
        owner: None,
        mark: "/nonexistent/.nisse-version".into(),
    });
    assert_eq!(theirs.describe(b"png").unwrap(), "A settings window.");
}

#[test]
fn an_answer_is_dropped_when_the_port_changed_hands_while_it_was_made() {
    // a port below the range the other tests are given: their listeners (SO_REUSEADDR) could otherwise take this one once it is
    // let go, as the same account, and the port would never have changed hands
    let start = 20_000 + (std::process::id() % 5_000) as u16;
    let listener = (0..2_000).find_map(|i| TcpListener::bind(("127.0.0.1", start + i)).ok()).unwrap();
    let url = format!("http://{}", listener.local_addr().unwrap());
    let server = std::thread::spawn(move || {
        let (stream, _) = listener.accept().unwrap();
        drop(listener);
        let mut reader = BufReader::new(stream.try_clone().unwrap());
        let (mut line, mut length) = (String::new(), 0);
        while line != "\r\n" {
            line.clear();
            reader.read_line(&mut line).unwrap();
            if let Some(value) = line.to_ascii_lowercase().strip_prefix("content-length:") {
                length = value.trim().parse().unwrap();
            }
        }
        reader.read_exact(&mut vec![0; length]).unwrap();
        let reply = said("A screen that is not there.").1;
        let mut stream = stream;
        write!(
            stream,
            "HTTP/1.1 200 OK\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{reply}",
            reply.len()
        )
        .unwrap();
    });
    assert!(own_eye(&url, Some(me())).describe(b"png").is_err());
    server.join().unwrap();
}
