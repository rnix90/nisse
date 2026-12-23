# The AI Native shell and the three modes: design

Status: APPROVED by Bert on 2026-12-23 after a walk through every (call) item (the answers are folded in below; where it still says (call), Bert approved the choice). Nothing in this document is built yet (ledger N-940). Inputs: Bert's brief and eight decisions (`docs/planning/ai-native-shell-brief.md`), the spike that
ran in the live session (`docs/ai-native-shell-spike.md`, screenshots in `docs/screenshots/ai-native-spike/`).
Lines marked **(call)** are my own choices, to be checked by Bert; everything else is his decision or a verified fact.

## Intent

nisse is an AI-native Fedora. Today the AI is a sidebar on top of an ordinary desktop. This adds a second way to use the computer, where the screen itself is built around the AI:
no desktop and no icons, three columns: the applications, a stack of live "Actions" widgets (what is waiting for you), and the AI (the nisse panel). The person can reshape any column by
asking the AI. The same computer can run as a traditional desktop, or as a handheld that starts straight into Steam Big Picture. A phone and a tablet get the same design as a native app, kept in step
with the PC by a pairing protocol.

Why: Bert wants the interface to follow how the AI is actually used (watching what comes in, acting on it, being changed by conversation), not a desktop with a chat window.

## Goals

1. Three modes chosen at install (AI Native, Traditional Desktop, Handheld). AI and Traditional switch from a bar at the bottom of the screen. Handheld is set up from Settings.
2. AI Native: three columns on the base layer, no icons. **Applications** (the full list, icon left, name left-aligned, type to filter). **Actions** (stacked widgets: Automations, Schedule, To-Do,
   New Messages, each switchable, each with its own settings). **Activations** (the existing nisse panel, unchanged).
3. New Messages is fed by notifications always, and by the windows of apps the person adds to a watch list, read by the local AI. No accounts, APIs or sign-ins. Each item has To-Do, Archive, View (in the app), Respond (in the app).
4. "Change This" on every column: a small box that asks the active AI CLI to change that section's widgets, shown live with a Keep? Yes/No countdown that reverts by itself.
5. A pairing and sync protocol for a PC and a phone: the person's setup and decisions, plus short message summaries (sender and one line). Full message text stays on the device that saw it.
6. The Android launcher (tablets, Titan 2 Elite Pro) is the same design as a native Kotlin app. It is a separate project (N-D08) that this design prepares for (the protocol, the tokens) and does not build.

## Non-goals

- A C++ fork of Plasma, or a new compositor. (Decision 1.)
- Reading accounts or APIs of any mail, calendar or chat service. (Decision 3.)
- The AI changing the shell's own code, in this release. The mechanism widens later by policy (decision 4).
- A slide-over column on small screens. (Parked.)
- The Android app, and the sync protocol's phone side, in this release (the PC side and the format are in).

## Anti-goals (what would make it a failure even if it runs)

- A person on a small or old computer gets a broken or cramped screen instead of the Traditional Desktop.
- A bad "Change This" edit leaves the person without a usable screen. (It must always revert.)
- Message text read from a work app leaves the computer, or reaches a cloud model.
- The shell stops working after a Fedora update with no test noticing.

## Constraints

- Plasma 6.6.4 and Qt 6.10.2 from Fedora's release repository only (no updates repository). The shell depends on private interfaces (`org.kde.notificationmanager`, `org.kde.plasma.private.*`); a test
  that loads the shell and reads one notification runs on every ISO.
- The 1080-pixel rule: AI Native needs a screen at least 1080 pixels wide.
- Rust is preferred for new services; QML for the shell; all strings follow the repo rules (punctuation, headline case, lowercase nisse, ASCII).
- The watching uses the local model (`docs/local-model.md`). On a machine too small for it (about 4 GB), the person is asked once whether a cloud AI they have already set up may do the watching, with a plain
  warning that window text would leave the computer (Bert, 2026-12-23: first choice). If they refuse, windows are read slowly in the background by whatever local model the machine can run; if it can run none, New Messages shows
  notifications only. Nothing is sent to a cloud model without that yes.

## Approaches considered

| | What | Verdict |
|---|---|---|
| A (chosen by Bert) | A Plasma shell package on KWin: our QML containment draws the columns; KWin keeps windows. Proven by the spike. | Chosen. |
| B | A C++ fork of plasma-workspace. | Rejected: rebuilt and re-patched on every Fedora update, for no gain the package route lacks. |
| C | A new compositor in Rust. | Rejected for now: months before it runs a browser; revisit after the shell has been lived in. |

