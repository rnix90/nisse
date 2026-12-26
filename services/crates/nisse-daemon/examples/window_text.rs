// SPDX-License-Identifier: GPL-2.0-or-later
//! What the daemon reads of an application's windows over the accessibility bus: `window_text org.kde.kate`. For work on the watch list and the Schedule on a live system.
use nisse_daemon::atspi::{AtspiReader, BusTree};
use nisse_inbox::watchlist::WindowReader;

fn main() {
    let Some(app) = std::env::args().nth(1) else {
        eprintln!("usage: window_text DESKTOP-ID");
        std::process::exit(64);
    };
    let runtime = tokio::runtime::Runtime::new().expect("a runtime");
    let Some(tree) = BusTree::new(runtime.handle().clone()) else {
        eprintln!("there is no accessibility bus");
        std::process::exit(1);
    };
    match AtspiReader::new(tree).read(&app) {
        Some(text) => println!("{text}"),
        None => eprintln!("{app} shows no text"),
    }
}
