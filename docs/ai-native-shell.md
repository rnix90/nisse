# The AI Native shell (N-940)

A desktop with no icons and no desktop: three columns. Applications (every installed app, one list), Actions (the person's widgets: New Messages, To-Do, Automations and
Schedule) and Activations (the nisse AI panel, pinned over the right-hand third). The design is `docs/superpowers/specs/2026-12-23-ai-native-shell-design.md`, the build
plan `docs/superpowers/plans/2026-12-23-ai-native-shell.md`, the spike that proved the base `docs/ai-native-shell-spike.md`.

## Which shell is running

A Plasma shell package (`org.nisse.shell`) on top of KWin, switched with `plasmashell --replace` (open windows stay). The rule, in `nisse-shell-mode` (crate
`nisse-shellmode`): AI Native only when the person wants it and the narrowest enabled screen is at least 1080 logical pixels wide; an unknown width is never AI Native.
Otherwise the base shell (Traditional, or Handheld on a handheld install) runs, and nisse says why (Bert, 2026-12-26: "loudly announce why"): setup shows a warning under AI Native
when the screen is too narrow, a notice that stays says it at the login, once until AI Native fits, and pressing the switch in the bar says it every time. `nisse-shell-mode watch` (the user unit `nisse-shell-mode.service`) re-checks every
5 seconds, so plugging in a small screen falls back by itself. The install question `shell-mode` has three answers (ai-native, traditional, handheld); the panel
icon `org.nisse.modetoggle` (in the AI Native bar and in the default Traditional panel) writes the preference with `nisse-shell-mode set ai|traditional`.

## The pieces

| Piece | Where | What it does |
|---|---|---|
| Mode rule and switch | `services/crates/nisse-shellmode`, `packaging/rpm/nisse-shell` | decides, writes `ShellPackage`, restarts `plasmashell` only on a change, pins or unpins the panel |
| Shell package and containment | `packaging/rpm/nisse-shell/{shell,containment}` | the bottom bar and the three columns |
| `Nisse.Shell` QML module | `packaging/rpm/nisse-shell/module` | `AppsModel`, `InboxModel`, `ScheduleModel`, `JobsModel`, `WidgetLoader`, `ChangeController`, the columns, `Theme` (the Ember palette), `ToastRule` |
| Widgets | `packaging/rpm/nisse-shell/widgets` | one folder each with `manifest.json` and `Widget.qml`; the person's (and what Change This makes) are in `~/.local/share/nisse/shell/sections/widgets` and win by id |
| Items | `services/crates/nisse-inbox` | the store (append-only `items.jsonl`), notification to item, the watch list, the change folders |
| Daemon side | `services/crates/nisse-daemon` (`inbox.rs`, `watch.rs`, `atspi.rs`, `dbus.rs`) | the notification monitor (a D-Bus bus monitor), `ListItems` and friends, the watcher, Change This sessions and their countdown; the calls are in `docs/daemon-protocol.md` |
| Guard rule | `services/crates/nisse-guard` | a Change This session may write only inside its staged folder and may not use the shell or other tools |
| Pinned panel | `panel/src` | `--pinned` and `SetPinned(bool)`: the panel docks as the third column and reserves its width |

## How the parts behave

