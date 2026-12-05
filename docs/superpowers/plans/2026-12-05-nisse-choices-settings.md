# Choices in Settings and Honest Setup Lists Implementation Plan (N-306h)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.
> Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A setup page that cannot list its choices says so, and the sidebar's Settings gains a Choices section.

**Architecture:** The engine gets one command, `change ID VALUE`, that records and applies one answer under a lock; a
polkit action lets the person at the computer run it after an administrator's password. The panel lists as the person
and changes through `pkexec`. Setup learns to tell a failed listing from an absent program.

**Tech Stack:** Rust (nisse-choices), C++ and QML (panel, forks/nisse-setup), polkit, RPM.

**Spec:** `docs/superpowers/specs/2026-12-05-nisse-choices-settings-design.md`

## Global Constraints

- ASCII only; "nisse" lowercase; short strings in headline case; full sentences end with punctuation; on-screen text short.
- Public repo: no addresses, credentials or personal details.
- A failing test first. Customizations ship as RPMs (release bump and changelog).
- Each change asks for an administrator's password, every time (`auth_admin`, nothing kept).
- Exact copy: "Choices couldn't load.", "Try Again", "Working...", "Restart to finish.", "Not changed.", section
  heading "Choices".
- Not shown: `taskbar-pins`, text choices.

## Verified before planning (spike on the installed test disk)

- `nisse-choices list --json` as the person: 0.2 s, no prompt, the same current values as root; answers readable.
- Checklist truth is `installed` in `nisse-extras list`; `effective` shows the ESP32 default although nothing is installed.
- pkexec run from the panel's kind of process (a user service) shows the system's password box in both sudo modes,
  drops the `NISSE_*` variables, and asks again every time. A dismissed box exits 127, like a refusal.

## Review Focus

- A person closes or restarts the panel while an install runs: a second change must be refused, not run beside it.
- The password box is dismissed: no error, and the control shows what is really in place.
- A change fails half way: the control shows the real state and the reason.
- An option with terms must never be applied without Accept, by mouse or keyboard.
- Unticking something installed must not remove it without a second, clear yes.

---

### Task 1: `nisse-choices change` and its polkit action

**Files:**
- Modify: `services/crates/nisse-choices/src/engine.rs`, `services/crates/nisse-choices/src/bin/nisse-choices.rs`,
  `packaging/rpm/nisse-choices/nisse-choices.spec`, `tests/rpm/test_nisse_choices.sh`, `docs/install-choices.md`
- Create: `packaging/rpm/nisse-choices/org.nisse.choices.policy`
- Test: `services/crates/nisse-choices/tests/` (next to the existing engine tests)

**Interfaces:**
- Produces: `Engine::change(&mut self, id: &str, raw: &str) -> Result<(), String>`; command `nisse-choices change ID VALUE`
  (exit 0, or 1 with `error: <one line>` on stderr); action `org.nisse.choices.change`.

