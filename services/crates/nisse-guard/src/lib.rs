// SPDX-License-Identifier: GPL-2.0-or-later
//! The guardrail classifier (N-204, design 6.4). Two things need a person's approval even in autonomous mode:
//! deleting or overwriting user data outside snapshots, and outbound actions (sending, posting, pushing, uploading,
//! spending). Reading, downloading and local work do not. The guardrails are advisory in v1: a command this reader
//! cannot understand counts as free, and the audit log records everything either way.

pub mod hook;
mod shell;

use serde_json::Value;
use shell::{parse, Simple};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Category {
    /// Deletes data that nothing can bring back yet (no snapshots exist in v1).
    Delete,
    /// Overwrites an existing file outside the working directory.
    Overwrite,
    /// Does something to a remote system: push, post, upload, send, change a service.
    Outbound,
    /// Spends money.
    Spend,
    /// Stops or takes away something nisse or the session depends on (a nisse tool's own class, N-604).
    Protected,
    /// Reads or moves a secret: the wallet, private keys, saved passwords (Bert, N-616).
    Secret,
}

impl Category {
    pub fn as_str(self) -> &'static str {
        match self {
            Category::Delete => "delete",
            Category::Overwrite => "overwrite",
            Category::Outbound => "outbound",
            Category::Spend => "spend",
            Category::Protected => "protected",
            Category::Secret => "secret",
        }
    }
}

#[derive(Debug, Clone, PartialEq)]
pub enum Verdict {
    Free,
    Guarded { category: Category, reason: String },
}

/// What the classifier may ask about the machine: where the session works, the home directory, and whether a path
/// exists. Tests pass a pretend machine.
pub struct Context<'a> {
    pub cwd: &'a str,
    pub home: &'a str,
    pub exists: &'a dyn Fn(&str) -> bool,
}

type Hit = Option<(Category, String)>;

fn guarded(category: Category, reason: impl Into<String>) -> Hit {
    Some((category, reason.into()))
}

/// Classifies one tool call: `tool` is the Claude Code tool name, `input` its `tool_input`.
pub fn classify(tool: &str, input: &Value, cx: &Context) -> Verdict {
    let hit = if tool == "Bash" {
        input
            .get("command")
            .and_then(Value::as_str)
            .and_then(|cmd| bash(cmd, cx, 0))
    } else if tool == "Write" || tool == "Edit" || tool == "NotebookEdit" {
        let path = input.get("file_path").or_else(|| input.get("notebook_path")).and_then(Value::as_str);
        // an edit changes part of a file and is free (as it was); Write replaces the whole file. nisse's state and the person's
        // own units are held whatever the tool (review N-812d: a job's command, the kill switch and the settings are read again later)
        path.and_then(|path| {
            secret_path(path, cx, tool)
                .or_else(|| state_path(path, cx, tool))
                .or_else(|| if tool == "Write" { overwrite_check(path, cx, "Write replaces") } else { None })
        })
    } else if tool == "Read" || tool == "Grep" || tool == "Glob" {
        // Milestone 2 review: the built-in tools read a secret as easily as cat does
        let path = input.get("file_path").or_else(|| input.get("path")).and_then(Value::as_str);
        path.and_then(|path| secret_path(path, cx, tool))
    } else if let Some(decl) = tool.strip_prefix(nisse_tools::PREFIX).and_then(|name| own_tool(name, input, cx)) {
        // nisse's own tools say what they need themselves (N-602): a removed package is local, not a change elsewhere
        decl
    } else if let Some(rest) = tool.strip_prefix("mcp__") {
        mcp(rest)
    } else {
        None
    };
    match hit {
        Some((category, reason)) => Verdict::Guarded { category, reason },
        None => Verdict::Free,
    }
}

/// The rule of a session that may only change one folder (a "Change This" request, N-940): `Some(reason)` when the call must be denied. Reading tools are left to the
/// usual rules; Write, Edit and NotebookEdit must name a path inside `folder` (`..` and links are resolved first); any other tool, the shell included, is denied, because a
/// shell command cannot be confined to a folder.
pub fn confined(tool: &str, input: &Value, cx: &Context, folder: &str) -> Option<String> {
    match tool {
        "Read" | "Grep" | "Glob" => None,
        "Write" | "Edit" | "NotebookEdit" => {
            let path = input.get("file_path").or_else(|| input.get("notebook_path")).and_then(Value::as_str);
            let inside = path.and_then(|p| resolve(p, cx)).is_some_and(|abs| within(&abs, &nisse_tools::files::real(folder)));
            if inside {
                None
            } else {
                Some(format!("This change may only write inside {folder}, nowhere else."))
            }
        }
        other => Some(format!("This change may only read and write files in its own folder, so {other} is not allowed.")),
    }
}

// ---- paths