- **Notifications** become items (sender and one line, at most 160 characters, never the full text), only while the person's AI Native preference is on. Plasma's own
  toasts are held back (Do Not Disturb in two-minute stretches, never over the person's own) while the columns show, and come back when a window covers them.
- **The watch list** has three routes: the "Watch an App" button, asking the AI (`WatchApp`), and a title-bar icon (not built, see `docs/ai-native-titlebar-spike.md`).
  Only listed apps are read, through the accessibility bus (an app that shows no text there is looked at as a picture, below); a capable local model reads every 30 seconds; a small computer asks once whether a cloud AI may; after a no, a
  slow local model reads every 5 minutes, or nothing is read.
- **Schedule** (N-940i): the same read of a watched window also looks for events, by day, with Hide (all of a repeating one) and a form to add one's own. No calendar account is
  read. What is asked, believed and left out, and how it syncs, is in `docs/sync.md`; the code is `schedule.rs` in `nisse-inbox` (the entries) and `schedule.rs` and `days.rs` in `nisse-daemon` (finding them).
- **Change This** (level 1, the widgets): the folder is copied to a staged one, a session of the active AI works there (guard-confined), the new version is shown live and
  Keep? Yes or No counts down 15 seconds. No answer, No, or a widget that fails to load puts the old version back; a daemon that stops mid-preview puts it back at the next
  start; one step of undo is kept.
- **Change This level 2, the look and layout (N-940g)**: the Applications heading's icon changes how the columns look. The section is `layout`; its folder holds one file,
  `look.json`, with optional keys `order` (Applications and Actions, each once), `applicationsShare` and `actionsShare` (0.5 to 2), `textScale` (0.8 to 1.5), `spacing`
  (compact, normal, roomy) and `accent` (`#rrggbb`, light enough to carry the dark button text). Numbers out of range are brought in; a file that is not understood is not used
  at all and the shell reports a load failure, so the old look is back at once. `Look` (`LookSettings.cpp`) reads it; `Theme` takes the accent, text sizes and spacing from it and
  the containment's grid takes the order and shares from it. The Activations column is the nisse panel, so the file has nothing for it. One controller serves both columns and each
  shows the Keep? bar only for its own section.
- **Change This level 3, the desktop itself (N-940g)**: asked for in the panel's Settings, under The Desktop Itself, while AI Native is on. The section is `shell`: a copy of the
  containment (`org.nisse.columns`), where the AI may rebuild `main.qml` and add files of its own; the columns' sources are in `/usr/share/nisse/shell/reference` for it to read.
  Plasma takes a package from the person's data folder before the system's, so their version is put there and Plasma's shell is started again (`own_shell.rs`, through its own
  unit). For 12 seconds its log is read: a file QML refuses is taken back at once, with the line that was wrong. Then the panel, which is a program of its own and stays up, asks
  Keep? for 30 seconds.
  - *The recovery key*, Meta+Ctrl+Backspace (`nisse-shell-mode restore`): back to the shipped desktop. It needs neither the desktop nor the daemon nor the panel.
  - *An update of nisse* that changes the shipped desktop sets the person's version aside at the next login and says so: what was made for the old one may not work with the new.
  - `metadata.json` stays nisse's whatever the AI wrote, and a folder of somebody else's in that place is never touched.
  - Seen on a live system with a stand-in AI (`tools/vm/own_shell_check.py`, `docs/screenshots/ai-native/own-desktop.png`). Not yet with a real AI, and the key itself was not
    pressed: the command it runs was, and the live session knows the key.

## Checks

| Check | What it proves |
|---|---|
| `cargo test -p nisse-shellmode -p nisse-inbox -p nisse-guard -p nisse-daemon` (in the build VM) | the mode rule and apply, the store and notification mapping, the watch list, the change folders, the confinement rule, the D-Bus calls, the watcher's rules |
| `cmake -S packaging/rpm/nisse-shell/module -B /tmp/nsm -G Ninja && cmake --build /tmp/nsm && ctest --test-dir /tmp/nsm` (in the build VM) | the C++ models and the widget QML (`tests/tst_widgets.qml` runs the real widget files against a stand-in daemon) |
| `tests/rpm/test_nisse_shell.sh` | the package holds every file, the plugin finds its library, no non-ASCII |
| `tests/rpm/test_shell_private_api.sh [IMAGE_ROOT]` | the private Plasma modules the shell imports (`org.kde.taskmanager`, `org.kde.notificationmanager`) and the names it uses exist in this Plasma |
| `python tools/vm/shell_check.py ISO OUTDIR NSROOT.tgz` | the live proof: the shell loads, windows survive the switch, notifications become items, a covering window lets toasts through |

## What the live check has shown (2026-12-23)

Run with `tools/vm/shell_check.py` on a booted ISO with the built files copied in (pictures in `docs/screenshots/ai-native/`): the shell loads and windows survive the
switch; the three columns are the same width (the pinned panel is a third of the screen); notifications become New Messages rows, with To-Do, Archive, View and
Respond; the panel pins as the third column; with the columns showing there is no pop-up, and with a window over them the pop-up comes back; the accessibility reader
reads a terminal's window title and menus. Three defects were found only by this run and are fixed with tests: the plugin's library path, the window filter of the
toast rule (`filterNotMinimized` keeps ONLY the minimized windows), and Do Not Disturb's reset (a property reset that QML cannot call by name; assigning `undefined`
does it). Not shown yet: Change This with a real AI, a summary of a watched app from a model, the cloud question on a really small computer, the 1024-wide fallback to
the base shell, and the Meta key.

## The Meta key (N-940h, built 2026-12-24)

