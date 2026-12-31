# Bugs in Windows programs, kept for later (N-927r)

Bert, 2026-12-30: "Let's not chase a rare bug while we [have] whole outstanding software suites. Record bugs, keep going, then work through all the bugs after all the software is sorted."
So: what stops a program for everybody is fixed when it is met; what is rare, small or only looks wrong comes here, with what is known and how to see it again.

| No. | Program | What happens | How often | What is known | How to see it again |
|---|---|---|---|---|---|
| 1 | Teams | The first window stays black and does not respond, for at least 12 minutes; opening it again brings the same window. | once in 22 starts (2026-12-30, engine 11.23-10, the first start on a fresh machine) | Not seen with engine 11.23-8 (parts 1 and 2 of DirectComposition), so parts 3 to 7 are suspected and not proven. 12 starts with an emptied Teams folder and 8 new installations on the same machine were good, also under load and with empty shader caches; so was one more fresh machine with 11.23-11. No log was left. | `D:\nisse-build-vm\hunt\fresh.py ROUNDS rpms11`: fresh machines one after another, and the stacks of all threads when it is black; `stress.sh` runs the composition probes in parallel. |
| 2 | all with a picture drawn by Direct2D | Dashes with round ends that are far too small to see come out full instead of strong. | always | Seen only in the probe d2dedge. | `probes/d2dedge.cpp` |
| 3 | picture editors | The effects Brightness (up to 7 of 255) and HighlightsShadows (up to 19) are only close; color management, HDR tone mapping, 3D tables and histograms give their input as it is. | always | The true curves of the first two were not found. | `probes/d2deffect.cpp` |
| 4 | 32-bit programs with web pages | Without a graphics card, pictures are not shared between 32-bit programs. | always, without a card | Mesa's software card has no `VK_EXT_map_memory_placed`; nisse's own could get it. | `probes/dchandle.cpp` as a 32-bit program |
| 5 | Office | At the start of a machine `SamSs` and `RpcSs` race; the check once found one of them late. | rare | Only a message in the log so far. | `tools/vm/office_check.py` |
| 6 | .NET programs with the old web control | A program that showed a page with a frame can crash when it ends (or when Mono tidies up). | always with `docmode look` | Mono lets go of a COM object from the thread of its finalizers; the web control has to be let go of on its own thread, and .NET on Windows takes it there. | `tools/wine/tests/net/docmode.cs` without its `Kill()` |

Before nisse's Wine goes to anybody (the HOLD files), number 1 has to be found or shown to be older than parts 3 to 7.
