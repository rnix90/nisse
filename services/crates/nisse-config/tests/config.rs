// SPDX-License-Identifier: GPL-2.0-or-later
use std::fs;
use std::path::PathBuf;

use nisse_config::{
    claude_env, config_path_from, load, load_eye, Authority, Backend, BackendKind, Config, ConfigError, Eye, EyeSetting,
};

const SAMPLE: &str = r#"
main = "max"

[[backends]]
name = "max"
kind = "max"

[[backends]]
name = "desktop-ollama"
kind = "ollama"
base_url = "http://192.0.2.10:11434"
model = "gpt-oss:20b"

[routes]
vision = "desktop-ollama"
"#;

fn write(name: &str, text: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-config-{}-{name}", std::process::id()));
    fs::create_dir_all(&dir).unwrap();
    let path = dir.join("backends.toml");
    fs::write(&path, text).unwrap();
    path
}

#[test]
fn a_full_config_loads() {
    let cfg = load(&write("full", SAMPLE)).unwrap();
    assert_eq!(cfg.main, "max");
    assert_eq!(cfg.backends.len(), 2);
    assert_eq!(cfg.main_backend().kind, BackendKind::Max);
    let ollama = &cfg.backends[1];
    assert_eq!(ollama.kind, BackendKind::Ollama);
    assert_eq!(ollama.base_url.as_deref(), Some("http://192.0.2.10:11434"));
    assert_eq!(cfg.routes["vision"], "desktop-ollama");
}

#[test]
fn ollama_env_points_claude_at_the_endpoint() {
    let cfg = load(&write("env", SAMPLE)).unwrap();
    let env = claude_env(&cfg.backends[1]);
    let get = |k: &str| env.iter().find(|(name, _)| name == k).map(|(_, v)| v.as_str());
    assert_eq!(get("ANTHROPIC_BASE_URL"), Some("http://192.0.2.10:11434"));
    assert_eq!(get("ANTHROPIC_AUTH_TOKEN"), Some("ollama"));
    assert_eq!(get("ANTHROPIC_API_KEY"), Some(""));
    assert_eq!(get("ANTHROPIC_MODEL"), Some("gpt-oss:20b"));
}

#[test]
fn max_env_is_empty() {
    let b = Backend {
        name: "max".into(),
        kind: BackendKind::Max,
        base_url: None,
        model: None,
        fallback: None,
        tools: None, style: None,
    };
    assert!(claude_env(&b).is_empty());
}

#[test]
fn a_missing_file_is_not_found_and_the_default_is_max() {
    let path = std::env::temp_dir().join("nisse-config-definitely-missing.toml");
    assert!(matches!(load(&path), Err(ConfigError::NotFound)));
    assert_eq!(Config::default_max().main_backend().kind, BackendKind::Max);
}

