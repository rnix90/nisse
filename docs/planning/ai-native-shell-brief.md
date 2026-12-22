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

## Open questions (parked in OVERNIGHT-QUESTIONS.md with a recommended default)

See the questions file; each has a default so work can start on the spike without waiting.
