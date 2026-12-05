# Choices in Settings, and setup lists that say when they fail (N-306h)

Short design, approved by Bert 2026-12-05.

## Intent

When first-boot setup cannot list its choices, the page vanishes and the person is told nothing. Setup also promises
"You can change them later", and no screen does that. Fix both.

## Bert's decisions (2026-12-05), as asked and answered

1. "Next task: if first-boot setup cannot load its choices page, the page silently vanishes. Also, the page promises
   "You can change them later", but no screen does that yet (only a command). What should nisse do?" Answer: "Add a
   later place" (the page stays and says "Choices couldn't load." with Try Again, Next skips it, and the sidebar's
   Settings gains a Choices section).
2. "Design for the new Choices section: it sits in the sidebar's Settings and shows everything setup asks, except
   taskbar apps (you pin those on the taskbar). Each change asks for an administrator's password in the system's own
   box, then applies. A setup page that can't load says "Choices couldn't load." with Try Again. Build it this way?"
   Answer: "Approve and build".

## Approaches

- **A Choices section in the panel's Settings (picked by Bert).** One place the person already knows.
- Setup's pages reopened in a window of their own. They run only inside the setup wizard, as its own account.
- A System Settings module. A second kind of settings screen to build and keep.

For administrator rights there is one sensible way: the system's own password box (polkit). The AI's sudo mode is not
used, because the person's settings should not depend on how much the AI may do.

## The section (the builder's calls are marked)

- Every `firstboot` choice that is on/off, pick-one, or one of the two catalog checklists (`extras`, `boards`). Not
  `taskbar-pins`.
- Each change asks for the password, every time; nothing is remembered (call: Bert's question said "each change").
- An option with terms asks Accept first, exactly as setup does.
- A checklist changes nothing until Apply. Its ticks are what is installed, not what was answered. An Apply that would
  remove something asks first (call).
- One change at a time. The section is disabled while one runs, and the engine refuses a second one (call: the program
  that does the work goes on if the panel closes).
- A change that fails shows why in one line.

## The root route

`nisse-choices change ID VALUE` records one answer and applies that choice. A polkit action allows exactly that
program with first argument `change`, for the person at the computer, after an administrator's password. Nothing else
is added. N-602 (the privileged helper) must take this route in or keep it as the one narrow exception.

## Setup

- "The listing failed" and "there is no listing program" are told apart. Failed: the page stays, says "Choices
  couldn't load." with Try Again, and Next passes it. Absent: no page, as now.
- The choices page does this for the choices listing; the two options pages for the options listing. The taskbar page
  needs only the choices listing and stays hidden with it (call).
- Tabbing keeps the focused control in view on the choices, options, boards and taskbar pages.

## Done when

A failed listing shows its message in a rendering test; tabbing keeps the focused control in view; a machine check
changes a choice in Settings on an installed system, types the password into the system's box, and sees it applied.

## Not doing

Text choices (none exists). Taskbar apps. Changing choices from a remote login.
