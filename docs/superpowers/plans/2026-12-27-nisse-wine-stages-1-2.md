# nisse's Own Wine, Stages 1 and 2: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** classic Outlook installs from a double-click and stays usable with a local mailbox, on a Wine nisse builds itself from reviewed patches.

**Architecture:** a package `nisse-wine-engine` puts Wine with nisse's patches in `/opt/nisse/wine`, beside Fedora's. `nisse-win-run` gets it as a third runner, gives each engine its own
copy of a program's Windows folder, and applies recipes. `tools/vm/office_check.py` proves the result in a throwaway machine and drives stage 2, one failure at a time.

**Tech Stack:** Wine 11.23 and Wine-Staging 11.23 (what Fedora 44 ships in its updates), RPM and mock, Rust (`nisse-winrun`, `nisse-prefix`), Python for the tools, QEMU.

**Spec:** `docs/superpowers/specs/2026-12-27-nisse-wine-design.md`

## Global Constraints

- Only reviewed patches. A patch goes in only when a tested program fails without it, and every line is read first.
- Never look inside Microsoft's files. Allowed: public documentation, public headers under a free license, Wine's own tests, and watching what a program asks Wine for. A patch that mentions
  offsets or instructions of Microsoft's files is left out and its effect written again from the failure.
- nisse never stands in for a license check. Wine may answer "unlicensed" where Windows would.
- No sign-in token in a shared temporary folder. No account is ever used in the test machine.
- Nothing of this goes to the daily channel or an image before Bert has signed in and used Outlook (stage 3). `nisse-wine` does not require the engine until then.
- Repo rules: ASCII only, sentences punctuated, SPDX headers, a failing test first, a Release bump with a changelog entry for each changed package.
- Builds go to the second computer through `tools/build/runner.sh`; one test machine at a time.

## Review Focus

1. A program that worked under Fedora's Wine before the engine was installed: it keeps its engine and its folder.
2. A computer without btrfs: a copy per engine costs 1.5 GB, so the cap of three folders must count them and the notice must still be true.
3. The person renames `OfficeSetup.exe` or downloads it twice (`OfficeSetup (1).exe`): the recipe still applies.
4. A menu entry made by a program in a folder that is gone: it says so in one sentence and does not make an empty new folder.
5. The installer is closed halfway, or the network drops: a second double-click goes on in the same folder.

---

### Task 1: The record of every patch

**Files:**
- Create: `tools/wine/patches.py`, `packaging/rpm/nisse-wine-engine/patches/SOURCES.toml`
- Test: `tools/wine/tests/test_patches.py`, `tests/repo/test_wine_patches.sh`

**Interfaces:**
- Produces: `python tools/wine/patches.py check [DIR]` (exit 1 and one line per problem), `python tools/wine/patches.py list ENGINE [DIR]` (file names in order for `wine` or `proton`).
- `SOURCES.toml`: one `[[patch]]` per file with `file`, `origin` (`nisse`, or `PROJECT COMMIT PATH`), `author`, `license`, `why`, `needed_by`, `test`, `engines` (list), `reviewed` (date).

- [x] **Step 1: Write the failing tests** in `test_patches.py`, against folders made in `tmp_path`:

```python
def test_a_patch_without_an_entry_is_a_problem(): assert problems(folder(patches=["0001-a.patch"], entries=[])) == ["0001-a.patch has no entry in SOURCES.toml"]
def test_an_entry_without_its_patch_is_a_problem(): ...  # "0001-a.patch is in SOURCES.toml and not in the folder"
def test_every_field_is_needed(): ...                    # "0001-a.patch: license is missing"
def test_a_license_wine_can_take(): ...                  # only LGPL-2.1-or-later, MIT, BSD-2-Clause, BSD-3-Clause, Zlib; else "...: GPL-2.0 cannot go into Wine"
def test_words_that_show_a_look_inside_a_microsoft_file(): ...  # "RVA 0x", "disassembl", "first instruction", ".pdb" in a patch: "...: line N reads like a look inside a Microsoft file"
def test_list_gives_the_engine_its_patches_in_order(): ...
def test_the_folder_as_it_is_has_no_problems(): assert problems(REPO_FOLDER) == []
```

