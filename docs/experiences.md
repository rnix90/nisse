# Two experiences: Windows-like and Unix-like (N-924 design, 2026-12-22)

Decided with Bert, one question at a time. The facts come from the Fedora 44 package lists and headers read in the build VM on 2026-12-22 (no
paid tools). Nothing was run on a desktop: the build VM has no display, so everything marked UNVERIFIED must be seen in a real Plasma session
(N-925) before it is built on.

## The decisions

1. **What "feels like Windows" covers in the first pass:** drive letters and This PC in the file manager and in every file dialog; the Win key; the
   standard folders; an Installed Programs list with Uninstall; and Windows-style paths in titles and bars. NOT in the first pass: a taskbar and
   Start layout (Bert replaced it with paths) and Control Panel wording (later).
2. **A drive letter is a view only.** C: is the system disk, then one letter per disk in order, remembered across restarts. The real mount points
   and the btrfs layout do not change. `/etc` and `/usr` are hidden in this view.
3. **Chosen in the installer, changeable in Settings, kept per user:** two people on one computer can differ.
4. **Names:** "Windows-like Experience" and "Unix-like Experience" (the word Linux is dropped).
5. **The AI always knows the real paths and says which it means** in the Windows-like one ("C:\Users\you\Documents, which is
   /home/you/Documents").

What nisse is today is the Unix-like experience: it must stay exactly what it is (N-925 proves it with today's goldens).

## What KDE offers for each item

| Item | What is there (how it was checked) | What is new | Cost |
|---|---|---|---|
| Drive letters and This PC | Dolphin's Places panel lists drives under Devices. `KFilePlacesModel` (`kfileplacesmodel.h`, read) has `addPlace(text, url, icon)` and `editPlace(index, text, url, icon)`, so a place can carry any name and point at a mount point. Fedora 44's `kio-extras` has NO `computer:` worker (its worker plugins were listed: activities, afc, archive, filter, fish, filenamesearch, man, mtp, nfs, recentlyused, sftp, smb, thumbnail), so there is no This PC page out of the box. | A small nisse service that writes the places list of the person (`Local Disk (C:)`, `Local Disk (D:)`, a This PC entry that opens a folder of links to every drive) and keeps each disk's letter in a file of its own. Whether the file dialog uses the same places list as Dolphin: UNVERIFIED (it should: both use `KFilePlacesModel`). | medium; a service plus a udev or Solid trigger |
| Hiding `/etc` and `/usr` in this view | A place can be hidden in `KFilePlacesModel`; a folder cannot be hidden by Dolphin's places. | The This PC folder of links shows only drives and the person's folders; the real tree is still one click away through the Root entry, which Dolphin offers anyway. The "hidden" promise therefore means "not shown in This PC", not "cannot be reached". | small |
| The Win key | The Meta key opens Plasma's application launcher by default (UNVERIFIED on the installed image). | nothing, only a check | tiny |
| Standard folders | `xdg-user-dirs` makes Desktop, Documents, Downloads, Music, Pictures, Videos at first login (UNVERIFIED on the installed image). | nothing, only a check | tiny |
| Installed Programs with Uninstall | Discover (`plasma-discover`) is in Fedora; its launcher entries include `--mode update`. An installed list (`--mode installed`) is UNVERIFIED. | a launcher named Installed Programs that opens Discover on that page, or a small page of ours that lists what nisse's `nisse-extras` and dnf installed (needed because Discover only shows what AppStream knows). | small to medium |
| Windows-style paths in titles and bars | Dolphin has two settings (`ShowFullPath` for the location bar and `ShowFullPathInTitlebar`, from its `kcfg`), but they only show the real Unix path. No setting changes how a path is written. The file dialog is `KFileWidget` in `kf6-kio`. | A translation of `/home/you/Documents` to `C:\Users\you\Documents` in two places that draw paths: Dolphin and the dialog. See the question below: this is the expensive item. | large (a patched Dolphin and a patched kio, rebuilt for every Fedora update) |
| Per-user choice | A choice in the installer and in Settings is a `nisse-choices` entry (N-514, N-515): it already has a manifest, a Settings page and a first-boot page. | one entry, and a service that applies the files above for the person's choice at login. | small |
| The AI's side | The AI's tools take real paths. | A line in the system prompt per experience, and a translator the panel uses when it says a path. | small |

## The expensive item, and the question for Bert

Paths in titles and bars have no setting in KDE. Three ways, with what each costs:

- A. Patch Dolphin and the file dialog (`kf6-kio`) to write paths the Windows way when the experience is on. Works everywhere, but nisse then
  carries two patched packages and rebuilds them for each Fedora update.
- B. Only the places and labels (drive letters in the sidebar and in dialogs, This PC); titles and bars keep their real paths. Cheap and safe.
- C. A KWin script that rewrites window titles. Cheap, but the location bar is not a title, so it does half of the job and is fragile.

Recommended: B in the first build, A for Dolphin alone only if Bert still wants it after seeing B. Asked in `docs/planning/OVERNIGHT-QUESTIONS.md`.

## Build parts (N-925)

- N-925a: the choice (a `nisse-choices` manifest entry, the installer page, the Settings switch), per user.
- N-925b: the drive-letter service (letters, the places list, This PC, the remembered letters) and its tests on a fake Solid.
- N-925c: Installed Programs with Uninstall.
- N-925d: the Win key and the standard folders checked (and fixed where not) on the installed image.
- N-925e: the AI's two prompt lines and the path translator for the panel.
- N-925f: paths in titles and bars (as Bert decides: B alone, or A for Dolphin).
- N-925g: the Unix-like experience proven unchanged against today's goldens, pictures of each experience at the panel sizes of N-901i, and the ISO
  rebuild.

## Built: the choice (N-925a, 2026-12-22)

`nisse-experience` (Rust, `services/crates/nisse-experience`) is the one program. A person's experience is, in this order: their own file
`~/.config/nisse/experience`, else the system's answer `/etc/nisse/experience`, else Unix-like (what nisse is without the choice). A file holds one word,
`windows-like` or `unix-like`; a damaged or unknown word is ignored, never trusted.

- The install choice: the manifest `20-experience.toml` (id `experience`, an enum, default unix-like, shown in the first-boot wizard like every firstboot choice). The engine runs
  `nisse-experience system WORD` as root, which writes the system's answer: the default for everyone who has none of their own.
- Settings: the panel's Settings lists the choice like the others, but its value is the PERSON's (`nisse-experience status`), and changing it runs
  `nisse-experience set WORD` as the person, with no password box (`ChoiceStore`). Two people on one computer keep different ones.
- At every login `/etc/xdg/autostart/nisse-experience.desktop` runs `nisse-experience apply`: it records the experience in the person's state folder and runs every executable in
  `/usr/libexec/nisse/experience.d`, in name order, each with the experience as its argument and as `NISSE_EXPERIENCE`; a failing hook is reported and the others still run. The
  features of N-925b to N-925f ship their hooks there (switching themselves on or off), so nothing in this task changes how nisse looks yet: today the folder is empty.
- Checked: 11 tests of the crate (layers, damaged files, atomic writes, hooks, the program), `tests/rpm/test_nisse_experience.sh` (the built RPM; the REAL choices engine accepts and
  lists the manifest; two people with different experiences; the login hook per person), 4 new panel tests (the person's own value in the list, the no-password change, a failure),
  the whole panel suite. NOT checked: the wizard page and the Settings page on a screen; the ISO test (queued for the rebuild).

## Built: the drive letters (N-925b, 2026-12-22)

`nisse-drives` (Rust, `services/crates/nisse-drives`; program `nisse-drive-letters`; hook `/usr/libexec/nisse/experience.d/20-drive-letters`). At every login the experience hook runs
`nisse-drive-letters apply` for the Windows-like experience and `remove` for any other, so the Unix-like one has none of it.

- The drives: the mounted file systems `lsblk --json` lists, each once by UUID: the root (a btrfs root also mounted at `/home` is one drive), and what is mounted under `/run/media`,
  `/media` or `/mnt`. Boot and EFI partitions, swap, zram, a locked or unmounted partition and everything under `/var` and the like are not drives.
- The letters: C: is the system disk always; the others get the next free letter from D: in the order they were first seen, remembered by UUID in
  `~/.local/state/nisse/drive-letters.json`. A letter stays reserved for a disk that is not plugged in, so a new disk never takes a stick's letter, and the stick has it again when it
  returns. A and B stay unused; after Z a disk is left out. The letters are each person's own file: two people see the same internal disks in the same order, but a stick
  plugged in by one first can get a different letter in the other's file.
- This PC: the folder `~/This PC` with a link per drive ("Local Disk (C:)", "Data (D:)", ...) and one per existing standard folder of the person (Desktop, Documents, ...). `/etc`, `/usr` and the rest
  of the real tree are not in it. It carries a marker file; a folder of the person's own with that name is never touched.
- Places: `~/.local/share/user-places.xbel` gets a line for This PC and one per drive (IDs starting `nisse-`); every other line stays byte for byte, and removing gives the file back exactly.
  If the file does not exist yet nothing is written (Dolphin makes it with its own defaults on first run; the next login adds ours).
- Checked: 17 library tests, 6 program tests; `tests/rpm/test_nisse_drives.sh` drives the built RPM through `nisse-experience apply` on the build VM's REAL `lsblk` (Unix-like shows nothing and leaves Places exact;
  Windows-like makes C: = `/`, This PC and the Places lines, a second login changes nothing, switching back removes all of it); and by hand with a real second file system mounted at `/mnt/second`: it was D:,
  gone when unmounted, D: again when plugged back.
- NOT checked: how Dolphin and a file dialog draw the Places lines (needs a real Plasma session); a disk plugged in while the person is logged in appears at the next login.

## Built: Installed Programs, the backend (N-925c, 2026-12-22)

`nisse-programs` (Rust, `services/crates/nisse-programs`): `nisse-programs list` prints the programs a person can start as JSON, and `nisse-programs remove ID` removes one.

- The list: every desktop file of the person's own folder, the flatpak exports (the person's and the system's) and `/usr/share/applications` that can be started (an Application with an Exec, not NoDisplay or
  Hidden, not limited to another desktop); the first folder with an id wins; name order. Where it came from: a flatpak by its folder, otherwise `rpm -qf`.
- What can be removed (the rule that keeps the desktop safe): Discover could not be the list (the image ignores its dnf backend, so it would show flatpaks only), so the list is ours. ONLY what the person
  installed after nisse was put on the computer can go. What came with nisse is recorded by the package's own `%posttrans` the first time it is installed (`/var/lib/nisse/system-packages`, the names of every
  package in that transaction; an upgrade or a reinstall never rewrites it). With no record nothing is offered. A package named `nisse-...`, a package in the record, and a package that something from the
  record needs (`rpm -q --whatrequires`) stay, each with its own sentence. A program of the extras menu is removed by unticking it (`nisse-choices change extras LIST`; the engine would put it back otherwise).
  A flatpak is removed with `flatpak uninstall` in its own place. Anything else with a package is `dnf remove -y`. A program nothing owns cannot be removed here.
