# Merge scrubs

Every merge to `main` is preceded by a scrub (CLAUDE.md rule 4). Newest first. Findings are fixed in place when small
and become ledger tasks when larger. Record, then merge.

## 2026-12-20: daily (383 commits ahead, 1698 files) into main, ledger task N-816 (Milestone 2, product version 0.2)

Scope: the whole of Milestone 2 since the last merge (2026-11-12): code, docs, the ledger and the public-repo rules. Not re-run
here: the ISO build and the VM checks; the final ISO of 2026-12-10 (3,644,930,048 bytes, daemon 0.1-50, screen 0.1-15) passed
GATE 6 and the N-812e gate pass (polkit confirmation, controls, screen, choices) on a fresh install, and nothing on the ISO has
changed since (only docs). Bert then ran his own trial on an installed system (N-815): "pretty stellar". Scrub done by the agent
alone; no review subagent (the third whole-branch review, N-812d, read the code on 2026-12-10).

Checks run: the repo and build scripts on the host (16), `python -m pytest tools` (944 passed), in the build VM `cargo test
--workspace` and `cargo clippy --workspace --all-targets` (clean), the panel's ctest (18 of 18), and the RPM and shell scripts
(58 ok); the ledger check, an ASCII audit of the two files changed here, and a search of tracked files for addresses,
credentials and personal names.

Findings and corrections made in place:

- **Stale:** `README.md` still said the ISO "boots to Plasma" and nothing more. Rewritten for Milestone 2 (installs to disk,
  the AI layer, VM-proven only, no published ISO or update channel yet).
- **Stale:** `docs/roadmap.md` "Where we are" described Milestone 1 only; the "Decisions waiting" list still held the default
  apps (decided 2026-11-25); item 4.3 still described a manual checklist (replaced by Bert's own trial); item 2.5 described a
  per-session checkbox (changed to one per-machine switch by N-209); the "Later" list still planned to move the ISO to
  Fedora's updates repository (decided against, N-907). All corrected.
- **Supersession:** `docs/milestone-1-acceptance.md` said the ISO is frozen "until the updates repository is added"; it stays
  frozen by decision (N-907). Corrected.
- **Contradiction:** N-811 (the soak run) said "closed at GATE 6" while its box was open. It stays open and deferred, and
  now says so; nothing waits on it.
- **Unowned work:** none. What is open has an owner: N-518e (a real machine with a TPM), N-617 (after Stage 9), N-811
  (deferred, optional), N-815a (deferred by Bert on 2026-12-20: a phone session in autonomous mode stays treated as
  unguarded, and the panel says so), and Stage 9 (N-901 to N-919).
- **Built, tested, never called:** no new sweep here; the N-812d review and the N-812e gate pass covered it (the gate found
  one real case: Qt's password field had no role the AI's screen tools knew, fixed in nisse-screen 0.1-15).
- **Public repo:** no credentials and no network addresses in tracked files. The only personal strings are the public GitHub
  login in the mirror's URL, the maintainer line in RPM changelogs (a no-reply address) and the build host's machine names in
  some docs; all of these were already on `main` and are accepted.
- **Known and accepted:** `tests/shell/test_run_vm.sh` fails inside the Linux build VM (it needs the Windows host's path
  tools) and passes on the host; it is a host-side test.

## 2026-11-12: daily (15 commits ahead) into main, ledger task N-002

Scope: the docs, the ledger, the brand art tooling and the host-side tests. Not re-run here: the ISO build and boot
tests (last run 2026-11-04 on the rebuilt ISO, sha 5cbcdf60; nothing on the ISO has changed since, only docs and
`tools/brandart`). Scrub done by the agent alone; no review subagent.

Checks run: `tests/build/test_cargo_lock.sh`, `tests/repo/test_tracked_files.sh`, `tests/build/test_system_art.sh`,
`hw` pytest (55), `tools/brandart` and `tools/ledger` pytest (71), ledger structure check, ASCII audit.

Findings and corrections made in place:

- **Real bug, fixed (test first):** `tools/brandart/serve.py` answered an oversized request body with a 413 and hung up
  without reading it, so about 4 requests in 100 on Windows reached the client as a connection reset instead of a 413
  (measured: 6 of 150; a browser would show a network error). The server now reads and discards the body, up to
  32 MB, before answering. Regression test `test_an_oversized_body_gets_its_413_every_time` (failed before the fix
  with WinError 10053); the same measurement is now 0 of 150. Found because the full suite failed once where the
  single test passed three times.
- **Stale:** `README.md` still said "Day zero. No build system, base, or package set chosen yet." Rewritten.
- **Supersession:** `docs/milestone-1-decisions.md` still listed the fuller Fedora preset and the Claude hook JSON as
  open. Both were resolved earlier (2026-11-02 and 2026-10-29). Marked RESOLVED; the hook verification, which lived only
  in the agent's memory, is now recorded in `docs/claude-cli-notes.md`.
- **Roadmap:** item 1.0 (branding foundations) was not marked done; "Public alpha ISO" contradicted the 2026-11-02
  decision that there is no alpha label. Fixed (now "First public ISO").
- **Unowned work:** none new. The open items the old docs carried (supervised `-p` behavior, remote control on
  daemon sessions, the managed-settings path, Bert's manual Milestone 1 checklist) are now owned by N-201, N-202 and
  N-003.
- **Known and accepted:** `test_system_art` and `test_tracked_files` fail inside the build VM (no Pillow, not a git
  checkout) and pass on the host; they are host-side tests.
