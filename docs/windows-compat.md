# Windows programs just work (N-926 design, 2026-12-22)

Decided with Bert, one question at a time. The facts come from plain web searches on 2026-12-22 (no paid tools), `dnf repoquery` against the
Fedora 44 repositories, and a small real test in the build VM (Fedora 44, 8 cores, 16 GB, btrfs). Anything marked NOT MEASURED was not run.

## The decisions

1. **What runs.** Wine from Fedora, plus Proton-GE for games outside Steam, DXVK and VKD3D for graphics. One runner per program, chosen by a rule and
   by what worked last time. Bert added a feedback loop: the AI adjusts the choice live, from what the program did on its last runs.
2. **The invisible part.** A double-click on a `.exe` or `.msi` just runs it, with no question. One prefix per program. A "last worked" record per
   program stays on the computer. The person is told only when something needs them.
3. **The compatibility doctor.** When a program fails to start or misbehaves, the AI reads the launch log, tries fixes from a fixed list (runtime
   libraries such as vcredist and .NET, DLL overrides, another runner, environment settings), re-launches, and keeps the one that worked. Fixes run
   automatically inside the program's own prefix, as the person, never as root. Anything outside the prefix asks first.
4. **What leaves the computer.** The Local Model (N-922) handles the common fixes offline. Launch logs go to a cloud AI only after the same plain
   notice as N-920's (`docs/providers.md`): logs can hold file names and paths.