- Root: `remove` puts `pkexec` in front of what needs root (not for a flatpak, which asks the system itself).
- Checked: 14 tests on stand-in desktop files and owners; `tests/rpm/test_nisse_programs.sh` installs the built RPM for real in the build VM (the record has 1788 packages, sorted; an upgrade, a removal and a reinstall keep it), lists the VM's real programs
  (all of them part of the system, each with its sentence), installs a later test package, lists it as removable, removes it through the program (the package is really gone), and is refused for a system program.
- NOT checked: a real extras item or flatpak removal; the `%posttrans` inside a kiwi image build (the ISO test checks the record after the rebuild); the window (N-925h).

## Built: the AI's side (N-925e, 2026-12-22)

- The AI is told, never the person: `nisse_experience::prompt_line` is None for the Unix-like experience (its runs are byte for byte what they were) and one short paragraph for the Windows-like one (drive letters,
  the home folder as C:\Users\NAME, always the real Linux paths, and "give both, for example C:\Users\you\Documents, which is /home/you/Documents"). The daemon's Claude runner reads the PERSON's experience at every
  turn (the daemon is a user service) and passes the line with `--append-system-prompt`; the offline chat-only turn keeps its own short prompt and gets none. Codex sessions do not get the line yet (N-925i).
- What the person sees: `WindowsPaths` in the panel (C++, asked at start, whenever the panel comes out and when Settings changes the experience) translates the assistant's bubbles only (never the person's words or an
  error). A real path is said both ways the first time ("C:\Users\you\Documents, which is /home/you/Documents") and the Windows way after; `/home/NAME` is `C:\Users\NAME`, a path under another drive's mount is that
  letter (the longest mount wins), anything else on the system disk is `C:` plus the path. It leaves alone: URLs, `and/or` and `3/4`, fenced and inline code, a path the AI already gave both ways, a root nisse does not
  know. A path cut by a streaming chunk is translated as far as it goes and corrected by the next chunk.
