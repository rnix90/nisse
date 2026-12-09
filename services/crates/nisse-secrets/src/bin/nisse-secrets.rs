// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-secrets: the secrets ledger (N-706), for the panel.
//!
//!   nisse-secrets ledger            every secret by area, as JSON, without a value
//!   nisse-secrets store NAME        saves the value read from stdin under NAME in the wallet
//!   nisse-secrets remove NAME       deletes nisse's secret NAME
//!
//! There is deliberately no command that prints a value.

use std::io::Read;
use std::process::ExitCode;

use nisse_mcp_core::SystemRunner;

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let home = std::path::PathBuf::from(std::env::var("HOME").unwrap_or_default());
    let result = match args.iter().map(String::as_str).collect::<Vec<_>>().as_slice() {
        ["ledger"] => {
            println!("{}", nisse_secrets::ledger(&mut SystemRunner, &home));
            Ok(())
        }
        ["store", name] => {
            let mut value = Vec::new();
            match std::io::stdin().read_to_end(&mut value) {
                Ok(_) => nisse_secrets::store(&mut SystemRunner, name, &value),
                Err(e) => Err(format!("could not read the value: {e}")),
            }
        }
        ["remove", name] => nisse_secrets::remove(&mut SystemRunner, name),
        _ => {
            eprintln!("usage: nisse-secrets ledger | store NAME (the value on stdin) | remove NAME");
            return ExitCode::from(2);
        }
    };
    match result {
        Ok(()) => ExitCode::SUCCESS,
        Err(e) => {
            eprintln!("nisse-secrets: {e}");
            ExitCode::from(1)
        }
    }
}
