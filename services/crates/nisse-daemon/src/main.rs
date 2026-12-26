// SPDX-License-Identifier: GPL-2.0-or-later
use std::sync::Arc;
use std::time::Duration;

use nisse_daemon::antigravity::AntigravityDriver;
use nisse_daemon::codex::CodexDriver;
use nisse_daemon::grok::GrokDriver;
use nisse_daemon::dbus::Daemon;
use nisse_daemon::provider::{DriverRunner, RoutingRunner};
use nisse_daemon::runner::{default_settings_path, AgentRunner, ClaudeCliRunner, FakeRunner};
use nisse_daemon::snapshots::ScriptSnapshots;
use nisse_daemon::undo::ScriptUndo;

#[tokio::main]
async fn main() -> zbus::Result<()> {
    // `nisse-daemon --read-app ID` prints what the accessibility bus shows for one application, as the watcher would read it (a check for support and the live tests)
    let args: Vec<String> = std::env::args().skip(1).collect();
    if let [flag, app] = args.as_slice() {
        if flag == "--read-app" {
            use nisse_inbox::watchlist::WindowReader;
            let handle = tokio::runtime::Handle::current();
            let wanted = app.clone();
            let text = tokio::task::spawn_blocking(move || nisse_daemon::atspi::BusTree::new(handle).and_then(|t| nisse_daemon::atspi::AtspiReader::new(t).read(&wanted)))
                .await
                .ok()
                .flatten();
            match text {
                Some(text) => println!("{text}"),
                None => {
                    eprintln!("nothing was read for {app}");
                    // what the accessibility bus does show, so a mismatch of names is visible
                    let handle = tokio::runtime::Handle::current();
                    let names = tokio::task::spawn_blocking(move || {
                        use nisse_daemon::atspi::A11yTree;
                        nisse_daemon::atspi::BusTree::new(handle).map(|t| t.applications().iter().map(|n| t.app_labels(n).join("/")).collect::<Vec<_>>())
                    })
                    .await
                    .ok()
                    .flatten();
                    // and what is under the app asked for, to see where a read comes up empty
                    let handle2 = tokio::runtime::Handle::current();
                    let wanted2 = app.clone();
                    let dump = tokio::task::spawn_blocking(move || {
                        use nisse_daemon::atspi::{find_app, A11yTree};
                        let t = nisse_daemon::atspi::BusTree::new(handle2)?;
                        let apps = t.applications();
                        let app = find_app(&t, &apps, &wanted2)?;
                        let mut lines = Vec::new();
                        let mut stack = vec![(app, 0usize)];
                        while let Some((n, d)) = stack.pop() {
                            if lines.len() >= 40 || d > 4 {
                                continue;
                            }
                            lines.push(format!("{}{:?} text={}", "  ".repeat(d), t.name(&n), t.text(&n).map(|x| x.len()).unwrap_or(0)));
                            for c in t.children(&n).into_iter().rev() {
                                stack.push((c, d + 1));
                            }
                        }
                        Some(lines)
                    })
                    .await
                    .ok()
                    .flatten();
                    match dump {
                        Some(lines) => eprintln!("under the app: {}", lines.join(" / ")),
                        None => eprintln!("no accessible application matches {app}"),
                    }
                    match names {
                        Some(names) => eprintln!("accessible applications: {}", names.join(", ")),
                        None => eprintln!("there is no accessibility bus"),
                    }
                }
            }
            return Ok(());
        }
    }
    let runner: Arc<dyn AgentRunner> = if std::env::var("NISSE_FAKE_RUNNER").as_deref() == Ok("1") {
        Arc::new(FakeRunner)
    } else {
        let mut runner = ClaudeCliRunner::new();
        if let Some(secs) = std::env::var("NISSE_CLI_HUNG_SECS")
            .ok()
            .and_then(|v| v.trim().parse::<u64>().ok())
            .filter(|s| *s > 0)
        {
            runner = runner.with_hung_after(Duration::from_secs(secs));
        }
        if let Some(settings) = default_settings_path() {
            runner = runner.with_settings(settings);
        }
        Arc::new(runner)
    };
    let sessions_file = nisse_daemon::state::default_state_path();
    // Max and Ollama backends go to Claude Code; each provider CLI gets its driver here (N-921c Codex, N-921d Antigravity, N-921e Grok Build). A provider whose driver is
    // not here yet answers with a plain message and never falls back to Claude Code.
    let provider_runner = |driver: Arc<dyn nisse_daemon::provider::CliDriver>| -> Arc<dyn AgentRunner> {
        let mut r = DriverRunner::new(driver).with_state_file(sessions_file.with_file_name("provider-sessions.json"));
        if let Some(secs) = std::env::var("NISSE_CLI_HUNG_SECS").ok().and_then(|v| v.trim().parse::<u64>().ok()).filter(|s| *s > 0) {
            r = r.with_hung_after(Duration::from_secs(secs));
        }
        Arc::new(r)
    };
    let runner: Arc<dyn AgentRunner> = Arc::new(
        RoutingRunner::new(runner)
            .with_driver(nisse_config::BackendKind::Codex, provider_runner(Arc::new(CodexDriver::new())))
            .with_driver(nisse_config::BackendKind::Grok, provider_runner(Arc::new(GrokDriver::new())))
            .with_driver(nisse_config::BackendKind::Antigravity, provider_runner(Arc::new(AntigravityDriver::new()))),
    );
    let mut daemon = Daemon::new(
        runner,
        nisse_config::default_config_path(),
        nisse_audit::default_log_path(),
    )
    .with_state_file(sessions_file.clone())
    .with_approvals_file(nisse_daemon::approvals::approvals_path_beside(&sessions_file))
    .with_system_config(nisse_config::SYSTEM_CONFIG.into())
    .with_remote_access(remote_options(&sessions_file))
    .with_usage_file(sessions_file.with_file_name("usage.json"))
    .with_killswitch_file(sessions_file.with_file_name("killswitch.json"))
    .with_events_dir(sessions_file.with_file_name("events"))
    .with_devices_file(nisse_daemon::devices::devices_path_beside(&sessions_file));
    // The rollback net (N-306): a snapshot pair around each AI turn. Off for the fake runner (development) and when
    // NISSE_NO_SNAPSHOTS=1; NISSE_SNAPSHOT_BATCH names another helper and NISSE_SNAPSHOT_SUDO=0 runs it without sudo.
    if std::env::var("NISSE_FAKE_RUNNER").as_deref() != Ok("1")
        && std::env::var("NISSE_NO_SNAPSHOTS").as_deref() != Ok("1")
    {
        daemon = daemon.with_snapshots(Arc::new(ScriptSnapshots::from_settings(
            std::env::var("NISSE_SNAPSHOT_BATCH").ok().as_deref(),
            std::env::var("NISSE_SNAPSHOT_SUDO").ok().as_deref(),
        )));
        // The undo list and the undo itself (N-311), under the same switches. NISSE_ROLLBACK_TOOL names another tool.
        daemon = daemon.with_undo(Arc::new(ScriptUndo::from_settings(
            std::env::var("NISSE_ROLLBACK_TOOL").ok().as_deref(),
            std::env::var("NISSE_SNAPSHOT_SUDO").ok().as_deref(),
            std::path::Path::new(nisse_daemon::undo::DEFAULT_ASKPASS),
        )));
    }
    // The AI's quiet jobs (N-701): the panel lists them and stops one.
    daemon = daemon.with_jobs(nisse_jobs::Paths::from_env(), Box::new(nisse_mcp_core::SystemRunner));
    // The setup from the person's own description (N-708): the approved preamble, and the description in their config folder.
    let config_home = std::env::var("XDG_CONFIG_HOME")
        .map(std::path::PathBuf::from)
        .unwrap_or_else(|_| std::path::PathBuf::from(std::env::var("HOME").unwrap_or_default()).join(".config"));
    daemon = daemon.with_setup(
        std::path::PathBuf::from("/usr/share/nisse/setup-preamble.md"),
        config_home.join("nisse/setup-prompt.md"),
    );
    // The secrets ledger for Settings (N-706).
    daemon = daemon.with_secrets(
        Box::new(nisse_mcp_core::SystemRunner),
        std::path::PathBuf::from(std::env::var("HOME").unwrap_or_default()),
    );
    daemon = daemon.with_screen_socket(nisse_daemon::screen::SOCKET.into());
    let screen_mark = nisse_daemon::screen::mark_path();
    if let Some(mark) = &screen_mark {
        daemon = daemon.with_screen_mark(mark.clone());
    }
    daemon.sync_screen_stop().await;
    daemon.sweep_orphan_events().await;
    let approvals = daemon.approvals();
    let usage = daemon.usage();
    let kill = daemon.killswitch();
    let usage_refresher = daemon.usage_refresher();
    let remote = daemon.remote();
    // The items of the AI Native shell's Actions column (N-940): kept in the person's data folder, fed by the notification monitor below.
    let inbox = match nisse_inbox::Store::open(&nisse_daemon::inbox::default_inbox_dir()) {
        Ok(store) => Some(Arc::new(std::sync::Mutex::new(store))),
        Err(error) => {
            eprintln!("nisse-daemon: the inbox could not be opened: {error}");
            None
        }
    };
    if let Some(store) = &inbox {
        daemon = daemon.with_inbox(Arc::clone(store));
        // what was archived or answered more than seven days ago goes, now and every hour
        let store = Arc::clone(store);
        tokio::spawn(async move {
            let mut hour = tokio::time::interval(std::time::Duration::from_secs(3600));
            loop {
                hour.tick().await;
                let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_millis() as u64);
                if let Some(Err(error)) = store.lock().ok().map(|mut s| s.forget_old(now)) {
                    eprintln!("nisse-daemon: old messages could not be removed: {error}");
                }
            }
        });
    }
    // the entries of the Schedule box (N-940i); what ended more than seven days ago goes, now and every hour
    match nisse_inbox::schedule::Schedule::open(&nisse_daemon::inbox::default_inbox_dir()) {
        Ok(schedule) => {
            let schedule = Arc::new(std::sync::Mutex::new(schedule));
            daemon = daemon.with_schedule(Arc::clone(&schedule));
            tokio::spawn(async move {
                let mut hour = tokio::time::interval(std::time::Duration::from_secs(3600));
                loop {
                    hour.tick().await;
                    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_millis() as u64);
                    if let Some(Err(error)) = schedule.lock().ok().map(|mut s| s.forget_old(now)) {
                        eprintln!("nisse-daemon: old schedule entries could not be removed: {error}");
                    }
                }
            });
        }
        Err(error) => eprintln!("nisse-daemon: the schedule could not be opened: {error}"),
    }
    daemon = daemon.with_watch_choice(nisse_daemon::inbox::default_inbox_dir().join("cloud-watching"));
    match nisse_inbox::watchlist::WatchList::open(&nisse_daemon::inbox::default_inbox_dir()) {
        Ok(list) => daemon = daemon.with_watchlist(Arc::new(std::sync::Mutex::new(list))),
        Err(error) => eprintln!("nisse-daemon: the watch list could not be opened: {error}"),
    }
    match nisse_inbox::setup::SharedSetup::open(&nisse_daemon::inbox::default_inbox_dir()) {
        Ok(setup) => daemon = daemon.with_shared_setup(setup),
        Err(error) => eprintln!("nisse-daemon: the shared setup could not be opened: {error}"),
    }
    // the port for paired phones and tablets (N-940d): off until the person turns Sync on, and then on a private network only
    daemon = daemon.with_sync(Arc::new(nisse_daemon::syncport::SyncPort::open(nisse_daemon::inbox::default_inbox_dir().with_file_name("sync"))));
    // "Change This" (N-940): a preview that was live when the daemon last stopped is undone first
    let sections = nisse_daemon::inbox::default_sections_dir();
    let own_shell = nisse_shellmode::own_shell::OwnShell::from_env();
    match nisse_inbox::change::Change::recover(&sections) {
        Ok(undone) if !undone.is_empty() => {
            eprintln!("nisse-daemon: put back the old version of {} after an unfinished change", undone.join(", "));
            if undone.iter().any(|s| s == "shell") && own_shell.sync().unwrap_or(false) {
                own_shell.restart_plasma();
            }
        }
        Ok(_) => {}
        Err(error) => eprintln!("nisse-daemon: an unfinished change could not be undone: {error}"),
    }
    let changes = Arc::new(std::sync::Mutex::new(nisse_inbox::change::ChangeManager::new(&sections)));
    daemon = daemon.with_changes(Arc::clone(&changes)).with_own_shell(own_shell);
    let watcher = daemon.watcher();
    let connection = zbus::connection::Builder::session()?
        .name("org.nisse.Daemon1")?
        .serve_at("/org/nisse/Daemon1", daemon)?
        .build()
        .await?;
    nisse_daemon::dbus::serve_sync(&connection).await?;
    nisse_daemon::dbus::run_change_countdown(&connection, changes).await?;
    nisse_daemon::dbus::forward_approval_signals(&connection, Arc::clone(&approvals)).await?;
    nisse_daemon::dbus::forward_screen_approvals(approvals, nisse_daemon::screen::SOCKET.into());
    if let Some(mark) = screen_mark {
        nisse_daemon::dbus::forward_screen_use(&connection, mark).await?;
    }
    nisse_daemon::dbus::forward_usage_signals(&connection, usage).await?;
    nisse_daemon::dbus::forward_entry_signals(&connection).await?;
    if let Some(store) = inbox {
        let (changed, items_changed) = tokio::sync::mpsc::unbounded_channel();
        nisse_daemon::dbus::forward_inbox_signals(&connection, items_changed).await?;
        // notifications are kept only while the person has AI Native on
        let enabled = Arc::new(nisse_daemon::inbox::CachedFlag::new(Duration::from_secs(10), || {
            nisse_shellmode::Paths::from_env().effective_choice().ai_native
        }));
        // the watched apps' windows are read by the same flag's say-so: nothing is read unless AI Native is on and the person put an app on the list
        tokio::spawn(watcher.run(Arc::clone(&store), Arc::clone(&enabled), changed.clone()));
        tokio::spawn(async move {
            if let Err(error) = nisse_daemon::inbox::run_monitor(store, enabled, changed).await {
                eprintln!("nisse-daemon: the notification monitor stopped: {error}");
            }
        });
    }
    nisse_daemon::dbus::forward_killswitch_signals(&connection, Arc::clone(&kill)).await?;
    // The limits are only known after a turn; read them once now so a status bar has something to show.
    tokio::spawn(async move {
        usage_refresher.refresh().await;
    });
    if let Some(remote) = &remote {
        nisse_daemon::dbus::forward_remote_signals(&connection, Arc::clone(remote)).await?;
        // The switch was left on: bring the server back (not while the kill switch is on; releasing it does).
        if !kill.is_engaged() {
            remote.resume().await;
        }
    }
    // Until the session ends: then the remote access server goes too, and the switch stays on for the next start.
    let mut term = tokio::signal::unix::signal(tokio::signal::unix::SignalKind::terminate())?;
    tokio::select! {
        _ = term.recv() => {}
        _ = tokio::signal::ctrl_c() => {}
    }
    nisse_daemon::dbus::end_screen_approvals(std::path::Path::new(nisse_daemon::screen::SOCKET)).await;
    if let Some(remote) = remote {
        remote.stop_for_exit().await;
    }
    Ok(())
}

/// Where the remote access server runs and what it uses (N-209): the home folder, the machine's Claude settings (the
/// audit and guardrail hooks), a name from the host name, and a wait of 5 seconds growing to 5 minutes between restarts.
fn remote_options(sessions_file: &std::path::Path) -> nisse_daemon::remote::RemoteOptions {
    let home = std::env::var_os("HOME")
        .map(std::path::PathBuf::from)
        .unwrap_or_default();
    let host = std::fs::read_to_string("/proc/sys/kernel/hostname")
        .map(|h| h.trim().to_string())
        .ok()
        .filter(|h| !h.is_empty())
        .unwrap_or_else(|| "this-computer".to_string());
    nisse_daemon::remote::RemoteOptions {
        binary: None,
        state_file: Some(sessions_file.with_file_name("remote.json")),
        claude_json: home.join(".claude.json"),
        work_dir: home,
        settings: default_settings_path(),
        name: format!("nisse-{host}"),
        backoff_initial: Duration::from_secs(5),
        backoff_max: Duration::from_secs(300),
        mode: Arc::new(|| "default".to_string()), // replaced by the daemon: it follows the authority switch
    }
}