- Checked: 2 daemon tests of the command line (windows-like appends the line, unix-like and no choice add nothing, chat-only gets none), 1 crate test, 17 translator tests (including the object with stand-in programs), a panel test that
  only assistant bubbles are translated; the whole panel (20 test programs) and runner suites pass in the build VM.
- NOT checked: a real Claude Code turn with the appended prompt (the flag is Claude Code's own; the stand-in `claude` only records it), and the translator in a real panel window.

## Checked: the Win key and the standard folders (N-925d, 2026-12-22)

- The six folders: a real `xdg-user-dirs-update` in the build VM makes Desktop, Documents, Downloads, Music, Pictures and Videos (and Templates and Public); the image's user preset enables `xdg-user-dirs.service`
  (an ISO test already checks it). Nothing to fix.
- The Win key: nisse's taskbar starts with Plasma's own Application Launcher (kickoff), and nothing of nisse's binds the Meta key alone (its one chord is Meta+N, a different key combination, which does not trigger
  the bare-Meta shortcut). `tests/rpm/test_experience_basics.sh` shows that, including that its own check can see a bare binding. That the Meta key really opens the launcher is KDE's default, kept inside its
  programs, so it can only be seen in a running session: it is part of N-925g's pictures and the real-install run.

## Built: the Installed Programs window (N-925h, 2026-12-22)