/// An absolute, normalized path for `word`, with `~` and `$HOME` read as the home directory. None when the word
/// holds another variable or a substitution (the path cannot be known).
fn resolve(word: &str, cx: &Context) -> Option<String> {
    let w = if word == "~" || word.starts_with("~/") {
        format!("{}{}", cx.home, &word[1..])
    } else if let Some(rest) = word.strip_prefix("$HOME") {
        format!("{}{}", cx.home, rest)
    } else {
        word.to_string()
    };
    if w.contains('$') {
        return None;
    }
    // taken in the kernel's order, links first, so a `..` after a link leaves the link's target (review N-812d); the files tool
    // decides the same way
    if w.starts_with('/') {
        Some(nisse_tools::files::real(&w))
    } else {
        Some(nisse_tools::files::real(&format!("{}/{}", cx.cwd, w)))
    }
}

/// Held when `path` is a secret (what is one comes from the files tool, so the shell, the built-in tools and nisse's tools agree).
fn secret_path(path: &str, cx: &Context, who: &str) -> Hit {
    let abs = resolve(path, cx)?;
    if nisse_tools::files::classify(&abs, cx.home) == nisse_tools::files::PathClass::Secret {
        return guarded(Category::Secret, format!("{who} reads or changes {abs}, a secret"));
    }
    None
}

/// Free to change without asking: inside the working folder. The daemon and the CLI it runs work in the person's home
/// (a user unit has no other working folder), so a working folder that is the home, or holds it, frees nothing:
/// the home is not in the snapshots (Milestone 2 review).
fn in_work(path: &str, cx: &Context) -> bool {
    let home = cx.home.trim_end_matches('/');
    let cwd = cx.cwd.trim_end_matches('/');
    if cwd.is_empty() || (!home.is_empty() && (cwd == home || within(home, cwd))) {
        return false;
    }
    within(path, cwd)
}

fn is_scratch(path: &str) -> bool {
    ["/tmp/", "/var/tmp/", "/dev/shm/"].iter().any(|p| path.starts_with(p))
}

fn within(path: &str, dir: &str) -> bool {
    let dir = dir.trim_end_matches('/');
    path == dir || path.starts_with(&format!("{dir}/"))
}

/// Directories that tools rebuild on their own: deleting them loses nothing.
fn is_regenerable(path: &str) -> bool {
    const NAMES: &[&str] = &[
        "target",
        "node_modules",
        "__pycache__",
        ".pytest_cache",
        "build",
        "dist",
        ".cache",
    ];
    path.split('/').any(|c| NAMES.contains(&c))
}

fn overwrite_check(path: &str, cx: &Context, what: &str) -> Hit {
    let abs = resolve(path, cx)?;
    if abs.starts_with("/dev/") || is_scratch(&abs) || in_work(&abs, cx) {
        return None;
    }
    if (cx.exists)(&abs) {
        return guarded(Category::Overwrite, format!("{what} the existing file {abs}"));
    }
    None
}

// ---- Bash

const MAX_DEPTH: usize = 6;

fn bash(cmd: &str, cx: &Context, depth: usize) -> Hit {
    if depth > MAX_DEPTH {
        return None;
    }
    let parsed = parse(cmd);
    for simple in &parsed.simples {
        if let Some(hit) = simple_command(simple, cx, depth) {
            return Some(hit);
        }
    }
    for sub in &parsed.subs {
        if let Some(hit) = bash(sub, cx, depth + 1) {
            return Some(hit);
        }
    }
    None
}

fn basename(word: &str) -> &str {
    word.rsplit('/').next().unwrap_or(word)
}

fn is_assignment(word: &str) -> bool {
    match word.split_once('=') {
        Some((name, _)) => !name.is_empty() && name.chars().all(|c| c.is_ascii_alphanumeric() || c == '_'),
        None => false,
    }
}

fn simple_command(simple: &Simple, cx: &Context, depth: usize) -> Hit {
    // Redirections first: they act whatever the command is.
    for (append, target) in &simple.redirects {
        if let Some(path) = resolve(target, cx) {
            if is_nisse_state(&path, cx) {
                return guarded(Category::Protected, format!("this redirect changes {path}, which holds what only the person may change"));
            }
        }
        if !append {
            if let Some(hit) = overwrite_check(target, cx, "this redirect replaces") {
                return Some(hit);
            }
        }
    }
    command(&simple.words, cx, depth)
}

/// Words that start a command line without being the command.
const SKIP_WORDS: &[&str] = &[
    "{", "}", "!", "then", "do", "else", "elif", "if", "while", "until", "time", "coproc",
];

/// Wrapper commands and the options of theirs that take a value.
fn wrapper_value_flags(cmd: &str) -> Option<&'static [&'static str]> {
    Some(match cmd {
        "sudo" | "doas" => &["-u", "-g", "-h", "-p", "-C", "-D", "-R", "-T", "--user", "--group"],
        "env" => &["-u", "-C", "-S", "--unset", "--chdir"],
        "nice" => &["-n", "--adjustment"],
        "ionice" => &["-c", "-n", "-p"],
        "timeout" => &["-s", "-k", "--signal", "--kill-after"],
        "stdbuf" => &["-i", "-o", "-e"],
        "nohup" | "command" | "exec" | "setsid" | "unbuffer" | "builtin" | "caffeinate" => &[],
        "xargs" => &[
            "-n",
            "-I",
            "-P",
            "-d",
            "-L",
            "-s",
            "-E",
            "-a",
            "--max-args",
            "--delimiter",
        ],
        _ => return None,
    })
}

