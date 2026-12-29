# Teams as a normal nisse program: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A double-click on Microsoft's Teams installer, or on a `.msix` of Teams, installs the real Teams from Microsoft's own package; nisse keeps it up to date, and the menu and meeting links open it.

**Architecture:** A new crate `nisse-msix` reads a package, checks Microsoft's signature and every file, and unpacks it. `nisse-winrun` gets a `package` step in its recipes, one fixed Windows folder per
package, a small state file saying which version runs, and `--app NAME` for the menu and links. Nothing runs in the background except while Teams itself was started.

**Tech Stack:** Rust (crates `zip`, `sha2`, `ring`, `x509-parser`), curl, Python for the check in the test machine.

**Spec:** `docs/superpowers/specs/2026-12-28-nisse-teams-design.md`, parts 2 to 5 (approved by Bert, 2026-12-28).

## Global Constraints

- The package comes only from `https://go.microsoft.com/fwlink/?linkid=2196106`; https all the way (`--proto =https --proto-redir =https`).
- No file of a package is used before the whole package has passed; a package that does not pass is deleted and said in one sentence.
- Nothing is published before Bert has signed in and used it: the `HOLD` file of `nisse-wine-engine` stays, and without that engine the recipe says so instead of trying.
- Everything happens inside the program's own Windows folder, as the person, with a line in the audit log for each install, update and going back.
- ASCII only; "nisse" lowercase; sentences punctuated; labels in headline case ("Microsoft Teams").
- License header `SPDX-License-Identifier: GPL-2.0-or-later` on every new file.

## Review Focus