`nisse-installed-programs` (Qt Quick, `programs/`): a window of its own (not the docked panel) with a search field (by name or package), one row per program with its icon, name and where it came from
("Package: kate", "Flatpak"), an Uninstall button only where `nisse-programs` says the program can go, the refusal sentence under the programs that stay, one plain question before a removal ("Remove X from
this computer?" with Yes and No), "Removing..." on the button being worked on (one removal at a time) and the reason under a program that could not be removed. It reads `nisse-programs list` when it opens and after every removal.
- Only the Windows-like experience shows it: the system's menu entry is hidden (`NoDisplay`), and the experience hook `30-installed-programs` gives the person a visible copy in their own applications folder
  (and takes it away again for the Unix-like experience). A person's copy keeps the owner of the entry it hides, so the window never lists itself as "Not a package". It is NOT in This PC (nothing of nisse's links
  programs there; the menu is where it lives).
- Checked: 8 store tests (a script stands in for nisse-programs), 9 window tests, `tests/rpm/test_nisse_installed_programs.sh` (the built RPM: the menu entry only for Windows-like and gone on switching back, the real window
  starts, stays open and asks the real `nisse-programs` for the list by itself), the whole of N-925c's real removal.
- NOT checked: the window on a screen (look, icon theme, the question box); clicking Uninstall through a real password box.

## Spike: Windows-style paths in Dolphin and file dialogs (N-925f, Bert chose A on 2026-12-22)

Read in the build VM from the Fedora 44 sources (`dnf download --source`): kf6-kio 6.25.0-1.fc44 and dolphin 25.12.3-1.fc44.

Where a path is drawn or typed, by package:
- **kf6-kio, `src/filewidgets`** (the library `KF6KIOFileWidgets`, used by every KDE file dialog and by Dolphin): `kurlnavigator.cpp` (1475 lines: the breadcrumb and the edit field;
  text to URL at `QUrl::fromUserInput` and the path box at about lines 374, 410, 1186 to 1257; URL to text at about 514, 672, 827, 956 to 989), `kurlnavigatorbutton.cpp` (each
  breadcrumb button's label), `kfilewidget.cpp` (3088 lines: the dialog's location field, `urlFromString` at 342, the error and confirmation texts at 809 to 888 and 1058) and
  `kfileplacesmodel.cpp` (the labels of places; N-925b already writes the drive labels into `user-places.xbel`).