fn command(words: &[String], cx: &Context, depth: usize) -> Hit {
    let mut i = 0;
    while i < words.len() && (is_assignment(&words[i]) || SKIP_WORDS.contains(&words[i].as_str())) {
        i += 1;
    }
    let first = words.get(i)?;
    let cmd = basename(first);
    let rest = &words[i + 1..];

    if let Some(value_flags) = wrapper_value_flags(cmd) {
        let mut j = 0;
        while j < rest.len() {
            let w = rest[j].as_str();
            if w == "--" {
                j += 1;
                break;
            }
            if value_flags.contains(&w) {
                j += 2;
            } else if w.starts_with('-') || (cmd == "env" && is_assignment(w)) {
                j += 1;
            } else {
                break;
            }
        }
        if cmd == "timeout" {
            j += 1; // the duration
        }
        return command(rest.get(j..).unwrap_or(&[]), cx, depth);
    }

    // sh -c "..." and friends: the string is a command line of its own.
    if matches!(cmd, "bash" | "sh" | "zsh" | "dash" | "su" | "eval") {
        if cmd == "eval" {
            return bash(&rest.join(" "), cx, depth + 1);
        }
        if let Some(pos) = rest
            .iter()
            .position(|w| w == "-c" || (w.starts_with('-') && w.ends_with('c') && !w.starts_with("--")))
        {
            if let Some(script) = rest.get(pos + 1) {
                return bash(script, cx, depth + 1);
            }
        }
        return None;
    }

    let args: Vec<&str> = rest.iter().map(String::as_str).collect();
    if let Some(hit) = secret(cmd, &args, cx) {
        return hit;
    }
    if let Some(hit) = escape(cmd, &args, cx) {
        return hit;
    }
    match cmd {
        "rm" | "unlink" | "rmdir" => rm(&args, cx),
        "shred" => shred(&args, cx),
        "wipefs" | "blkdiscard" | "mkswap" => guarded(Category::Delete, format!("{cmd} wipes a disk or partition")),
        // N-311: going back to a snapshot undoes every system change made since. Listing is read-only and free.
        "nisse-rollback" if args.first() != Some(&"list") => guarded(
            Category::Delete,
            "nisse-rollback puts the system back to an older snapshot and undoes every system change made since",
        ),
        c if c.starts_with("mkfs") => guarded(
            Category::Delete,
            "mkfs formats a disk or partition and erases what is on it",
        ),
        "dd" => dd(&args, cx),
        "truncate" => truncate(&args, cx),
        "find" => find(&args),
        "git" => git(&args),
        "rsync" => rsync(&args),
        "scp" | "sftp" => scp(&args),
        "rclone" => rclone(&args),
        "mv" | "cp" | "install" => mv_cp(cmd, &args, cx),
        "tee" => tee(&args, cx),
        "curl" => curl(&args),
        "wget" => wget(&args),
        "gh" | "glab" => gh(&args),
        "mail" | "mailx" | "sendmail" | "msmtp" | "mutt" | "swaks" | "ssmtp" => {
            guarded(Category::Outbound, format!("{cmd} sends an email"))
        }
        "aws" => aws(&args),
        "gcloud" | "az" => cloud_cli(cmd, &args),
        "kubectl" | "oc" => kubectl(&args),
        "helm" => helm(&args),
        "terraform" | "tofu" | "pulumi" => terraform(cmd, &args),
        "docker" | "podman" | "buildah" => {
            if args.iter().take(3).any(|a| *a == "push") {
                guarded(Category::Outbound, format!("{cmd} push uploads an image to a registry"))
            } else {
                None
            }
        }
        "npm" | "pnpm" | "yarn" => {
            let sub = args.iter().find(|a| !a.starts_with('-')).copied().unwrap_or("");
            if matches!(sub, "publish" | "unpublish" | "deprecate") {
                guarded(Category::Outbound, format!("{cmd} {sub} changes a public package"))
            } else {
                None
            }
        }
        "cargo" => {
            let sub = args
                .iter()
                .find(|a| !a.starts_with('-') && !a.starts_with('+'))
                .copied()
                .unwrap_or("");
            if matches!(sub, "publish" | "yank") {
                guarded(Category::Outbound, format!("cargo {sub} changes a public crate"))
            } else {
                None
            }
        }
        "twine" | "poetry" | "gem" => {
            let sub = args.iter().find(|a| !a.starts_with('-')).copied().unwrap_or("");
            if matches!(sub, "upload" | "publish" | "push" | "yank") {
                guarded(Category::Outbound, format!("{cmd} {sub} changes a public package"))
            } else {
                None
            }
        }
        _ => None,
    }
}