- **A package cut off or changed on the way** (a hotel's sign-in page saved as the package, a full disk): nothing of it is used, and the Teams that is there goes on working. Task 1, Task 3.
- **The same installer double-clicked twice, or once as `.exe` and once as `.msix`**: one Teams, which then just opens. Task 2.
- **A meeting link while Teams runs, or before it was ever installed**: it goes to the running one; without Teams nisse has no handler and the browser says so itself. Task 4.
- **An update that does not start**: the next start is the version before, and the bad one is not fetched again. Task 3.
- **No internet**: Teams starts as it is; the look for updates fails silently and is tried again the next day. Task 3.

---

### Task 1: `nisse-msix`, a package that proves where it comes from

**Files:**
- Create: `services/crates/nisse-msix/Cargo.toml`, `src/lib.rs`, `src/signature.rs`, `src/blockmap.rs`, `src/microsoft-root-2011.der`
- Test: `services/crates/nisse-msix/tests/package.rs`, `tests/common/mod.rs` (makes signed packages with the `openssl` command and a root of its own)

**Interfaces:**
- Produces:
  - `pub struct Identity { pub name: String, pub version: [u16; 4], pub publisher: String, pub arch: String }`
  - `Identity::folder(&self) -> String` (`MSTeams_26334.1708.5530.6563_x64__8wekyb3d8bbwe`)
  - `pub enum MsixError { NotAPackage, Signature(String), Changed(String), Io(io::Error) }` with `Display` in plain sentences
  - `Package::open(path: &Path) -> Result<Package, MsixError>` and `Package::open_with_root(path: &Path, root_der: &[u8]) -> Result<Package, MsixError>`: every check but the files' own blocks
  - `Package::identity(&self) -> &Identity`, `Package::protocols(&self) -> &[String]`
  - `Package::unpack(&mut self, into: &Path) -> Result<PathBuf, MsixError>`: writes to `into/<folder>.partial`, checks each block while it writes, renames to `into/<folder>`, gives that back
  - `pub fn peek(path: &Path) -> Option<Identity>`: who a package says it is, unchecked, to choose a recipe

What the signature part checks, in this order (Microsoft's MIT-licensed `msix-packaging` does the same): `AppxSignature.p7x` starts with `PKCX`; the rest is a PKCS#7 `signedData` whose content is
`1.3.6.1.4.1.311.2.1.4`; the signed attributes hold the SHA-256 of that content and are signed by the leaf certificate (RSA, SHA-256); the leaf has the extended use "code signing" and leads over the
certificates inside to the root given; the content's digest starts with `APPX` and names `AXBM` and `AXCT`, the SHA-256 of `AppxBlockMap.xml` and `[Content_Types].xml` unpacked (`AXCI`, when it is
there, that of `AppxMetadata/CodeIntegrity.cat`); the leaf's subject is the `Publisher` of the manifest's `Identity`. A certificate that has run out since is no fault: the package was signed before.

The last part of the folder name is the publisher id: the first 8 bytes of the SHA-256 of `Publisher` in UTF-16LE, in 13 groups of 5 bits (a zero bit appended), in the letters
`0123456789abcdefghjkmnpqrstvwxyz`.

- [ ] **Step 1: Write the failing tests** in `tests/package.rs`, each on a package made by `common::package(dir, &Change)`:
  - `the_publisher_id_is_windows_own`: Microsoft's publisher line gives `8wekyb3d8bbwe`
  - `a_signed_package_is_unpacked_whole`: files, folders, a name with `%20`, an empty file, a file over 64 KB and one stored without compression are there with the right bytes; no `.partial` is left
  - `a_changed_file_is_refused` (one byte in a file's data): `unpack` is `Changed`, and neither the folder nor `.partial` is there
  - `a_file_the_block_list_does_not_name_is_refused`, `a_file_that_is_missing_is_refused`: `Changed`
  - `a_changed_block_list_is_refused`, `another_root_is_refused`, `another_publisher_in_the_manifest_is_refused`, `a_leaf_that_may_not_sign_code_is_refused`, `no_signature_is_refused`: `Signature`
  - `a_page_saved_as_a_package_is_none`: a text file is `NotAPackage`
  - `a_name_that_leaves_the_folder_is_refused`: an entry `../x` is `Changed`, and `x` is not there
  - `the_real_teams_passes` (only when `NISSE_TEAMS_MSIX` names a file): `open` passes with the root shipped, `identity().name == "MSTeams"`
- [ ] **Step 2: Run** `cargo test -p nisse-msix` -- Expected: FAIL, the crate has no `Package`
- [ ] **Step 3: Implement** the interfaces above. `microsoft-root-2011.der` is "Microsoft Root Certificate Authority 2011" from Microsoft's own address; its SHA-256 is
  `847df6a78497943f27fc72eb93f9a637320a02b561d0a91b09e87a7807ed7c61`, which a test compares.
- [ ] **Step 4: Run** `cargo test -p nisse-msix`, and once with `NISSE_TEAMS_MSIX=.../MSTeams-x64.msix` -- Expected: PASS
- [ ] **Step 5: Commit** `git commit -m "nisse-msix: a Windows package that proves where it comes from"`

### Task 2: Installing from a double-click

**Files:**
- Create: `services/crates/nisse-winrun/src/package.rs`
- Modify: `services/crates/nisse-winrun/src/recipe.rs`, `src/lib.rs` (`Kind`, `run`), `packaging/rpm/nisse-winrun/windows-recipes.toml`, `nisse-win-run.desktop`, `kde-mimeapps.list`, `nisse-winrun.spec`
- Test: `services/crates/nisse-winrun/tests/package.rs`

**Interfaces:**
- Consumes: everything of Task 1.
- Produces:
  - in a recipe: `package = { name = "MSTeams", url = "https://go.microsoft.com/fwlink/?linkid=2196106", program = "ms-teams.exe" }`; `Recipes::for_package(&self, name: &str) -> Option<&Recipe>`
  - `Kind::Msix` for the ending `.msix`
  - `pub struct Installed { pub current: String, pub previous: Option<String>, pub proven: bool, pub failures: u32, pub refused: Vec<String>, pub asked_at: u64, pub changed: String }` in `<Windows folder>/nisse-package.json`; `Installed::load(dir: &Path) -> Option<Installed>`, `save(&self, dir: &Path) -> io::Result<()>`
  - `Launcher::app_path(&self, name: &str) -> PathBuf`: `<store root>/packages/<name>`, the path the store's folder and record are named after, whatever was double-clicked
  - `Launcher::install_package(&self, r: &Recipe, file: Option<&Path>) -> Result<PathBuf, LaunchError>`: the Windows folder; `file` is a `.msix` the person has, otherwise the package is fetched
- The recipe's other parts (WebView2, registry) are made by `follow_recipe` before the package is unpacked.
- A failure is said as "Teams could not be installed: ..." with the sentence of `MsixError`, or "Teams could not be downloaded. Is this computer online?".

- [ ] **Step 1: Write the failing tests** in `tests/package.rs` (stand-ins for Wine and curl as in `tests/recipe.rs`, packages from Task 1's helper):
  - `the_small_installer_brings_the_package`: curl was asked for the recipe's address with `--proto =https` and `--proto-redir =https`; `drive_c/Program Files/WindowsApps/<folder>/ms-teams.exe` is there; Wine was called with it and never with `MSTeamsSetup.exe`
  - `a_package_the_person_has_needs_no_internet`: curl was not called for the package
  - `the_same_program_twice_is_one_folder`: first the `.exe`, then the `.msix`: one entry in `Store::programs()`, and the second call only starts it
  - `a_package_that_does_not_pass_leaves_nothing`: a page instead of a package: the error names Teams, there is no `WindowsApps/*`, and no download is left
  - `a_package_without_a_recipe_is_refused`: "nisse can only install packages it knows, and this is not one of them."
  - `without_nisses_own_wine_it_says_so`: `CannotWork` with "Teams needs a newer nisse."; nothing was fetched
  - `the_status_counts_what_arrives`: `windows.status` read `installing N` during the download
- [ ] **Step 2: Run** `cargo test -p nisse-winrun --test package` -- Expected: FAIL to compile (`Kind::Msix`)
- [ ] **Step 3: Implement.** The download goes to `<Windows folder>/drive_c/nisse-package/`, so the progress of `with_progress` counts it. MIME type of a package: `application/msix` is what
  shared-mime-info gives `.msix` (asked in the build machine).
- [ ] **Step 4: Run** `cargo test -p nisse-winrun` -- Expected: PASS, all files
- [ ] **Step 5: Commit** `git commit -m "Windows programs: Teams installs from a double-click, from Microsoft's own package"`

### Task 3: Starting it, and newer versions

**Files:**
- Modify: `services/crates/nisse-winrun/src/package.rs`, `src/main.rs`
- Test: `services/crates/nisse-winrun/tests/package.rs`

**Interfaces:**
- Consumes: `Installed`, `Launcher::install_package`, `Launcher::app_path`.
- Produces:
  - `Launcher::run_app(&self, name: &str, args: &[OsString]) -> Result<Outcome, LaunchError>`: starts `current` with nisse's Wine, waits for its end
  - `Launcher::update_app(&self, name: &str) -> Result<bool, LaunchError>`: true when a newer version was unpacked for the next start
  - command line: `nisse-win-run --app NAME [ARG]`
- A version is **proven** once a run of it has lasted 60 seconds. (Not when it ended without an error: a second start hands its link to the Teams that runs and ends at once, and that one can be the
  old version.) When an unproven one ends with an error within 60 seconds twice in a row, `current` goes back to `previous`, the version is put on `refused`, and that start goes on with the one before.
  The folder of `previous` is deleted once `current` is proven. Only the start that holds the lock file of the Windows folder judges and updates; one beside it only hands over.
- `run_app` calls `update_app` in a thread 60 seconds after the start when `asked_at` is a day old or more. It asks with `curl --head` first and fetches only when `Last-Modified` changed since; the
  version in the package decides (greater than `current`, not on `refused`).

- [ ] **Step 1: Write the failing tests:**
  - `it_starts_the_current_version_with_the_link`: Wine got the program and `msteams:/l/meetup-join/x` as one argument
  - `a_newer_version_waits_for_the_next_start`: `update_app` is true, `current` is new, `previous` is the old one, both folders are there; an older or the same package gives false and leaves no folder
  - `the_old_version_goes_when_the_new_one_has_run`, `a_version_that_does_not_start_is_taken_back` (and `update_app` with the same package gives false afterwards)
  - `it_asks_once_a_day`: the second start within a day does not call curl; the next day it does
  - `no_internet_changes_nothing`: curl fails: `Ok(false)`, the state file is as it was but for `asked_at`
  - `each_change_is_in_the_audit_log`: `installed`, `updated`, `went back`
- [ ] **Step 2: Run** `cargo test -p nisse-winrun --test package` -- Expected: FAIL to compile (`run_app`)
- [ ] **Step 3: Implement**
- [ ] **Step 4: Run** `cargo test -p nisse-winrun` -- Expected: PASS
- [ ] **Step 5: Commit** `git commit -m "Windows programs: Teams looks for a newer version once a day, and goes back when it does not start"`

### Task 4: The menu entry and the links

**Files:**
- Modify: `services/crates/nisse-winrun/src/menu.rs`, `src/package.rs`
- Test: `services/crates/nisse-winrun/tests/menu.rs`

**Interfaces:**
- Produces: `menu::write_app_entry(apps: &Path, icons: &Path, r: &Recipe, folder: &Path) -> io::Result<PathBuf>`; in the recipe `menu = { name = "Microsoft Teams", icon = "Images/...png", links = ["msteams"] }` (the icon is chosen from the package's own pictures, the largest square one)
- The entry is `nisse-app-MSTeams.desktop`: `Exec=/usr/bin/nisse-win-run --app MSTeams %u`, `MimeType=x-scheme-handler/msteams;`, `StartupWMClass=ms-teams.exe`, `Categories=Network;InstantMessaging;`

- [ ] **Step 1: Write the failing tests:** `an_installed_package_has_one_entry` (the lines above, the icon copied, `desktop-file-validate` content rules kept), `installing_again_keeps_one_entry`, `only_the_links_of_the_recipe_are_taken` (no `tel`, `sip`, `callto`)
- [ ] **Step 2: Run** `cargo test -p nisse-winrun --test menu` -- Expected: FAIL to compile
- [ ] **Step 3: Implement**; `install_package` writes the entry at the end
- [ ] **Step 4: Run** `cargo test -p nisse-winrun` -- Expected: PASS
- [ ] **Step 5: Commit** `git commit -m "Windows programs: Teams is in the menu and opens meeting links"`

### Task 5: The whole of it in the test machine

**Files:**
- Create: `tools/vm/teams_check.py`, `tools/vm/tests/test_teams_check.py`
- Modify: `packaging/rpm/nisse-winrun/nisse-winrun.spec` (Release, changelog), `docs/windows-compat.md`, `docs/planning/TASK-LEDGER.md`

**Interfaces:**
- Consumes: `office_check.Run` (guest, pictures, windows), the packages of Tasks 1 to 4 and `nisse-wine-engine` 11.23-3.
- Produces: `teams_check.py --install-dir D --work W --rpms R [--minutes 10] [--from install|open]`, exit 1 with one line per problem; `judge(facts) -> list[str]`

- [ ] **Step 1: Write the failing tests** for `judge`: one fact missing gives one problem each: `installed`, `window`, `sign_in_page`, `larger`, `minutes_open`, `in_panel_after_close`, `opened_again_from_the_menu`, `link_opened_it`; all there gives none
- [ ] **Step 2: Run** `python -m pytest tools/vm/tests/test_teams_check.py` -- Expected: FAIL, no module
- [ ] **Step 3: Implement**: a double-click on `MSTeamsSetup.exe` in Dolphin's place is `nisse-win-run FILE` as `office_check` does it; nothing is typed into the sign-in page
- [ ] **Step 4: Run** it three times from nothing in the build host's test machine and LOOK at the pictures -- Expected: PASS three times. Then `office_check.py` once with the same packages -- Expected: PASS
- [ ] **Step 5: Run** every test in `tests/repo` and `tests/rpm/test_nisse_winrun.sh`, update the ledger entry N-927m, commit and push
