# Safe-apply: updating with a way back (N-308)

`nisse-apply-updates` (package `nisse-update`) is the update flow of the rollback net. It does not decide when to
update (the update policy, N-703, and the scheduled job, N-704, do), it does the update safely once asked. It sits on the
snapshots (`docs/snapshots.md`) and on the boot fallback (`docs/boot-recovery.md`); N-309 (health check) and N-310
(watchdog) read the state it leaves.

## What it does

    nisse-apply-updates run [--reboot] [--tries N] [--dnf-arg ARG]...

| Step | What happens |
|---|---|
| 1. A way back, or no update | Refuses on live media, on a root that is not btrfs, without the snapper root config, below 10% free space (the snapshot hook would skip there, and without a snapshot there is no way back), and while an earlier update is still pending verification. Nothing is touched when it refuses. |
| 2. Snapshot | A "before" snapshot (type pre, cleanup `number`, userdata `nisse=safe-apply`): the rollback target. The dnf hook of nisse-snapshots stands aside for this run (`NISSE_SNAPSHOT_SKIP`), so the change is not snapshotted twice. If the snapshot cannot be taken the update does not start. |
| 3. Hardware kernel | `nisse-hwroute` (when installed) keeps the kernel and drivers this machine needs in place (Surface, Intel MacBook). A failure stops the run. |
| 4. Packages | `dnf upgrade -y --refresh`, plus any `--dnf-arg`. A failure stops the run. |
| 5. Nothing changed? | Then the "before" snapshot is deleted again and the state is idle (`last=nothing-to-do`): no arm, no reboot. |
| 6. Pending verification | The paired "after" snapshot is taken, the state becomes `pending-verify`, and GRUB is armed on the "before" snapshot (`nisse-boot arm --tries N SNAPSHOT`, 3 tries by default). GRUB is armed last. |
| 7. Reboot | Only with `--reboot` (Bert's decision: a desktop is never restarted under open work; when the quiet updater may reboot is N-703). Otherwise it says a reboot is needed to finish and verify. |

A failure at any step records `state=failed` with a one-line `message=`, arms nothing, and never reboots, even with
`--reboot`: an update that could not be armed has no way back by itself. The snapshot number is in the state.

## What stays: Qt and Plasma (N-308a)

nisse's own programs are built on Qt's private interface, and its on-screen keyboard is a patched build, both against the
Fedora release the image is built from. Without help `dnf upgrade` on an installed system failed as a whole once Fedora's
`updates` repository moved to a newer Qt. Decided (Bert, 2026-12-05): hold Qt and Plasma and take the other updates.

| File | What it does |
|---|---|
| `/usr/share/dnf5/repos.override.d/90-nisse-pin.repo` | leaves Qt and Plasma out of Fedora's `updates` repository |
| `/usr/share/dnf5/libdnf.conf.d/90-nisse-updates.conf` | `best=False`: an update that needs the newer Qt is skipped instead of stopping the rest |

- **Much more than Qt and Plasma stays behind.** Whatever is built for the newer Qt waits too: measured 2026-12-05, about
  170 other source packages, among them all of KDE Frameworks, KDE's applications (Dolphin, Konsole, Okular), KDE
  Connect, and gpgme, appstream, gstreamer1-plugins-good, poppler and vlc. **Their fixes, security fixes included, do not
  arrive** until nisse is built on a newer Fedora set or has its own update server.
- **`best=False` also covers what you run yourself.** `dnf install` and `dnf upgrade` pick an older version, or skip, and
  no longer stop to say that the newest one cannot be installed.
- Discover asks the same package library: its list of updates held no Qt or Plasma package, and was empty after a
  real update. Applying an update from Discover has not been tried.
- **A change at Fedora can break the pin.** The first real run (2026-12-05) stopped on a new Fedora package that shipped a
  file nisse ships too (the Obsoletes of nisse-lookandfeel stopped at 43). The update fails safe: nothing is installed, the
  snapshot is kept and `state=failed` says why. A fix can only reach an installed system by hand until nisse has an
  update server. `tools/vm/update_check.py` runs the real update, and is part of GATE 3.
- A rolled-back update is held off while dnf offers the same set (below). The held packages are part of what it offers,
  so a new version of one of them also lets the update be tried again.
- To let Qt and Plasma move anyway: a file named `90-nisse-pin.repo` in `/etc/dnf/repos.override.d/` with an empty
  `excludepkgs=` under `[updates]` (not tried).
- `tests/iso/test_iso_contents.sh` fails an image with a Qt or Plasma package that is not on the list.

## The state file (`/var/lib/nisse/update/state`, key=value lines)

| Key | Meaning |
|---|---|
| `state` | `idle`, `running`, `pending-verify` or `failed` |
| `snapshot` | the "before" snapshot (the rollback target; the one GRUB is armed on) |
| `post-snapshot` | the paired "after" snapshot (may be empty if snapper could not take it) |
| `applied-at` | epoch seconds when the update finished (N-310's time limit counts from the reboot, not from this) |
| `changed` | how many packages are new or changed (the list is in `changed.txt` beside the state) |
| `kernel-changed` | `yes` when `kernel-core` is among them |
| `message` | the reason for a failure |
| `last` | in `idle`: `verified` or `nothing-to-do` |

## The health check (N-309)

`nisse-health-check` (same package) decides whether the machine that came up after an update is good. The unit
`nisse-health-check.service` starts after the graphical target on every boot, and does nothing unless
`state=pending-verify` (it logs "nothing to check").

    nisse-health-check run [--deadline SECONDS] [--force]      status

| Check (`/usr/lib/nisse/health.d/`) | Healthy means |
|---|---|
| `10-boot` | the default target is active, and the machine is not in rescue or emergency mode |
| `20-network` | NetworkManager runs and answers, and it lists every physical network interface the kernel has. **Bert's decision: the network STACK must work, not the internet**: a machine offline for any reason (no cable, a plane, the router off) is healthy, a broken driver or a broken NetworkManager is not |
| `30-services` | every unit in `/usr/share/nisse/health/services.d/*.list` is active (dbus-broker, systemd-logind, polkit, systemd-journald, NetworkManager) |
| `40-display` | for a graphical machine: the login manager runs without a restart loop (more than 2 restarts fails) and a greeter or user session exists on a seat (a serial or console login has no seat and does not count) |

- **A check is an executable** in that folder: exit 0 when healthy, otherwise non-zero with ONE line saying what is wrong. A
  package adds its own check, or a service list, without touching the runner (the AI daemon will add one).
- **A slow start is not a failure.** The runner goes through the checks again and again until all have passed or the
  deadline (180 s) is over; a check that has passed is not run again; a check that hangs is stopped after 20 s.
- **Healthy:** it writes `/var/lib/nisse/update/health` (`result=healthy`, `checked-at`, `boot-id`, `checks`) and calls
  `nisse-apply-updates verified`, which disarms the boot fallback. **Unhealthy:** `result=unhealthy`, `failed=` every failing
  check and a `message-NAME=` line with its reason, and the update stays pending with GRUB still armed. Acting on that is
  the watchdog's job (next section).
- No checks installed is a failure, not a pass. `status` prints the last result (`result=none` before any run). `--force`
  runs the checks without an update pending and without calling `verified` (for looking, and for the tests).

## The other commands

- `nisse-apply-updates status` prints the state file (`state=idle` when there is none).
- `nisse-apply-updates verified` is what the health check (N-309) calls once the new system is good: it runs
  `nisse-boot clear` (disarm GRUB, mark the boot good) and sets the state to `idle`, `last=verified`. With nothing pending
  it does nothing.
- `nisse-apply-updates reboot` reboots, only while an update waits for verification.

## The watchdog rollback (N-310)

Two tools, kept apart on purpose: `nisse-rollback` is the mechanism (also the engine of the panel's undo button, N-311),
`nisse-update-watchdog` is the policy (when to use it on an update). Bert's decisions, 2026-11-21: a **60 second countdown
with a notice** before anything happens, a **ten minute hang limit**, and an update that was rolled back is **not tried
again until it changes**.

### nisse-rollback: the swap

    nisse-rollback run SNAPSHOT [--reason TEXT] [--reboot]
    nisse-rollback list                       (N-311: the snapshots nisse made, one line each, for the panel's undo list)

`snapper rollback` does not work on this layout (docs/boot-recovery.md), so the rollback swaps subvolumes at the top level of
the btrfs file system and leaves fstab and the kernel line alone, because both say `subvol=root`. Proven on an installed disk
first (`tools/spike/rollback_swap_spike.sh`): renaming the running root works, `.snapshots` can be moved from one parent to
another, and the next boot with the unchanged `subvol=root` starts the restored system with the changed file gone and snapper
still listing every snapshot.

| Step | What happens |
|---|---|
| refuse | live media, a root that is not btrfs, snapshot 0 or a number that is not a snapshot, a snapshot whose kernel is no longer in `/boot` (a newer kernel against older modules ends in emergency mode), a default boot entry for another kernel with no boot entry for the snapshot's. Nothing is touched when it refuses. |
| 1. copy | a writable btrfs snapshot of the snapshot, `root.rollback-new` (a leftover of a crashed run is deleted first) |
| 2. record | written INTO the copy: `state=idle`, `last=rolled-back`, `rolled-back-at`, `snapshot`, `reason`, `rolled-back-from`, the failed update's fingerprint as `blocked-fingerprint`, its package list as `failed-changed.txt`, its health result as `failed-health`, the arm record so the next boot's `nisse-boot reconcile` hands the snapshot back to snapper's cleanup, and the history of rollbacks `rollbacks` (the old root's last 19 lines and this one, `AT;SNAPSHOT;UPTO;REASON`, UPTO the newest snapshot there was; Undo System Changes marks what each undo undid from it, N-311a). The failed update's files are read from the real root, never from the running system, so this also works from the fallback boot |
| 3. swap | `.snapshots` and every other subvolume nested in the running root move into the copy (below), the running root is renamed `root.failed-<time>`, the copy becomes `root`. The last two are consecutive renames: a machine that lost power exactly between them has no `root` until `mv root.rollback-new root` from a rescue shell (the message says so). Failing before them undoes what it did, including every subvolume already moved |
| 4. boot | the default boot entry goes back to the snapshot's own kernel if the failed update had installed a newer one; GRUB is disarmed (`nisse-boot clear`) only after the swap; older `root.failed-*` are deleted, only the newest is kept for inspection |
| 5. reboot | only with `--reboot` |

### What a rollback does not touch (N-312)

- **Separate subvolumes** (`home`, `var_log`, `var_cache`, and any data subvolume mounted from fstab, such as a future model
  store) are siblings of the root at the top level of the file system, so a rollback never touches them. Their files stay as they
  are, including what was written after the snapshot. `tests/e2e/test_excluded_subvolumes.sh` proves it on a real installed disk
  for home, `var_log`, `var_cache` and a data subvolume.
- **A subvolume nested inside the root** is not in a snapshot (a snapshot holds an empty placeholder directory where it was), and
  the swap moves the whole old root aside, so without care its files would seem to vanish into the kept old root. Bert decided
  (2026-11-21) that they are carried across: every nested subvolume of the old root except `.snapshots` (outermost only, one inside
  another goes with it) is moved to the same path in the restored root, an empty placeholder directory is removed first and a
  missing parent is made. A path with anything else on it (a non-empty directory, a file) is left alone, the subvolume stays in the
  kept old root, `nested-left=` in the record names it, and the rollback still goes through. The sequence matters and was checked
  on a real btrfs first (`tools/spike/nested_subvolume_spike.sh`): `mv` onto an existing directory moves the subvolume INSIDE it,
  so the path is made free with `rmdir` (which refuses anything that is not empty) and the subvolume is moved to the absent path.
- **The limit, said plainly:** `fstab` is part of the root, so it comes back as it was at the snapshot. A mount line added for a data
  subvolume AFTER the snapshot is gone from the restored `fstab`: the files are safe in their subvolume, but nothing mounts it until
  the line is put back (the end-to-end test shows exactly this). The installer's own subvolumes are in `fstab` from the first
  snapshot on, so they are never affected.
Moving `.snapshots` empties the running system's snapshot list for the seconds before the reboot, so `nisse-boot-sync.path`
removes the boot menu file; `nisse-boot-setup` writes it again at the next boot.

`nisse-rollback list` (root, through sudo) prints one line per snapshot nisse made, never the running system (0) or one made by
hand: `NUMBER;TYPE;PRE;EPOCH;BOOTABLE;USERDATA`. `TYPE` is pre, post or single; `PRE` is the pre snapshot a post one pairs with;
`EPOCH` is the time in seconds (snapper's own date column, read with `date -d`); `BOOTABLE` is `yes` or `no:REASON` (the same
kernel rule as the refusal above); `USERDATA` is snapper's "nisse=KIND, session=ID" text, where KIND is `ai-batch`, `safe-apply`
or `package-transaction`. It prints nothing and exits 0 on live media, on a root that is not btrfs and before snapper has its
root config, and fails with snapper's words if snapper fails. The daemon turns the lines into the undo list.

### nisse-update-watchdog: when

`nisse-update-watchdog.service` runs on every boot (enabled by the preset) and ends at once when there is nothing to do. It
acts in three cases, and in each one every person with an active graphical session gets a warning and the 60-second countdown
to save their work, then `nisse-rollback run SNAPSHOT --reason ... --reboot`. There is no button to keep the update (Bert,
2026-12-07, N-310a): a check that fails outright fails about 23 seconds after power-on, so a Keep button ran out before anyone
could log in and see it.

| Case | Trigger |
|---|---|
| unhealthy | the health check of THIS boot ended `unhealthy` while the update still waits. The result says which boot it is about (`boot-id=`, the kernel's boot id); a result with another boot's id, or none, is not this boot's verdict. Not by comparing times: in the end-to-end test `chronyd` stepped the guest's clock forward by 658397 seconds (7.6 days; the test machine's clock restarts at a fixed date on every power cycle) within about half a minute of the boot, so a result written before the step was a week older than "now minus uptime", the time comparison called this boot's result stale, and the watchdog fell through to the hang limit. A machine whose clock is wrong at boot (a flat CMOS battery) does the same |
| hang | the machine has been up for 600 s and the update still waits for its verdict (the boot or the checks never finished) |
| fallback | GRUB fell back (`nisse-boot status` says `fell-back=yes`) and the running root is a snapshot: the watchdog settles it with a real rollback to that snapshot, so the machine does not stay on a read-only root |

With nobody logged in there is nobody to warn and the countdown runs anyway. The warning goes through `runuser` to each
person's own session bus (`notify-send --urgency=critical`, no action); the login screen and text logins are not told. A failed rollback fails the unit and leaves the state `pending-verify`.

After the reboot `nisse-update-notice` (an autostart entry at every KDE login) tells each person once, in plain words, that the
update was undone and why, and that their files were not changed; what a person has been told is one number in their own
`~/.local/state/nisse/update-notice-seen`.

### Not tried again until it changes

`nisse-apply-updates run` asks dnf which packages the upgrade would install, hashes the sorted list (`fingerprint=` in the
pending state) and a rollback carries it into the restored system as `blocked-fingerprint=`. While dnf offers exactly that
set, `run` skips (exit 0, state untouched apart from `skipped-at=`, a line saying why); different versions mean a new
fingerprint and the update goes ahead. If dnf cannot say, there is no fingerprint and nothing is blocked.

## Tests

| Test | Where it runs | What it proves |
|---|---|---|
| `tests/shell/test_nisse_apply_updates.sh` | anywhere | the flow, its order (snapshot, hardware, dnf, post snapshot, arm), every refusal, each failure arming nothing and rebooting nothing, nothing-to-update, status, verified, reboot, against fakes |
| `tests/shell/test_snapshot_scripts.sh` | anywhere | the dnf hook stands aside when safe-apply is running |
| `tests/shell/test_nisse_health.sh` | anywhere | each of the four checks, healthy and broken, and the runner (retries, a hanging check, no checks, nothing pending, --force), against fakes |
| `tests/rpm/test_nisse_update.sh` | build VM | the package contents and requirements, the checks executable, the unit, what the pin holds, rpmlint |
| `tools/vm/update_check.py` | host (QEMU, installed disk) | Fedora's real updates of the day: taken, verified after the restart, Qt, Plasma and the patched keyboard unchanged, sign-ins, a second run changing nothing |
| `tests/e2e/test_health_check.sh` | host (QEMU, installed disk) | the REAL checks on the healthy machine, the display and services checks failing when the login manager or polkit is stopped, a healthy update verifying itself after the reboot, an idle boot touching nothing, an update with a masked NetworkManager staying pending with the reasons recorded |
| `tests/e2e/test_apply_updates.sh` | host (QEMU, installed disk) | the real dnf, snapper and GRUB: an update from a local file repository ends pending-verify with GRUB armed on the before snapshot, the packages really changed, the machine survives the reboot, and `verified` finishes it; a failing update arms nothing |
| `tests/shell/test_nisse_rollback.sh` | anywhere | the swap on a directory standing in for the top level: the copy, the record in it, `.snapshots` moved, the failed root kept (only the newest), GRUB disarmed only after the swap, the default boot entry, every refusal leaving the top level as it was, a crashed run's leftover, a run from a snapshot boot |
| `tests/shell/test_nisse_watchdog.sh` | anywhere | each trigger (unhealthy this boot, a stale result ignored, the hang limit, the fallback boot, a snapshot picked from the menu left alone), the notice and its Cancel, no graphical user, two users, a failing rollback, the after-rollback notice shown once; a fake clock makes ten minutes take no time |
| `tests/e2e/test_rollback.sh` | host (QEMU, installed disk) | the real thing, twice: a broken update rolled back by the watchdog (old packages back, writable root, snapshots, GRUB disarmed, the record, home untouched, the same update skipped, a different one verified), and an update that never finishes booting, where GRUB falls back and the watchdog settles it |
| `tests/iso/test_iso_contents.sh` | ISO rebuild (queued) | the package is in the image |

## The quiet updater (N-704)

Bert's N-703: security updates apply by themselves when the machine is idle and on power, everything else waits for the
person. `nisse-auto-update` (this package) does the system's part, the panel the person's.

| Piece | What it does |
|---|---|
| `nisse-update-check.timer` | daily (and 15 minutes after start): `nisse-auto-update check` counts the waiting updates with a dry run into `/var/lib/nisse/update/available` (`security=`, `other=`, `checked-at=`); nothing is installed |
| `nisse-auto-update.timer` | every 15 minutes, on mains power only: `nisse-auto-update tick` runs `nisse-apply-updates run --dnf-arg --security` when security updates wait, nothing is running or waiting to be verified, it was not tried since the last count, and every graphical session has been idle for 15 minutes (or there is none). No reboot: the update is verified at the next start, and undone by the watchdog if that fails |
| the panel's idle file | KDE's idle detection is only seen inside the session (Plasma does not tell logind, and `GetSessionIdleTime` is not supported on Wayland: spike 2026-12-09), so the panel writes `$XDG_RUNTIME_DIR/nisse/idle-since` (when the person went idle) and removes it when they are back or the panel quits; a session without it counts as busy |
| the panel's offer | "Updates Are Ready" with Install and Later when other updates wait, nothing is pending and it was not offered in the last day; Install runs `pkexec nisse-apply-updates run` (the polkit action `org.nisse.update.install`, an administrator's password every time); a notice says to restart when it is done |

Tests: `tests/shell/test_nisse_auto_update.sh` (the counts, every condition of the tick, one try per count), the panel's
`tst_updateoffer` and `tst_notify`, and `tools/vm/autoupdate_check.py` on an installed disk (below).

## Handed on

- N-309 (done): the health check runs after the reboot and calls `nisse-apply-updates verified` when the machine is good.
- N-310 (done): the watchdog above. **After a fallback boot the real root's state said `pending-verify` and nobody could edit
  it from the read-only snapshot**: the watchdog now settles that with a real rollback (the record is written into the restored
  root from the top level), so nothing is left pending. The end-to-end test proves both the fallback and the settling.
- N-311 (done): the panel's undo button, in Settings under "Undo System Changes" (`docs/panel-notes.md`), goes through the daemon
  (`ListUndo`, `Undo`, `docs/daemon-protocol.md`) to `nisse-rollback list` and `nisse-rollback run SNAPSHOT --reboot` with
  `sudo`; the confirmation says home and data are not covered and that the computer restarts at once. An undo by hand has no
  failed update behind it, so its record has no fingerprint and blocks no update. In limited sudo mode only `nisse-rollback list`
  is passwordless; the rollback asks in the password popup. N-312 proves the excluded subvolumes with a data subvolume.
- The notice's Cancel button and the after-rollback notice are checked in unit tests with a stand-in `notify-send`; a real
  click on a real Plasma notification is a GATE 3 hand check.
- N-703/N-704 (done): the quiet updater below decides when it runs; it never reboots by itself.
