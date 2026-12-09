// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-jobs: the AI's quiet jobs (N-701).
//!
//!   nisse-jobs list                  every job as JSON lines, with its last result
//!   nisse-jobs run NAME              run the job's command now (what its timer's service does); exits with its status
//!   nisse-jobs start NAME            run it once through its service, in the background
//!   nisse-jobs remove NAME           stop its timer and delete it
//!
//! Jobs are made through the AI's create_job tool, which records the owning session.

use std::process::ExitCode;

use nisse_jobs::{list, remove, run, start, Paths};
use nisse_mcp_core::SystemRunner;

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let paths = Paths::from_env();
    let result = match args.iter().map(String::as_str).collect::<Vec<_>>().as_slice() {
        ["list"] => {
            for job in list(&paths) {
                println!("{job}");
            }
            Ok(0)
        }
        ["run", name] => run(&paths, name, &nisse_audit::now_rfc3339()),
        ["start", name] => start(&paths, name, &mut SystemRunner).map(|_| 0),
        ["remove", name] => remove(&paths, name, &mut SystemRunner).map(|_| 0),
        _ => {
            eprintln!("usage: nisse-jobs list | run NAME | start NAME | remove NAME");
            return ExitCode::from(2);
        }
    };
    match result {
        Ok(code) => ExitCode::from(code.clamp(0, 255) as u8),
        Err(e) => {
            eprintln!("nisse-jobs: {e}");
            ExitCode::from(1)
        }
    }
}
