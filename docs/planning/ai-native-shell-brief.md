# AI Native shell: Bert's initial brief (2026-12-22)

Status: BRIEF ONLY. Nothing is designed or built. It starts after the current ISO build and USB flash are done (Bert's words: "for after this build/flash").
It is a new design task (N-940 in the ledger) and begins with the brainstorming skill and a spike, not with code.

## The brief, as Bert gave it

The next big add is a substantial KDE fork, with the idea of inventing and deploying a totally new form of PC UI specifically for nisse's AI-harness design.

Three modes, chosen in the install: AI Native, Traditional Desktop, and Handheld. A toggle in the taskbar switches between AI and Traditional. Handheld is in settings, with a
setup process. Handheld defaults to installing Steam and loading into Big Picture without KDE in the background until Big Picture is switched off.

AI Native:
- No desktop, no icons. Three columns take the base-layer screen: Applications, Actions and Activations.
- Applications: the full list, working like a start menu, with the icon on the left and the left-aligned app name.
- Actions: a dynamic area that can be customized, with multiple widget sections stacked to form the column. Selectable, toggleable default widgets include Automations,
  Schedule (calendars linked), To-Do and New Messages (emails as selected, plus whatever team collaboration app is in use, brought together to view in real time, with quick
  buttons to move an item to To-Do, Archive (remove from this view), View (in the app) and Respond (in the app)).
- Activations: the nisse AI panel.
- Each column has a small "Change This" icon that opens a small text box. It uses the active AI CLI to customize the function of that section in real time, with a Keep? Yes/No
  toast after each change.
- This AI Native mode should be the foundation of an Android launcher for tablets and for the Titan 2 Elite Pro (see N-D08, the Pocket nisse launcher).

## What this touches that already exists (read before designing)

- The two experiences of N-924 (Windows-like and Unix-like) are about paths, drive letters, the start menu and what programs say. The three modes here are about the whole shell.
  How they combine (for example Traditional Desktop plus Windows-like) is an open question below.
- The panel (`panel/`, QML, the Activations column is today's chat and approvals), the daemon and its D-Bus contract, the approvals and guard (a "Change This" edit is a change to the
  computer, so it goes through them), the snapshots (a Keep? No must really undo), the mail and calendar setup of earlier stages.
- The Android launcher in N-D08 is a separate Kotlin app. "Foundation" can honestly mean the same three-column design, the same tokens and the same daemon contract, not shared code.

## Decisions (Bert, 2026-12-22, in the design conversation after research and front-end advice)

Research and the facts it rests on are in the ledger task N-940 and the spike notes (`docs/ai-native-shell-spike.md` once written). Each line is Bert's decision unless it says "proposal".

1. **Base: a shell package on KWin**, loaded in place of Plasma's desktop and panel (how Plasma Mobile and Plasma Bigscreen are built). Not a C++ fork of plasma-workspace and not a new compositor.
   If the spike finds something the QML layer cannot reach, only that piece is patched. Plasma Mobile and Bigscreen show the mechanism exists; VERIFIED by the spike of 2026-12-23 (`docs/ai-native-shell-spike.md`): Plasma 6.6.4 loads our package and a three-column containment, windows survive a switch, notifications reach QML in process, and the existing panel docks as the third column.
2. **The three modes and the two experiences are independent.** The mode picks the shell; Windows-like or Unix-like still picks paths, drive letters and wording in all three.
3. **The Actions column reads no accounts, APIs or sign-ins.** The local AI watches notifications always, and the windows of apps the person adds to a watch list (and only those). Order of preference
   (proposal, from the research): notifications, then the accessibility tree, then a picture read by the local vision model as a fallback. Everything stays on the local model, never a cloud one.
   Known limits: the screen tool reads only the active window today; Chromium and Electron need an accessibility flag to show their tree; X11 apps are a known gap under KDE Wayland.
4. **Change This** edits only that section's own widgets (files in the person's home directory, never the shell's code), shown live with a Keep? Yes/No countdown that reverts by itself. It is built so that widening
   to the column layout and look, and later to the whole shell (with a snapshot and a recovery key), is a policy change and not a rewrite.
5. **Android: the same design as a separate native Kotlin app** (tablets and the Titan 2 Elite Pro), plus a **pairing and sync protocol** so a PC and a phone stay basically in step. Sync scope: the person's
   setup and decisions (To-Do, schedule entries, widgets, watch list, automations, what was archived or answered) AND short message summaries (sender and one line). Full message text stays on the device that saw it.
   The existing paired-device contract of N-220 and N-221 is the starting point.
6. **AI Native needs a screen at least 1080 pixels wide.** Below that the shell falls back to Traditional Desktop, unless Handheld was the original choice, in which case it falls back to Handheld; AI Native
   returns when the screen is wide enough again. No slide-over column (parked). The build VM's 1024x600 screen is under the rule, so tests use a larger virtual screen.
7. **Proposals not yet confirmed:** a slim bottom bar with the mode toggle, tray and clock; the Meta key opens the application list with typing to filter; a Keep? prompt that shows the change live and reverts after a countdown;
   dividers and headings between Actions widgets instead of identical rounded cards; the Ember palette; 48 dp touch targets by density mode.
8. **Method: a throwaway spike first** (N-940a), then the written design, then the work is built whole after Bert approves the design. No step splits.

## Still open (to settle in the design, after the spike)

Handheld details (where Steam comes from, what returns from Big Picture, controller handling), the exact watch-list gesture, the widget file format, and what the sync protocol carries on the wire.
