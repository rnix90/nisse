# nisse's own Wine and Proton: design (N-927j)

Status: APPROVED by Bert 2026-12-27, with one change: Teams comes right after classic Outlook, before Proton.

## Why

Bert, 2026-12-26: "Let's keep experimenting on our own forks of Wine and Proton working together. This is what makes nisse real." The real Windows programs, started with
a double-click. Not their web versions, and not a hidden Windows.

The experiment (`docs/windows-compat.md`, last section) got classic Outlook to its main window and Microsoft's sign-in page on a patched Wine 11.19. It then crashes.

## Goals

1. **Classic Outlook works.** From a double-click on Microsoft's `OfficeSetup.exe`, with nothing done by hand: it installs, starts from the menu, signs in, and reads and sends mail.
2. **Games and other programs are no worse than today.**
3. **nisse can stand behind every patch it ships:** where it came from, what it does, and why it is needed.

After those: the new Outlook and Teams. They need more (see stage 4).

## Not goals

- No stand-in for a license check. Wine may answer "unlicensed" where Windows would; the person signs in to Microsoft in Office's own window.
- No way around the rules of a workplace. A work account can require a managed Windows computer; if Microsoft refuses the sign-in for that reason, nisse says so and stops there.
- No promise for Windows programs in general. Each one is tested by itself.

## Approaches

| | What | Trade-off |
|---|---|---|
| **One patch set, two engines (Bert's pick)** | nisse's patches go into a Wine for desktop programs and into Proton for games | Two builds to keep up; some patches need a second version |
| One engine | Everything on Proton's Wine | Simplest to use, but these patches were written for another Wine |
| Fork Wine only | Proton-GE stays its makers' | Least work, but Proton is not ours |

For the patches Bert picked **reviewed patches only** over taking the whole `wine-altars` series, now or in private.

## The parts

**1. `nisse-wine-engine` (new package).** The same Wine and Staging sources Fedora ships, plus nisse's patches, installed in `/opt/nisse/wine` beside Fedora's Wine. Fedora moves its
Wine every few weeks; ours moves when our tests pass. Fedora's Wine stays as the fallback.

**2. The patches: `packaging/rpm/nisse-wine-engine/patches/`** (both engines read them from there)**.** One file per change, small, in order. `SOURCES.toml` has an entry for each: where it is from (project, commit, author, license) or
"written for nisse", which program needs it, the test that shows it, and which engines take it (`wine`, `proton`). A repository test fails when a patch has no entry.

**3. The rules for a patch.**
- It goes in when a program we test fails without it, or when it may well help another one. Bert, 2026-12-29: "When in doubt, go ahead and include something. It might be helpful in a future app." (Before that: only when a tested program fails.) Such a patch needs its own test, with Windows' answers, all the more.
- Every line is read first.
- Allowed sources for how Windows behaves: Microsoft's public documentation, public headers under a free license, the tests in Wine, and watching what a program asks Wine for.
- Not allowed: code or descriptions taken from looking inside Microsoft's files. A patch that mentions such offsets or instructions is left out, and what it does is written again from the
  allowed sources, by somebody who works from the failure and not from that patch.
- No sign-in token is ever kept in a shared temporary folder.

**4. `nisse-proton` (last, replaces `nisse-proton-ge`).** GE-Proton's sources with the patches marked `proton`. NOT PROVEN: that it can be built on the second computer. Its makers build it in
a container of Valve's; the first step of stage 5 is to try that. Until it works, Proton-GE stays as it is.

**5. The launcher (`nisse-winrun`).**
- It picks between `nisse-wine-engine`, Proton and Fedora's Wine, by the rule and the record it has now.
- **Trying another engine gets a copy of the program's Windows folder** (a reflink, so it costs almost nothing on btrfs). Proton changes a folder when it opens it, and the way back must stay.
- **Recipes:** a list like `windows-fixes.toml` for programs that need settings before their first start. The first is Office: its own `riched20` and Visual C++ libraries, WebView2, and the two
  settings that make it use its own sign-in window.
- **Menu entries** a Windows program makes start through `nisse-win-run`, with the right engine and folder. Today they would call Fedora's Wine directly.
- An installer that shows no progress gets one line in nisse: what is installing, and how much has arrived.

**6. The test machine.** `tools/vm/office_check.py` installs Office from Microsoft in a throwaway machine, opens Outlook with a local mailbox (`/PIM`, no account), and passes when its window is
still there after ten minutes, a message can be written and saved, and Outlook closes and opens again. Pictures are kept and looked at. No account is ever used in it.

## The stages

Each ends with something that can be shown, and with a stop if it does not work.

1. **The engine and the test.** The package, `SOURCES.toml` and its check, `office_check.py`. The result is expected to FAIL at the installer, as Fedora's Wine does. That is the starting line.
2. **Outlook with a local mailbox.** Add patches one failure at a time until `office_check.py` passes. Known so far: the certificate race; the licensing functions that crash instead of answering;
   the security-descriptor check that answers the opposite; Office's XML pieces; one Visual C++ function; registry files that are never loaded (`RegRestoreKeyW`); the missing drawing functions.
3. **Bert signs in**, on a machine of Bert's choosing, by hand. Mail arrives, one is sent, an hour of use. Then the daily channel.
4. **Teams, and with it the new Outlook.** Both need an identity as an installed Windows package, which Wine does not have, and WebView2 in their main window. This gets its own design.
   Expect a long stretch with little to show: it needs the most that Wine lacks.
5. **Proton.** Try the build; add the patches that fit; compare a few games with Proton-GE before it replaces it.

## Keeping up

Every new Fedora Wine: rebuild, run the tests, move on only if they pass. A patch upstream has taken is dropped. An hourly or daily job is not needed; it is part of publishing a build.

## Risks

- **It may not get there.** Outlook can hit another wall after the drawing functions. Stage 2 stops and reports when a failure cannot be traced or its fix would be a project by itself.
- **Reviewed only is slower**, and Outlook will be worse than in the experiment for a while: that one had all 578 patches.
- **Office changes by itself.** Its version is kept fixed while testing. In use it updates, and an update can break it; the check is run against the newest version before each build.
- **Microsoft does not support this.** If a mailbox matters, it stays reachable another way.

## Calls I made (say if one is wrong)

- Side by side with Fedora's Wine, not in its place.
- Classic Outlook first, because it is the closest. Teams next (Bert, 2026-12-27).
- The daily channel gets the engine only after stage 3, so the mini PC does not get a half-working one.
- Offering our patches to the Wine project is left open; it has rules of its own.
