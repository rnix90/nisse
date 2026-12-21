# Install progress, stall notice and cancel (N-901l, 2026-12-21)

Filed from Bert's first-boot setup on the mini PC (Wi-Fi, 4 GB): while the third-party options installed he could not tell how far along they
were or whether anything had stalled.

## What the spike found (build VM, dnf5 5.4.8)

- With its output on a pipe (the root helper's case) dnf5 prints no live bar. It prints, on stderr and stdout alike: the transaction table, then
  `Total size of inbound packages is 53 MiB. Need to download 53 MiB.`, then ONE line per package as it finishes downloading,
  `[ 1/46] name-1.0-1.fc44.x86_64   100% |   1.0 MiB/s | 210.7 KiB |  00m00s`, a dashed line, `[46/46] Total ...`, then `Running transaction` and
  `[1/3] Verify package files`, `[2/3] Prepare transaction`, `[3/3] Installing name-...`. Nothing is printed inside a package: a 100 MB package on
  slow Wi-Fi is silent until it is done.
- So a real amount exists for dnf (bytes to fetch, packages n of N, bytes done), but not for `curl` and `git clone` (the boards, the local model),
  whose output nisse-extras hides, and not inside one package.
- The one signal every one of these programs gives is I/O: `/proc/PID/io` `rchar` and `wchar` of the processes of the command's group grow while it
  receives or writes data and stand still when it is stuck. nisse-extras starts each command as its own process group and samples that every second.
  "Moving" means at least 1 KiB more than a second ago. The stall rule is the page's: nothing moving for 60 seconds.
- A cancel cannot go through the root helper (it is busy for the whole install and answers one call at a time). The page writes a request file in a
  folder that exists for it (`/run/nisse-extras/cancel`, sticky and world-writable: the worst anyone local can do is cancel an install); the root
  `nisse-extras` sees it within a second, stops the running command's process group and undoes the item exactly as it does for a failure.

## What it does (Bert, 2026-12-21: Cancel stops this one, keeps the rest)

`progress.json` gives every item: `state` (waiting, working, done, failed, cancelled), `phase` (waiting, working, downloading, installing, done, failed,
cancelled), `step` (n of N), `total_bytes` and `done_bytes` when dnf says, `started` and `moved` (unix seconds), and `log` (the newest 20 lines the
commands printed). The page draws a bar (a moving one when there is no total), the amount and the elapsed time, and after 60 quiet seconds the line
"No progress for a minute. Still working, or stuck?" with Show Log. Every working item has Cancel.

Cancel (the page creates `/run/nisse-extras/cancel`; tmpfiles.d makes the folder with the sticky bit at every boot):

- stops the running command's whole process group (TERM, then KILL after three seconds) and undoes the item as a failure does: the repository file
  and key it made are removed, replaced packages are put back, nothing is recorded as installed;
- is not a failure: the run goes on with the next item and exits 0, and the item shows "Stopped";
- is ignored once dnf says "Running transaction" (the packages are going in): stopping rpm there is not safe, so the page offers no Cancel in that
  phase and the install drops a request that arrives anyway, so it cannot cancel the next item;
- a request left from an earlier run is removed when an apply starts;
- the page takes a stopped item out of the answer (a second, quick apply), so it is not tried again at the next start, and says so.

## Proven (2026-12-21, build VM)

- `cargo test -p nisse-extras`: dnf line parsing against real dnf5 5.4.8 output, the I/O sampling of a real process group, a streamed command and a
  stopped one, the apply loop with a scripted runner (phase, amounts, time, stall, log, cancel, cancel ignored while installing, stale request), and
  the real binary against a stand-in `dnf` that fetches a little and then stalls: the progress file shows the download, a cancel ends it in about a
  second, the repository file is gone, exit 0.
- The page (QtTest and the offscreen harness): sizes and times, the stall rule at 59 and 60 seconds, the bar, Show Log, Cancel writing the request, no
  Cancel while installing. Picture: `docs/screenshots/n901l-extras-progress.png`.

## Not proven yet

- A real throttled Wi-Fi install of a real item on a real installed nisse (needs the ISO rebuild), and what a person sees on the mini PC's panel.
- Cancel of a board or local-model fetch (they run `curl` and `git` through the same watcher, but only the dnf amounts are parsed: those items show a
  moving bar, the time and the stall question, no percent).