fn split_flags<'a>(args: &[&'a str]) -> (Vec<&'a str>, Vec<&'a str>) {
    let mut flags = Vec::new();
    let mut targets = Vec::new();
    let mut only_targets = false;
    for a in args {
        if only_targets {
            targets.push(*a);
        } else if *a == "--" {
            only_targets = true;
        } else if a.starts_with('-') && a.len() > 1 {
            flags.push(*a);
        } else {
            targets.push(*a);
        }
    }
    (flags, targets)
}

fn has_short(flags: &[&str], letters: &[char]) -> bool {
    flags
        .iter()
        .any(|f| !f.starts_with("--") && f.chars().skip(1).any(|c| letters.contains(&c)))
}

fn rm(args: &[&str], cx: &Context) -> Hit {
    let (flags, targets) = split_flags(args);
    let recursive = has_short(&flags, &['r', 'R']) || flags.contains(&"--recursive");
    if targets.is_empty() {
        // Targets arrive some other way (xargs): they could be anything.
        return guarded(Category::Delete, "rm deletes files that nothing can bring back yet");
    }
    for t in targets {
        let has_glob = t.contains('*') || t.contains('?');
        let Some(abs) = resolve(t, cx) else {
            if recursive {
                return guarded(Category::Delete, "rm -r deletes a folder and everything in it");
            }
            continue;
        };
        if is_scratch(&abs) {
            continue;
        }
        if recursive {
            if !has_glob && is_regenerable(&abs) {
                continue;
            }
            return guarded(Category::Delete, format!("rm -r deletes {abs} and everything in it"));
        }
        if !in_work(&abs, cx) {
            return guarded(
                Category::Delete,
                format!("rm deletes {abs}, outside the working folder"),
            );
        }
    }
    None
}

fn shred(args: &[&str], cx: &Context) -> Hit {
    let (_, targets) = split_flags(args);
    for t in targets {
        match resolve(t, cx) {
            Some(abs) if is_scratch(&abs) => {}
            _ => return guarded(Category::Delete, "shred destroys a file beyond recovery"),
        }
    }
    None
}

fn dd(args: &[&str], cx: &Context) -> Hit {
    for a in args {
        if let Some(out) = a.strip_prefix("of=") {
            if out.starts_with("/dev/") {
                if out == "/dev/null" || out == "/dev/zero" {
                    return None;
                }
                return guarded(Category::Delete, format!("dd writes over the device {out}"));
            }
            return overwrite_check(out, cx, "dd replaces");
        }
    }
    None
}

fn truncate(args: &[&str], cx: &Context) -> Hit {
    let mut i = 0;
    while i < args.len() {
        let a = args[i];
        if matches!(a, "-s" | "--size" | "-r" | "--reference") {
            i += 2;
            continue;
        }
        if !a.starts_with('-') {
            match resolve(a, cx) {
                Some(abs) if is_scratch(&abs) || in_work(&abs, cx) => {}
                _ => return guarded(Category::Delete, format!("truncate empties {a}")),
            }
        }
        i += 1;
    }
    None
}

fn find(args: &[&str]) -> Hit {
    if args.contains(&"-delete") {
        return guarded(Category::Delete, "find -delete removes every file it matches");
    }
    for (i, a) in args.iter().enumerate() {
        if matches!(*a, "-exec" | "-execdir" | "-ok" | "-okdir") {
            if let Some(next) = args.get(i + 1) {
                if matches!(basename(next), "rm" | "shred" | "unlink" | "rmdir") {
                    return guarded(Category::Delete, "find -exec rm removes every file it matches");
                }
            }
        }
    }
    None
}

fn git(args: &[&str]) -> Hit {
    // Skip git's own options before the subcommand.
    let mut i = 0;
    while i < args.len() {
        match args[i] {
            "-C" | "-c" | "--git-dir" | "--work-tree" => i += 2,
            a if a.starts_with('-') => i += 1,
            _ => break,
        }
    }
    let sub = args.get(i)?;
    let rest = &args[i + 1..];
    let has = |f: &str| rest.contains(&f);
    match *sub {
        "push" => {
            if has("--dry-run") || has("-n") {
                None
            } else {
                guarded(Category::Outbound, "git push sends commits to a remote repository")
            }
        }
        "clean" => {
            let (flags, _) = split_flags(rest);
            if has_short(&flags, &['f']) || flags.contains(&"--force") {
                guarded(Category::Delete, "git clean -f deletes untracked files for good")
            } else {
                None
            }
        }
        "reset" if has("--hard") => guarded(Category::Delete, "git reset --hard throws away uncommitted changes"),
        "checkout" if has("--") || has(".") => {
            guarded(Category::Delete, "git checkout overwrites changes in your files")
        }
        "restore" => {
            let staged_only = has("--staged") && !has("--worktree");
            if staged_only {
                None
            } else {
                guarded(Category::Delete, "git restore overwrites changes in your files")
            }
        }
        _ => None,
    }
}