5. **Honesty.** The panel says plainly what cannot work (programs with kernel-level anti-cheat, some DRM, drivers), not a silent failure.
6. **Proton-GE ships ON the ISO** (Bert's choice; my recommendation was to fetch it on first need). The license manifest of N-918 has to cover
   everything inside it. nisse supplies no Windows software and no Windows license, either way.

## What Fedora 44 has (dnf repoquery, 2026-12-22)

| Package | Version | Download size | Note |
|---|---|---|---|
| `wine-core` | 11.0-3.fc44 | 232 MB (x86_64) | installed 1.42 GB |
| `wine-mono` | 10.4.1-2.fc44 | 81 MB | installed 319 MB; the .NET stand-in |
| `wine-dxvk` | 2.7.1-6.fc44 | 4 MB | installed 19 MB; Direct3D 9, 10 and 11 over Vulkan |
| `winetricks` | 20260125-1.fc44 | 0.2 MB | the fixed-list fixes (vcredist, fonts, .NET) |
| `protontricks`, `bottles`, `lutris` | 1.14.0, 52.0, 0.5.22 | small to 2.5 MB | present; none is wanted (one prefix per program is nisse's own) |
| `gamemode`, `gamescope`, `mangohud` | 1.8.2, 3.16.22, 0.8.3~rc1 | 0.1 to 2 MB | optional extras for games |

NOT in Fedora 44: `vkd3d-proton` (Direct3D 12 over Vulkan), `umu-launcher` (the tool that runs a Proton build outside Steam) and Steam itself
(RPM Fusion). Proton-GE brings its own DXVK and VKD3D-Proton, so for the Proton path nothing is needed from Fedora but `umu-launcher`, which upstream
publishes as RPMs (Open Wine Components, GPL-3.0) and nisse would rebuild as its own RPM (`tools/rpm/mock-build.sh`, like moonlight).

## Proton-GE and `umu-launcher` (from the projects' pages, not run)

- `umu-launcher` runs a Proton build with `PROTONPATH` (a build name such as `GE-Proton`, which makes it download the newest, or a full path to an
  installed one) and `GAMEID` (an entry of the umu database that carries per-game fixes). It also downloads the Steam Runtime Proton needs, into
  `~/.local/share/umu`. For an ISO that ships Proton-GE, `PROTONPATH` is the path of the shipped build, and the runtime must be shipped too, or the first
  game start downloads it (a notice, like any other download).
- Proton-GE's license is a mix: the repository's license field reads "other" with its own LICENSE file; the build bundles components under MIT,
  zlib, BSD-3-Clause, MPL-2.0, LGPL-2.1-or-later and a custom Proton license (from the AUR and Gentoo package records). NOT READ: the LICENSE file
  itself and the per-component texts. N-927 must read them before the ISO carries it (and N-918's manifest lists each).
- The download size of a Proton-GE release and of the Steam Runtime was NOT found. It is measured when N-927 packages it.
- GE-Proton publishes new builds often (11-12 was out in November 2026): the ISO carries one pinned build, and updates come as an RPM.

## Measured in the build VM (Fedora 44, no display attached)

- `dnf install wine-core wine-mono wine-dxvk winetricks`: 1.76 GB installed in total (1.42 GB, 319 MB, 19 MB and 1 MB). With the ISO's compression
  the added ISO size is NOT MEASURED (it is measured at the first build that carries it).
- The first prefix (`wineboot -u`) took 54 seconds and 1.5 GB: 798 MB in `system32`, 593 MB in `syswow64`, 85 MB in `winsxs`. Wine copies its
  files into each prefix; it does not link them.
- Per-program prefixes are cheap on btrfs: copying the 1.5 GB prefix with a reflink (`cp -a --reflink=auto`) took 0.22 seconds, and `btrfs
  filesystem du` shows each copy adds about 3 MiB of its own data. nisse's default file system is btrfs, so "one prefix per program" is made by
  copying a clean template prefix, not by running `wineboot` again (54 seconds) per program. On a file system without reflinks (ext4, a USB stick)
  the same copy costs 1.5 GB per program and the template idea gives no saving: the build must say so and cap the number of prefixes there.
- Wine 11 reports itself as Windows 10 (`Microsoft Windows 10.0.19045`). A console program (`cmd`, `hostname.exe`) took 6.4 to 6.8 seconds from the
  command line in this display-less VM, for every run, so the time is the start of Wine and not the program. The cause was not investigated; NOT
  MEASURED on a desktop with a display.
- Wine refuses a prefix under `/tmp` when `/tmp` is not owned by the user (the same message that Codex gives): the prefix always lives in the
  person's home.

## NOT run in this spike (and why)

The ledger asked for a handful of real programs: a classic installer, a .NET app, a DirectX 11 game, a Steam game and a 32-bit program. None was run:
nisse supplies no Windows software, the build VM has no display or GPU, and the mini PC has no GPU for games (the Surface Go or a desktop does). What
this spike knows about failures is therefore from the projects' own pages and not from a measured run. N-927h carries the real runs and fills in the
list of common failures and what fixed them; the doctor's fixed list below is a starting set and is changed by those results.

## The doctor's fixed list (a starting set, to be changed by N-927h)

1. A missing runtime library: install the matching `winetricks` verb inside the prefix (vcredist, .NET, core fonts, DirectX 9 files).
2. A DLL that Wine's own version should replace or leave alone: a per-program `WINEDLLOVERRIDES` value.
3. A different runner: Wine, or Proton-GE through `umu-launcher`, or a different Proton build already on the computer.
4. An environment setting: `WINEDEBUG=-all`, sync mode, a Windows version in the prefix.
5. A graphics layer: DXVK on or off, VKD3D-Proton on or off.

Every fix is a record (what, why, which program), kept in the program's "last worked" file, and each one is audited like any other action the
AI takes (the guardrail of N-204 sees a tool call; a fix inside the prefix is allowed by rule, one outside asks).

## The build, in lettered parts (N-927)

- N-927a: the runtime as RPMs (Wine, mono, dxvk, winetricks as dependencies of one `nisse-wine`; umu-launcher rebuilt; Proton-GE and the Steam
  Runtime packaged; the license manifest entry for each).
- N-927b: the prefix store (template prefix, reflink copy per program, a cap on other file systems) and the "last worked" record.
- N-927c: the launcher: file associations for `.exe`, `.msi` and `.lnk` that start a program with no question, one prefix each.
- N-927d: the runner rule and the feedback loop (what worked last time first, then the rule).
- N-927e: the compatibility doctor as a daemon job: the fixed list, its guard and audit lines, the notice before a log leaves the computer, the
  Local Model path.
- N-927f: the plain "this cannot work here" notices.
- N-927g: the panel's look for it (a program that is being fixed says so in plain words).
- N-927h: real runs on a desktop or the Surface Go with real programs, the list of common failures, and the ISO rebuild.

## The runtime as RPMs (N-927a, built 2026-12-22)

| Package | What | Size (RPM / installed) | Source and check |
|---|---|---|---|
| `nisse-wine` | metapackage: `wine-core`, `wine-mono`, `wine-dxvk`, `winetricks` (Fedora 44: Wine 11.0, mono 10.4.1, DXVK 2.7.1, winetricks 20260125) and the three below | 8 KB | none |
| `umu-launcher` 1.4.4 | built from the pinned tag with Fedora's pyzstd and urllib3 (upstream's own spec downloads during the build) | 412 KB | tag archive, sha256 `19767e22...` (taken at the first fetch; not compared with a second source) |
| `nisse-proton-ge` 11.19 | GE-Proton11-19, whole and unchanged, under `/opt/nisse/proton` (since 11.19-2) | 369 MB / 1568 MB | release asset, sha256 `84f8a906...`: equal to the digest GitHub publishes for it |
| `nisse-steam-runtime` 4.0.20261110.268882 | Steam Linux Runtime 4 (steamrt4), under `/usr/share/nisse/steam-runtime`; GE-Proton11-19's toolmanifest asks for app 4183110, which umu maps to steamrt4 | 167 MB / 679 MB | Valve's versioned image, sha256 `44ac1a89...`: equal to Valve's SHA256SUMS |

Installed they add about 2.3 GB to the image before squashfs, plus Fedora's Wine parts (the dnf install pulled them; size not measured separately). On a 32 GB stick that fits;
the exact ISO growth is measured at the next rebuild.

Checked (`tests/rpm/test_nisse_wine.sh --live` in the build VM, packages built in mock): the four install together, `rpm -V` is clean, `wine`, `winetricks` and `umu-run` start,
and a Windows command (`wine cmd /c echo`) ran in a fresh prefix. NOT checked: a Proton run through umu with a real program (needs the launcher, N-927c, and a display),
how a person's `~/.local/share/umu` is seeded from the shipped runtime so umu does not download its own (umu looks for the runtime under the person's data folder, checks
Valve's `latest-public-beta.txt` unless `UMU_RUNTIME_UPDATE=0`, and keeps an install marker: N-927c must prove it), and the license of the Steam Runtime image.

### License manifest entries for N-918 (read 2026-12-22)

- **GE-Proton11-19:** the release's `LICENSE` (Valve's Proton, BSD-3-Clause, "Copyright (c) 2018-2022, Valve Corporation") lists what it bundles: Wine (LGPL-2.1),
  DXVK and FAudio (zlib), vkd3d-proton (LGPL-2.1), GStreamer and plugins (LGPL-2), Liberation, Source Han Sans and Noto fonts (SIL OFL 1.1, text in `LICENSE.OFL`), Ume fonts (their own
  license), wine-mono and wine-gecko (a mix, listed in the file), orc, Rust libraries (MIT) and others. `files/share/soundfonts/GeneralUser-GS-LICENSE.txt` covers a SoundFont with its
  own free-use license. All three license files are installed under `/usr/share/licenses/nisse-proton-ge/`. The RPM's license field says `BSD-3-Clause AND LGPL-2.1-or-later AND Zlib AND MIT
  AND OFL-1.1 AND LicenseRef-Proton-GE-bundle`; the bundled components' sources were not checked one by one.
- **umu-launcher:** GPL-3.0-only (upstream's spec and LICENSE file); the license text is installed.
- **Steam Runtime 4:** a Debian-based image; each package's own copyright file is inside (`files/share/doc/*/copyright`, `share/common-licenses`). Whether Valve's terms allow putting the
  image on an ISO was NOT read: OVERNIGHT-QUESTIONS 13.
- **Fedora's parts** (`wine-*`, `winetricks`): Fedora's own license fields.

## The prefix store and the launcher (N-927b and N-927c, built 2026-12-22)

- **`nisse-prefix`** (Rust library): the template prefix, made once by `wineboot -u` in a folder of its own and moved into place (one caller makes it; a second
  double-click waits; a lock a crashed run left is broken after 20 minutes); a prefix per program under `~/.local/share/nisse/windows/prefixes`, copied with
  `cp --reflink=always` (a plain copy with a cap of 3 and a plain notice where the file system has no reflinks); a record per program (last 20 runs, fixes kept).
  Measured with real Wine on btrfs in the build VM: template 54 s, second prefix 251 ms.
- **`nisse-win-run`** (package `nisse-winrun`): `.exe` runs as is, `.msi` through `msiexec /i`, `.lnk` through `start /unix`, `.bat` and `.cmd` through `cmd /c`; each in its own
  prefix; what the runner printed goes to `~/.local/state/nisse/windows/logs/<id>.log` for the doctor; while the template is made `windows.status` says `preparing`; a problem is
  one sentence on the standard error and a desktop notice. The runner is the one that worked last for that program, else Wine (the rule of N-927d replaces "else Wine").
  Proton-GE runs through `umu-run` with `PROTONPATH` (the shipped build), `GAMEID=umu-0`, `UMU_RUNTIME_UPDATE=0`.
- **The default:** `/etc/xdg/kde-mimeapps.list` makes `nisse-win-run.desktop` the default for the Windows MIME types (`application/x-msdownload`,
  `vnd.microsoft.portable-executable`, `x-dosexec`, `x-ms-dos-executable`, `x-msi`, `x-ms-shortcut`, `x-bat`); Fedora's Wine ships no handler of its own.
- **Proven in the build VM with real Wine:** a double-click (`gio launch` of the desktop entry with a `.bat`) ran the batch file in a fresh prefix (58 s with the template), a second
  program started in 3 s, record and log written, `gio mime` in a KDE session names nisse-win-run as the default for `.bat` and `.msi`.
- **NOT proven:** a real `.exe` or `.msi` (the VM has no Windows software; a `.bat` is the one Windows format that can be written here), the Proton path through umu (the
  umu runtime has to be seeded into a person's home first; umu has not been run), the click in Plasma's file manager (hand check on the next ISO), `.lnk` through `start /unix`.

## The runner rule and the feedback loop (N-927d, built 2026-12-22)

`nisse_winrun::choose` picks the runner from a program's last runs: the runner that worked most recently, as long as it has not failed twice in a row since; then the other one;
a runner that has never worked and has failed gives way to one not tried yet; with nothing to go on, Wine. Runs of a runner the build does not know are ignored, and with no
Proton-GE on the computer Wine is the only runner.

A launch that ends in an error within 30 seconds, under a runner that has never worked for that program, is started again once under the other runner; whichever works is
remembered by the record and used first next time. A program that worked under that runner before, or ran longer than 30 seconds, is not started again (its error is the
person's own, and a second window would only annoy). Both tries are noted; if both fail, the launch says so and the doctor (N-927e) takes over.

Checked with stand-in runners (18 tests): the rule's cases, the retry, the remembered choice, no loop, no retry for a program that worked before or ran long or without Proton.
NOT checked: the retry through the real umu-run (the Proton path is unproven, see above), and the 30 second window against real programs (N-927h).

## What cannot work here (N-927f, mechanism built 2026-12-22)

`windows-cannot-work.toml` (installed at `/usr/share/nisse/`) lists entries: `markers` (file or folder names, any case, looked for in the program's own folder and one folder down,
at most 2000 names a folder and 50 folders), a `title` in headline case, a one-sentence `notice`, and `blocks`. A blocking entry makes `nisse-win-run` refuse the program with the
notice before it prepares or starts anything (a desktop notice, the exit code 1). An advisory entry lets the program start, and the notice is added only if the program then fails.
A missing or damaged list counts as empty, so it can never stop a program that has no business being stopped.

**The list is empty.** Which protections cannot run here is a matter of fact to be read from a maintained source (OVERNIGHT-QUESTIONS 14), then written with its source and date.
Checked with stand-in markers (7 tests): the block, the one-folder-down scan and its limit, the advisory notice, the damaged list, the shipped file's format.

## The compatibility doctor (N-927e, built 2026-12-22)

When a launch fails (after the retry under the other runner), `nisse-win-run` reads the launch log and asks the doctor (`nisse_winrun::Doctor`) which fixes of
`/usr/share/nisse/windows-fixes.toml` fit: a log line that says a library was "not found" (or could not be loaded) and names one of an entry's needles. The starting set has
13 `winetricks` verbs (the Visual C++ runtimes from 6 to 2022, DirectX 9, 10 and 11 helper libraries, the Direct3D shader compilers 43 and 47, Microsoft XML 3 and 6). Every verb was
checked against Fedora's winetricks 20260125 (`list-all`), and the needles are the DLL names its own catalog lists for the verb. .NET is NOT in the list: Wine Mono covers most
programs and `dotnet48` is heavy and changes the Windows version; the real programs of N-927h decide.

For each fitting fix (at most 2 per launch, never one the program already has or already tried): `windows.status` says `fixing`; the audit log gets an `apply` line;
`winetricks -q VERB` runs in the program's own prefix, as the person, never root; the program is started again; the fix is kept in the record only if it then worked, else it is
noted as tried and not made again; the audit log gets a `result` line (`kept`, `did not help` or `could not be made`). The audit lines (`kind` windows-fix, `source` windows) say
the program, the prefix, the verb, why, and that the guard rule allowed it (inside the program's own prefix, as the person; the list has no fix outside a prefix, which would ask).

Checked: 7 doctor tests with stand-in runners (the diagnosis, the fix, the audit lines, a fix that cannot be made, one that does not help, no loop, doctor off) and a mutation (keeping a fix that
did not help is caught); with REAL Wine and REAL winetricks in the build VM: `winetricks -q d3dcompiler_43` installed into a real prefix in 6 s and replaced Wine's stand-in library
(917 KB to 2.1 MB), and every verb of the shipped list exists in this winetricks. The fixes download from Microsoft, so they need the internet.

The AI part is below (N-927i). NOT proven: a real program that fails for a listed reason (the VM has no Windows software that does), the doctor running as a daemon job
(it runs inside `nisse-win-run`, as the person, which is where the launch is) and the panel's line (N-927g).

## The doctor's AI part (N-927i, built 2026-12-23)

When no rule of the list fits, the launch ended within 30 seconds (a program that ran longer was used, and its error is the person's business) and a model is available, the doctor
asks one (`nisse-winrun` `advisor` module):

1. **The Local Model first.** The `offline` backend of `backends.toml` (the person's file, else `/etc/nisse/backends.toml`; a damaged file means no model), asked through `curl` on its own
   address (`/api/generate`, temperature 0, JSON). Nothing leaves the computer or the home network.
2. **A cloud AI second, only after a yes.** The Claude CLI's own sign-in (`claude -p`, the prompt on standard input, `--tools ""`), offered only when `claude` is on the path. A dialog
   (`kdialog --yesno`) says the log goes to that company and can hold file and folder names; it is asked every time, and anything but a clear yes (a no, a closed dialog, no
   dialog program, no way to ask) sends nothing. Other providers' CLIs are not used for this (N-921 drives them for chat only).
3. **What a model gets.** A prompt with the ids and reasons of the list, the last 6000 bytes of the log, and an instruction to answer `{"fix": "ID"}` or `{"fix": "none"}`. The
   person's home folder (also as Wine shows it, `Z:\home\...`) is replaced by `~`.
4. **What is taken from the answer.** Only the id of one fix of the list that was not already made or tried, from the first JSON object in the answer or from a one-word answer. A command line, an
   id that is not on the list, two ids, `none` and no answer are all "no fix", and nothing is made. The fix then goes through the same code as a rule's: inside the program's own
   prefix, as the person, started again after it, kept only if the program then worked.
5. **The audit log.** Every line has `proposed_by` (`rule`, `local model` or `cloud model`). A model adds `proposed` (which fix), `no fix` (it said none, or something not on the list,
   or did not answer), `not sent` (no yes) or `sent` (how many bytes, with the note that the person said yes).

Checked: 12 new tests (the prompt, the answer parser, the Local Model naming a fix, bad answers changing nothing, the cloud never reached without a yes, a rule keeping the models out, a
program that ran a while not sent) and 6 for the helpers against stand-in `curl`, `claude` and `kdialog`; two mutations caught (sending without the yes; accepting an id already made).
NOT proven: a real Local Model or a real Claude answer to a real log (the model on the image is 2B parameters: it may name nothing useful, and that is a safe answer), the
dialog on a screen, and a real program that fails for a reason that only a model recognizes (N-927h).

## The panel line (N-927g, built 2026-12-22)

`nisse-win-run` writes one word to `windows.status` in its state folder while it works: `preparing` (the first Windows program builds the base Windows folder, about a minute,
once) and `fixing` (the doctor adds a library). The daemon's `GetSetupStatus` now carries it as `windows` (a word it does not know, or no file, is empty), read from the file every time
like the Claude Code status. The panel shows one sentence in its existing setup banner: the Claude Code sentence when there is one, else the Windows one ("Getting ready for your first
Windows program. This takes about a minute, once." or "This Windows program needs something added. nisse is adding it, then starting the program again."); it keeps asking every poll while
Windows is busy and the sentence goes away by itself. Checked: daemon tests over the real D-Bus interface (the word, an unknown word, no file, the path rule), panel sentence tests; the
whole panel and daemon suites pass in the build VM. NOT checked: the banner on a real screen with real Windows work going on (N-927h); the `cannot work here` notice comes as a desktop
notification from `nisse-win-run`, not through the panel.

## Changed 2026-12-22: the Steam Runtime is not shipped (Bert, question 13)

The ISO carries Proton-GE but NOT the Steam Linux Runtime image. `nisse-wine` no longer requires `nisse-steam-runtime` (the package stays in the repo, unused), and a Proton
launch no longer sets `UMU_RUNTIME_UPDATE=0`: umu downloads the runtime on the first Proton launch and keeps it up to date, so the first Proton program needs the internet.
Wine launches are unaffected. `tests/iso/test_iso_contents.sh` now fails if the runtime is in the image. Checked: 32 winrun tests, the two nisse-wine package tests.

## What the maintained anti-cheat lists say (read 2026-12-22, Bert's yes to question 14)

Sources: areweanticheatyet.com (per game: Supported, Running, Planned, Broken, Denied; no page date, per-game dates only) and gamingonlinux.com/anticheat (per game and
per vendor: Works, Broken; its updates list shows entries up to 2026-12-20).
- Vendor level, "Broken" for every listed game: EA Javelin Anticheat (Battlefield 2042, Battlefield 6, Apex Legends; last update 2026-12-19) and RICOCHET (Call of Duty
  titles; 2026-10-21). areweanticheatyet marks Valorant (Vanguard) and Apex Legends (Hyperion) "Denied", Rainbow Six Siege (BattlEye and FairFight) "Denied".
- Easy Anti-Cheat and BattlEye are "Works" for many games and "Broken" for others game by game; no vendor-wide answer exists.
- NEITHER SITE NAMES THE FILES OR FOLDERS A PROTECTION INSTALLS IN A GAME'S FOLDER, which is what `windows-cannot-work.toml` matches on. So no entry was written: a
  marker name from memory would be an invented fact, and a vendor's status is per game, not per marker. `windows-cannot-work.toml` stays empty. See
  `docs/planning/OVERNIGHT-QUESTIONS.md` 1 for the options.

## The first real programs: Outlook and Teams (N-927h, run 2026-12-26)

Run on an installed daily build in QEMU (Wine 11.23, 8 GB, no graphics card), with Microsoft's own installers and a double-click. Nobody was signed in.

| Program | What happened |
|---|---|
| Outlook (classic), Microsoft 365 Apps 16.0.20326 | The installer runs and downloads 4.8 GB in about 35 minutes; its window shows no progress. It ended with error 30175 because Wine's XML library ignores what Office asks of it. With `msxml6`, `msxml3`, `riched20` and `vcrun2022` put in by hand, that stage passes, a menu entry exists and `OUTLOOK.EXE` shows its own dialog, then crashes while starting. On the way Office's licensing part stops at a function Wine lacks (`sppc.dll SLInstallLicense`). nisse does not stand in for a license check |
| Outlook (new) 1.2026.1207 | `Setup.exe` fails, and it only hands the program to the Windows Store's package system, which Wine does not have. Unpacked by hand with the WebView2 runtime it stays running with a taskbar icon and never shows a window: WebView2's main process ends with a stack overflow, under every setting tried |
| Teams (new) | `MSTeamsSetup.exe` fails the same way. Unpacked by hand it crashes at once in Wine, and ends with exit code 5 in Proton |

So neither can be used this way today. A `.msix` file opens in the archive program.

What it found in nisse, all fixed in nisse-winrun 0.1-8, nisse-wine 0.1-3 and nisse-proton-ge 11.19-2, and seen working on the same machine:

- **Proton could not start anything.** It runs in a container with a `/usr` of its own, so Proton-GE under `/usr/share` was not found. It is in `/opt/nisse/proton` now.
- **No .NET program could start.** Wine Mono asks for `iconv.dll` and, for 32-bit programs, `libgcc_s_dw2-1.dll`. Fedora keeps the first where Wine does not look and does not install the second.
- **A failure was silent in AI Native**, which holds ordinary notices back. The notice is critical now.
- The second try under Proton overwrote the log of the first; the log keeps both.
- The question about sending the log to a cloud AI came although nobody was signed in to one.
- The doctor did not act on "unimplemented function vcruntime140.dll", which its Visual C++ fix answers.

## Three engines, a folder for each (N-927k, built 2026-12-27)

`nisse-win-run` knows nisse's own Wine (`/opt/nisse/wine`, record name `nisse-wine`), Proton-GE and Fedora's Wine. A program that has worked stays with the engine it worked under until that
one fails twice in a row. One that never worked is tried under each, in that order, once. Where nisse's Wine is not installed, the order is Fedora's Wine, then Proton, as before.

An engine changes a Windows folder when it opens it, so each has its own: `prefixes/ID` for the first one, `prefixes/ID@ENGINE` for a later one. A program that has worked gets a copy of the folder
it works in; one that never worked starts clean. The record's `engine_dirs` says which is whose, and a folder from before belongs to the engine the program worked with. On a disk without
reflinks every copy is 1.5 GB and counts toward the three that are kept; when there is no room, the next engine is not tried. Removing a program removes all of its folders.

## Menu entries, recipes and the progress line (N-927k, built 2026-12-27)

- **Menu entries.** Wine writes `Exec=env "WINEPREFIX=FOLDER" wine ...`, which is Fedora's Wine whatever the program was installed with. After every start `nisse-win-run` changes the entries of
  programs in its own folders to `nisse-win-run --in FOLDER -- ...`; the record says whose folder it is. A folder that is gone gives one sentence and nothing is made. How a program ends when it
  is used from the menu is not noted: the record is about its installer.
- **Recipes** (`windows-recipes.toml`): what a program needs before its first start in a folder. The program is known by the product name and the original file name in its version resource, so a
  renamed or doubled download is still known. A recipe can put the program's own libraries before Wine's, run an installer from its maker (WebView2, from Microsoft) and set registry values. It is
  made once per folder, inside it, as the person, with a line in the audit log; what fails for want of the internet is tried again at the next start. The first and only one is Microsoft Office.
- **The progress line.** For a recipe marked `long` the panel says how much has arrived ("A large Windows program is being installed: 1.2 GB so far."), because Office's own window stays empty.
  Found on the way: the panel stopped asking for the setup status once Claude Code was installed, so none of the lines about Windows programs (N-927g) was ever shown on a normal computer.

## Programs that come as a package (N-927m, built 2026-12-28)

Teams is given out as a Windows package (`.msix`); Microsoft's small installer only hands it to a service of Windows that Wine has not. nisse does that part itself:

- **Known by what it says of itself**: the installer by its version resource, a `.msix` by the name in its manifest. A package without a recipe is refused; nisse installs no unknown ones.
- **From the maker, and proven** (`services/crates/nisse-msix`): the signature inside leads to "Microsoft Root Certificate Authority 2011", which comes with nisse; it covers the package's block list,
  and every 64 KB of every file is compared with that while it is unpacked. The publisher in the manifest is the one who signed. A certificate that ran out since is no fault, as with Microsoft's own
  reader. What does not pass leaves nothing behind.
- **One Windows folder**, whatever file was opened: its record is `packages/NAME` in the store. Each version has a folder of its own under `Program Files/WindowsApps`; `nisse-package.json` in the
  Windows folder says which one runs.
- **Newer versions**: a minute after the start, at most once a day, nisse asks the maker's address when the package was changed, and fetches it only when that is new. The new version runs from the
  next start on. It is trusted when it has run for a minute; when it ends with an error twice before that, the version before comes back and the new one is not fetched again.
- **The menu and links**: `nisse-win-run --app NAME [LINK]`. Only the links the recipe names (`msteams:`); the package also asks for `tel:`, `sip:`, `callto:` and `im:`.
- Each of these steps is a line in the audit log (`windows-package`).

## The starting line (N-927k, 2026-12-27)

`tools/vm/office_check.py` ran from a double-click on Microsoft's `OfficeSetup.exe` to its first failure by itself, on nisse's own Wine 11.23 with no patches: 4.8 GB arrived in 38 minutes, then
Office's error **30175 AppVISVAPIError**, as with Fedora's Wine. The installer's window is drawn better than before (its pictures and the progress bar), because the recipe puts Microsoft's own
Visual C++ libraries first. A failed download (30183) on the way is retried by the installer and is not the end.

## nisse's own Wine, the first experiment (N-927j, 2026-12-26)

Upstream Wine 11.19 with the public `wine-altars` series (578 patches, LGPL-2.1), built on the second computer (13 minutes to compile, 8 seconds for one changed
library) and run in a throwaway test machine. **Classic Outlook 16.0.20729 opens its main window: ribbon, folders, a local mailbox without an account
(`OUTLOOK.EXE /PIM NAME`), and Microsoft's own "Sign in or create account" page. It then crashes, so it cannot be used yet.** Nobody was signed in. The 578 patches were scanned for
programs they start, addresses they contact and embedded data (nothing found), and the licensing ones were read; they were NOT all read line by line.

What it took beyond those patches, in the order it was found:

1. **Two threads checking a certificate at once crashed the program** (`crypt32`, `get_chain_engine`): both build the default engine and the loser frees its copy. Fixed with the
   `chain.c` part of `o365-wine`'s patch 0007 (MIT).
2. **Office's virtual registry stayed empty.** The installer logs "Registry merging (and staging) completed successfully" for 18 files after 56 ms, and
   `HKLM\Software\Microsoft\Office\ClickToRun\REGISTRY` holds 5 to 7 keys. Loading the files by hand (23,206 keys, App-V path names filled in) ended the "class not registered"
   errors. In Wine `RegRestoreKeyW`, `NtRestoreKey` and `RegReplaceKeyW` do nothing and report success. That the installer uses one of them is likely and NOT proven; a trace of the
   install would tell. nisse's Wine should implement them either way.
3. **Office needs its own `riched20` and Visual C++ libraries** (`native,builtin`): with Wine's, Outlook ends itself at "Loading Profile" with the internal code 0x013c1512. All were set
   at once, so which one it is was not separated.
4. **Open: the crash in the main window** (0x216cc30f, a drawing thread). Just before it Outlook asks for `Windows.UI.Composition.CompositionPath` and for
   `CreateRoundedRectangleGeometry`, which this Wine does not have. Switching hardware acceleration and animations off in Office does not avoid it. The likely next piece to write.

Not tried yet: the sign-in, Teams and the new Outlook on this Wine, anything on Proton. The experiment is on the build computer in `D:\nisse-build-vm\wine-spike` (`build.sh`,
`one-dll.sh`, `more/`) and `D:\nisse-build-vm\wine-testmachine` (Office installed). Nothing of it is in nisse, on the daily channel or on an image.

## The new Outlook, Word, Excel and PowerPoint (N-927m, 2026-12-29)

**The new Outlook** (`olk.exe`) is a program of its own beside the classic one. It comes as a package like Teams, with a recipe of its own (`outlook-new`); it needed no new patch. `tools/vm/new_outlook_check.py`
installs it with Microsoft's small `Setup.exe` and uses it up to the sign-in window. Two faults of nisse's launcher came out on the way:

- That `Setup.exe` has libraries packed into it, each with a version of its own, and nisse took the first name in the file for the program's. It now reads the program's own version resource.
- Unknown, the installer went on to Fedora's Wine, which asked for a Wine Mono in a window nobody saw, and nisse waited without end. Making a Windows folder now has a limit of five minutes, and then a second
  try that cannot ask.

**Word, Excel and PowerPoint** were tried on the second computer's graphics card, with DXVK, with a file each:

| | |
|---|---|
| Start page, ribbon, icons, text | as on Windows |
| Opening a file | works since patch 0032. Before, all three ended: they ask whether the file is on a mounted disk image, and Wine said yes without saying which |
| Slide show, chart in a sheet | work |
| "Blank workbook", typing into a document | switched off by Office: "Trial period has expired. Editing has been disabled." Nobody was signed in. nisse leaves that alone |

**Without a graphics card** Office shows its pages but not most of its text (Wine's own Direct3D cannot share a picture between two devices). See N-927o for a software one.

**The black title bar of Teams** is black on a real graphics card too. What Teams composes for its window is right now (a light gray, faded in; patch 0020 draws that since 11.23-5), but the page above it is
transparent there, and Wine copies a page to its window without its transparency. WebView2's setting for the background color changes nothing, as Teams sets its own.