How it gets built: spike first, then this design, then built whole after approval (Bert's method).

## Design

### The pieces

| Piece | What it is | Where it lives |
|---|---|---|
| `nisse-shell` | The shell package `org.nisse.shell` (metadata, `defaults`, `layout.js`) and the containment `org.nisse.columns` (QML). The layout script reuses nisse's own taskbar layout, with the mode toggle added. | new RPM, `/usr/share/plasma/shells`, `/usr/share/plasma/plasmoids` |
| Applications column | A list of the installed apps from the same data Plasma's Application Menu uses (to be chosen in the plan's first task: the menu's model, or the desktop files directly), icon left, name left, type to filter, keyboard first. The Meta key focuses its filter. | in the containment |
| Actions column | A stack of widgets. A widget is a folder of QML files plus a small manifest, in the person's home (`~/.local/share/nisse/shell/widgets/`), with four defaults shipped in `/usr/share/nisse/shell/widgets/`. The person turns each on or off in the column's own settings. | in the containment; loader reads both folders |
| Activations column | The existing nisse panel, docked as a layer-shell surface on the right (spike: works unchanged). New: a pinned mode (`--pinned`) so it is always visible and reserves its width, so the columns beside it shrink instead of being covered (**call**). | `nisse-panel` |
| Watcher | A small service in the daemon (`nisse-daemon`) that takes notifications (from the notification manager) and, for apps on the watch list, the window text (accessibility tree first, then a picture read by the local model) and turns them into items: sender, one line, source app, when. Items live in a local store (SQLite). | `nisse-daemon`, new crate `nisse-inbox` |
| Mode manager | `nisse-shell-mode`: decides the shell from the person's choice (AI Native on or off), the base mode (Traditional or Handheld, chosen at install) and the screen width. Writes `ShellPackage` in `plasmashellrc` and restarts `plasmashell --replace`; windows stay (spike). Watches the outputs, so a monitor plugged in switches to AI Native and unplugged falls back. | new RPM or part of `nisse-shell` |
| Change This | See below. | daemon plus the containment |
| Sync | A versioned wire format and a pairing flow on top of the paired-device contract (N-220, N-221). | daemon; phone side later |

### Modes

- Install asks one question with three answers, as Bert described. AI Native records a base of Traditional Desktop with the AI Native preference on. Traditional Desktop records the same base with the preference off.
  Handheld records a base of Handheld with the preference off (**call**: it can be turned on later in Settings). The Windows-like or Unix-like experience stays a separate question (decision 2).
- The rule: shell = AI Native if the person wants it and the screen is at least 1080 pixels wide; otherwise the base mode (Traditional Desktop unless Handheld was chosen originally). It is re-evaluated when the outputs change.
- The bar: a slim bar at the bottom with the AI/Traditional toggle, the tray and the clock (**call**; in the spike it was Plasma's stock panel, so nisse's own layout is a task, not a surprise). The toggle writes the person's preference and calls the mode manager. In Traditional
  the stock nisse desktop appears exactly as today.
- Each shell keeps its own layout file (spike: `plasma-org.nisse.spike-appletsrc` next to the desktop's), so switching never overwrites a person's desktop.
- Handheld: starts Steam's own session (gamescope, as Bazzite does) with no Plasma behind it, set up from Settings, installing Steam on first use through the extras path. What happens when Big Picture
  exits, how the controller is handled and the exact Steam source are left to the plan (open point 1).

### Actions widgets and the watcher

- The four default widgets read the item store through one QML module (`Nisse.Inbox`) and show: Automations (the daemon's jobs and automations, N-701), Schedule (events found in what was watched, plus ones the person adds), To-Do (the person's items, plus Items moved here from New Messages), New Messages.
- New Messages row buttons: To-Do (moves the item), Archive (hides it; an undo toast, approved), View (raises the app's window; if the app is closed, starts it), Respond (raises the window and focuses its reply field when the accessibility tree allows, otherwise just raises it). The words are the same everywhere (**call**).
- Notification text arrives wrapped in HTML and the model's `count` counts groups: the module strips the markup and counts rows (spike findings).
- The Plasma toast for the same notification (Bert, 2026-12-23): hidden while the three columns are visible, shown again whenever a window covers them. The shell needs to know whether it is covered (KWin reports window state; a builder item).
- The watch list (Bert, 2026-12-23: all three routes): (1) every window's title bar carries an icon, a sparkle inside a magnifying glass, grey by default; a click turns it on and puts that app in the AI watch, another click turns it off;
  (2) a "Watch an app" button at the foot of the New Messages widget lists the open windows to tick; (3) the person can ask the AI in the Activations column ("watch Teams"). Nothing in an unlisted window is read.
  The title-bar icon is NOT something a theme or a script can add (Plasma's decoration themes offer a fixed set of buttons). It needs either a small C++ decoration plugin or one of the existing optional buttons re-drawn and
  re-wired; neither is verified. The plan makes this its own first spike, with routes (2) and (3) built first so the feature works whichever way the spike goes.
- The watcher never sends anything off the computer; the model is the local one; the store is encrypted at rest with the same key as the rest of the person's nisse data (**call**, via the existing encrypted export path).

### Change This

- Each column has a small icon (Change This). It opens a text box; the text goes to the daemon as a request to the person's active AI CLI, with a fixed instruction: change only files inside this section's own folder.
- The daemon copies the section's folder to a staging folder; the AI works in the copy; the shell loads the staged version live; a Keep? Yes/No prompt stays up with a countdown. Yes moves the copy into place (the previous version is kept as one step of undo). No, or the countdown ending, or the shell failing to load the copy, restores the previous version.
- It goes through the guard and audit like any other change; the staging folder is the only place the AI may write for this request (a path rule in the guard hook).
- Level 1 (now): that section's widgets. The same mechanism with a wider folder is level 2 (the column layout and look) and level 3 (the shell itself, with a snapshot and a recovery key). Moving up is a policy value, not new code (decision 4).
- If the shell itself crashes while a staged version is live, the next start loads the saved version (the staged copy is only in use while a Keep? prompt is open and recorded as such).

### Sync (PC side and format)

- One versioned format of items (id as a hash of source and time so two devices agree, kind, sender, one-line summary, state: new, to-do, archived, answered), plus the person's setup (widget choices, watch list, automations).
- Pairing and transport reuse N-220/N-221 (a paired-device contract already exists); the sync adds two calls: send changes since a point, and receive them. Conflicts: the later decision wins; an archive beats a new.
- Full message text and the pictures never leave the device that saw them (decision 5). A lost phone exposes the summaries; unpairing from the PC removes the device and its key.

## Security and privacy

- The watcher reads only notifications and listed windows; the list is the person's; the kill switch and the approval rules that already govern the AI govern the watcher's model calls (the local model, no cloud).
- Accessibility is turned on for the session, as the screen tools already do (`docs/nisse-screen.md`); Chromium and Electron apps need their accessibility flag set by nisse's own launchers (spike did not verify other apps).
- Change This can only write inside the staged section folder (guard rule), and a failed load always reverts.

## Testing

- Every piece has a test that runs without a screen where it can (the rules of the mode manager, the item store, the sync format, the guard rule, the widget loader); the rest is checked in the live session by a driver like the spike's
  (`tools/vm/spike940.py` becomes the first of them): the shell loads, a notification becomes an item, the panel docks, the switch keeps windows, a width under 1080 falls back, Change This reverts.
- ISO checks for every new file; a screenshot gate for the three columns at 1280 wide and the fallback at 1024 wide. The VM's old 1024x600 screen is under the rule: tests use 1280x800.

## What is left to the builder

- The exact widget manifest and the widget QML API; the item store's schema; the watcher's polling and cost on a small machine (measure on the 4 GB machine first); how Respond finds a reply field.
- Visual design inside the columns: use the Ember palette and the front-end notes in the conversation (dividers, not identical cards; one accent; sentence-case headings; no decoration).
- Handheld details (open point 1) and the Android project's own design (N-D08).

## Open points

0. Bert's answers on 2026-12-23 are folded in above; the title-bar icon (see the watch list) is the one new unknown they created.

1. Handheld: Steam's source, what returns from Big Picture, controller input, and how the session is switched (the login manager's session list, as Bazzite does with `steamos-session-select`).
2. The watch-list gesture, and Respond's reliability across apps.
3. Whether the person can have AI Native on a screen under 1080 wide by choice (the brief says it falls back; a settings override is a later question).