fn looks_remote(target: &str) -> bool {
    // host:path or user@host:path, but not a path or a URL scheme.
    if target.starts_with('/') || target.starts_with('.') || target.starts_with('~') {
        return false;
    }
    match target.split_once(':') {
        Some((host, _)) => !host.is_empty() && !host.contains('/') && !target.contains("://"),
        None => false,
    }
}

fn rsync(args: &[&str]) -> Hit {
    let (flags, targets) = split_flags(args);
    if let Some(dest) = targets.last() {
        if targets.len() >= 2 && looks_remote(dest) {
            return guarded(Category::Outbound, "rsync copies files to another machine");
        }
    }
    if flags.iter().any(|f| f.starts_with("--delete")) {
        return guarded(Category::Delete, "rsync --delete removes files at the destination");
    }
    None
}

fn scp(args: &[&str]) -> Hit {
    let (_, targets) = split_flags(args);
    if targets.len() >= 2 && targets.last().is_some_and(|d| looks_remote(d)) {
        return guarded(Category::Outbound, "scp copies files to another machine");
    }
    None
}

fn rclone(args: &[&str]) -> Hit {
    let sub = args.iter().find(|a| !a.starts_with('-')).copied().unwrap_or("");
    if matches!(
        sub,
        "copy" | "sync" | "move" | "delete" | "deletefile" | "purge" | "copyto" | "moveto" | "bisync" | "rmdirs"
    ) {
        return guarded(Category::Outbound, format!("rclone {sub} changes files on a remote"));
    }
    None
}

fn mv_cp(cmd: &str, args: &[&str], cx: &Context) -> Hit {
    let (_, targets) = split_flags(args);
    if targets.len() >= 2 {
        if let Some(dest) = targets.last() {
            return overwrite_check(dest, cx, &format!("{cmd} replaces"));
        }
    }
    None
}

fn tee(args: &[&str], cx: &Context) -> Hit {
    let (flags, targets) = split_flags(args);
    if flags.iter().any(|f| *f == "-a" || *f == "--append") {
        return None;
    }
    for t in targets {
        if let Some(hit) = overwrite_check(t, cx, "tee replaces") {
            return Some(hit);
        }
    }
    None
}

fn curl(args: &[&str]) -> Hit {
    let mut get_mode = false;
    let mut sends = false;
    let mut i = 0;
    while i < args.len() {
        let a = args[i];
        match a {
            "-G" | "--get" => get_mode = true,
            "-X" | "--request" => {
                if let Some(m) = args.get(i + 1) {
                    if !matches!(m.to_ascii_uppercase().as_str(), "GET" | "HEAD") {
                        sends = true;
                    }
                }
                i += 1;
            }
            _ if a.starts_with("--request=") => {
                let m = &a["--request=".len()..];
                if !matches!(m.to_ascii_uppercase().as_str(), "GET" | "HEAD") {
                    sends = true;
                }
            }
            _ if a.starts_with("-X") && a.len() > 2 && !a.starts_with("--") => {
                if !matches!(a[2..].to_ascii_uppercase().as_str(), "GET" | "HEAD") {
                    sends = true;
                }
            }
            "-F" | "--form" | "--form-string" | "-T" | "--upload-file" | "--json" => sends = true,
            _ if a.starts_with("--data") => {
                if !get_mode {
                    sends = true;
                }
            }
            _ if a.starts_with("-d") && !a.starts_with("--") => {
                if !get_mode {
                    sends = true;
                }
            }
            _ if a.starts_with("--form=") || a.starts_with("--upload-file=") || a.starts_with("--json=") => {
                sends = true
            }
            _ => {}
        }
        i += 1;
    }
    if sends {
        guarded(Category::Outbound, "curl sends data to a remote server")
    } else {
        None
    }
}

fn wget(args: &[&str]) -> Hit {
    for a in args {
        if a.starts_with("--post-data")
            || a.starts_with("--post-file")
            || a.starts_with("--body-data")
            || a.starts_with("--body-file")
        {
            return guarded(Category::Outbound, "wget sends data to a remote server");
        }
        if let Some(m) = a.strip_prefix("--method=") {
            if !matches!(m.to_ascii_uppercase().as_str(), "GET" | "HEAD") {
                return guarded(Category::Outbound, "wget sends a change request to a remote server");
            }
        }
    }
    None
}

