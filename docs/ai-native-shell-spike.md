# AI Native shell spike (N-940a), 2026-12-23

Throwaway. The package and the driver stay in the repo only until the design is built (`tools/vm/spike940/`, `tools/vm/spike940.py`). The run: the new ISO (Plasma 6.6.4, kwin_wayland, Qt 6.10.2)
booted in QEMU with a 1280x800 screen, the spike shell package and containment put in the live user's own folders, the shell switched with `plasmashell --replace`. Screenshots are in
`docs/screenshots/ai-native-spike/`. The decisions this serves are in `docs/planning/ai-native-shell-brief.md`.

## The four questions, answered by running it

| Question | Answer | Evidence |
|---|---|---|
| 1. Does Plasma 6.6.4 load our own shell package and a three-column containment in place of the desktop? | **Yes.** No C++ and no fork: a `Plasma/Shell` package (`metadata.json`, `contents/defaults`, `contents/layout.js`) naming a QML `Plasma/Applet` containment (`X-Plasma-ContainmentType` Desktop). The package kept Plasma's own `org.kde.plasma.desktop` as `X-Plasma-FallbackPackage`, so the views we did not write came from it. No desktop icons appear. | `2-spike-shell.png` (against `1-baseline.png`) |
| 2. Does switching modes keep open windows? | **Yes.** `kwin_wayland` and the open terminal kept their process ids (2222 and 3785) through the switch to the spike shell and back. Only `plasmashell` restarts (new pid). Each shell keeps its own layout file (`plasma-org.nisse.spike-appletsrc` beside `plasma-org.kde.plasma.desktop-appletsrc`), so the modes do not overwrite each other. | `spike940-results.json`, `6-back-to-stock.png` |
| 3. Can the middle column be fed from notifications, with no accounts? | **Yes, in process.** `import org.kde.notificationmanager` gives a list model of every notification (sender, summary, body) that the QML reads directly: no D-Bus watcher to write. Two notifications sent over D-Bus appeared in the column. | `4-notification.png` |
| 4. Does the existing nisse panel work as the Activations column? | **Yes, unchanged.** The panel, started as it is, docks on the right edge as a layer-shell surface over the third column. Nothing was rewritten. | `5-panel-docked.png` |

## What the pictures also show (things to design for, not blockers)

- **The notification body arrives as HTML** (`<?xml version="1.0"?><html>...`). The column has to strip it before showing it.
- **The model's `count` is not the number of rows** (it said 1 for 2 notifications, because it counts groups). The column must use the list's own length.
- **Plasma still pops its own toast** for each notification while the column shows it. The design has to decide whether AI Native keeps the toasts, shrinks them or hides the ones already in a column.
- **The panel floats** (exclusive zone 0), so it covers part of the window under it and is not aligned to column 3 (the column is 420 px, the panel is 420 px but its x position was 12 px off). The shell needs to reserve the third column's width for the panel.
- **The bottom bar in the spike is Plasma's own default**, not nisse's taskbar (the pins differ in the two screenshots). The real shell reuses nisse's own layout script.
- **Setup Claude Code card**: the panel in the picture is the ISO's panel with no CLI installed, nothing to do with the shell.

## Not tested, so not claimed

- How long the switch takes and whether the screen flickers (the run waited a fixed 25 s). A stock Plasma `refreshCurrentShell` does the same thing, a restart of `plasmashell`, and its source has a `FIXME` for a true live switch.
- The login screen starting straight into a chosen shell, the lock screen, autostart items, several monitors, touch, the Meta key, and the 1080-pixel rule (nothing reads the screen width yet).
- Widgets for the Actions column as Plasma applets (a natural fit; not tried), and the accessibility-tree and picture watching (only notifications were tried).
- Handheld and gamescope (not part of this spike).

## Risks

- **Private interfaces.** `org.kde.notificationmanager` and anything under `org.kde.plasma.private` can change between Plasma releases. nisse ships Fedora's release repository only (a frozen Plasma), so the risk is at each Fedora upgrade: a test that loads the shell and reads one notification must run on every ISO.
- **A containment is less documented than an applet.** The spike worked from the shipped Plasma Mobile and Plasma Desktop packages; there is no stable guide, so the design carries a test for each key it depends on.
- **Switching restarts the shell.** Windows stay; panels and desktop disappear for a moment. If that is not acceptable the answer is a second spike on a real live switch.

## Next

The written design (the brainstorming skill's next step), then Bert's approval, then the plan and the build. This spike changes decision 1 of the brief from "not verified" to verified for the points above.

Note (2026-12-23): the throwaway spike files (`tools/vm/spike940*`) were removed once the design was built; the git history keeps them.
