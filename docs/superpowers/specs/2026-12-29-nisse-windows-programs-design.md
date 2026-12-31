# The programs people miss most: how nisse gets them working (N-927p)

Status: APPROVED by Bert 2026-12-29: way A, "with intel from" C.

## Why

Bert, 2026-12-29: get the listed programs working "however possible", and "approach it in such a way that each program fixed brings other programs closer, so that over time we can eliminate the bulk of
all compatibility problems (i.e. aim for full root solutions, not single-use case patches)". On size: "We're aiming big if it's worth it."

The list: Adobe Creative Cloud (Premiere Pro, After Effects, Illustrator, Photoshop), AutoCAD, SolidWorks, Fusion 360, Power BI Desktop, Tableau Desktop, QuickBooks Desktop, Affinity Photo, Designer and
Publisher, Pro Tools, Nuendo, Corsair iCUE, Razer Synapse, Logitech G Hub, ArcGIS Pro, LabVIEW.

## What the first programs taught

- The software graphics card repaired five programs at once. The new Outlook needed no patch: Teams had brought them all.
- One wrong answer (`GetStorageDependencyInformation`) ended Word, Excel and PowerPoint alike.
- A try with Power BI (2026-12-29, its files read, nothing started): 1,835 programs and libraries, 43,997 requests to Windows, 42 of them missing in nisse's Wine, and most of those in C++ libraries it brings
  itself. What will stop it is how things behave, not what is missing. That shows only when it runs.

## Approaches

| | What | Trade-off |
|---|---|---|
| **A. Look at all, then fix by gap (proposed)** | Every program is fetched, read and started once, with nothing fixed. One list of gaps, each with the programs behind it; the ones with the most programs first | The first program that fully works comes later; every fix counts several times |
| B. Program by program | The easiest first, until it works | First successes early; root causes show late, and are met again and again |
| C. Take what others have | The recipes and patches of the community for each | Quick for some; patches for one program each, some of them against the fork's rules |

## The way (A)

1. **The look.** For each program: what the community found out about it (which symptom, what helped), as a lead to the gap behind it and not as a patch to take; its installer from its maker;
   what it asks for (`tools/wine/asks.py`); then one start in the test machine, up to the first thing that stops it, with the log and a picture.
   Nothing is fixed. The result is `docs/windows-programs.md`: the gaps, how many programs wait for each, and the size of each as far as one can tell.
2. **The order, with Bert.** The gaps that free the most programs first. This also settles how early a real DirectComposition (N-927q) comes.
3. **Closing a gap.** A small probe of our own, measured on Windows; the behavior written from the public documentation until Wine answers the same; the probe stays as a test. Then all programs of the list
   once more: which went further, and did one fall back?
4. **A program is done** when it installs with a double-click, does its main job in a check that runs by itself, and Bert has used it.

What is expected to come up several times. To be proven or thrown out by the look:

| Ground | Likely behind it |
|---|---|
| Web pages inside programs (WebView2, CEF, DirectComposition) | Fusion 360, Power BI, Creative Cloud, ArcGIS Pro, QuickBooks, G Hub |
| .NET Framework and WPF | Power BI, ArcGIS Pro, AutoCAD, QuickBooks |
| Drawing (Direct2D, Direct3D 11 and 12, OpenGL) | Affinity, Adobe, AutoCAD, SolidWorks, Fusion 360 |
| Windows Runtime classes | Affinity, Creative Cloud |
| Sound with little delay (ASIO) | Pro Tools, Nuendo |
| Installers and license services | nearly all |

## Limits

- **Creative Cloud in three steps (Bert, 2026-12-30).** (1) Without an account: the installer runs and shows its page to sign in. (2) With a free Adobe account, which Bert makes and signs in to: the
  sign-in, the Creative Cloud program, and one program put in by it (Character Animator has a free version). (3) Only when that works, Bert starts the 7-day trial, once, for Photoshop, Illustrator,
  Premiere Pro and After Effects; it asks for a card and charges after the 7 days unless it is canceled before. Before a test machine is deleted, Bert signs out of Adobe there.
- **No license check is got around.** Where a program wants an account or a license, Bert signs in, or it stops there. Expected: Adobe, Autodesk, SolidWorks, QuickBooks, ArcGIS Pro, Nuendo, Pro Tools, LabVIEW.
- **Drivers for the Windows kernel do not run in Wine.** iCUE, Synapse and G Hub speak to their devices partly through such drivers, and the iLok of Pro Tools has one. For the three the look has a second
  question: what do the free Linux tools for these devices do already, and is nisse's own settings page over them the better root solution?
- **Affinity** has Linux versions of its own in development. The look says how far away the Windows ones are; if it is little, they are done, else nisse waits for the native ones.
- The rules of the fork stay: public documentation, measuring from outside, no looking inside a maker's files beyond the tables Windows itself reads to start a program.

## What it needs from Bert

- During the look: a sign-in where a maker gives out the installer or a trial only with an account. One program at a time, when it is its turn; until then the look goes on with the others.
- After the look: the order.

Allowed (Bert, 2026-12-29): in throwaway test machines the makers' license pages of the listed programs may be accepted. No account is created, no paid trial started and no license entered.
