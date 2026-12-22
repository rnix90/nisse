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
