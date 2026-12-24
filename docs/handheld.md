# Handheld mode (N-940c, built 2026-12-24)

A computer that starts straight into Steam Big Picture, like a game console, with no desktop behind it. Off by default; turned on in Settings (Handheld Mode); the install
answer `handheld` of `shell-mode` only records the base. Decided with Bert (2026-12-24): Steam comes from RPM Fusion through the options catalog, and Switch to Desktop lands in the
person's base desktop with Handheld left on and a way back.

## How it works

| Piece | What it does |
|---|---|
| Choice `handheld` (`choice-handheld.toml`, Settings only, Off or On) | On has the options page install Steam first (`needs = "steam"`, RPM Fusion nonfree, the Steam License Agreement accepted there), then runs `nisse-handheld-setup on` |
| `nisse-handheld-setup on/off/status` (root) | turns the autologin on or off through the helper below and records `on` or `off` in `/var/lib/nisse/handheld` |
| `nisse-handheld-select handheld/desktop/off/status` (root, polkit action `org.nisse.handheld.select`, allowed without a password for the person at the computer) | writes `/etc/plasmalogin.conf.d/50-nisse-handheld.conf`: `[Autologin]` for the person who asked (PKEXEC_UID, never root, the name checked), `Session=nisse-handheld` or the base session `plasma`, `Relogin=true` |
| Session `nisse-handheld` (`/usr/share/wayland-sessions/nisse-handheld.desktop`) | runs `gamescope -e -- steam -gamepadui -steamos3`: Big Picture as the whole session |
| `/usr/bin/steamos-session-select` | what Steam runs for Switch to Desktop (`desktop`) and back (`gamescope`): chooses the session through pkexec, and only if that worked ends this session (`loginctl terminate-session`) so the login manager signs in to the one chosen |
| Autostart `nisse-handheld-rearm` (KDE only) | at every desktop login, when Handheld is on, makes the NEXT start Handheld again; so Switch to Desktop is for this session only |
| Menu entry Return to Handheld | the same choice, then ends the desktop session; says "Turn Handheld on in Settings first." when it is off |

The sign-in is automatic in this mode (a game console does not ask for a password); a disk password, if the disk is encrypted, is still asked at start. The setting says so.

## Checked

`tests/rpm/test_nisse_handheld.sh`, against stand-in programs: the files in the package, the login manager's file for each action, the person taken from PKEXEC_UID and refused for
root or anything that is not a login name, the setup script (on needs Steam, off undoes it), Switch to Desktop (the session is ended only when the desktop was chosen), the rearm
(nothing when off), Return to Handheld (says why when off), the session command line, the polkit policy covering only the select helper, the choice listed by `nisse-choices`.

## NOT proven

- A real start into Big Picture: Steam is not in the build VM and gamescope needs a real GPU session. The command line (`gamescope -e -- steam -gamepadui -steamos3`) is the
  documented one for SteamOS-style sessions, not run here.
- That Plasma Login Manager honors `Session=nisse-handheld` for an autologin on a real install, and that `Relogin=true` signs back in after Return to Handheld. Both are Plasma Login Manager's documented
  keys; seen only on the next install.
- That Steam's Switch to Desktop runs `/usr/bin/steamos-session-select` on a non-SteamOS system (it does on Bazzite and ChimeraOS, which ship the same name).
- Controller input: Steam handles its own controllers; udev rules come with RPM Fusion's `steam-devices`, which the `steam` package requires. Not tried with a controller.
- The handheld sign-in on a computer where autologin was already set up by hand: the file here (50-nisse-handheld.conf) wins over earlier files, and Off removes only that file.