Plasma runs its "Activate Application Launcher" shortcut on the Meta key (`ShellCorona::activateLauncherMenu`, read from the Plasma 6.6 source): it activates the first panel
or desktop containment, or an applet in one, whose metadata says `"X-Plasma-Provides": ["org.kde.plasma.launchermenu"]`. The columns' containment says so and answers
`Plasmoid.onActivated` by minimizing any window that covers the columns (from the last, because minimized windows leave the model) and putting the cursor in the Applications
filter. Nothing binds Meta itself, so Traditional Desktop keeps Plasma's launcher on the same key and the standing rule that nisse binds no bare Meta key holds. Shown in a live
session by calling the same D-Bus method the key runs (`docs/screenshots/ai-native/meta-*.png`): with the columns showing, the filter takes the focus; with a terminal over
them, the terminal is minimized and the filter takes the focus. The physical key press was not sent (the shortcut service is the same). Windows minimized this way come back
from the taskbar as usual.

## A watched app with no text (N-940f, built 2026-12-24)

Some programs tell the accessibility bus nothing: Chromium until its tree is switched on, games, toolkits of their own. When a watched app gives less than 80 characters, the
daemon asks KWin for a picture of that app's largest window (`window_picture.rs`; of the window itself, so one that covers it does not matter; a minimized one is left alone) and
asks a vision model the same question it asks about text.

- **The picture stays on this computer.** The model is the local eye when one is chosen, else the packed-in one. A yes to cloud reading was a yes to text; pictures never go.
- At most every five minutes, and only when the window changed: a small trace of the last look is kept in memory, the picture itself nowhere.
- KWin gives window pictures only to a program whose desktop file asks for them: the daemon's own (`org.nisse.Daemon1.desktop`). The AI's processes cannot use it.
- Checked with drawn windows (`cargo test -p nisse-daemon --test watch`) and on a live system with a chat page in Chromium (`tools/vm/picture_check.py`).

## Sync with a phone or tablet (N-940d, built 2026-12-24)

Items, the watch list and the widget choices are the same on paired devices, over a private network only: `docs/sync.md`. The widget choices are kept by the daemon since then
(`ListWidgetChoices`); the containment's own setting is what is used for a widget the daemon knows nothing about.

## The title-bar watch button (N-940b, built 2026-12-24)

In AI Native every window's title bar carries a magnifying glass with a sparkle in it: grey until the window's app is on the watch list, the Ember accent after. A click toggles it.

- **The glyph.** nisse carries a patched `plasma-breeze` (`packaging/rpm/plasma-breeze-nisse`, one patch, built with `tools/rpm/mock-build-patched.sh plasma-breeze`, checked against
  Fedora's version by `tools/rpm/check-patched-current.sh` like the kf6-kio and dolphin patches). While `nisse-watch-buttonEnabled` is on in `kwinrc` it draws
  Breeze's "on all desktops" pin as the watch button and keeps it visible with one desktop (KDecoration hides the pin then); otherwise the pin is KDE's own. The first build of the patch
  drew the glass everywhere, so in the ordinary desktop, where the script does not run, it looked like a watch button and only pinned the window (found on the image of 2026-12-25). The decoration needs no other change.
- **The press.** The KWin script `nisse-watch-button` (`packaging/rpm/nisse-shell/kwin/`) hears the window go on all desktops (the pin's own effect) and calls `WatchApp` (or
  `UnwatchApp` for a press on a lit button) on the nisse daemon with the window's desktop file name. It keeps every window in step with `ListWatched` (on start, after each press, every
  5 seconds), so a change made in the New Messages widget shows on the buttons. A window with no desktop file name, or a dialog, has its press undone and nothing is watched.
  When the daemon says no, the button goes back to what the list says.
- **The switch.** `nisse-shell-mode` turns it on in AI Native only: `kwinrc` gets `nisse-watch-buttonEnabled`, `ButtonsOnRight=SIAX` and `ButtonsOnLeft=M` (so the pin is not
  drawn twice), then KWin reconfigures and loads the script; anywhere else it undoes exactly that. A title-bar layout the person made is never touched.
- **Side effect.** A watched app's windows are "on all desktops", which changes nothing with one desktop. There is one such button per title bar, so the pin and the watch button are the same thing.
- **Seen.** A nested KWin in a live session with the patched plugin (`tools/vm/titlebar_check.py`): `docs/screenshots/ai-native/titlebar-watch-button.png` (the lit state, and the press itself in a
  real KWin, are not yet seen; the script logic is tested with stand-ins in `tst_watchbutton.qml`).

## Not built, and why

The Android launcher is a separate repository (N-940e). Handheld mode is `docs/handheld.md`. The
ISO is rebuilt once, after Bert's test notes are in (the batch rule).