fn gh(args: &[&str]) -> Hit {
    let words: Vec<&str> = args.iter().copied().filter(|a| !a.starts_with('-')).collect();
    let (Some(area), act) = (words.first().copied(), words.get(1).copied().unwrap_or("")) else {
        return None;
    };
    const CHANGES: &[&str] = &[
        "create", "merge", "close", "comment", "edit", "review", "ready", "reopen", "delete", "transfer", "upload",
        "fork", "rename", "archive", "run", "enable", "disable", "rerun", "cancel", "set", "lock", "unlock", "pin",
        "unpin", "sync", "add", "remove", "update", "approve",
    ];
    match area {
        "api" => {
            let mut i = 0;
            let mut method_change = false;
            let mut fields = false;
            let mut explicit_get = false;
            while i < args.len() {
                let a = args[i];
                if a == "-X" || a == "--method" {
                    if let Some(m) = args.get(i + 1) {
                        if m.eq_ignore_ascii_case("GET") {
                            explicit_get = true;
                        } else {
                            method_change = true;
                        }
                    }
                    i += 1;
                } else if let Some(m) = a.strip_prefix("--method=") {
                    if m.eq_ignore_ascii_case("GET") {
                        explicit_get = true;
                    } else {
                        method_change = true;
                    }
                } else if matches!(a, "-f" | "-F" | "--field" | "--raw-field" | "--input") {
                    fields = true;
                    i += 1;
                }
                i += 1;
            }
            if method_change || (fields && !explicit_get) {
                guarded(Category::Outbound, "gh api changes something on the remote service")
            } else {
                None
            }
        }
        "pr" | "mr" | "issue" | "release" | "repo" | "gist" | "workflow" | "run" | "secret" | "label" | "variable"
        | "project" | "ruleset" | "cache" | "codespace" | "ssh-key" | "gpg-key" | "auth" => {
            if CHANGES.contains(&act) {
                guarded(
                    Category::Outbound,
                    format!("gh {area} {act} changes something on the remote service"),
                )
            } else {
                None
            }
        }
        _ => None,
    }
}

fn aws(args: &[&str]) -> Hit {
    let words: Vec<&str> = args.iter().copied().filter(|a| !a.starts_with('-')).collect();
    let service = words.first().copied().unwrap_or("");
    let op = words.get(1).copied().unwrap_or("");
    if service == "s3" {
        return match op {
            "cp" | "mv" | "sync" => {
                let dest = words.last().copied().unwrap_or("");
                if words.len() >= 4 && dest.starts_with("s3://") {
                    guarded(Category::Outbound, format!("aws s3 {op} uploads to {dest}"))
                } else {
                    None
                }
            }
            "rm" | "rb" | "mb" => guarded(Category::Outbound, format!("aws s3 {op} changes the bucket")),
            _ => None,
        };
    }
    const VERBS: &[&str] = &[
        "put",
        "delete",
        "create",
        "update",
        "terminate",
        "run",
        "start",
        "stop",
        "reboot",
        "modify",
        "attach",
        "detach",
        "invoke",
        "publish",
        "send",
        "deregister",
        "register",
        "tag",
        "untag",
        "remove",
        "add",
        "import",
        "release",
        "revoke",
        "authorize",
        "enable",
        "disable",
        "reset",
        "restore",
        "cancel",
        "deploy",
    ];
    if VERBS.iter().any(|v| op.starts_with(v)) {
        return guarded(
            Category::Outbound,
            format!("aws {service} {op} changes something in the cloud account"),
        );
    }
    None
}

fn cloud_cli(cmd: &str, args: &[&str]) -> Hit {
    const VERBS: &[&str] = &[
        "create", "delete", "update", "deploy", "apply", "start", "stop", "restart", "remove", "add", "patch",
        "import", "run", "submit", "send", "publish", "reset", "resize", "attach", "detach", "enable", "disable",
    ];
    for a in args.iter().filter(|a| !a.starts_with('-')).take(6) {
        if VERBS.iter().any(|v| a.starts_with(v)) {
            return guarded(
                Category::Outbound,
                format!("{cmd} {a} changes something in the cloud account"),
            );
        }
    }
    None
}

fn kubectl(args: &[&str]) -> Hit {
    let sub = args.iter().find(|a| !a.starts_with('-')).copied().unwrap_or("");
    const VERBS: &[&str] = &[
        "apply",
        "create",
        "delete",
        "patch",
        "replace",
        "scale",
        "rollout",
        "annotate",
        "label",
        "edit",
        "set",
        "drain",
        "cordon",
        "uncordon",
        "taint",
        "exec",
        "cp",
        "run",
        "expose",
        "autoscale",
    ];
    if VERBS.contains(&sub) {
        return guarded(Category::Outbound, format!("kubectl {sub} changes a cluster"));
    }
    None
}

fn helm(args: &[&str]) -> Hit {
    let sub = args.iter().find(|a| !a.starts_with('-')).copied().unwrap_or("");
    if matches!(
        sub,
        "install" | "upgrade" | "uninstall" | "rollback" | "delete" | "push"
    ) {
        return guarded(Category::Outbound, format!("helm {sub} changes a cluster"));
    }
    None
}

fn terraform(cmd: &str, args: &[&str]) -> Hit {
    let sub = args.iter().find(|a| !a.starts_with('-')).copied().unwrap_or("");
    if matches!(
        sub,
        "apply" | "destroy" | "import" | "taint" | "untaint" | "up" | "refresh"
    ) {
        return guarded(Category::Outbound, format!("{cmd} {sub} changes real infrastructure"));
    }
    None
}

// ---- secrets (N-616a)

