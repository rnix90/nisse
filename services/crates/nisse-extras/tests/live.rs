// SPDX-License-Identifier: GPL-2.0-or-later
// N-901l: what nisse-extras can tell about a running install: dnf5's output lines, whether anything is moving, and a command that can be
// stopped. The dnf lines below are real dnf5 5.4.8 output with its stdout and stderr on pipes.

use nisse_extras::live::{group_io, parse_dnf_line, parse_size, DnfEvent, Event, Live, Movement, Verdict};
use nisse_extras::apply::{Runner, SystemRunner};
use std::time::{Duration, Instant};

#[test]
fn sizes_read_as_bytes() {
    assert_eq!(parse_size("17 KiB"), Some(17 * 1024));
    assert_eq!(parse_size("16.5 KiB"), Some(16896));
    assert_eq!(parse_size("1.0 MiB"), Some(1024 * 1024));
    assert_eq!(parse_size("53 MiB"), Some(53 * 1024 * 1024));
    assert_eq!(parse_size("1.5 GiB"), Some(1610612736));
    assert_eq!(parse_size("1.0   B"), Some(1));
    assert_eq!(parse_size("12 B"), Some(12));
    assert_eq!(parse_size("lots"), None);
}

#[test]
fn dnf_lines_are_told_apart() {
    assert_eq!(
        parse_dnf_line("Total size of inbound packages is 53 MiB. Need to download 53 MiB."),
        Some(DnfEvent::Download { bytes: 53 * 1024 * 1024 })
    );
    assert_eq!(
        parse_dnf_line("Total size of inbound packages is 0 B. Need to download 0 B."),
        Some(DnfEvent::Download { bytes: 0 })
    );
    assert_eq!(
        parse_dnf_line("[ 2/46] OpenTimelineIO-0:0.17.0-5.fc44. 100% |   1.0 MiB/s | 249.1 KiB |  00m00s"),
        Some(DnfEvent::Package { n: 2, total: 46, bytes: 255078 })
    );
    assert_eq!(
        parse_dnf_line("[1/1] sl-0:5.02-25.fc44.x86_64          100% |  38.2 KiB/s |  16.5 KiB |  00m00s"),
        Some(DnfEvent::Package { n: 1, total: 1, bytes: 16896 })
    );
    // the summary line after the packages is not a package
    assert_eq!(parse_dnf_line("[1/1] Total                             100% |  20.0 KiB/s |  16.5 KiB |  00m01s"), None);
    assert_eq!(parse_dnf_line("Running transaction"), Some(DnfEvent::Transaction));
    assert_eq!(
        parse_dnf_line("[3/3] Installing sl-0:5.02-25.fc44.x86_ 100% |  49.0 KiB/s |  22.7 KiB |  00m00s"),
        Some(DnfEvent::Step { n: 3, total: 3 })
    );
    assert_eq!(
        parse_dnf_line("[1/3] Verify package files              100% | 250.0   B/s |   1.0   B |  00m00s"),
        Some(DnfEvent::Step { n: 1, total: 3 })
    );
    assert_eq!(parse_dnf_line("Updating and loading repositories:"), None);
    assert_eq!(parse_dnf_line("--------------------------------------------------------------------------------"), None);
    assert_eq!(parse_dnf_line(""), None);
}

#[test]
fn a_whole_dnf_run_moves_through_downloading_to_installing() {
    let run = "Updating and loading repositories:
Repositories loaded.
Total size of inbound packages is 17 KiB. Need to download 17 KiB.
After this operation, 21 KiB extra will be used (install 21 KiB, remove 0 B).
[1/1] sl-0:5.02-25.fc44.x86_64          100% |  38.2 KiB/s |  16.5 KiB |  00m00s
--------------------------------------------------------------------------------
[1/1] Total                             100% |  20.0 KiB/s |  16.5 KiB |  00m01s
Running transaction
[1/3] Verify package files              100% | 250.0   B/s |   1.0   B |  00m00s
[2/3] Prepare transaction               100% |   4.0   B/s |   1.0   B |  00m00s
[3/3] Installing sl-0:5.02-25.fc44.x86_ 100% |  49.0 KiB/s |  22.7 KiB |  00m00s
Complete!";
    let mut live = Live::new();
    assert_eq!(live.phase, "working");
    let mut phases = Vec::new();
    for line in run.lines() {
        live.feed(line);
        if phases.last() != Some(&live.phase) {
            phases.push(live.phase);
        }
    }
    assert_eq!(phases, vec!["working", "downloading", "installing"]);
    assert_eq!(live.total_bytes, Some(17 * 1024));
    assert_eq!(live.done_bytes, 16896, "what was fetched; the install steps add nothing");
    assert_eq!(live.step, Some((3, 3)));
}

