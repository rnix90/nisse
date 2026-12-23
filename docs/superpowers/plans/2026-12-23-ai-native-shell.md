# AI Native Shell Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (native, in one session; Bert chose "plan and build straight through" on 2026-12-23). Steps use checkbox (`- [ ]`) syntax.

**Goal:** Ship the AI Native shell (three columns on KWin), its mode manager and install choice, the inbox behind New Messages, the watch list and Change This, as nisse RPMs.

**Architecture:** A Plasma shell package `org.nisse.shell` with a QML containment `org.nisse.columns` (proven by `docs/ai-native-shell-spike.md`), a small C++ QML module `Nisse.Shell` (applications model, inbox model, widget loader) in the same RPM, a Rust mode manager `nisse-shell-mode` modeled on `nisse-experience`, an inbox store and notification monitor in the per-user daemon, and a pinned mode for the existing panel as the third column.

**Tech Stack:** QML and C++ (Qt 6.10, KF6 Service, layer-shell-qt 6.6.4), Rust (serde_json, toml, zbus as already in the workspace; NO new crates: the daemon's Cargo.lock is overwritten by `vm.sh sync`), shell tests, the live-session driver (`tools/vm/livevm.py`).

**Spec:** `docs/superpowers/specs/2026-12-23-ai-native-shell-design.md` (approved). Brief and decisions: `docs/planning/ai-native-shell-brief.md`. Spike: `docs/ai-native-shell-spike.md`, throwaway code in `tools/vm/spike940/` and `tools/vm/spike940.py`.

**Out of this plan (own plans later, spec open points):** Handheld mode (Steam, gamescope session), the sync protocol and the Android launcher (N-D08), the full-window picture reading. The mode manager treats a Handheld base as "no AI Native shell change needed beyond the fallback rule".

## Global Constraints

- Plasma 6.6.4, Qt 6.10.2, kwin_wayland; Fedora release repository only. Private interfaces (`org.kde.notificationmanager`) are used only through a test that runs on every ISO (Task 12).
- AI Native needs a screen at least 1080 pixels wide (`MIN_WIDTH = 1080`); below it the shell is the base mode (Traditional unless Handheld was chosen at install). Installed mode: three answers, base plus preference.
- Watching: notifications always; windows only for apps on the watch list; the local model only (cloud only after an explicit yes on a small machine).
- Change This level 1: only files inside that section's own folder, shown live with a Keep? Yes/No countdown that reverts by itself; goes through the guard and audit.
- Rules: ASCII only; short strings in headline case; full sentences end with punctuation; "nisse" lowercase; customizations ship as RPMs (Release bump and changelog entry per change); TDD (failing test first); a task's code needs a named runtime caller; every merge to main gets a scrub; no credentials, addresses or personal data in the repo; `vm.sh sync` deletes the VM's build dirs (re-run cmake in the VM after a sync).
- Windows-like or Unix-like experience stays independent of the mode (decision 2).

## Review Focus

- A screen of exactly 1079 and 1080 pixels, and an output that disappears (the width is unknown): unknown width never switches to AI Native. Test in Task 2.
- A notification with HTML, an empty body, a very long body, or a replace id that updates an old one: one item, markup stripped, no crash. Test in Task 6.
- Archive then undo, and the same notification delivered twice: state is right and ids dedupe. Test in Task 5.
- A "Change This" edit that makes the widget fail to load, or a prompt left unanswered: the old version returns. Test in Task 11.
- A widget folder with a bad manifest, or two widgets with one id: skipped with a reason, the rest still show. Test in Task 8.

---

## File Structure

| Path | Responsibility |
|---|---|
| `services/crates/nisse-shellmode/` (`src/lib.rs`, `src/bin/nisse-shell-mode.rs`, `tests/mode.rs`, `tests/apply.rs`) | The rules and the commands of the mode manager. |
| `services/crates/nisse-inbox/` (`src/lib.rs`, `src/item.rs`, `src/store.rs`, `src/notify.rs`, `src/watchlist.rs`, `src/change.rs`, `tests/*.rs`) | Items, their store, the notification parser, the watch list and the Change This state machine. No D-Bus here. |
| `services/crates/nisse-daemon/src/inbox.rs` | The daemon side: the notification monitor and the `org.nisse.Daemon1` inbox methods and signal. |
| `services/crates/nisse-proto/` | The inbox types and schema entries. |
| `packaging/rpm/nisse-shell/` | The RPM: shell package, containment, `Nisse.Shell` C++ module, default widgets, choice file, user unit, preset, tests. |
| `panel/src/Sidebar.*`, `LayerShellDock.*`, `main.cpp` | The pinned mode. |
| `tests/rpm/test_nisse_shell.sh`, `tests/shell/test_shell_mode_service.sh`, `tools/vm/shell_check.py` | Package, service and live-session checks. |

---

### Task 1: Mode rules (`nisse-shellmode`, pure logic)

**Files:** Create `services/crates/nisse-shellmode/Cargo.toml`, `src/lib.rs`, `tests/mode.rs`; modify `services/Cargo.toml` (workspace member).

**Interfaces:**
- Produces: `pub const MIN_WIDTH: u32 = 1080;` `pub enum Base { Traditional, Handheld }` `pub enum Shell { AiNative, Traditional, Handheld }` `pub struct Choice { pub base: Base, pub ai_native: bool }` `pub fn decide(choice: &Choice, width: Option<u32>) -> Shell` `impl Shell { pub fn package(self) -> &'static str }` (`org.nisse.shell`, `org.kde.plasma.desktop`, and `org.kde.plasma.desktop` for Handheld until its plan) `pub fn parse_choice(answer: &str) -> Option<Choice>` for the install answers `ai-native`, `traditional`, `handheld`.

- [ ] **Step 1: Failing tests in `tests/mode.rs`:** `ai_native_needs_1080` (1080 -> AiNative, 1079 -> Traditional), `unknown_width_never_ai_native` (None -> base), `handheld_base_falls_back_to_handheld`, `preference_off_is_base`, `install_answers_map` (`ai-native` -> {Traditional, true}, `traditional` -> {Traditional, false}, `handheld` -> {Handheld, false}, junk -> None), `packages_are_the_ids`.
- [ ] **Step 2: Run** `cd services && cargo test -p nisse-shellmode` (in the build VM); expect compile failure.
- [ ] **Step 3: Implement** the items above in `src/lib.rs`.
- [ ] **Step 4: Run** the tests; expect PASS.
- [ ] **Step 5: Commit** `feat(shellmode): the mode rules (N-940)`.

### Task 2: Mode manager commands (`apply`, `status`, `set`, `system`)

**Files:** Create `src/bin/nisse-shell-mode.rs`, `tests/apply.rs`; modify `src/lib.rs`.

**Interfaces:**
- Consumes: Task 1.
- Produces: `pub struct Paths { pub system_dir: PathBuf, pub user_dir: PathBuf, pub kwriteconfig: String, pub plasmashell: String, pub screen_probe: String }` with `Paths::from_env()` (env overrides `NISSE_SHELLMODE_SYSTEM`, `..._USER`, `..._KWRITECONFIG`, `..._PLASMASHELL`, `..._SCREEN` for tests); `Paths::system_choice() -> Option<Choice>` (file `shell-base`, one word); `Paths::user_preference() -> Option<bool>` (file `ai-native`, `on` or `off`; the person's wins over the system's); `pub fn screen_width(paths: &Paths) -> Option<u32>` (runs `kscreen-doctor -j`, takes the smallest enabled output width; any failure is `None`); `pub fn apply(paths: &Paths) -> Applied { shell: Shell, changed: bool }` (writes `[Shell] ShellPackage` with kwriteconfig6 and runs `plasmashell --replace` detached ONLY when the package changed). CLI: `nisse-shell-mode status|apply|set ai|traditional|system ai-native|traditional|handheld|system-status|watch`.

- [ ] **Step 1: Failing tests in `tests/apply.rs`** with stub scripts for the three external programs in a temp dir: `apply_switches_and_restarts_once` (stub width 1280 -> kwriteconfig called with `ShellPackage org.nisse.shell`, plasmashell called once; a second apply changes nothing and calls nothing), `small_screen_falls_back` (stub width 1024 -> package desktop), `probe_failure_is_not_ai_native`, `person_overrides_system`, `set_writes_the_user_file`.
- [ ] **Step 2: Run** `cargo test -p nisse-shellmode --test apply`; expect FAIL.
- [ ] **Step 3: Implement** to the signatures above. `watch` loops: re-run `apply` when `screen_width` changes, polling every 5 seconds (a user unit runs it, Task 3); it never exits on a probe failure.
- [ ] **Step 4: Run** all tests; expect PASS.
- [ ] **Step 5: Commit.**

### Task 3: The `nisse-shell` RPM: shell package, install choice, user unit

**Files:** Create `packaging/rpm/nisse-shell/nisse-shell.spec`, `shell/org.nisse.shell/{metadata.json,contents/defaults,contents/layout.js}` (from the spike, with `X-Plasma-FallbackPackage` org.kde.plasma.desktop), `choice-shell-mode.toml`, `nisse-shell-mode.service` (user unit, `ExecStart=/usr/bin/nisse-shell-mode watch`, `WantedBy=graphical-session.target`, `ConditionEnvironment=XDG_SESSION_TYPE=wayland`), `86-nisse-shell.preset`; `tests/rpm/test_nisse_shell.sh`, `tests/shell/test_shell_mode_service.sh`. Model the spec on `packaging/rpm/nisse-experience/nisse-experience.spec`.

**Interfaces:**
- Consumes: Tasks 1 and 2 (the binary).
- Produces: package `nisse-shell` (Version 0.1, Release 1); installed paths `/usr/share/plasma/shells/org.nisse.shell/`, `/usr/share/nisse/choices.d/20-shell-mode.toml` (`id = "shell-mode"`, `stage = "firstboot"`, `kind = "enum"`, `default = "ai-native"`, apply `["/usr/bin/nisse-shell-mode","system","{value}"]`), the user unit and preset.

- [ ] **Step 1: Failing tests:** `test_nisse_shell.sh` asserts the built RPM holds every path above, the choice parses (id, three options with the titles "AI Native", "Traditional Desktop", "Handheld"), `layout.js` loads the nisse taskbar layout (not Plasma's default panel template) and the toggle, metadata keys match the spike's, and no non-ASCII; `test_shell_mode_service.sh` asserts the unit text.
- [ ] **Step 2: Run** and watch it fail (no package yet).
- [ ] **Step 3: Build** the package: `tools/rpm/build-rpm.sh nisse-shell`. The bottom bar is nisse's own layout script (`assets/theme/lookandfeel/layout.js` is the source) plus a toggle plasmoid entry added by Task 9.
- [ ] **Step 4: Run** both tests plus `tests/rpm/test_no_unexpanded_macros.sh` and `tests/rpm/test_no_file_conflicts.sh`; expect PASS.
- [ ] **Step 5: Add** `nisse-shell` to `build/build-all.sh`, `build/kiwi/nisse/components/nisse-live.xml` and `tests/iso/test_iso_contents.sh` (a check that the shell package, the choice and the preset are in the image). **Commit.**

### Task 4: The panel's pinned mode (Activations column)

**Files:** Modify `panel/src/Sidebar.h`, `Sidebar.cpp`, `LayerShellDock.cpp`, `PanelService.cpp`, `main.cpp`; test `panel/tests/tst_sidebar.cpp`.

**Interfaces:**
- Produces: `Sidebar::setPinned(bool)` and `bool pinned() const`; command line `--pinned`; D-Bus `org.nisse.Panel` property `Pinned`; behavior: pinned means always open, ignores Escape and the edge strip, `LayerShellDock` sets the exclusive zone to the panel width (420) while pinned and back to 0 when not.

- [ ] **Step 1: Failing tests** in `tst_sidebar.cpp`: `pinned_stays_open_on_escape_and_focus_loss`, `pinned_reserves_its_width` (a `zone()` accessor on the dock logic, tested without a compositor like the existing rules), `unpinned_behaves_as_before`.
- [ ] **Step 2: Run** `cd panel && cmake --build build -j4 && QT_QPA_PLATFORM=offscreen ctest -R tst_sidebar` in the VM; expect FAIL.
- [ ] **Step 3: Implement**; the mode manager starts the panel with `--pinned` when the shell is AI Native (Task 9's layout script autostarts it) and the unpinned background panel otherwise.
- [ ] **Step 4: Run** the whole panel `ctest`; expect PASS. **Step 5: Commit**; bump `nisse-panel` Release with a changelog line.

### Task 5: Items and their store (`nisse-inbox`)

**Files:** Create `services/crates/nisse-inbox/{Cargo.toml,src/lib.rs,src/item.rs,src/store.rs,tests/store.rs}`.

**Interfaces:**
- Produces: `pub enum State { New, Todo, Archived, Answered }` `pub struct Item { pub id: String, pub source: String, pub sender: String, pub summary: String, pub at_ms: u64, pub state: State }` `pub fn item_id(source: &str, sender: &str, at_ms: u64, text: &str) -> String` (hex of the first 16 bytes of the SHA-256 already in the workspace dependency set; if none is in `Cargo.lock`, a stable 64-bit FNV-1a in hex: say which in the commit) `pub struct Store` over a JSON-lines file: `Store::open(dir: &Path)`, `add(&mut self, Item) -> bool` (false when the id exists), `set_state(&mut self, id: &str, State) -> Result<(), StoreError>`, `list(&self, States) -> Vec<Item>` newest first, `undo_last(&mut self) -> Option<String>` (reverts the last state change).

- [ ] **Step 1: Failing tests:** `same_notification_twice_is_one_item`, `archive_hides_from_new_list`, `undo_last_restores_the_state`, `reopening_the_store_keeps_items_and_states`, `a_corrupt_line_is_skipped_not_fatal`.
- [ ] **Step 2: Run** `cargo test -p nisse-inbox --test store`; FAIL. **Step 3: Implement.** **Step 4: Run;** PASS. **Step 5: Commit.**

### Task 6: Notification parser and monitor

**Files:** Create `services/crates/nisse-inbox/src/notify.rs`, `tests/notify.rs`; create `services/crates/nisse-daemon/src/inbox.rs`; modify `services/crates/nisse-daemon/src/lib.rs`, `main.rs`.

**Interfaces:**
- Produces: `pub struct Notification { pub app: String, pub replaces_id: u32, pub summary: String, pub body: String }` `pub fn to_item(n: &Notification, at_ms: u64) -> Option<Item>` (drops the daemon's own notifications and empty ones; strips HTML tags and entities; one line; at most 160 characters) and `nisse_daemon::inbox::spawn_monitor(store: Arc<Mutex<Store>>, events: Sender<InboxEvent>)` which becomes a bus monitor on the session bus (`org.freedesktop.DBus.Monitoring.BecomeMonitor`, match `interface='org.freedesktop.Notifications',member='Notify'`).

- [ ] **Step 1: Failing tests** (`tests/notify.rs`, from the spike's real payloads): `html_body_is_stripped` (`<?xml version="1.0"?><html>Standup in 10 minutes</html>` -> `Standup in 10 minutes`), `empty_notification_is_dropped`, `long_body_is_cut_to_160`, `our_own_notifications_are_ignored`, `replace_id_updates_not_duplicates` (Store-level, with Task 5).
- [ ] **Step 2: Run;** FAIL. **Step 3: Implement** the parser; the monitor is wired in `main.rs` (the named caller). **Step 4: Run** crate tests and, in the VM, `cargo test -p nisse-daemon`; PASS.
- [ ] **Step 5: Commit**; bump `nisse-daemon` Release.

### Task 7: Inbox API on the daemon and in the protocol

**Files:** Modify `services/crates/nisse-proto/src/lib.rs` and `schema/daemon-protocol.schema.json`, `services/crates/nisse-daemon/src/dbus.rs`, `docs/daemon-protocol.md`; test `services/crates/nisse-daemon/tests/inbox_dbus.rs`.

**Interfaces:**
- Produces on `org.nisse.Daemon1`: `ListItems(states_json: String) -> String` (JSON array of `Item`), `SetItemState(id: String, state: String) -> bool`, `UndoLastItemChange() -> String`, signal `ItemsChanged()`; the proto type `InboxItem` mirrors `Item` (round-tripped through the schema like the others).

- [ ] **Step 1: Failing tests:** the proto round-trip and schema check for `InboxItem`; `inbox_dbus.rs` follows `tests/dbus.rs`' rig: add through the store, `ListItems` returns it, `SetItemState` archives it and emits `ItemsChanged`, `UndoLastItemChange` restores it.
- [ ] **Step 2-4:** run, implement, run. **Step 5: Commit.**

### Task 8: The `Nisse.Shell` QML module (C++): applications, inbox, widgets

**Files:** Create under `packaging/rpm/nisse-shell/module/`: `CMakeLists.txt`, `AppsModel.{h,cpp}`, `InboxModel.{h,cpp}`, `WidgetLoader.{h,cpp}`, `tests/tst_appsmodel.cpp`, `tst_inboxmodel.cpp`, `tst_widgetloader.cpp`.

**Interfaces:**
- Produces: `AppsModel : QAbstractListModel` (roles `name`, `icon`, `exec`, `desktopId`; `setFilter(QString)`; `launch(int row)`; built on `KApplicationTrader::query`, hidden and NoDisplay entries excluded, sorted by name case-insensitively); `InboxModel : QAbstractListModel` (roles `sender`, `summary`, `source`, `atMs`, `state`; talks to `org.nisse.Daemon1` over the session bus; `Q_INVOKABLE archive(row)`, `toTodo(row)`, `answer(row)`, `undo()`; refreshes on `ItemsChanged`); `WidgetLoader : QObject` (`Q_INVOKABLE QVariantList widgets()` scanning `/usr/share/nisse/shell/widgets/` and `~/.local/share/nisse/shell/widgets/`, each folder with `manifest.json` `{id, title, order, enabledByDefault, main}`; a bad manifest or duplicate id is skipped and listed in `problems()`). Registered as QML module `Nisse.Shell` 1.0.

- [ ] **Step 1: Failing tests:** `AppsModel` filters by text and excludes NoDisplay; `InboxModel` against a fake bus service shows rows, archives and undoes; `WidgetLoader` skips a bad manifest and a duplicate id and reports each (`problems()` text), orders by `order`, and a person's folder with the same id as a shipped one wins.
- [ ] **Step 2: Run** `cmake --build` and `ctest` in the VM; FAIL. **Step 3: Implement.** **Step 4: Run;** PASS. **Step 5: Commit.**

### Task 9: The containment: three columns and the four default widgets

**Files:** Create under `packaging/rpm/nisse-shell/`: `containment/org.nisse.columns/{metadata.json,contents/ui/main.qml,ApplicationsColumn.qml,ActionsColumn.qml,ActivationsColumn.qml,ChangeThis.qml}`, `widgets/{new-messages,todo,schedule,automations}/{manifest.json,Widget.qml}`, `tests/tst_widgets.qml`.

**Interfaces:**
- Consumes: Tasks 4, 7, 8.
- Produces: the visible shell: left column `AppsModel` list (icon left, name left-aligned, type-to-filter, Meta focuses it), middle column a stack of enabled widgets (headings and dividers, not identical cards; Ember palette from `assets/palette/ember.json`), right column a reserved region the pinned panel covers; each column header has the Change This icon. The New Messages widget rows carry exactly four buttons: To-Do, Archive (with an undo toast), View, Respond. Widgets are plain QML items taking `inbox` (the `InboxModel`) as a property.

- [ ] **Step 1: Failing tests** in `tst_widgets.qml` (run with `QT_QPA_PLATFORM=offscreen`, the panel's `tst_chat` runner pattern): `new_messages_shows_four_buttons_per_row`, `archive_shows_undo_and_undo_restores`, `todo_lists_only_todo_items`, `applications_filter_narrows_the_list`, `widgets_disabled_in_settings_are_not_shown`.
- [ ] **Step 2-4:** run, implement, run. **Step 5:** live check `tools/vm/shell_check.py` (the spike driver promoted: boots the ISO at 1280x800, loads the shell, sends two notifications, screenshots, checks the panel docks pinned and windows survive a switch, 1024 wide falls back); screenshots saved to `docs/screenshots/ai-native/`. **Commit.**

### Task 10: The watch list (routes 2 and 3) and window reading hook

**Files:** Create `services/crates/nisse-inbox/src/watchlist.rs`, `tests/watchlist.rs`; modify `nisse-daemon/src/dbus.rs`; add the "Watch an app" button to `widgets/new-messages/Widget.qml`.

**Interfaces:**
- Produces: `pub struct WatchList` over a JSON file (`add(app_id)`, `remove`, `contains`, `list`); D-Bus `WatchApp(app_id: String)`, `UnwatchApp(app_id: String)`, `ListWatched() -> String`; a `pub trait WindowReader { fn read(&self, app_id: &str) -> Option<String>; }` with a fake in tests and the real reader built on the screen tools in Task 13; the reader is called only for apps on the list.

- [ ] **Step 1: Failing tests:** `only_listed_apps_are_read` (a counting fake reader), `unwatch_stops_reading`, `the_list_survives_a_restart`, `the_ai_route_adds_an_app` (calls `WatchApp` over the bus rig). **Steps 2-5** as usual. **Commit.**

### Task 11: Change This (level 1) with Keep? and revert

**Files:** Create `services/crates/nisse-inbox/src/change.rs`, `tests/change.rs`; modify `nisse-daemon/src/dbus.rs`, `nisse-guard/src/lib.rs`; create `ChangeThis.qml` behavior and `tests/tst_changethis.qml`.

**Interfaces:**
- Produces: `pub struct Change { pub section: String, pub live: PathBuf, pub staged: PathBuf, pub saved: PathBuf }` and `Change::begin(sections_root: &Path, section: &str) -> io::Result<Change>` (copies the live folder to `staged`; refuses a section name containing a path separator or `..`), `commit(self)` (moves staged into place and keeps the old as `saved`), `revert(self)`, `undo_once(sections_root, section)`; the daemon method `ChangeSection(section: String, request: String) -> String` (starts a throwaway session whose working folder is `staged`, with the fixed instruction "change only files in this folder"), `KeepChange(section: String, keep: bool)` and a countdown of 15 seconds that calls `revert` if unanswered; the guard gets a rule: while a Change is open, Write or Edit outside `staged` is denied. QML: the Keep? Yes/No bar stays visible with a countdown.

- [ ] **Step 1: Failing tests:** `begin_refuses_traversal`, `commit_replaces_and_keeps_old`, `revert_restores`, `unanswered_countdown_reverts` (a fake clock), `guard_denies_writes_outside_the_staged_folder`, `a_widget_that_fails_to_load_reverts` (the loader reports a problem for the staged copy -> revert).
- [ ] **Steps 2-5.** **Commit**; bump daemon and guard releases.

### Task 12: Notification model and toast rule: the live proof

**Files:** Modify `ActionsColumn.qml`, `main.qml`; add a check to `tools/vm/shell_check.py`; test `tests/rpm/test_shell_private_api.sh`.

**Interfaces:** the containment exposes `covered` (true when a window overlaps the three columns: from the KWin window list through `org.kde.taskmanager`), and while `!covered` the shell hides Plasma's toasts (Plasma's own notification settings `NotificationManager.Settings`, restored when covered or when the shell exits).

- [ ] **Step 1:** a live check that sends two notifications with a window covering the columns (toast visible in the screenshot) and without (no toast) fails. A static check `test_shell_private_api.sh` lists the private imports used (`org.kde.notificationmanager`, `org.kde.taskmanager`) and fails when the ISO's Plasma has no such module.
- [ ] **Steps 2-5.** If the toast cannot be hidden without a patch, say so in the commit and in `docs/ai-native-shell-spike.md` and keep toasts (Bert's rule stands as a goal; do not build a hack). **Commit.**

### Task 13: Window reading for watched apps

**Files:** Create `services/crates/nisse-daemon/src/watch.rs`; modify `inbox.rs`; test `tests/watch.rs`.

**Interfaces:** `pub trait Summarizer { fn summarize(&self, text: &str) -> Option<String>; }` (the local-model implementation calls the local model's front door as `nisse-daemon/src/backend.rs` does; the fake returns the first sentence), `pub fn poll_once(list: &WatchList, reader: &dyn WindowReader, summarizer: &dyn Summarizer, store: &mut Store, now_ms: u64)`; polling interval 30 seconds, off when the machine is too small for the local model (`Resolver::tools_state` equivalent: the model size), unless the person said yes to the cloud prompt (stored flag); the real `WindowReader` runs `nisse-screen read` style accessibility reads for one app.

- [ ] **Step 1: Failing tests:** `poll_adds_an_item_per_new_text`, `unchanged_text_adds_nothing`, `unlisted_app_is_never_read`, `small_machine_without_a_yes_never_polls`, `cloud_only_after_yes`. **Steps 2-5.** **Commit.**

### Task 14: The title-bar watch icon: spike first

**Files:** Create `docs/ai-native-titlebar-spike.md` (the result) and throwaway code under `tools/vm/spike-titlebar/`.

- [ ] **Step 1:** In the VM session, try (a) a KDecoration plugin built from the Breeze sources with one extra button, (b) re-drawing an existing optional decoration button (Keep Above or Shade) with the sparkle-magnifier icon and a KWin script that turns its action into `WatchApp`. Record which works, what it costs per Fedora update, screenshots.
- [ ] **Step 2:** Write the answer and a recommendation in the document; if (b) works, build it: the icon asset (grey and active states, in `assets/`), the KWin script in `nisse-shell`, a test that the script calls `WatchApp` for the window's desktop file; if only (a) works, file a ledger task with the cost and stop (routes 2 and 3 already deliver the feature). **Commit.**

### Task 15: Docs, ledger, ISO gates

**Files:** Create `docs/ai-native-shell.md` (how the pieces fit, the files, the checks); modify `docs/planning/TASK-LEDGER.md` (N-940 done when 1 to 14 are; sub-ledger entries N-940b to N-940h for Handheld, sync, full-window pictures, titlebar if (a)); `tests/iso/test_iso_contents.sh`; scrub entry in `docs/planning/MERGE-SCRUBS.md` when merging to main.

- [ ] **Step 1:** run every guard (`tools/ledger/check.py`, tracked files, punctuation, headline case, lowercase name, ASCII). **Step 2:** `build/build-all.sh` is NOT run (batch rule: one ISO rebuild after Bert's test notes). **Step 3: Commit.**

---

## Self-review (run 2026-12-23)

- **Spec coverage:** modes and rule (1, 2, 3), three columns (9), Actions widgets (8, 9), New Messages buttons and undo (5, 9), notifications (6, 7), watch list all three routes (10, 14), watcher and small-machine rule (13), toast rule (12), Change This (11), pinned panel (4), install choice (3), tests and ISO gates (3, 9, 15). Not covered on purpose: Handheld, sync, Android (own plans).
- **Types:** `Choice`, `Shell`, `Item`, `State`, `Store`, `WatchList`, `WindowReader`, `Summarizer` are defined once and used with the same names later.
- **Proportion:** each task names signatures and test names and no function bodies.
