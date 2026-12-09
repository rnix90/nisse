// SPDX-License-Identifier: GPL-2.0-or-later
//! N-708: setting the computer up from the person's own description. `RunSetup` keeps the description on this machine only,
//! starts a session titled Setup and sends it the approved preamble (N-707) and then the description; `GetSetupPrompt` gives
//! the saved description back for the panel to show and run again.
use std::fs;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use async_trait::async_trait;
use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use tokio::sync::mpsc::Sender;
use zbus::{Connection, Proxy};

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";
const PREAMBLE: &str = "# Setting up this computer\n\nThese instructions come first and always apply.\n";

#[derive(Default)]
struct Recorder {
    prompts: Mutex<Vec<(String, String)>>,
}

#[async_trait]
impl AgentRunner for Recorder {
    async fn run(&self, req: RunRequest, tx: Sender<RunEvent>) {
        self.prompts.lock().unwrap().push((req.session_id.clone(), req.prompt.clone()));
        let _ = tx.send(RunEvent::Started).await;
        let _ = tx.send(RunEvent::Text("Done.".into())).await;
        let _ = tx.send(RunEvent::Done).await;
    }
}

async fn start(name: &str, with_preamble: bool) -> (Connection, Proxy<'static>, PathBuf, Arc<Recorder>) {
    let dir = std::env::temp_dir().join(format!("nisse-daemon-setup-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    let preamble = dir.join("setup-preamble.md");
    if with_preamble {
        fs::write(&preamble, PREAMBLE).unwrap();
    }
    let recorder = Arc::new(Recorder::default());
    let daemon = Daemon::new(recorder.clone(), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_approvals_file(dir.join("approvals.json"))
        .with_setup(preamble, dir.join("config/nisse/setup-prompt.md"));
    let (s, c) = tokio::net::UnixStream::pair().unwrap();
    let server = zbus::connection::Builder::unix_stream(s)
        .server(zbus::Guid::generate())
        .unwrap()
        .p2p()
        .serve_at(PATH, daemon)
        .unwrap()
        .build();
    let client = zbus::connection::Builder::unix_stream(c).p2p().build();
    let (server, client) = tokio::try_join!(server, client).unwrap();
    let proxy = Proxy::new(&client, NAME, PATH, NAME).await.unwrap();
    (server, proxy, dir, recorder)
}

#[tokio::test]
async fn a_setup_is_a_session_titled_setup_that_gets_the_preamble_first() {
    let (_server, proxy, dir, recorder) = start("run", true).await;
    let empty: String = proxy.call("GetSetupPrompt", &()).await.unwrap();
    assert_eq!(empty, "");
    let prompt = "Install htop and turn on the SSH server.";
    let id: String = proxy.call("RunSetup", &(prompt,)).await.unwrap();

    // kept on this machine, for the person only
    let saved = dir.join("config/nisse/setup-prompt.md");
    assert_eq!(fs::read_to_string(&saved).unwrap(), prompt);
    use std::os::unix::fs::PermissionsExt;
    assert_eq!(fs::metadata(&saved).unwrap().permissions().mode() & 0o077, 0, "readable by others");
    let back: String = proxy.call("GetSetupPrompt", &()).await.unwrap();
    assert_eq!(back, prompt);

    // the session: titled Setup, its first message the preamble and then the description
    let mut sent = None;
    for _ in 0..50 {
        sent = recorder.prompts.lock().unwrap().first().cloned();
        if sent.is_some() {
            break;
        }
        tokio::time::sleep(Duration::from_millis(50)).await;
    }
    let (session, text) = sent.expect("the setup was sent to the AI");
    assert_eq!(session, id);
    assert!(text.starts_with(PREAMBLE.trim_end()), "{text}");
    let at_preamble = text.find("These instructions come first").unwrap();
    let at_prompt = text.find(prompt).unwrap();
    assert!(at_preamble < at_prompt, "{text}");
    let sessions: Vec<String> = proxy.call("ListSessions", &()).await.unwrap();
    let setup = sessions
        .iter()
        .map(|s| serde_json::from_str::<serde_json::Value>(s).unwrap())
        .find(|s| s["id"] == id.as_str())
        .expect("the session is listed");
    assert_eq!(setup["title"], "Setup");
    let audit = fs::read_to_string(dir.join("audit.jsonl")).unwrap();
    assert!(audit.contains("setup-run"), "{audit}");
}

#[tokio::test]
async fn an_empty_description_or_a_missing_preamble_is_refused() {
    let (_server, proxy, dir, recorder) = start("refuse", true).await;
    assert!(proxy.call::<_, _, String>("RunSetup", &("   ",)).await.is_err());
    let too_long = "x".repeat(20_001);
    assert!(proxy.call::<_, _, String>("RunSetup", &(too_long.as_str(),)).await.is_err());
    assert!(!dir.join("config/nisse/setup-prompt.md").exists());
    let (_server2, proxy2, _dir2, _rec2) = start("nopre", false).await;
    let err = proxy2.call::<_, _, String>("RunSetup", &("Install htop.",)).await.unwrap_err();
    assert!(err.to_string().contains("preamble"), "{err}");
    assert!(recorder.prompts.lock().unwrap().is_empty());
}