#[test]
fn an_unknown_main_is_rejected() {
    let text = SAMPLE.replace(r#"main = "max""#, r#"main = "nope""#);
    assert!(matches!(load(&write("main", &text)), Err(ConfigError::UnknownMain(name)) if name == "nope"));
}

#[test]
fn a_route_to_an_unknown_backend_is_rejected() {
    let text = SAMPLE.replace(r#"vision = "desktop-ollama""#, r#"vision = "ghost""#);
    assert!(matches!(
        load(&write("route", &text)),
        Err(ConfigError::UnknownRoute { .. })
    ));
}

#[test]
fn malformed_toml_is_a_parse_error_not_a_panic() {
    assert!(matches!(load(&write("bad", "main = [")), Err(ConfigError::Parse(_))));
}

#[test]
fn config_path_prefers_the_override_then_xdg_config_then_home() {
    assert_eq!(
        config_path_from(Some("/x/b.toml"), Some("/c"), Some("/h")),
        PathBuf::from("/x/b.toml")
    );
    assert_eq!(
        config_path_from(None, Some("/c"), Some("/h")),
        PathBuf::from("/c/nisse/backends.toml")
    );
    assert_eq!(
        config_path_from(None, None, Some("/h")),
        PathBuf::from("/h/.config/nisse/backends.toml")
    );
    assert_eq!(
        config_path_from(Some(""), Some(""), None),
        PathBuf::from("backends.toml")
    );
}

const MAX_ONLY: &str = "main = \"max\"\n[[backends]]\nname = \"max\"\nkind = \"max\"\n";

#[test]
fn authority_defaults_to_autonomous() {
    assert_eq!(
        load(&write("auth-default", MAX_ONLY)).unwrap().authority,
        Authority::Autonomous
    );
    assert_eq!(Config::default_max().authority, Authority::Autonomous);
}

#[test]
fn authority_supervised_is_read_from_the_file() {
    let text = format!("authority = \"supervised\"\n{MAX_ONLY}");
    assert_eq!(
        load(&write("auth-supervised", &text)).unwrap().authority,
        Authority::Supervised
    );
    let text = format!("authority = \"autonomous\"\n{MAX_ONLY}");
    assert_eq!(
        load(&write("auth-autonomous", &text)).unwrap().authority,
        Authority::Autonomous
    );
}

#[test]
fn an_unknown_authority_fails_closed_to_supervised() {
    // A typo must never grant more authority than the user meant.
    for bad in ["autonomus", "AUTONOMOUS", "root", ""] {
        let text = format!("authority = \"{bad}\"\n{MAX_ONLY}");
        let cfg = load(&write("auth-bad", &text)).unwrap();
        assert_eq!(cfg.authority, Authority::Supervised, "authority = {bad:?}");
    }
}

#[test]
fn authority_has_stable_names() {
    assert_eq!(Authority::Autonomous.as_str(), "autonomous");
    assert_eq!(Authority::Supervised.as_str(), "supervised");
}

#[test]
fn the_approval_expiry_defaults_to_fifteen_minutes() {
    assert_eq!(
        load(&write("expiry-default", MAX_ONLY)).unwrap().approval_expiry_secs,
        900
    );
    assert_eq!(Config::default_max().approval_expiry_secs, 900);
}

#[test]
fn the_approval_expiry_is_read_from_the_file() {
    let text = format!("approval_expiry_secs = 120\n{MAX_ONLY}");
    assert_eq!(load(&write("expiry-set", &text)).unwrap().approval_expiry_secs, 120);
}

#[test]
fn a_zero_approval_expiry_is_refused() {
    // Zero would expire every approval the moment it is asked.
    let text = format!("approval_expiry_secs = 0\n{MAX_ONLY}");
    assert!(matches!(
        load(&write("expiry-zero", &text)),
        Err(ConfigError::BadApprovalExpiry)
    ));
}

// ---- the backend model (ledger N-210): a main backend, per-category routes, and three kinds of target

use nisse_config::{Category, Target};

const BASE: &str = r#"
main = "max"

[[backends]]
name = "max"
kind = "max"
"#;

fn with(extra: &str) -> String {
    format!("{BASE}\n{extra}")
}

const LOCAL: &str = r#"
[[backends]]
name = "here"
kind = "ollama"
base_url = "http://127.0.0.1:11436"
model = "gpt-oss:20b"
"#;

const REMOTE: &str = r#"
[[backends]]
name = "desk"
kind = "ollama"
base_url = "http://192.0.2.10:11434"
model = "qwen3-vl:8b"
"#;

#[test]
fn the_categories_have_stable_names() {
    for (name, category) in [
        ("chat", Category::Chat),
        ("vision", Category::Vision),
        ("background", Category::Background),
    ] {
        assert_eq!(Category::parse(name), Some(category));
        assert_eq!(category.as_str(), name);
    }
    assert_eq!(Category::parse("Chat"), None);
    assert_eq!(Category::parse("images"), None);
    assert_eq!(Category::ALL.len(), 3);
}

#[test]
fn a_category_without_a_route_uses_the_main_backend() {
    let cfg = load(&write("route-main", &with(LOCAL))).unwrap();
    for category in Category::ALL {
        assert_eq!(cfg.backend_for(category).name, "max");
    }
}

#[test]
fn a_routed_category_uses_its_backend_and_the_others_keep_the_main() {
    let text = with(&format!(
        "{LOCAL}\n{REMOTE}\n[routes]\nvision = \"desk\"\nbackground = \"here\"\n"
    ));
    let cfg = load(&write("route-some", &text)).unwrap();
    assert_eq!(cfg.backend_for(Category::Vision).name, "desk");
    assert_eq!(cfg.backend_for(Category::Background).name, "here");
    assert_eq!(cfg.backend_for(Category::Chat).name, "max");
}

#[test]
fn chat_can_be_routed_away_from_the_main_too() {
    let text = with(&format!("{LOCAL}\n[routes]\nchat = \"here\"\n"));
    let cfg = load(&write("route-chat", &text)).unwrap();
    assert_eq!(cfg.backend_for(Category::Chat).name, "here");
    assert_eq!(cfg.main_backend().name, "max", "the main backend is still the fallback");
}

#[test]
fn a_route_for_an_unknown_category_is_rejected_not_ignored() {
    let text = with(&format!("{LOCAL}\n[routes]\nimages = \"here\"\n"));
    assert!(matches!(
        load(&write("route-cat", &text)),
        Err(ConfigError::UnknownCategory(name)) if name == "images"
    ));
}

#[test]
fn the_three_targets_are_told_apart() {
    let text = with(&format!("{LOCAL}\n{REMOTE}"));
    let cfg = load(&write("targets", &text)).unwrap();
    let target = |name: &str| cfg.backends.iter().find(|b| b.name == name).unwrap().target();
    assert_eq!(target("max"), Target::MaxAccount);
    assert_eq!(target("here"), Target::LocalOllama);
    assert_eq!(target("desk"), Target::RemoteOllama);
}

#[test]
fn local_means_this_machine_in_every_spelling() {
    for url in [
        "http://localhost:11434",
        "http://127.0.0.1:11436",
        "http://127.1.2.3:11434",
        "http://[::1]:11434",
        "http://LOCALHOST:11434/",
    ] {
        let text = with(&format!(
            "[[backends]]\nname = \"x\"\nkind = \"ollama\"\nbase_url = \"{url}\"\nmodel = \"m\"\n"
        ));
        let cfg = load(&write("local-spelling", &text)).unwrap();
        assert_eq!(cfg.backends[1].target(), Target::LocalOllama, "{url}");
    }
    for url in [
        "http://192.0.2.10:11434",
        "https://ollama.example.net",
        "http://10.0.0.5",
    ] {
        let text = with(&format!(
            "[[backends]]\nname = \"x\"\nkind = \"ollama\"\nbase_url = \"{url}\"\nmodel = \"m\"\n"
        ));
        let cfg = load(&write("remote-spelling", &text)).unwrap();
        assert_eq!(cfg.backends[1].target(), Target::RemoteOllama, "{url}");
    }
}

#[test]
fn an_ollama_backend_needs_an_address_and_a_model() {
    let no_url = with("[[backends]]\nname = \"x\"\nkind = \"ollama\"\nmodel = \"m\"\n");
    assert!(matches!(
        load(&write("no-url", &no_url)),
        Err(ConfigError::MissingField { backend, field }) if backend == "x" && field == "base_url"
    ));
    let no_model = with("[[backends]]\nname = \"x\"\nkind = \"ollama\"\nbase_url = \"http://localhost:11434\"\n");
    assert!(matches!(
        load(&write("no-model", &no_model)),
        Err(ConfigError::MissingField { backend, field }) if backend == "x" && field == "model"
    ));
    let empty = with("[[backends]]\nname = \"x\"\nkind = \"ollama\"\nbase_url = \"\"\nmodel = \"m\"\n");
    assert!(matches!(
        load(&write("empty-url", &empty)),
        Err(ConfigError::MissingField { .. })
    ));
}

#[test]
fn an_address_that_is_not_a_web_address_is_rejected() {
    for url in [
        "192.0.2.10:11434",
        "ftp://host",
        "http://",
        "not a url",
        "file:///etc/passwd",
    ] {
        let text = with(&format!(
            "[[backends]]\nname = \"x\"\nkind = \"ollama\"\nbase_url = \"{url}\"\nmodel = \"m\"\n"
        ));
        assert!(
            matches!(load(&write("bad-url", &text)), Err(ConfigError::BadUrl { .. })),
            "{url} was accepted"
        );
    }
}

#[test]
fn a_max_backend_takes_no_address() {
    let text = "main = \"m\"\n[[backends]]\nname = \"m\"\nkind = \"max\"\nbase_url = \"http://x\"\n";
    assert!(matches!(
        load(&write("max-url", text)),
        Err(ConfigError::MaxWithAddress(name)) if name == "m"
    ));
}

#[test]
fn backend_names_must_be_unique_and_not_empty() {
    let dup = with("[[backends]]\nname = \"max\"\nkind = \"max\"\n");
    assert!(matches!(
        load(&write("dup", &dup)),
        Err(ConfigError::DuplicateBackend(name)) if name == "max"
    ));
    let empty = "main = \"\"\n[[backends]]\nname = \"\"\nkind = \"max\"\n";
    assert!(matches!(load(&write("empty-name", empty)), Err(ConfigError::EmptyName)));
}

#[test]
fn the_default_config_routes_everything_to_max() {
    let cfg = Config::default_max();
    for category in Category::ALL {
        assert_eq!(cfg.backend_for(category).target(), Target::MaxAccount);
    }
}

#[test]
fn the_target_has_stable_names_for_clients() {
    assert_eq!(Target::MaxAccount.as_str(), "max-account");
    assert_eq!(Target::LocalOllama.as_str(), "local-ollama");
    assert_eq!(Target::RemoteOllama.as_str(), "remote-ollama");
}

// ---- fallbacks (ledger N-212 decision, N-213): a backend can name the backend to step up to when it is not reachable

const THREE: &str = r#"
main = "max"

[[backends]]
name = "max"
kind = "max"

[[backends]]
name = "here"
kind = "ollama"
base_url = "http://127.0.0.1:11436"
model = "gpt-oss:20b"
fallback = "desk"

[[backends]]
name = "desk"
kind = "ollama"
base_url = "http://192.0.2.10:11434"
model = "qwen3-vl:8b"
fallback = "max"
"#;

#[test]
fn a_backend_can_name_a_fallback_and_the_chain_is_followed_in_order() {
    let cfg = load(&write("fb-chain", THREE)).unwrap();
    let here = cfg.backends.iter().find(|b| b.name == "here").unwrap();
    let names: Vec<&str> = cfg.fallback_chain(here).iter().map(|b| b.name.as_str()).collect();
    assert_eq!(names, ["desk", "max"]);
    let max = cfg.backends.iter().find(|b| b.name == "max").unwrap();
    assert!(cfg.fallback_chain(max).is_empty(), "no fallback named means none");
}

#[test]
fn fallbacks_are_on_unless_the_file_says_off() {
    assert!(load(&write("fb-default", THREE)).unwrap().fallback_enabled);
    let on = format!("fallback = \"on\"\n{THREE}");
    assert!(load(&write("fb-on", &on)).unwrap().fallback_enabled);
    let off = format!("fallback = \"off\"\n{THREE}");
    assert!(!load(&write("fb-off", &off)).unwrap().fallback_enabled);
}

#[test]
fn a_fallback_setting_that_is_not_exactly_on_fails_closed_to_off() {
    // an automatic step-up can send work off the machine, so a typo must not switch it on
    for bad in [
        "fallback = \"ON \"\n",
        "fallback = \"yes\"\n",
        "fallback = true\n",
        "fallback = 1\n",
    ] {
        let text = format!("{bad}{THREE}");
        assert!(!load(&write("fb-typo", &text)).unwrap().fallback_enabled, "{bad}");
    }
}

#[test]
fn switching_fallbacks_off_leaves_the_chain_empty() {
    let off = format!("fallback = \"off\"\n{THREE}");
    let cfg = load(&write("fb-off-chain", &off)).unwrap();
    let here = cfg.backends.iter().find(|b| b.name == "here").unwrap();
    assert!(cfg.fallback_chain(here).is_empty());
}

#[test]
fn a_fallback_to_an_unknown_backend_is_rejected() {
    let text = THREE.replace("fallback = \"desk\"", "fallback = \"ghost\"");
    assert!(matches!(
        load(&write("fb-unknown", &text)),
        Err(ConfigError::UnknownFallback { backend, fallback }) if backend == "here" && fallback == "ghost"
    ));
}

#[test]
fn a_backend_cannot_be_its_own_fallback_and_a_loop_is_rejected() {
    let own = THREE.replace("fallback = \"desk\"", "fallback = \"here\"");
    assert!(matches!(
        load(&write("fb-own", &own)),
        Err(ConfigError::FallbackLoop(name)) if name == "here"
    ));
    let looped = THREE.replace("fallback = \"max\"", "fallback = \"here\"");
    assert!(matches!(
        load(&write("fb-loop", &looped)),
        Err(ConfigError::FallbackLoop(_))
    ));
}

#[test]
fn a_max_backend_may_name_a_fallback_too() {
    let text = format!("{THREE}\n[[backends]]\nname = \"spare\"\nkind = \"max\"\n").replace(
        "name = \"max\"\nkind = \"max\"",
        "name = \"max\"\nkind = \"max\"\nfallback = \"spare\"",
    );
    let cfg = load(&write("fb-max", &text)).unwrap();
    let max = cfg.backends.iter().find(|b| b.name == "max").unwrap();
    assert_eq!(cfg.fallback_chain(max).len(), 1);
}

// ---- where a backend is, as a connection (N-213: the reachability probe connects there)

#[test]
fn an_ollama_address_becomes_a_host_a_port_and_whether_it_is_https() {
    let cases = [
        ("http://192.0.2.10:11434", "192.0.2.10", 11434, false),
        ("http://localhost", "localhost", 80, false),
        ("https://ollama.example.net", "ollama.example.net", 443, true),
        ("https://ollama.example.net:8443/", "ollama.example.net", 8443, true),
        ("http://[::1]:11434/path?x=1", "::1", 11434, false),
        ("HTTP://User:pw@Desk.Example.Net:9/x", "desk.example.net", 9, false),
    ];
    for (url, host, port, tls) in cases {
        let b = Backend {
            name: "x".into(),
            kind: BackendKind::Ollama,
            base_url: Some(url.into()),
            model: Some("m".into()),
            fallback: None,
            tools: None, style: None,
        };
        let e = b.endpoint().unwrap_or_else(|| panic!("{url} has no endpoint"));
        assert_eq!((e.host.as_str(), e.port, e.tls), (host, port, tls), "{url}");
    }
}

#[test]
fn a_max_backend_or_a_bad_address_has_no_endpoint() {
    let max = Backend {
        name: "m".into(),
        kind: BackendKind::Max,
        base_url: None,
        model: None,
        fallback: None,
        tools: None, style: None,
    };
    assert!(max.endpoint().is_none());
    for url in ["", "nothing", "http://", "http://host:notaport", "http://host:99999"] {
        let b = Backend {
            name: "x".into(),
            kind: BackendKind::Ollama,
            base_url: Some(url.into()),
            model: Some("m".into()),
            fallback: None,
            tools: None, style: None,
        };
        assert!(b.endpoint().is_none(), "{url}");
    }
}

// ---- reading and writing the config as a whole (ledger N-216: the settings panel edits it)

use nisse_config::parse;

fn full() -> Config {
    parse(&format!(
        "authority = \"supervised\"\napproval_expiry_secs = 300\nfallback = \"off\"\n{THREE}\n[routes]\nvision = \"desk\"\nbackground = \"here\"\n"
    ))
    .unwrap()
}

#[test]
fn parse_is_load_without_the_file() {
    assert_eq!(parse(THREE).unwrap().backends.len(), 3);
    assert!(matches!(parse("main = ["), Err(ConfigError::Parse(_))));
    assert!(matches!(
        parse("main = \"ghost\"\n[[backends]]\nname = \"a\"\nkind = \"max\"\n"),
        Err(ConfigError::UnknownMain(_))
    ));
}

#[test]
fn a_config_written_as_toml_reads_back_the_same() {
    let cfg = full();
    let text = cfg.to_toml();
    let again = parse(&text).unwrap_or_else(|e| panic!("{e}\n{text}"));
    assert_eq!(again, cfg);
}

#[test]
fn the_written_toml_is_ascii_says_who_wrote_it_and_keeps_the_top_keys_first() {
    let text = full().to_toml();
    assert!(text.is_ascii());
    assert!(text.starts_with("# Written by nisse"), "{text}");
    let first_table = text.find("[[backends]]").unwrap();
    for key in ["authority =", "approval_expiry_secs =", "fallback =", "main ="] {
        assert!(
            text.find(key).unwrap() < first_table,
            "{key} must come before the tables:\n{text}"
        );
    }
}

#[test]
fn awkward_text_in_names_and_models_is_escaped_and_survives() {
    let text = "main = \"a\"\n[[backends]]\nname = \"a\"\nkind = \"ollama\"\nbase_url = \"http://127.0.0.1:11436\"\nmodel = \"quote\\\"back\\\\slash\"\n";
    let cfg = parse(text).unwrap();
    assert_eq!(cfg.backends[0].model.as_deref(), Some("quote\"back\\slash"));
    assert_eq!(parse(&cfg.to_toml()).unwrap(), cfg);
}

#[test]
fn the_default_config_round_trips() {
    let cfg = Config::default_max();
    assert_eq!(parse(&cfg.to_toml()).unwrap(), cfg);
}

#[test]
fn json_has_the_shape_the_settings_panel_edits() {
    let v = full().to_json();
    assert_eq!(v["authority"], "supervised");
    assert_eq!(v["approval_expiry_secs"], 300);
    assert_eq!(v["fallback"], false);
    assert_eq!(v["main"], "max");
    assert_eq!(v["backends"][1]["name"], "here");
    assert_eq!(v["backends"][1]["kind"], "ollama");
    assert_eq!(v["backends"][1]["fallback"], "desk");
    assert!(v["backends"][0]["base_url"].is_null());
    assert_eq!(v["routes"]["vision"], "desk");
    assert_eq!(
        v["targets"]["here"], "local-ollama",
        "each backend's target is told for display"
    );
}

#[test]
fn json_that_the_panel_sends_becomes_a_checked_config() {
    let cfg = full();
    let back = Config::from_json(&cfg.to_json()).unwrap();
    assert_eq!(back, cfg);
}

#[test]
fn json_is_checked_like_the_file_is() {
    let mut v = full().to_json();
    v["main"] = serde_json::json!("ghost");
    assert!(matches!(Config::from_json(&v), Err(ConfigError::UnknownMain(_))));
    let mut v = full().to_json();
    v["routes"]["images"] = serde_json::json!("here");
    assert!(matches!(Config::from_json(&v), Err(ConfigError::UnknownCategory(_))));
    let mut v = full().to_json();
    v["backends"][1]["base_url"] = serde_json::json!("not a url");
    assert!(matches!(Config::from_json(&v), Err(ConfigError::BadUrl { .. })));
    let mut v = full().to_json();
    v["approval_expiry_secs"] = serde_json::json!(0);
    assert!(matches!(Config::from_json(&v), Err(ConfigError::BadApprovalExpiry)));
}

#[test]
fn json_of_the_wrong_shape_is_an_error_not_a_panic() {
    for bad in [
        serde_json::json!(null),
        serde_json::json!([]),
        serde_json::json!({}),
        serde_json::json!({"main": 5, "backends": []}),
        serde_json::json!({"main": "a", "backends": "x"}),
        serde_json::json!({"main": "a", "backends": [{"name": "a", "kind": "quantum"}]}),
        serde_json::json!({"main": "a", "backends": [{"kind": "max"}]}),
        serde_json::json!({"main": "a", "backends": [{"name": "a", "kind": "max"}], "routes": []}),
    ] {
        assert!(Config::from_json(&bad).is_err(), "{bad}");
    }
}

#[test]
fn the_panel_may_leave_optional_fields_out() {
    let v = serde_json::json!({"main": "a", "backends": [{"name": "a", "kind": "max"}]});
    let cfg = Config::from_json(&v).unwrap();
    assert_eq!(cfg.authority, Authority::Autonomous);
    assert_eq!(cfg.approval_expiry_secs, 900);
    assert!(cfg.fallback_enabled);
    assert!(cfg.routes.is_empty());
}

#[test]
fn authority_in_json_follows_the_fail_closed_rule() {
    let v = serde_json::json!({"main": "a", "backends": [{"name": "a", "kind": "max"}], "authority": "AUTONOMOUS"});
    assert_eq!(Config::from_json(&v).unwrap().authority, Authority::Supervised);
}

// The eye (N-621): which model looks at the screen for the AI.

const EYE_FILE: &str = "kind = \"ollama\"\nbase_url = \"http://127.0.0.1:11436\"\nmodel = \"seeing:8b\"\n";

fn eye_files(name: &str, user: Option<&str>, system: Option<&str>) -> (PathBuf, PathBuf) {
    let dir = std::env::temp_dir().join(format!("nisse-eye-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    let (u, s) = (dir.join("backends.toml"), dir.join("eye.toml"));
    if let Some(text) = user {
        fs::write(&u, text).unwrap();
    }
    if let Some(text) = system {
        fs::write(&s, text).unwrap();
    }
    (u, s)
}

fn eye_of(name: &str, user: Option<&str>, system: Option<&str>) -> Result<EyeSetting, ConfigError> {
    let (u, s) = eye_files(name, user, system);
    load_eye(&u, &s)
}

fn model(setting: &EyeSetting) -> (&str, &str) {
    match &setting.eye {
        Eye::Model(b) => (b.base_url.as_deref().unwrap(), b.model.as_deref().unwrap()),
        Eye::Claude => panic!("expected a model eye"),
    }
}

#[test]
fn with_nothing_set_the_eye_is_claude() {
    let setting = eye_of("none", None, None).unwrap();
    assert_eq!(setting.eye, Eye::Claude);
    assert!(setting.pictures);
}

#[test]
fn the_vision_route_is_the_eye() {
    let setting = eye_of("route", Some(SAMPLE), None).unwrap();
    assert_eq!(model(&setting), ("http://192.0.2.10:11434", "gpt-oss:20b"));
}

#[test]
fn without_a_vision_route_the_system_eye_applies_and_not_the_main_backend() {
    let local_main = "main = \"l\"\n[[backends]]\nname = \"l\"\nkind = \"ollama\"\nbase_url = \"http://127.0.0.1:1\"\nmodel = \"m\"\n";
    assert_eq!(eye_of("main", Some(local_main), None).unwrap().eye, Eye::Claude);
    let setting = eye_of("system", Some(local_main), Some(EYE_FILE)).unwrap();
    assert_eq!(model(&setting), ("http://127.0.0.1:11436", "seeing:8b"));
    assert_eq!(
        model(&eye_of("system-only", None, Some(EYE_FILE)).unwrap()).1,
        "seeing:8b"
    );
}

#[test]
fn a_vision_route_to_the_max_account_beats_a_system_model() {
    let chosen = "main = \"max\"\n[[backends]]\nname = \"max\"\nkind = \"max\"\n[routes]\nvision = \"max\"\n";
    assert_eq!(eye_of("max", Some(chosen), Some(EYE_FILE)).unwrap().eye, Eye::Claude);
}

#[test]
fn never_sending_pictures_is_read() {
    let off = format!("eye_pictures = false\n{SAMPLE}");
    assert!(!eye_of("off", Some(&off), None).unwrap().pictures);
}

#[test]
fn a_broken_eye_setting_is_an_error_and_never_claude() {
    for (name, user, system) in [
        ("user", Some("main = "), None),
        ("user-over-system", Some("main = "), Some(EYE_FILE)),
        ("system", None, Some("kind = ")),
        (
            "no-model",
            None,
            Some("kind = \"ollama\"\nbase_url = \"http://127.0.0.1:11436\"\n"),
        ),
        (
            "bad-url",
            None,
            Some("kind = \"ollama\"\nbase_url = \"file:///etc\"\nmodel = \"m\"\n"),
        ),
        (
            "word",
            Some("eye_pictures = \"no\"\nmain = \"max\"\n[[backends]]\nname = \"max\"\nkind = \"max\"\n"),
            None,
        ),
    ] {
        assert!(eye_of(name, user, system).is_err(), "{name}");
    }
}

#[test]
fn never_sending_pictures_survives_a_save_from_the_panel() {
    let off = format!("eye_pictures = false\n{SAMPLE}");
    let cfg = nisse_config::parse(&off).unwrap();
    assert!(!nisse_config::parse(&cfg.to_toml()).unwrap().eye_pictures);
    assert_eq!(cfg.to_json()["eye_pictures"], serde_json::json!(false));
    assert!(!Config::from_json(&cfg.to_json()).unwrap().eye_pictures);
    // and the ordinary case writes nothing new into the file
    let plain = nisse_config::parse(SAMPLE).unwrap();
    assert!(plain.eye_pictures && !plain.to_toml().contains("eye_pictures"));
    let mut v = plain.to_json();
    v["eye_pictures"] = serde_json::json!("no");
    assert!(Config::from_json(&v).is_err());
}

// ---- N-921b: the signed-in provider CLIs (Codex, Antigravity, Grok Build) ----

const PROVIDERS: &str = r#"
main = "max"

[[backends]]
name = "max"
kind = "max"

[[backends]]
name = "openai"
kind = "codex"
model = "gpt-5"

[[backends]]
name = "google"
kind = "antigravity"

[[backends]]
name = "xai"
kind = "grok"
fallback = "max"
"#;

#[test]
fn the_provider_cli_kinds_load() {
    let cfg = parse(PROVIDERS).unwrap();
    let kinds: Vec<BackendKind> = cfg.backends.iter().map(|b| b.kind).collect();
    assert_eq!(kinds, [BackendKind::Max, BackendKind::Codex, BackendKind::Antigravity, BackendKind::Grok]);
    assert_eq!(cfg.backends[1].model.as_deref(), Some("gpt-5"));
    assert_eq!(cfg.backends[2].model, None);
}

#[test]
fn a_provider_cli_is_a_cloud_account_target() {
    let cfg = parse(PROVIDERS).unwrap();
    for b in &cfg.backends[1..] {
        assert_eq!(b.target(), Target::ProviderAccount);
        assert_eq!(b.target().as_str(), "provider-account");
        assert_eq!(b.endpoint(), None, "a provider CLI has no address to probe");
    }
}

#[test]
fn a_provider_cli_takes_no_address() {
    for kind in ["codex", "antigravity", "grok"] {
        let text = format!(
            "main = \"p\"\n[[backends]]\nname = \"p\"\nkind = \"{kind}\"\nbase_url = \"http://192.0.2.1:1\"\n"
        );
        assert!(
            matches!(parse(&text), Err(ConfigError::ProviderWithAddress(name)) if name == "p"),
            "{kind} must refuse a base_url"
        );
    }
}

#[test]
fn a_provider_cli_is_not_pointed_at_by_claude_env() {
    let cfg = parse(PROVIDERS).unwrap();
    for b in &cfg.backends[1..] {
        assert!(claude_env(b).is_empty(), "{} is not driven through Claude Code", b.name);
    }
}

#[test]
fn the_provider_kinds_survive_toml_and_json() {
    let cfg = parse(PROVIDERS).unwrap();
    assert_eq!(parse(&cfg.to_toml()).unwrap(), cfg);
    assert_eq!(Config::from_json(&cfg.to_json()).unwrap(), cfg);
}

#[test]
fn the_eye_cannot_be_a_provider_cli() {
    let text = format!("{PROVIDERS}\n[routes]\nvision = \"openai\"\n");
    assert!(matches!(parse(&text), Err(ConfigError::EyeNeedsPictureBackend(_))));
}

#[test]
fn an_unknown_kind_is_still_refused() {
    let text = "main = \"p\"\n[[backends]]\nname = \"p\"\nkind = \"cursor\"\n";
    assert!(matches!(parse(text), Err(ConfigError::Parse(_))));
}

// ---- N-921f: Other API Key (a key-only provider through Claude Code) ----

const API: &str = r#"
main = "max"

[[backends]]
name = "max"
kind = "max"

[[backends]]
name = "deepseek"
kind = "api"
base_url = "https://api.deepseek.com/anthropic"
model = "deepseek-chat"
fallback = "max"
"#;

#[test]
fn an_api_backend_loads_and_goes_to_a_provider_account() {
    let cfg = parse(API).unwrap();
    let b = &cfg.backends[1];
    assert_eq!(b.kind, BackendKind::Api);
    assert_eq!(b.target(), Target::ProviderAccount);
    assert_eq!(b.endpoint(), None, "a company's web address is not probed");
    assert!(!BackendKind::Api.is_provider_cli(), "it is driven through Claude Code, not its own CLI");
}

#[test]
fn an_api_backend_needs_an_address_and_a_model() {
    let no_url = "main = \"d\"\n[[backends]]\nname = \"d\"\nkind = \"api\"\nmodel = \"m\"\n";
    assert!(matches!(parse(no_url), Err(ConfigError::MissingField { field: "base_url", .. })));
    let no_model = "main = \"d\"\n[[backends]]\nname = \"d\"\nkind = \"api\"\nbase_url = \"https://example.invalid/anthropic\"\n";
    assert!(matches!(parse(no_model), Err(ConfigError::MissingField { field: "model", .. })));
    let bad_url = "main = \"d\"\n[[backends]]\nname = \"d\"\nkind = \"api\"\nbase_url = \"ftp://x\"\nmodel = \"m\"\n";
    assert!(matches!(parse(bad_url), Err(ConfigError::BadUrl { .. })));
}

#[test]
fn an_api_backend_points_claude_code_at_the_address_with_the_key_it_is_given() {
    let cfg = parse(API).unwrap();
    let b = &cfg.backends[1];
    let env = nisse_config::claude_env_with_key(b, Some("sk-test-123"));
    let get = |k: &str| env.iter().find(|(n, _)| n == k).map(|(_, v)| v.as_str());
    assert_eq!(get("ANTHROPIC_BASE_URL"), Some("https://api.deepseek.com/anthropic"));
    assert_eq!(get("ANTHROPIC_AUTH_TOKEN"), Some("sk-test-123"));
    assert_eq!(get("ANTHROPIC_MODEL"), Some("deepseek-chat"));
    assert_eq!(get("ANTHROPIC_API_KEY"), Some(""), "a login's own key must not be sent to another company");
}

#[test]
fn the_key_is_never_part_of_the_config() {
    let cfg = parse(API).unwrap();
    let text = cfg.to_toml() + &cfg.to_json().to_string();
    assert!(!text.contains("sk-"), "no key field exists");
    assert!(text.contains("api"));
    assert_eq!(parse(&cfg.to_toml()).unwrap(), cfg);
    assert_eq!(Config::from_json(&cfg.to_json()).unwrap(), cfg);
}

#[test]
fn the_wallet_name_of_a_key_follows_the_backend_name() {
    let cfg = parse(API).unwrap();
    assert_eq!(cfg.backends[1].key_secret().as_deref(), Some("api-key-deepseek"));
    assert_eq!(cfg.backends[0].key_secret(), None, "only an api backend has a key");
    let upper = parse(&API.replace("deepseek\"\nkind", "Deep Seek 2\"\nkind")).unwrap();
    assert_eq!(upper.backends[1].key_secret().as_deref(), Some("api-key-deep-seek-2"));
}

#[test]
fn the_eye_cannot_be_an_api_backend() {
    let text = format!("{API}\n[routes]\nvision = \"deepseek\"\n");
    assert!(matches!(parse(&text), Err(ConfigError::EyeNeedsPictureBackend(_))));
}

#[test]
fn the_panel_is_told_each_api_keys_wallet_name_and_never_the_key() {
    let json = parse(API).unwrap().to_json();
    assert_eq!(json["backends"][1]["key_secret"], "api-key-deepseek");
    assert!(json["backends"][0]["key_secret"].is_null(), "only an api backend has one");
}

// N-923d: the backend the AI steps down to when the internet is away.
const OFFLINE_SAMPLE: &str = r#"
main = "max"
offline = "local"

[[backends]]
name = "max"
kind = "max"

[[backends]]
name = "local"
kind = "ollama"
base_url = "http://127.0.0.1:11436"
model = "qwen3-vl:2b-instruct"
"#;

#[test]
fn the_offline_backend_is_read_and_defaults_to_none() {
    let cfg = load(&write("offline-on", OFFLINE_SAMPLE)).unwrap();
    assert_eq!(cfg.offline.as_deref(), Some("local"));
    assert_eq!(cfg.offline_backend().map(|b| b.name.as_str()), Some("local"));
    let plain = load(&write("offline-none", SAMPLE)).unwrap();
    assert_eq!(plain.offline, None);
    assert!(plain.offline_backend().is_none());
}

#[test]
fn an_offline_backend_that_does_not_exist_is_rejected() {
    let text = OFFLINE_SAMPLE.replace("offline = \"local\"", "offline = \"nowhere\"");
    let err = load(&write("offline-unknown", &text)).unwrap_err();
    assert!(matches!(err, ConfigError::UnknownOffline(ref n) if n == "nowhere"), "{err:?}");
}

#[test]
fn an_offline_backend_must_be_an_ollama_one() {
    // the Max account needs the internet itself: stepping down to it would not help
    let text = OFFLINE_SAMPLE.replace("offline = \"local\"", "offline = \"max\"");
    let err = load(&write("offline-max", &text)).unwrap_err();
    assert!(matches!(err, ConfigError::OfflineNeedsOllama(ref n) if n == "max"), "{err:?}");
}

#[test]
fn the_offline_backend_survives_toml_and_json_round_trips() {
    let cfg = load(&write("offline-rt", OFFLINE_SAMPLE)).unwrap();
    let again = load(&write("offline-rt2", &cfg.to_toml())).unwrap();
    assert_eq!(again.offline.as_deref(), Some("local"));
    let json = Config::from_json(&cfg.to_json()).unwrap();
    assert_eq!(json.offline.as_deref(), Some("local"));
    // and a config with none writes no key at all
    let plain = load(&write("offline-rt3", SAMPLE)).unwrap();
    assert!(!plain.to_toml().contains("offline"));
}

fn api_at(url: &str) -> Backend {
    Backend {
        name: "x".into(),
        kind: BackendKind::Api,
        base_url: Some(url.into()),
        model: Some("m".into()),
        fallback: None,
        tools: None, style: None,
    }
}

#[test]
fn which_backends_need_the_internet() {
    let cfg = load(&write("needs-net", OFFLINE_SAMPLE)).unwrap();
    assert!(cfg.backends[0].needs_internet(), "the Max account does");
    assert!(!cfg.backends[1].needs_internet(), "Ollama is on this computer or the home network");
    for url in ["https://api.deepseek.com/anthropic", "http://gateway.example:4000", "http://8.8.8.8:4000"] {
        assert!(api_at(url).needs_internet(), "{url}");
    }
    for url in ["http://192.168.1.5:4000", "http://10.0.0.2:4000", "http://127.0.0.1:4000", "http://169.254.1.1:4000", "http://[::1]:4000"] {
        assert!(!api_at(url).needs_internet(), "{url}");
    }
}

// N-923d: the system's default config, shipped by the local model's package, is what a person who has set nothing up gets.
fn shipped_default() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-local-model/backends.toml")
}

#[test]
fn the_shipped_default_config_is_valid_and_steps_down_to_the_baked_in_model() {
    let cfg = load(&shipped_default()).expect("the shipped backends.toml loads");
    assert_eq!(cfg.main, "max");
    assert_eq!(cfg.main_backend().kind, BackendKind::Max);
    let local = cfg.offline_backend().expect("the shipped config names an offline backend");
    assert_eq!(local.kind, BackendKind::Ollama);
    assert_eq!(local.base_url.as_deref(), Some("http://127.0.0.1:11436"), "the socket of the local model service");
    assert_eq!(local.model.as_deref(), Some("qwen3-vl:2b-instruct"), "the model nisse-model-qwen3-vl installs");
}

#[test]
fn the_default_config_is_the_system_file_when_there_is_one_else_the_max_account() {
    let from_file = nisse_config::default_config_from(&shipped_default());
    assert_eq!(from_file.offline.as_deref(), Some("local"));
    let missing = nisse_config::default_config_from(&PathBuf::from("/nonexistent/nisse/backends.toml"));
    assert_eq!(missing.backends.len(), 1);
    assert_eq!(missing.offline, None);
    let broken = nisse_config::default_config_from(&write("broken-default", "main = [\n"));
    assert_eq!(broken.backends.len(), 1, "a damaged system file must not stop the AI: it falls back to the Max account");
}

// N-923e: the local model is the eye of a person who says pictures never go to Claude and chose no eye of their own.
fn eye_setting(top: &str, system: &std::path::Path) -> nisse_config::EyeSetting {
    // a top-level key has to come before the first table
    let text = format!("{top}\n{OFFLINE_SAMPLE}");
    nisse_config::load_eye(&write(&format!("eye-{}", top.len()), &text), system).unwrap()
}

#[test]
fn with_pictures_never_going_to_claude_and_no_eye_chosen_the_local_model_is_the_eye() {
    let none = PathBuf::from("/nonexistent/eye.toml");
    let never = eye_setting("eye_pictures = false", &none);
    assert!(!never.pictures);
    match never.eye {
        Eye::Model(b) => {
            assert_eq!(b.name, "local");
            assert_eq!(b.model.as_deref(), Some("qwen3-vl:2b-instruct"));
        }
        other => panic!("expected the local model, got {other:?}"),
    }
}

#[test]
fn by_default_the_eye_is_still_claude() {
    let none = PathBuf::from("/nonexistent/eye.toml");
    let default = eye_setting("", &none);
    assert!(default.pictures);
    assert_eq!(default.eye, Eye::Claude, "nothing changes for a person who has not asked for it");
}

#[test]
fn a_chosen_eye_beats_the_local_model() {
    let text = format!(
        "eye_pictures = false\n{}\n[[backends]]\nname = \"desk\"\nkind = \"ollama\"\nbase_url = \"http://192.0.2.10:11434\"\nmodel = \"qwen3-vl:8b\"\n\n[routes]\nvision = \"desk\"\n",
        OFFLINE_SAMPLE
    );
    let cfg = load(&write("eye-chosen", &text)).unwrap();
    assert!(matches!(cfg.eye(None), Eye::Model(ref b) if b.name == "desk"));
}

#[test]
fn with_no_offline_backend_never_sending_pictures_leaves_the_eye_as_it_was() {
    let text = "eye_pictures = false\nmain = \"max\"\n\n[[backends]]\nname = \"max\"\nkind = \"max\"\n";
    let cfg = load(&write("eye-no-offline", text)).unwrap();
    assert_eq!(cfg.eye(None), Eye::Claude);
}

// ---- N-923k: tools for an Ollama model of 7 billion parameters or more, switchable per backend

const TOOLS_FILE: &str = r#"
main = "big"

[[backends]]
name = "big"
kind = "ollama"
base_url = "http://192.0.2.7:11434"
model = "a-big-model"
tools = false

[[backends]]
name = "other"
kind = "ollama"
base_url = "http://192.0.2.8:11434"
model = "another"
"#;

#[test]
fn the_tools_switch_is_read_kept_and_round_trips() {
    let cfg = parse(TOOLS_FILE).unwrap();
    assert_eq!(cfg.backends[0].tools, Some(false));
    assert_eq!(cfg.backends[1].tools, None, "not said means the default");
    assert_eq!(parse(&cfg.to_toml()).unwrap(), cfg);
    assert_eq!(Config::from_json(&cfg.to_json()).unwrap(), cfg);
    assert_eq!(cfg.to_json()["backends"][0]["tools"], false);
    assert!(cfg.to_json()["backends"][1]["tools"].is_null());
}

#[test]
fn tools_belong_to_ollama_backends_only() {
    let text = "main = \"m\"\n[[backends]]\nname = \"m\"\nkind = \"max\"\ntools = true\n";
    assert!(matches!(parse(text), Err(ConfigError::ToolsNeedOllama(name)) if name == "m"));
}

#[test]
fn a_model_gets_tools_only_at_seven_billion_parameters_and_when_the_switch_is_not_off() {
    let cfg = parse(TOOLS_FILE).unwrap();
    let (off, default) = (&cfg.backends[0], &cfg.backends[1]);
    assert!(!off.tools_allowed(Some(70.0)), "the person switched it off");
    assert!(default.tools_allowed(Some(7.0)), "seven is enough");
    assert!(default.tools_allowed(Some(8.0)));
    assert!(!default.tools_allowed(Some(6.9)), "under seven stays chat only");
    assert!(!default.tools_allowed(Some(2.3)), "the packed-in model");
    assert!(!default.tools_allowed(None), "a size that could not be read is not trusted with tools");
    let max = &Config::default_max().backends[0];
    assert!(max.tools_allowed(None), "only an Ollama model is limited by its size");
}

#[test]
fn a_parameter_size_is_read_from_ollamas_words() {
    use nisse_config::parameter_billions;
    assert_eq!(parameter_billions("7B"), Some(7.0));
    assert_eq!(parameter_billions("2.3B"), Some(2.3));
    assert_eq!(parameter_billions("8.0B"), Some(8.0));
    assert_eq!(parameter_billions("70b"), Some(70.0));
    assert_eq!(parameter_billions("566M"), Some(0.566));
    assert_eq!(parameter_billions("1.2T"), Some(1200.0));
    assert_eq!(parameter_billions(""), None);
    assert_eq!(parameter_billions("big"), None);
    assert_eq!(parameter_billions("-3B"), None);
}

// N-921g: what the setup page's provider choice writes as the system's backends file. Each template is loaded by the real loader, so a template
// the daemon would refuse (and so fall back to the Max account without a word) is caught here.
#[test]
fn every_provider_template_loads_and_names_its_main_backend() {
    let dir = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-firstboot/providers");
    let expect = [
        ("claude", BackendKind::Max),
        ("openai", BackendKind::Codex),
        ("google", BackendKind::Antigravity),
        ("xai", BackendKind::Grok),
        ("api", BackendKind::Ollama),
        ("local", BackendKind::Ollama),
    ];
    for (name, kind) in expect {
        let path = dir.join(format!("{name}.toml"));
        let cfg = load(&path).unwrap_or_else(|e| panic!("{name}: {e:?}"));
        assert_eq!(cfg.main_backend().kind, kind, "{name}: main backend");
        // every pick keeps the Max account listed, so Settings can still switch to it, and the local model for the offline step-down
        assert!(cfg.backends.iter().any(|b| b.kind == BackendKind::Max), "{name}: Max stays listed");
        assert_eq!(cfg.offline.as_deref(), Some("local"), "{name}: offline step-down");
        // pictures of the screen go to the local model for every pick but Claude: the provider CLIs cannot look at them (the terms say so)
        if name != "claude" {
            assert!(matches!(cfg.eye(None), Eye::Model(ref b) if b.name == "local"), "{name}: the local model is the eye");
        }
    }
}

// The file the Set Up Your AI window writes for Other API Key (welcome/src/ProviderSetup.cpp, saveKey): the same text, loaded by the real loader. Its key
// is looked up in the wallet as "api-key-other", the name the window stores it under.
#[test]
fn the_file_the_api_key_window_writes_loads_and_finds_its_key_in_the_wallet() {
    let text = "# nisse-provider-template: a file made from this one may be replaced by the AI picker; a file without this line is a person's own and never is.\n\
# Made by the Set Up Your AI window for Other API Key. The key is in the wallet as api-key-other, never in this file.\n\
main = \"other\"\noffline = \"local\"\n\n[routes]\nvision = \"local\"\n\n\
[[backends]]\nname = \"other\"\nkind = \"api\"\nbase_url = \"https://api.deepseek.com/anthropic\"\nmodel = \"deepseek-chat\"\n\n\
[[backends]]\nname = \"max\"\nkind = \"max\"\n\n\
[[backends]]\nname = \"local\"\nkind = \"ollama\"\nbase_url = \"http://127.0.0.1:11436\"\nmodel = \"qwen3-vl:2b-instruct\"\n";
    let path = std::env::temp_dir().join(format!("nisse-api-window-{}.toml", std::process::id()));
    std::fs::write(&path, text).unwrap();
    let cfg = load(&path).unwrap();
    let main = cfg.main_backend();
    assert_eq!(main.kind, BackendKind::Api);
    assert_eq!(main.key_secret().as_deref(), Some("api-key-other"));
    assert_eq!(cfg.offline.as_deref(), Some("local"));
    let _ = std::fs::remove_file(&path);
}

// N-921j: a provider with only an OpenAI-style API.
#[test]
fn an_api_backend_says_how_it_is_spoken_to() {
    let with = |kind: &str, line: &str| parse(&format!("main = \"x\"\n[[backends]]\nname = \"x\"\nkind = \"{kind}\"\nbase_url = \"https://api.example.com/v1\"\nmodel = \"m\"\n{line}\n"));
    let c = with("api", "style = \"openai\"").unwrap();
    assert_eq!(c.backends[0].style, Some(nisse_config::ApiStyle::OpenAi));
    assert_eq!(with("api", "").unwrap().backends[0].style, None);
    assert!(with("api", "style = \"other\"").is_err());
    assert!(with("ollama", "style = \"openai\"").is_err(), "it belongs to api backends");
    // it survives the settings page and the file
    let back = Config::from_json(&c.to_json()).unwrap();
    assert_eq!(back.backends[0].style, c.backends[0].style);
    assert_eq!(parse(&back.to_toml()).unwrap().backends[0].style, c.backends[0].style);
}
