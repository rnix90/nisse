// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-drive-letters: the Windows-like experience's drive letters (N-925b), run at login by the experience hook.
//!   nisse-drive-letters list     the drives and their letters (writes nothing)
//!   nisse-drive-letters apply    remember the letters, make the This PC folder, add This PC and the drives to Places
//!   nisse-drive-letters remove   take all of that away again (the Unix-like experience)

use std::path::PathBuf;
use std::process::ExitCode;

use nisse_drives::{network_drives, parse_lsblk, places, read_drives, this_pc, Letters, Plan};

const USAGE: &str = "usage: nisse-drive-letters list | apply | remove";

fn env_path(name: &str) -> Option<PathBuf> {
    std::env::var_os(name).filter(|v| !v.is_empty()).map(PathBuf::from)
}

struct Where {
    home: PathBuf,
    letters: PathBuf,
    places: PathBuf,
    this_pc: PathBuf,
}

fn locate() -> Where {
    let home = env_path("HOME").unwrap_or_else(|| PathBuf::from("."));
    let state = env_path("XDG_STATE_HOME").unwrap_or_else(|| home.join(".local/state"));
    let share = env_path("XDG_DATA_HOME").unwrap_or_else(|| home.join(".local/share"));
    Where { letters: state.join("nisse/drive-letters.json"), places: share.join("user-places.xbel"), this_pc: home.join("This PC"), home }
}

/// The disks of this computer and the mapped network drives, and the letters the network ones were mapped to (N-901q).
fn drives() -> Result<(Vec<nisse_drives::Fs>, std::collections::BTreeMap<String, char>), String> {
    let mut all = match env_path("NISSE_DRIVES_LSBLK_FILE") {
        Some(file) => parse_lsblk(&std::fs::read_to_string(&file).map_err(|e| e.to_string())?)?,
        None => read_drives()?,
    };
    let mut wanted = std::collections::BTreeMap::new();
    for n in network_drives(&env_path("NISSE_MOUNTS_ROOT").unwrap_or_else(|| PathBuf::from("/"))) {
        if let Some(letter) = n.letter {
            wanted.insert(n.fs.uuid.clone(), letter);
        }
        all.push(n.fs);
    }
    Ok((all, wanted))
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let w = locate();
    match args.first().map(String::as_str) {
        Some("list") if args.len() == 1 => {
            let mut letters = Letters::open(&w.letters);
            match drives() {
                Ok((d, wanted)) => {
                    for e in Plan::build_with(&d, &mut letters, &wanted).entries {
                        println!("{}: {} {}", e.letter, e.title, e.target.display());
                    }
                    ExitCode::SUCCESS
                }
                Err(e) => {
                    eprintln!("nisse-drive-letters: {e}");
                    ExitCode::from(1)
                }
            }
        }
        Some("apply") if args.len() == 1 => {
            let (d, wanted) = match drives() {
                Ok(d) => d,
                Err(e) => {
                    eprintln!("nisse-drive-letters: {e}");
                    return ExitCode::from(1);
                }
            };
            let mut letters = Letters::open(&w.letters);
            let plan = Plan::build_with(&d, &mut letters, &wanted);
            if let Err(e) = letters.save() {
                eprintln!("nisse-drive-letters: could not remember the letters: {e}");
                return ExitCode::from(1);
            }
            if let Err(e) = this_pc::write(&w.this_pc, &plan, &w.home) {
                eprintln!("nisse-drive-letters: This PC: {e}");
                return ExitCode::from(1);
            }
            let list: Vec<String> = plan.entries.iter().map(|e| format!("{}:", e.letter)).collect();
            let head = format!("{} drive{}: {}.", plan.entries.len(), if plan.entries.len() == 1 { "" } else { "s" }, list.join(" "));
            match places::write(&w.places, &plan, &w.this_pc) {
                Ok(places::Done::Written) => println!("{head} This PC and Places updated."),
                Ok(places::Done::NoPlacesFileYet) => println!("{head} This PC updated; Places not yet (the file manager has not made its list)."),
                Err(e) => {
                    eprintln!("nisse-drive-letters: Places: {e}");
                    return ExitCode::from(1);
                }
            }
            ExitCode::SUCCESS
        }
        Some("remove") if args.len() == 1 => {
            let a = this_pc::remove(&w.this_pc);
            let b = places::remove(&w.places);
            for (what, r) in [("This PC", a), ("Places", b)] {
                if let Err(e) = r {
                    eprintln!("nisse-drive-letters: {what}: {e}");
                    return ExitCode::from(1);
                }
            }
            println!("This PC and the drive letters removed.");
            ExitCode::SUCCESS
        }
        _ => {
            eprintln!("{USAGE}");
            ExitCode::from(2)
        }
    }
}
