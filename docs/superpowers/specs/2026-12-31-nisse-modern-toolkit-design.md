# The modern Windows toolkit (XAML Islands) for nisse's Wine: the plan

Ledger: N-927t. **Approved, all steps (Bert, 2026-12-31).** Asked for by Bert on 2026-12-31 ("Start on iCUE instead").

## Why

Corsair iCUE's installer ends before it shows anything, because its window is made with `Windows.UI.Xaml`, the toolkit inside Windows for modern programs. Wine has it only by name. Watched on
2026-12-31: the installer asks for `Windows.UI.ColorHelper`, which Wine answers, and then for `Windows.UI.Xaml.Hosting.WindowsXamlManager`, the first object of the toolkit, and ends.
Every other program with such windows ends the same way: programs from the Microsoft Store, and normal programs with "XAML Islands" in them.

**Goal:** programs whose windows are made with this toolkit open and can be used. iCUE's installer is the first; it is not the only reason.
**Not a goal:** the Store itself, and every control on the first day.
**It would have failed if** iCUE's installer opens through a special case made for it, and the next program does not.

## What was found (2026-12-31)

- **Microsoft's own successor of the toolkit, WinUI 3, is open source now, with its core** (`microsoft/microsoft-ui-xaml`, MIT, `dxaml/xcp`, about a million lines). The migration ended this summer. It builds with
  Clang and CMake outside of Microsoft. It is the same code as the toolkit in Windows, carried on under other names (`Microsoft.UI.Xaml` instead of `Windows.UI.Xaml`), and it makes most of its interfaces with a generator.
- **It leans on parts that are not open:** composition (putting pictures together), input, "content islands" (the connection to a window), and a small helper library.
- **The largest of them, composition, is mostly in nisse's Wine already**, from the work for Teams and Outlook: compositor, visuals, brushes, animations, expressions, effects, about 27,000 lines. Of the 88 interfaces of it
  that the toolkit names, the missing ones are shapes and gradients, lights, projected shadows and a few smaller ones; lights and projected shadows can stay out at first.
- **Not known yet:** whether iCUE itself works once it is installed. Its installer only fetches it. It speaks to its devices over USB and, for some, through a driver for the Windows kernel, which Wine cannot run.

## Approaches

1. **Build Microsoft's open core as the toolkit of nisse's Wine (recommended).** Real behavior for all controls, and it serves programs with WinUI 3 later too. Large, and the first picture comes late. New versions of
   Microsoft's have to be followed now and then.
2. **Write a small toolkit of our own** with the controls that iCUE's installer needs. Something is seen sooner, but each further program needs more of it, and it never gets the details right. Against "root solutions".
3. **Leave the toolkit out and install iCUE without its installer's window.** Small, but helps no other program. Only of use to find out what iCUE does afterwards; so it is step 1 below, for a test and not as a solution.

## Steps, each with a point to stop at

| Step | What | It goes on when |
|---|---|---|
| 1 | Does iCUE itself start in nisse's Wine? Its own package is put into a test machine without the installer's window. No Corsair device is needed for that. | always; if iCUE cannot work without its driver, Bert decides whether the toolkit is still worth it for other programs |
| 2 | The open core is built with nisse's compiler for Windows programs (llvm-mingw), as it is. | it builds without parts that are not open; what they gave is listed |
| 3 | The names and numbers of the toolkit in Windows are put on it, by its generator, from Microsoft's published description. Checked with a small program on Windows and on Wine. | an own test program gets its first object |
| 4 | Input, islands and the helper library, as thin layers over what Wine has; the missing composition parts. | a window with a text and a button, and the button hears a click |
| 5 | iCUE's installer opens and can be used. Then two more programs with the toolkit, chosen beforehand. | pictures looked at, answers compared with Windows |
| 6 | A package of its own (`nisse-xaml`), with HOLD like the others, and the tests stay. | all tests of the engine as before |

## Rules

Those of the Wine fork stand: only open sources and published descriptions, nothing from inside Microsoft's files, nothing of the packages that are not open goes into nisse. Each part has a test with Windows' answers.