- **dolphin, `src`**: the window title and tab tooltips (`dolphintabwidget.cpp` 445 and 506, `dolphinview.cpp` 2274), the status and the properties text, and
  `dolphinpart.cpp` 290 and 433 (the part's pretty URL).
- Both texts go both ways: what the person types (`C:\Users\me\Documents`, `D:\`) has to become a real path again, or the location bar is useless.

Shape of the patch (an estimate from reading, not yet written): one small shared Qt library, `libnisse-pathview`, with exactly two functions (real path to Windows-style text, and
Windows-style text to real path) over the drive letters of N-925b (`letters.json`, C: always the system disk, `This PC`) and the person's experience (it does nothing for
Unix-like); the same code is then used by the panel's `WindowsPaths`. kf6-kio and dolphin are patched at about ten call sites each to go through it. The patches are rebuilt as
nisse packages of the same version with `.nisse1` appended to the release, so they win over Fedora's.

The cost, plainly: nisse then carries two patched KDE packages. Every Fedora update of kf6-kio or dolphin has to be rebuilt with the patch (until it is, dnf prefers Fedora's higher
release and the paths silently read as real ones again: nothing breaks), and a kf6-kio rebuild is a long build (about 10 to 20 minutes in mock). The update job needs a check that
fails when Fedora's version moves past the patched one.

Split into: N-925j (the library, tested offscreen), N-925k (the kf6-kio patch), N-925l (the dolphin patch), N-925m (build both in mock as nisse packages, install them and look at them
in a real Dolphin and a file dialog, and the check that fails when Fedora's version has moved).

## Built: the two patches (N-925k, N-925l, 2026-12-23)

- **Where they live.** `packaging/rpm/kf6-kio-nisse/` and `packaging/rpm/dolphin-nisse/`: `BASE` (the exact Fedora name-version-release.dist the patch was written for), `0001-nisse-pathview.patch`, and the
  offscreen test the patch carries (`nissepathviewtest.cpp`, `nissedolphintest.cpp`; also inside the patch, so a build with tests on runs them). `tools/rpm/mock-build-patched.sh NAME` fetches that exact
  source package, adds the patch and a `BuildRequires: pkgconfig(nisse-pathview)`, appends `.nisse1` to the release (so `1.fc44.nisse1` sorts above Fedora's `1.fc44`) and builds in mock. It stops when
  Fedora no longer has the BASE version. `build/build-all.sh` runs both after plasma-keyboard; the nisse repository has priority 90, so the patched packages win.
- **kf6-kio (9 files).** `KUrlComboBox` (what the location box shows and `urls()` reading it back), `KUrlNavigator` (the edit field's typed text, the pasted and copied path, the middle-click paste, the history
  tooltip), `KUrlNavigatorButton` (the root reads `C:`, `/home` reads `Users`), `KFileWidget` (a typed location and the could-not-be-found message) and the file properties page (Location).
  `KFilePlacesModel` shows no path text (its path use is internal), so it is not patched.
- **dolphin (5 files).** The window title (full path), tab tooltips, the history entries, the "no longer accessible" and "location is invalid" texts, and the part's pretty URL.
- **What a person sees only in the Windows-like experience.** For Unix-like (and for anything that is not a local file) every call returns the text it was given, so nothing changes.
- **Checked.** kf6-kio: 9 offscreen tests (drive letters in the edit field, the root and Users labels, a typed `D:\` opening its mount, the properties Location, the combo box round trip), run twice, once as
  Windows-like and once as Unix-like (`NISSE_TEST_UNIX_LIKE=1`), all pass. dolphin: 4 offscreen tests, the same two runs, all pass; the two Windows-like ones were seen to fail before the patch.
  libnisse-pathview kept a trailing separator the person typed (a folder box writes `/home/me/Music/` and reads it back); a library test pins it.
- **Fedora moves on.** `tools/rpm/check-patched-current.sh` fails when Fedora has a newer kf6-kio or dolphin than the BASE (it also fails when it cannot ask the repository, or compare); the test
  `tests/rpm/test_patched_current.sh` fakes a newer version and an unreachable repository and sees the failure. `build/build-all.sh` runs it against the release repository only (all the image carries);
  the update job (N-909) runs it with updates too.