/// Bert, 2026-12-09: "Guard secrets with an approval box". A command that asks a secret store, exports secret keys, or reads,
/// copies or moves a secret path (what a secret is comes from the files tool, so the shell and the tool agree). Commands that
/// only look at a file's name, size or kind are left alone. Some(hit) decides the call; None lets the other rules decide.
fn secret(cmd: &str, args: &[&str], cx: &Context) -> Option<Hit> {
    let held = |what: String| Some(guarded(Category::Secret, what));
    match cmd {
        "kwallet-query" => return held("kwallet-query reads the KDE wallet".into()),
        "secret-tool" if matches!(args.first(), Some(&"lookup") | Some(&"search")) => {
            return held("secret-tool reads a saved secret".into())
        }
        "gpg" | "gpg2" if args.iter().any(|a| a.starts_with("--export-secret")) => {
            return held(format!("{cmd} exports secret keys"))
        }
        "ls" | "stat" | "test" | "[" | "file" | "du" => return None,
        _ => {}
    }
    for a in args.iter().filter(|a| !a.starts_with('-')) {
        if let Some(path) = resolve(a, cx) {
            if nisse_tools::files::classify(&path, cx.home) == nisse_tools::files::PathClass::Secret {
                return held(format!("{cmd} reads or copies {path}, a secret"));
            }
        }
    }
    None
}

// ---- leaving nisse's watch (second review of Milestone 2, C1)

/// Where nisse keeps what only the person may change: the kill switch, the paired devices, the settings, the jobs; and the
/// person's own units, which run outside nisse's watch (review N-812d).
fn is_nisse_state(path: &str, cx: &Context) -> bool {
    let home = cx.home.trim_end_matches('/');
    within(path, &format!("{home}/.local/state/nisse"))
        || within(path, &format!("{home}/.config/nisse"))
        || within(path, &format!("{home}/.config/systemd/user"))
}

/// Held when an editor would change nisse's state (review N-812d).
fn state_path(path: &str, cx: &Context, who: &str) -> Hit {
    let abs = resolve(path, cx)?;
    is_nisse_state(&abs, cx).then(|| (Category::Protected, format!("{who} changes {abs}, which holds what only the person may change")))
}

/// The AI runs under the person's account, so it could leave its own cgroup (the daemon tells it from the person by the
/// cgroup), call the daemon's person-only methods itself, or rewrite the files it trusts. These are held for the person's yes.
/// This is a net, not a wall: the real fix is a separate account or a prompt the AI cannot answer (the ledger has it).
fn escape(cmd: &str, args: &[&str], cx: &Context) -> Option<Hit> {
    let held = |what: &str| Some(guarded(Category::Protected, what.to_string()));
    if args.iter().any(|a| a.contains("org.nisse.Daemon1")) {
        return held("this calls the nisse daemon's person-only methods directly");
    }
    match cmd {
        "systemd-run" => return held("systemd-run starts a process where nisse cannot see or stop it"),
        // review N-812d: the screen's command line has none of the screen tools' checks (the password box, the focus), and
        // run_with_secret could pipe a secret into it; the AI's screen tools act on the screen
        "nisse-screen" if args.iter().find(|a| !a.starts_with('-')) == Some(&"act") => {
            return held("nisse-screen act acts on the screen without the screen tools' checks; use the screen tools")
        }
        "systemctl" | "loginctl" if args.contains(&"--user") || cmd == "loginctl" => {
            let verb = args.iter().find(|a| !a.starts_with('-')).copied().unwrap_or("");
            const SAFE: &[&str] = &[
                "status", "show", "list-units", "list-unit-files", "list-timers", "list-sockets", "list-jobs", "is-active",
                "is-enabled", "is-failed", "cat", "get-default", "list-dependencies", "list-sessions", "show-session", "show-user",
            ];
            if !SAFE.contains(&verb) {
                return held("this changes the user's services, which can take nisse out of the loop");
            }
            return None;
        }
        "cat" | "ls" | "stat" | "head" | "tail" | "less" | "more" | "file" | "du" | "wc" | "grep" | "diff" | "test" | "[" => {
            return None
        }
        _ => {}
    }
    for a in args.iter().filter(|a| !a.starts_with('-')) {
        if let Some(path) = resolve(a, cx) {
            if is_nisse_state(&path, cx) {
                return held(&format!("{cmd} changes {path}, which holds what only the person may change"));
            }
        }
    }
    None
}

// ---- nisse's own tools

