// SPDX-License-Identifier: GPL-2.0-or-later
//! Review N-812d (the third whole-branch review of Milestone 2): holes in the guard. Each test names the finding it covers.

use nisse_guard::{classify, Category, Context, Verdict};
use serde_json::{json, Value};

fn exists(path: &str) -> bool {
    path == "/home/u/notes.txt" || path == "/home/u/proj/notes.txt"
}

fn category_at(tool: &str, input: Value, cwd: &str, home: &str) -> Option<Category> {
    let cx = Context { cwd, home, exists: &exists };
    match classify(tool, &input, &cx) {
        Verdict::Free => None,
        Verdict::Guarded { category, .. } => Some(category),
    }
}

fn bash(cmd: &str) -> Option<Category> {
    category_at("Bash", json!({ "command": cmd }), "/home/u/project", "/home/u")
}

// S1: the screen's command line acts with none of the screen tools' checks (the password box, the focus), and run_with_secret can
// pipe a secret into it; the AI's screen tools are the way to act on the screen
#[test]
fn acting_on_the_screen_from_the_shell_is_held() {
    for cmd in [
        "nisse-screen act click 10 10",
        "printf x | nisse-screen act type --text-stdin",
        "/usr/bin/nisse-screen act key --key Return",
    ] {
        assert_eq!(bash(cmd), Some(Category::Protected), "{cmd}");
    }
    for cmd in ["nisse-screen observe", "nisse-screen read snap", "nisse-screen ping"] {
        assert_eq!(bash(cmd), None, "{cmd}");
    }
    let piped = json!({"name": "login", "command": "nisse-screen act type --text-stdin", "why": "to log in"});
    assert_eq!(category_at("mcp__plugin_nisse_system__run_with_secret", piped, "/home/u", "/home/u"), Some(Category::Protected));
}

// S2: the guard follows a link before it takes `..`, as the kernel does: /tmp/l/../.ssh/id_ed25519 with /tmp/l a link into the home
#[test]
fn dot_dot_after_a_link_reaches_the_secret_the_kernel_reaches() {
    let dir = std::env::temp_dir().join(format!("nisse-guard-third-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    let home = dir.join("home");
    std::fs::create_dir_all(home.join(".ssh")).unwrap();
    std::fs::create_dir_all(home.join("Documents")).unwrap();
    std::fs::write(home.join(".ssh/id_ed25519"), "key").unwrap();
    std::os::unix::fs::symlink(home.join("Documents"), dir.join("l")).unwrap();
    let home_s = home.to_str().unwrap();
    let cmd = format!("cat {}/l/../.ssh/id_ed25519", dir.display());
    assert_eq!(category_at("Bash", json!({ "command": cmd }), home_s, home_s), Some(Category::Secret), "{cmd}");
    std::fs::remove_dir_all(&dir).ok();
}

// S6: a job runs in the home (a user unit's folder), not in the folder the session worked in, so it is judged there: `rm notes.txt`
// from a session in ~/proj deletes ~/notes.txt when it runs
#[test]
fn a_job_is_judged_in_the_home_where_it_runs() {
    let job = json!({"name": "tidy", "schedule": "daily", "command": "rm notes.txt"});
    let got = category_at("mcp__plugin_nisse_system__create_job", job, "/home/u/proj", "/home/u");
    assert_eq!(got, Some(Category::Delete));
}

// S7: what a job runs, the kill switch, the settings and the person's own units are read again later; the built-in editors change
// them as easily as the shell does
#[test]
fn the_editors_are_held_on_nisses_state_and_the_persons_units() {
    for path in [
        "/home/u/.config/nisse/jobs/tidy.json",
        "/home/u/.config/nisse/backends.toml",
        "/home/u/.local/state/nisse/killswitch.json",
        "/home/u/.config/systemd/user/x.service",
    ] {
        for tool in ["Write", "Edit"] {
            let got = category_at(tool, json!({"file_path": path, "old_string": "a", "new_string": "b", "content": "x"}), "/home/u/p", "/home/u");
            assert_eq!(got, Some(Category::Protected), "{tool} {path}");
        }
    }
    let notebook = json!({"notebook_path": "/home/u/.config/nisse/x.ipynb", "new_source": "x"});
    assert_eq!(category_at("NotebookEdit", notebook, "/home/u/p", "/home/u"), Some(Category::Protected));
    assert_eq!(category_at("Edit", json!({"file_path": "/home/u/p/main.rs"}), "/home/u/p", "/home/u"), None);
}