#[test]
fn nothing_to_download_goes_straight_to_installing_and_a_package_count_is_kept() {
    let mut live = Live::new();
    live.feed("Total size of inbound packages is 0 B. Need to download 0 B.");
    assert_eq!(live.phase, "installing");
    let mut live = Live::new();
    live.feed("Total size of inbound packages is 53 MiB. Need to download 53 MiB.");
    live.feed("[ 1/46] dvdauthor-0:0.7.2-29.fc44.x86_6 100% |   1.0 MiB/s | 210.7 KiB |  00m00s");
    live.feed("[ 2/46] OpenTimelineIO-0:0.17.0-5.fc44. 100% |   1.0 MiB/s | 249.1 KiB |  00m00s");
    assert_eq!(live.phase, "downloading");
    assert_eq!(live.step, Some((2, 46)));
    assert_eq!(live.done_bytes, 215757 + 255078);
}

#[test]
fn movement_needs_a_kilobyte_since_the_last_look() {
    let mut m = Movement::new(1000);
    assert_eq!(m.moved, 1000);
    m.observe(0, 1001);
    assert_eq!(m.moved, 1000, "nothing read or written: not moving");
    m.observe(500, 1002);
    assert_eq!(m.moved, 1000, "half a kilobyte is housekeeping, not an install");
    m.observe(500 + 4096, 1003);
    assert_eq!(m.moved, 1003);
    m.observe(500 + 4096 + 10, 1010);
    assert_eq!(m.moved, 1003, "it stands still again");
    // a counter that goes down (a new command started) is not a stall and not a move
    m.observe(0, 1011);
    assert_eq!(m.moved, 1003);
}

#[test]
fn the_io_of_a_process_group_is_read_from_proc() {
    use std::os::unix::process::CommandExt;
    let dir = std::env::temp_dir().join(format!("nisse-live-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let file = dir.join("f");
    // its own process group, as nisse-extras starts every command; the shell itself keeps writing, so there is something to read at any moment
    let mut busy = std::process::Command::new("sh")
        .args(["-c", &format!("while :; do echo xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx >> '{}'; done", file.display())])
        .process_group(0)
        .spawn()
        .unwrap();
    let mut idle = std::process::Command::new("sleep").arg("30").process_group(0).spawn().unwrap();
    std::thread::sleep(Duration::from_millis(1200));
    let busy_io = group_io(busy.id());
    let idle_io = group_io(idle.id());
    let _ = busy.kill();
    let _ = idle.kill();
    let _ = busy.wait();
    let _ = idle.wait();
    let _ = std::fs::remove_dir_all(&dir);
    assert!(busy_io >= 1_000_000, "a command that keeps writing shows its I/O: {busy_io}");
    assert!(idle_io < 100_000, "a sleeping command shows almost none: {idle_io}");
    assert_eq!(group_io(4_000_000_000), 0, "no such group");
}

#[test]
fn a_command_streams_its_lines_and_can_be_stopped() {
    let mut r = SystemRunner;
    let mut lines: Vec<String> = Vec::new();
    let mut ticks = 0;
    let out = r
        .run_watched(&["sh".into(), "-c".into(), "echo one; echo two >&2; sleep 1.3; echo three".into()], &mut |e| {
            match e {
                Event::Line(l) => lines.push(l.to_string()),
                Event::Tick { .. } => ticks += 1,
            }
            Verdict::Continue
        })
        .unwrap();
    assert_eq!(out, "one\nthree\n");
    lines.sort();
    assert_eq!(lines, vec!["one", "three", "two"]);
    assert!(ticks >= 1, "a tick for each quiet second");

    let started = Instant::now();
    let err = r
        .run_watched(&["sh".into(), "-c".into(), "sleep 60 & sleep 60".into()], &mut |e| match e {
            Event::Tick { .. } => Verdict::Cancel,
            _ => Verdict::Continue,
        })
        .unwrap_err();
    assert!(err.contains("cancelled"), "{err}");
    assert!(started.elapsed() < Duration::from_secs(15), "the whole group is stopped, not waited for: {:?}", started.elapsed());
}
