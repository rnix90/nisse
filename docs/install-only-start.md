# An install-only start (N-901e)

Bert's note while installing on the mini PC (2026-12-21): the live ISO should offer the live session as it is now AND a second start
that goes straight into the installer, without loading the rest of the live desktop, so a small machine installs with less memory and
less waiting.

## What the spike measured (2026-12-21, `tools/vm/installonly_spike.py`, the 2026-12-10 ISO, QEMU with 4096 MB under WHPX)

| | Memory in use | Notes |
|---|---|---|
| A. the idle live desktop | 1556 MB of 3896 MB | power-on to the desktop 91 s (an emulated disk and CPU; not a real machine's time). The biggest: plasmashell 453 MB, plasma-keyboard 265, kwin_wayland 254, polkit-kde-authentication-agent 229, nisse-panel 160, kded6 150, kdeconnectd 125 |
| B. with the installer open (`liveinst`) | 1840 MB (+284) | the installer is Anaconda's WebUI shown in `slitherer`, a Qt WebEngine window (408 MB) with `QtWebEngineProc` (209 MB): not Firefox |
| C. B with the Plasma-only processes stopped | 1486 MB (-354 against B, -70 against A) | plasmashell, krunner, baloo, kdeconnectd, the panel, the daemon, kded6 and the others in the script's list; compositor, SDDM, polkit-kde-authentication-agent, plasma-keyboard and xdg-desktop-portal were NOT stopped |

C is a proxy, not a session: the installer ran on a bare KWin and looked complete (picture `installer-alone.png` in the run folder), so the
installer needs a compositor and nothing else of Plasma. A real install-only session also skips the processes C left running
(about 450 MB more on paper), so the saving is somewhere around 350 to 800 MB of a 4 GB machine, and the start-up work Plasma does.

What the spike did NOT measure, and why: the time saved on real hardware (QEMU on a fast host cannot say), and the memory pressure of
an install itself (the copy of the image and the package work come on top of every figure here). Both need the real build on the
real machine.

## Decided and built (Bert, 2026-12-21)

- The row: "Install nisse" (key i) on the live ISO, right under nisse, in place of Computer Settings, which moved inside More Ways to Start there
  (the theme fits four rows; five overlap the countdown on screens 768 lines or less). The installed menu is unchanged.
- The way: no second image. The row adds `nisse.install` to the kernel line. `nisse-install-mode.service` (conditional on that word, after
  livesys and before the display manager) runs `nisse-install-mode`: it writes a session file for this start only (so no login choice exists on
  an installed system), points the live autologin in `/etc/sddm.conf` at it, and writes one polkit rule so the live user can run `liveinst`
  without a prompt (the bare session has no polkit agent; the rule names that one action and that one user). The session,
  `nisse-install-session`, is `dbus-run-session -- kwin_wayland_wrapper ... --exit-with-session /usr/bin/liveinst`: a bare KWin with the
  installer as its one client, ending when the installer does.
- Package: `nisse-installer` 0.1-3 (files, unit, preset, this document). Tests: `tests/shell/test_install_mode.sh`, `tests/rpm/test_nisse_installer.sh`,
  `tests/build/test_kiwi_description.sh`, the art tests of the menu.

## The end page (N-901f)

The stock Anaconda WebUI success page has one button, "Exit to live desktop" (it kills the WebUI process; a boot ISO gets "Reboot to installed
system" instead). `nisse-installer-text` (run by a file trigger when anaconda-webui is installed or updated) now swaps that button for a small
helper added to the page bundle: **Restart** (`systemctl reboot`) always, and **Exit to live desktop** only when the installer was opened from a
live session. The install-only start has no live desktop to return to (leaving the installer would only log in again), so it gets Restart alone;
the helper knows it from `nisse.install` on the kernel line, read once from /proc/cmdline. Tested in `tests/rpm/test_installer_text.sh` against a
stand-in bundle, a real node run of the helper, and (in the build VM, `REAL_BUNDLE_DIR`) the real anaconda-webui bundle, which still parses.
Not proven: the page itself in a real install (the install harness); the install harness has no end-page check yet.

## Not proven yet

Nothing here has run as a real start: the session, the polkit rule and the autologin swap are checked as files and text only. Whether SDDM
takes `nisse-install.desktop` from `/usr/share/wayland-sessions`, whether `liveinst` finds its environment under a bare KWin, and what
the install-only start really saves on the mini PC wait for the ISO rebuild and the install harness run through this start (the ledger task
stays open for them).

## Found on the first real use (2026-12-23, Bert's USB stick): the row did nothing

The "Install nisse" row started the live desktop. Cause: Fedora 44's image uses Plasma Login Manager, whose config is `/etc/plasmalogin.conf` (livesys writes the live autologin there when
`plasma-login-manager` is installed), and there is no `/etc/sddm.conf`; `nisse-install-mode` only knew `sddm.conf`, found no autologin section and exited without doing anything. The test only had
an SDDM config, so it passed. `nisse-installer` 0.1-5 changes whichever of the two has an `[Autologin]` section, and the test now has the real image's `plasmalogin.conf`. Whether the bare session
then starts under Plasma Login Manager is checked by booting the row, see the ledger (N-901n).

## Found on the second real boot (2026-12-23): the session started and ended within a second

With the config fixed, the row started the installer session, and then the login manager showed its greeter. The journal: Anaconda started, then `the webui-desktop script ended abruptly`, then Anaconda
quit, so KWin (which exits with its one client) quit, and Plasma Login Manager fell back to the greeter. Cause: Anaconda's viewer script `webui-desktop` runs under `set -eu` and starts the installer's
viewer (`slitherer`) with `DISPLAY=$DISPLAY` and the environment of the user's systemd manager. A bare KWin session had no `DISPLAY` (KWin needs `--xwayland`), and the user manager's environment held
only the bus address, because Plasma's own startup is what fills `WAYLAND_DISPLAY` and `DISPLAY` into it. Fix (`nisse-installer` 0.1-6): `nisse-install-session` starts KWin with `--xwayland`, and its one
client is the new `nisse-install-client`, which imports the display variables into the user manager and the bus activation environment and then `exec`s `liveinst`. Proven on the real image by patching the two
scripts into a booted copy (the installer's Welcome page appeared alone, no desktop), and the boot check `tools/vm/install_row_check.py` now also fails if the greeter is showing.