- [ ] **Step 1: Failing tests.**
  `change_records_and_applies_one_choice` (the answer is written, that choice's command ran, the others' did not);
  `a_change_that_fails_says_why_and_the_answer_stays` (error holds the program's line);
  `a_change_with_a_bad_value_writes_nothing`;
  `a_second_change_while_one_runs_is_refused` (hold the lock, error contains "another change").
- [ ] **Step 2: Run** `cargo test -p nisse-choices` in the build VM: they fail.
- [ ] **Step 3: Implement.** Lock file `<state dir>/change.lock`, `flock` exclusive and non-blocking, held through apply.
- [ ] **Step 4: Run:** pass, clippy clean.
- [ ] **Step 5: Package test first** (`test_nisse_choices.sh`): the policy is installed at
  `/usr/share/polkit-1/actions/org.nisse.choices.policy`, parses as XML, has `allow_active` = `auth_admin`,
  `allow_any` and `allow_inactive` = `no`, `exec.path` = `/usr/bin/nisse-choices`, `exec.argv1` = `change`; the package
  requires `polkit`. Run: fails. Add the file and spec lines. Build and run: passes.
- [ ] **Step 6: Commit.**

### Task 2: The panel's Choices section

**Files:**
- Create: `panel/src/ChoiceStore.h`, `panel/src/ChoiceStore.cpp`, `panel/qml/ChoicesView.qml`,
  `panel/tests/tst_choicestore.cpp`, `panel/tests/tst_choices.qml`
- Modify: `panel/CMakeLists.txt`, `panel/src/main.cpp`, `panel/qml/Main.qml`, `panel/qml/ConfigView.qml`,
  `packaging/rpm/nisse-panel/nisse-panel.spec`, `tools/repo/*labels*` as the repo checks ask

**Interfaces:**
- Consumes: Task 1's command.
- Produces: `ChoiceStore(QString choices = "/usr/bin/nisse-choices", QString extras = "/usr/bin/nisse-extras",
  QString elevate = "/usr/bin/pkexec")`; properties `choices` (QString, JSON), `extras` (QString, JSON), `failed` (bool),
  `busy` (QString, id being changed), `errorId`, `error`; invokables `refresh()`, `change(id, value)`.
  `ChoicesView { property var store }`.

- [ ] **Step 1: Failing C++ tests** with shell scripts as the three programs: a listing is handed on;
  a listing that exits 1 or prints no JSON sets `failed`; `change` runs `elevate choices change ID VALUE`;
  `busy` is set until it ends and a second `change` meanwhile starts nothing; exit 126 and 127 (dismissed or refused: they cannot be told apart)
  give "Not changed."; exit 1 gives the text after "error: "; every end refreshes the listing.
- [ ] **Step 2: Run** ctest: fails. **Step 3:** implement (all asynchronous; a listing gets 30 s). **Step 4:** passes.
- [ ] **Step 5: Failing QML tests** with a stub store: a bool choice is a switch showing `current`; clicking calls
  `change("ssh","true")` and the switch keeps showing `current` until the store changes; an enum is a combo box; picking
  an option with terms opens Accept and calls nothing until Accept; Cancel calls nothing; `boards` and `extras` list
  their group's items ticked from `installed`; Apply is off until a tick differs; an item with `accept` asks first;
  Apply that removes an installed item asks first; the value sent is the ids joined by commas (empty is "");
  while `busy` all controls are off and "Working..." shows; `failed` shows "Choices couldn't load." and "Try Again"
  calls `refresh`; the error shows under its own choice; `taskbar-pins` is not shown.
- [ ] **Step 6: Run, implement, run.** Then the wiring test: `ConfigView` with a store shows the heading "Choices" and
  asks for a refresh when Settings is shown.
- [ ] **Step 7: Wire** `main.cpp`, build the package, run its test, commit.

### Task 3: Setup says when a list failed, and follows the keyboard

**Files:**
- Modify: `forks/nisse-setup/modules/choicesutil/choicesutil.{h,cpp}`, the `choices`, `extras` and `taskbar` modules'
  `main.qml` / `OptionsPage.qml`, `tests/e2e/test_nisse_setup_choices_page.sh`, `forks/nisse-setup/NISSE-PATCHES.md`,
  `packaging/rpm/nisse-setup/nisse-setup.spec`
- Create: `forks/nisse-setup/modules/choices/contents/ui/FocusFollower.qml` (shared by relative path)

**Interfaces:**
- Produces: `ChoicesUtil.listingFailed` and `ChoicesUtil.extrasFailed` (bool): the program started and did not give a
  usable list. A program that is not there is not a failure.

- [ ] **Step 1: Failing rendering tests:** with an engine that exits 1, the choices page is available, shows
  "Choices couldn't load." and a "Try Again" button, and Next is on; Try Again with the engine working shows the
  choices; with no engine the page is not available; the options page does the same for a failing options list;
  tabbing to the last control of the choices, options, boards and taskbar pages leaves it inside the visible area.
- [ ] **Step 2: Run:** fails. **Step 3:** implement. **Step 4:** passes; unit tests of the fork pass.
- [ ] **Step 5: Commit.**

### Task 4: On a real machine

**Files:**
- Create: `tools/vm/choices_check.py`, `tools/vm/tests/test_choices_check.py`

- [ ] **Step 1: Failing test of `judge()`:** SSH off before; a password box appeared; after the password SSH is on
  (root's `nisse-choices list`); a second change asks again; Escape leaves it as it was.
- [ ] **Step 2: Implement** on `screen_check`'s Guest: install the RPMs, walk setup, log in, open Settings, switch SSH
  on through the section, type the password, read the result; take screenshots and look at them.
- [ ] **Step 3: Run it.** Expected: PASS. Commit.

### Task 5: Records

- [ ] Docs (`docs/install-choices.md`: the section, the command, the action; README of setup patches), the ledger
  (tick N-306h, NOW pointer, queued ISO checks; note on N-602 that `change` is a second narrow root route), commit, push.