- [x] **Step 2:** `python -m pytest tools/wine/tests -q`. Expected: fails, no module `patches`.
- [x] **Step 3: Implement** `problems(folder: Path) -> list[str]`, `listed(folder: Path, engine: str) -> list[str]` and the command line in `tools/wine/patches.py` (`tomllib`).
- [x] **Step 4:** the same command. Expected: 11 passed. `tests/repo/test_wine_patches.sh` runs `patches.py check`; expected PASS.
- [x] **Step 5: Commit** "Every Wine patch has a record, and a check for it (N-927k)".

### Task 2: The engine package

**Files:**
- Create: `packaging/rpm/nisse-wine-engine/nisse-wine-engine.spec`, `fetch-sources.sh`, `sources.sha256`, `nisse-wine-engine.rpmlintrc`
- Test: `tests/rpm/test_nisse_wine_engine.sh`

**Interfaces:**
- Consumes: `patches.py list wine`.
- Produces: `/opt/nisse/wine/bin/{wine,wineserver,wineboot}`, version `11.23`.

- [x] **Step 1: Write the failing test.** Contents: the three programs; `lib/wine/{x86_64-windows,i386-windows,x86_64-unix}/ntdll.*`; the license text; nothing outside `/opt/nisse/wine` and
  `/usr/share/licenses`; provides no library to the system (`rpm -qp --provides` has no `.so`). With `--live`: installed beside Fedora's Wine, `/usr/bin/wine --version` is unchanged,
  `/opt/nisse/wine/bin/wine cmd /c echo works` prints `works`, a 32-bit program runs, and Wine Mono is found.
- [x] **Step 2:** `runner.sh run -- bash tests/rpm/test_nisse_wine_engine.sh`. Expected: "a package is not built".
- [x] **Step 3: Write the package.** `fetch-sources.sh` follows `packaging/rpm/umu-launcher/fetch-sources.sh` with the Wine and Staging 11.23 archives and pinned sha256 sums; the Wine archive's
  signature is checked once by hand and the result noted in the file. `%prep`: unpack, Staging's `patchinstall.py --all`, then every patch of `patches.py list wine` with `patch -p1`, stopping at
  the first that does not apply. `%build`: out of tree, `--prefix=/opt/nisse/wine --enable-archs=i386,x86_64 --disable-tests`. `AutoReqProv: no` with the runtime libraries of Fedora's
  `wine-core` written out (`rpm -q --requires wine-core`). Links from `/opt/nisse/wine/share/wine/{mono,gecko}` to Fedora's, after checking that this Wine wants the versions Fedora ships.
- [x] **Step 4:** `runner.sh run -- bash -c 'tools/rpm/mock-build.sh nisse-wine-engine && bash tests/rpm/test_nisse_wine_engine.sh'`, then `--live` in the test machine. Expected: PASS both.
- [x] **Step 5: Commit** "nisse's own Wine as a package beside Fedora's (N-927k)".

### Task 3: The launcher knows the engine

**Files:**
- Modify: `services/crates/nisse-winrun/src/lib.rs`, `services/crates/nisse-prefix/src/lib.rs`
- Test: `services/crates/nisse-winrun/tests/launch.rs`, `services/crates/nisse-prefix/tests/`

**Interfaces:**
- Produces: `Runner::NisseWine` (name `"nisse-wine"`); `Launcher::with_engine(PathBuf)` (default `/opt/nisse/wine` when `bin/wine` is there);
  `choose(runs: &[Run], here: &[Runner]) -> Runner` in place of the `proton: bool` argument;
  `Store::prefix_for_engine(&self, exe: &Path, engine: &str) -> Result<Prefix, PrefixError>`; `Record.engine_dirs: BTreeMap<String, String>`.

- [x] **Step 1: Write the failing tests:**
  - with nothing to go on, the engine is chosen when it is installed, else Fedora's Wine;
  - a program whose record says Fedora's Wine worked stays with it, in the folder it has (Review Focus 1);
  - the order of tries for a program that never worked is engine, Proton, Fedora's Wine, each once;
  - a second engine gets a copy of the first one's folder, and a file it changes there is unchanged in the first;
  - without reflinks the copies count toward the cap, and the notice names the number (Review Focus 2);
  - a record from before this change still loads;
  - `plan(Runner::NisseWine, ...)` runs `/opt/nisse/wine/bin/wine` with `WINESERVER=/opt/nisse/wine/bin/wineserver`, and the template is made by the same engine.
