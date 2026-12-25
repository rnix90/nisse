// SPDX-License-Identifier: GPL-2.0-or-later
//! The session's wallet: a wallet service nobody has started yet (an automatic or fingerprint sign-in) is started, so moving
//! to a new computer does not leave the passwords behind.

use nisse_mcp_core::{Output, Runner};
use nisse_transfer::{SessionWallet, Wallet};

const ERROR: &str = "Traceback (most recent call last):\ngi.repository.GLib.GError: g-dbus-error-quark: \
                     GDBus.Error:org.freedesktop.DBus.Error.ServiceUnknown: The name is not activatable (2)\n";

struct Asleep {
    on: bool,
    started: bool,
}

impl Runner for Asleep {
    fn run(&mut self, argv: &[String], _stdin: Option<&[u8]>) -> Result<Output, String> {
        let out = |status, stdout: &str, stderr: &str| Ok(Output { status, stdout: stdout.into(), stderr: stderr.into() });
        if argv[0] == "busctl" && argv.iter().any(|a| a == "org.kde.secretservicecompat") {
            self.started = self.on;
            return out(0, "u 1\n", "");
        }
        assert_eq!(argv[0], "python3");
        if self.started {
            out(0, r#"[{"label":"Mail","attributes":{},"secret":"eA==","content_type":"text/plain"}]"#, "")
        } else {
            out(1, "", ERROR)
        }
    }
}

#[test]
fn a_wallet_service_that_is_not_running_is_started() {
    let items = SessionWallet { run: &mut Asleep { on: true, started: false } }.items().unwrap();
    assert_eq!(items.len(), 1);
    SessionWallet { run: &mut Asleep { on: true, started: false } }.create(&items[0]).unwrap();
}

#[test]
fn a_wallet_that_is_switched_off_is_said_in_plain_words() {
    let said = SessionWallet { run: &mut Asleep { on: false, started: false } }.items().err().unwrap();
    assert_eq!(said, "The wallet is switched off.");
}