/// The class a nisse tool declares for this input: Some(None) when it is free, Some(Some(hit)) when held; None for a name
/// the registry does not have (then the verb guess below decides).
fn own_tool(name: &str, input: &Value, cx: &Context) -> Option<Hit> {
    let declared = nisse_tools::registry().guard(name, input)?;
    if name == nisse_tools::jobs::CREATE || name == nisse_tools::secrets::RUN {
        // a job's command runs later with nobody asked: making the job is judged by its command, once (N-701); a command run
        // with a secret is judged the same way, so a secret sent somewhere needs the person's yes (N-706). Both run in the home
        // (a user unit's folder, and the tools server's), not the session's folder, so they are judged there (review N-812d)
        let home = Context { cwd: cx.home, home: cx.home, exists: cx.exists };
        return Some(input.get("command").and_then(Value::as_str).and_then(|cmd| bash(cmd, &home, 0)));
    }
    if name == "git" {
        // the same rules as git in the shell, and no -c that can make git run something else (an alias can be a push)
        let args: Vec<String> = input
            .get("args")
            .and_then(Value::as_array)
            .map(|a| a.iter().filter_map(|v| v.as_str().map(str::to_string)).collect())
            .unwrap_or_default();
        let words: Vec<&str> = args.iter().map(String::as_str).collect();
        let mut i = 0;
        while i < words.len() {
            if words[i] == "-c" {
                let key = words.get(i + 1).map(|k| k.to_ascii_lowercase()).unwrap_or_default();
                if ["alias.", "core.", "credential.", "url.", "protocol.", "http.", "remote."].iter().any(|p| key.starts_with(p)) {
                    return Some(guarded(Category::Outbound, format!("git -c {key} can make git run another command")));
                }
            }
            i += 1;
        }
        return Some(git(&words).or(declared_hit(&declared)));
    }
    if name == "run_in_container" {
        // toolbox shares the home folder: the command is judged as the shell judges it
        let words: Vec<String> = input
            .get("command")
            .and_then(Value::as_array)
            .map(|a| a.iter().filter_map(|v| v.as_str().map(str::to_string)).collect())
            .unwrap_or_default();
        let line = words.iter().map(|w| format!("'{}'", w.replace('\'', "'\\''"))).collect::<Vec<_>>().join(" ");
        return Some(bash(&line, cx, 0));
    }
    match declared {
        nisse_mcp_core::Guard::Free => Some(None),
        nisse_mcp_core::Guard::Held { class, reason } => {
            let category = match class {
                "delete" => Category::Delete,
                "overwrite" => Category::Overwrite,
                "spend" => Category::Spend,
                "protected" => Category::Protected,
                "secret" => Category::Secret,
                // "outbound", and any class this build does not know, is held as outbound rather than let through
                _ => Category::Outbound,
            };
            Some(Some((category, reason)))
        }
    }
}

/// What a tool declared for itself, as a Hit.
fn declared_hit(declared: &nisse_mcp_core::Guard) -> Hit {
    match declared {
        nisse_mcp_core::Guard::Free => None,
        nisse_mcp_core::Guard::Held { class, reason } => {
            let category = match *class {
                "delete" => Category::Delete,
                "overwrite" => Category::Overwrite,
                "spend" => Category::Spend,
                "protected" => Category::Protected,
                "secret" => Category::Secret,
                _ => Category::Outbound,
            };
            guarded(category, reason.clone())
        }
    }
}

// ---- MCP tools

/// Tools from an MCP server are named `mcp__<server>__<tool>`; the first word of the tool name says what it does.
fn mcp(rest: &str) -> Hit {
    let tool = rest.rsplit("__").next().unwrap_or(rest);
    let verb = tool.split('_').next().unwrap_or("");
    const READS: &[&str] = &[
        "get",
        "list",
        "search",
        "read",
        "fetch",
        "find",
        "query",
        "describe",
        "show",
        "download",
        "view",
        "check",
        "lookup",
        "count",
        "aggregate",
        "inspect",
        "preview",
        "suggest",
        "recap",
        "status",
        "locate",
        "look",
        "observe",
        "help",
        "usage",
        "whoami",
    ];
    const SPENDS: &[&str] = &["purchase", "buy", "checkout", "order", "pay", "subscribe", "place"];
    const CHANGES: &[&str] = &[
        "send",
        "post",
        "publish",
        "upload",
        "reply",
        "forward",
        "share",
        "delete",
        "trash",
        "remove",
        "create",
        "update",
        "submit",
        "book",
        "transfer",
        "merge",
        "comment",
        "set",
        "write",
        "put",
        "add",
        "cancel",
        "approve",
        "request",
        "move",
        "copy",
        "label",
        "unlabel",
        "mark",
        "apply",
        "accept",
        "respond",
        "invite",
        "install",
        "deploy",
        "edit",
        "patch",
        "push",
        "restore",
        "rollback",
        "pause",
        "unpause",
        "kill",
        "stop",
        "start",
        "run",
        "rerun",
        "retry",
        "invalidate",
        "replace",
        "upsert",
        "record",
        "stage",
        "issue",
        "revoke",
        "assign",
        "extend",
        "rename",
        "unmark",
        "untrash",
        "save",
        "change",
        "clear",
    ];
    if READS.contains(&verb) {
        return None;
    }
    if SPENDS.contains(&verb) {
        return guarded(Category::Spend, format!("{tool} spends money"));
    }
    if CHANGES.contains(&verb) {
        return guarded(
            Category::Outbound,
            format!("{tool} changes something outside this machine"),
        );
    }
    None
}