- [x] **Step 2:** `runner.sh run -- bash -c 'cd services && cargo test -p nisse-winrun -p nisse-prefix'`. Expected: does not compile, no `NisseWine`.
- [x] **Step 3: Implement.** Folders are `prefixes/ID` for the first engine and `prefixes/ID@ENGINE` for a later one; templates are `template` (Fedora's Wine) and `template@nisse-wine`.
- [x] **Step 4:** the same command. Expected: all pass, the 44 launcher tests of today included.
- [x] **Step 5: Commit** "nisse-win-run starts programs with nisse's own Wine, and every engine has its own copy of the folder (N-927k)".

### Task 4: Menu entries start through nisse

**Files:**
- Create: `services/crates/nisse-winrun/src/menu.rs`
- Modify: `services/crates/nisse-winrun/src/{lib,main}.rs`
- Test: `services/crates/nisse-winrun/tests/menu.rs`

**Interfaces:**
- Produces: `nisse-win-run --in ID LNK [FILE...]`; `menu::adopt(apps: &Path, prefixes: &Path) -> io::Result<Vec<PathBuf>>` (the entries it changed), called after every run.

- [x] **Step 1: Write the failing tests** with a desktop file as Wine writes it (`Exec=env WINEPREFIX="/home/x/.../prefixes/ID" wine C:\\\\...\\\\Outlook.lnk`; take a real one from the test
  machine first and use it as the fixture): it becomes `Exec=/usr/bin/nisse-win-run --in ID "..."`; one of another folder is left alone; a second run changes nothing; `--in` with a folder that
  is gone says "This program's Windows folder is gone. Install the program again." and makes nothing (Review Focus 4).
- [x] **Step 2:** run them. Expected: fail, no module `menu`.
- [x] **Step 3: Implement.** `--in` uses the runner of that folder's record and notes the run there.
- [x] **Step 4:** run them. Expected: pass. **Step 5: Commit** "Programs in the menu start with their own engine and folder (N-927k)".

### Task 5: Recipes, and Office's

**Files:**
- Create: `packaging/rpm/nisse-winrun/windows-recipes.toml`, `services/crates/nisse-winrun/src/recipe.rs`
- Modify: `services/crates/nisse-winrun/src/lib.rs`, `packaging/rpm/nisse-winrun/nisse-winrun.spec`
- Test: `services/crates/nisse-winrun/tests/recipe.rs`, `tests/rpm/test_nisse_winrun.sh`

**Interfaces:**
- Produces: `[[recipe]]` with `id`, `title`, `product` and `file` (the version resource's product name and original file name), `overrides` (library names set to `native,builtin`), `registry`
  (`key`, `name`, `type`, `data`), `install` (`url`, `args`), `long` (the panel shows the progress). `Recipes::load(&Path)`, `find(&self, exe: &Path) -> Option<&Recipe>`, `apply(&self, ...)`: once per folder, before the
  first start, with a line in the audit log.

- [x] **Step 1: Find what identifies the installer:** read the version resource's product and original file name of `OfficeSetup.exe`, and check that the same text is not in the installers of
  Teams, the new Outlook, WebView2 and two unrelated programs. Write it in the file as a comment.
- [x] **Step 2: Write the failing tests:** a stand-in program with that text gets the recipe under any name (Review Focus 3); one without it does not; it is applied once; a damaged list is empty;
  only known fields are taken; the shipped list parses.
- [x] **Step 3: Implement**, with Office's recipe: `riched20`, `msvcp140*`, `vcruntime140*`, `concrt140`, `vccorlib140`; `IsWebView2ForOneAuthEnabled` and `DisableBrokerForOneAuth` for Outlook, Word,
  Excel and PowerPoint; `needs = ["webview2"]` (Microsoft's own installer, downloaded from Microsoft, run silently in the folder).
- [x] **Step 4:** the panel's status line shows `says` while it runs, with how much has arrived when the folder grows. Test in `nisse-daemon` and the panel's sentence test.
- [ ] **Step 5:** separate which library setting Outlook really needs: in the kept test machine, one at a time. Keep only those. **Step 6: Commit** "Office gets the settings it needs by itself (N-927k)".

### Task 6: The Outlook test

**Files:**
- Create: `tools/vm/office_check.py`
- Test: `tools/vm/tests/test_office_check.py`

**Interfaces:**
- Consumes: `livevm.Vm`, `screen_check.Guest`, `install_disk.py --wizard`, `nisse-win-run`.
- Produces: `python tools/vm/office_check.py --install-dir DIR --work W --rpms FOLDER [--keep] [--from install|open]`; exit 0 only for a full pass; `judge(facts: dict) -> list[str]`.

- [x] **Step 1: Write the failing tests for `judge`:** each of these alone is a problem with its own sentence: the installer ended with an error; the registry has under 10,000 keys of Office's; no menu
  entry; Outlook ended before ten minutes; "Unhandled" in the log; no window named Outlook; the message was not in Drafts after a restart. All good: `[]`.
- [x] **Step 2: Implement** the run: double-click `OfficeSetup.exe` in the session, poll in short calls (a long one blocks the console), open Outlook with `/PIM check`, press New Email with real
  clicks, type, save, close, open again. A picture every 30 seconds, kept in W. `--from open` starts at a kept machine with Office installed.
- [x] **Step 3:** run it with the engine and no patches. Expected: it FAILS at the installer with error 30175, as in the experiment. Write that in `docs/windows-compat.md`: the starting line.
- [x] **Step 4: Commit** "A test that installs Office and uses Outlook (N-927k)". Tick N-927k.

### Task 7: Outlook, one failure at a time (stage 2)

Repeat this loop until `office_check.py` passes:

- [ ] Run the check and read its FIRST failure. Say what Wine was asked and what it answered (`WINEDEBUG=+seh,+reg,+relay` for one library only).
- [ ] Look for an existing fix: Wine's newer versions first (then take that commit), `wine-altars`, `o365-wine`. Read all of it. Apply the rules of the design. Measure Windows either way: twice the
  other projects had guessed an answer that Windows does not give.
- [ ] Write a small test that shows the fault without Office: a program of our own, or a case in Wine's own tests. It must fail before and pass after.
- [ ] Add the patch with its record. Rebuild only that library in the experiment's tree to try it; then the package.
- [ ] Run the check again. Commit each patch by itself.

What is known already, in the order it was met. Each still goes through the loop:

| Failure | Where | Note |
|---|---|---|
| Error 30175: Office's XML is refused | `msxml3` | `wine-altars` has this in several patches; take the part about undeclared name prefixes |
| Crash in `SLInstallLicense` | `sppc` | must answer "unlicensed"; read `wine-altars` 0014, 0017 and 0033 with the license rule in hand |
| Every registry file "damaged" | `ntdll`, `RtlValidRelativeSecurityDescriptor` | answers the opposite of the truth |
| Crash in a Visual C++ function | `ucrtbase`, `__C_specific_handler_noexcept` | no patch: Office brings its own copy, and the recipe of task 5 uses it. `wine-altars` 0034 describes the inside of Microsoft's library, and the session that wrote this plan has read it, so it does not write a replacement either |
| Crash when two threads check a certificate | `crypt32/chain.c` | `o365-wine` 0007, the `chain.c` part (MIT), read and tried |
| Office's registry stays empty | `RegRestoreKeyW`, `NtRestoreKey` | FIRST prove with a trace that the installer calls it. Then write it: read a registry file by its public format and make its keys |
| Crash in the main window | `dcomp`: `CompositionPath`, `CreateRoundedRectangleGeometry` | likely, not proven; may need more of that library than one function |

**Where this stands (2026-12-28).** Patches 0001 to 0015 are in. On a computer with a real graphics card (the HTPC, on an invisible screen) Office installed from nothing in 20 minutes with
exit code 0, and Outlook opened with all of its text. Bert allowed pressing Accept in test installations (2026-12-28). In the test machine
(no graphics card) Outlook opens its main window, but its text and icons are missing. None of the rows above was needed as it was expected; each fault was found by a trace and measured on
Windows first (`packaging/rpm/nisse-wine-engine/probes/`: the program, and what Windows 11 answers in `*.windows`).

**`office_check.py` passed three times from nothing on 2026-12-28** with the package 11.23-2 (fifteen patches): double-click, Office installed, Outlook in the menu, eleven minutes open, a folder
opened, closed, opened again without a question. Next is stage 3: Bert signs in. Not seen yet: anything after the password, a message written, DXVK put in place by `nisse-winrun` on a nisse with a card.

Decided by Bert, 2026-12-28: both ways for the graphics, DXVK first. Tests with a real card may run on the HTPC while nobody uses it, Outlook included, with an empty mailbox and no account.

- DXVK: `nisse-winrun` puts the DXVK of Proton-GE into the folder where `vulkaninfo` shows a real card (`graphics.rs`), and Wine's own Direct3D back where there is none. Not yet seen on a
  whole nisse with a card.
- Second, and it can wait until Bert has used Outlook: shared surfaces in Wine's own Direct3D for computers without a card (`IDXGIResource::GetSharedHandle` is a stub there; `wine-altars` 0018
  and 0167 have it). Office's own setting "disable hardware graphics acceleration" makes it worse.

Still open, in the order it was met:

- Office's service ends itself right after the folder has started, because Wine's `SamSs` and `RpcSs` cannot be started while the other services are still starting (`RpcServerRegisterAuthInfo`
  0x6d3). It comes up again when a program asks for it.
- `office_check.py` runs in the test machine, which has no card: it can judge the windows, not the text.
- After Outlook was ended from outside it asks about safe mode at the next start.
- A new class of Windows Runtime is known to a folder only after its update (`wineboot -u`), which Wine does by itself when the engine's `wine.inf` is newer. Check that with the package.
- Solved 2026-12-28, Outlook ended by itself a few seconds after its main window was there, on the HTPC every time and in the test machine never: `_wcsicmp` asked `LCMapStringW` for every
  character, that looks in the registry for a language that is new to it ("en"), and Office compares names with `_wcsicmp` whenever the registry is asked. The two called each other until the stack
  was full. It depends on which thread asks first, so it could have come on any computer. Windows takes the first 256 characters from a table, measured from outside (0014, `probes/casehook.c`).
  Two guesses before that were wrong: the language of the desktop, and that Windows does not open the registry there (it does).
- Seen 2026-12-28 on the HTPC: File, Office Account, Sign In opens Microsoft's sign-in page (OneAuth in WebView2) with all of its text. Nothing was typed into it. Before 0015 it ended with
  "The file USER32.dll is incompatible". What comes after the password is not known.
- Outlook without a license opens, shows its folders, closes and opens again, but refuses to make a message ("The operation failed", and its red bar says why). So `office_check.py` no longer asks
  for a message in Drafts; writing, sending and receiving belong to Bert's sign-in test.
- Solved 2026-12-28, no Windows program got into nisse's menu: a message that arrived while Wine's `winemenubuilder` waited was taken for a failure (0012), and Office's service, which makes the
  shortcuts, was not told that there is a desktop (0013). `nisse-winrun` needs nothing for it.
- Seen, not needed by a program yet: `RetailInfo` (a finished library for it is in the workshop, `later/`), `= -1` in an XPath query, the four lists of `StagePackageOptions`.

Learned on the way: Office's installer notes `%ProgramFiles%` as its path, and later fails with 30029, when it is started before `wineboot -u` is really finished. nisse waits for that
(`wineserver -w` in `nisse-prefix`); a script of one's own has to do so too.

**Stop and tell Bert when** a failure cannot be traced after a day of work on it, when its fix would be a project by itself, or when the only way on is a patch the rules leave out.

- [ ] When the check passes three times in a row: update `docs/windows-compat.md`, and ask Bert for the sign-in test (stage 3).

## Self-review

- Spec coverage: parts 1 to 3 are tasks 1 and 2, part 5 is tasks 3 to 5, part 6 is task 6, stage 2 is task 7. Part 4 (Proton) and stages 3 to 5 are outside this plan and in the ledger.
- Not proven, and checked in the task that needs it: that Staging and Wine 11.23 build in mock (task 2), that Fedora's Mono fits this Wine (task 2), what a menu entry looks like (task 4), what
  identifies the installer (task 5), which library setting Outlook needs (task 5), that the installer uses `RegRestoreKeyW` (task 7).
