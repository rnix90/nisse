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

## Log

**2026-12-31, step 1.** `Install iCUE.exe --quiet` makes its window all the same, so it does not help. iCUE 4.33.138 is a whole package (MSI, from Corsair's server, checksum as in Microsoft's winget catalog) and is being
installed in the workshop to see whether iCUE and its services run.

**2026-12-31, step 3, looked at beforehand** because it is the largest risk (`tools/wine/xaml/compare_winmd.cs`, WinUI 2.7.2 against the description of Windows 11 22H2): of 875 classes in Windows' toolkit 736 are in the
open code (compared by name only; the members were compared for the interfaces); what is missing is mostly ink, maps, camera and media. Of 2,134 interfaces 1,229 are the same and 169 have all of Windows' members and more; 57 differ and 679 are not there,
mostly the later versions of an interface (`I...2`, `I...3`), which WinUI joined into one.

**2026-12-31, step 2.** The generated code is in the repository, so the generator is not needed to begin. With small changes to the headers of llvm-mingw (`tools/wine/xaml/compat`), a first sample of 108 files gets through all
headers of Windows and stops at `microsoft.ui.input.h`: the first of the parts that are not open.

**2026-12-31, step 1, continued.** iCUE 4 installs up to its last step in a test machine: all files, settings and drivers are put in place, then its service `CorsairService` does not start and the installer takes everything
back. On the way, for all programs: Wine announced no USB device at all and hid those a user may not open (Wine 0067), and it answered a careless question at the end of a list of devices in another way than Windows, so
that the installer went on without end (Wine 0068).

What stops the service: it is a .NET program and looks for the process that started it, most likely by the counter "Creating Process ID". Mono has the counters of "Process" for Linux only (the instance is taken for a
number, and nearly all are 0), and it knows no process 0 and 4. Measured with `tools/wine/tests/net/processes.cs`; next is to give Mono these counters on Windows, then the installer again. Not looked at yet: two of its
driver tools end with c0000409, and `CorsairLLAccess64.sys` is a driver for the Windows kernel.

**2026-12-31, step 1, the process counters are there** (Mono 0022, Wine 0069), and the service came further: it stopped at the named pipes of WCF, and one of its tools in WCF as well. Mono's own WCF has no named pipes, no sign-in and
few of the settings. Microsoft has opened the code of its WCF (MIT, in Mono's own archive), so nisse's Mono has that now and not Mono's: `packaging/rpm/nisse-wine-mono/wcf.make`. The texts that were not opened come from WCF for
newer versions of .NET or are made from their names. Left out: transactions between computers (WS-AtomicTransaction; that library is not open), the log for security, and hosting inside IIS (Mono's old library for it still fits).

What it needed on the way, all for every program: overlapped calls (Mono 0023), sets of performance counters (0024), sections of settings with collections (0025), what a program may do (0026), extended protection (0027),
`CriticalHandle` (0028), and `HttpListener` with the numbers of Windows (0030); in Wine, parts of messages and callbacks that wait for each other (0070). Checked against Windows with eight new programs in `tools/wine/tests/net`
(`pipeservice`, `services`, `overlap`, `counterset`, `cfgread`, `trust`, `critical`, `listen`): all the same in the workshop. Next: the packages, and the installer of iCUE 4 again.

**2026-12-31, step 2, what is missing** (`tools/wine/xaml/missing_headers.py`). The 5,415 files of the core include 150 headers that are neither open nor in llvm-mingw. About a third are only the list of controls for phones.
Those that matter are few: `Microsoft.UI.Composition` (23 files, and its helpers), `.Input` (10), `.Content` (8), `.Dispatching` and `.Windowing` (3 each), the core window (10), DirectManipulation (9) and resources (4).
The old toolkit used the `Windows.UI` side of the same things, so these headers can point there.

**2027-01-01, step 1, done: iCUE works.** The installer of iCUE 4.33.138 ends well (code 0, 93 seconds), its services run, and its window opens with the home page, the dashboard, profiles, sensors and the icon in the
tray. What it still needed, all for every program:

- Certificates that Windows' own libraries can read (Mono 0032), and services that start as on Windows: 30 seconds and not 10, side by side, after what they need (Wine 0071).
- All 26 fields of the devices in WMI, where there were 6 (Wine 0072).
- `Environment.UserInteractive`: Mono always said that a person had started the program, so the service waited for that person and never reported (Mono 0033). Many .NET services ask this.
- A tree of devices that can be walked and has an end (Wine 0073); iCUE overflowed its stack in it.

**About its drivers:** iCUE does not need `CorsairLLAccess64.sys` to open and be used. Without its drivers it says "Macro Execution Unavailable", and "Failed to open LLAccess library" in its log (most likely sensors and the
lights of memory and mainboard). **Not tested:** a real device of Corsair; the test machine has none. So whether iCUE
can steer a real device without them is not known; asked in `docs/planning/OVERNIGHT-QUESTIONS.md`, going on until answered, because the toolkit serves other programs as well.

This was version 4 from its whole package. The small installer that Corsair offers now still needs the toolkit: steps 2 to 5.

**2027-01-01, step 2, done: the whole core is built and linked** (`tools/wine/xaml/cmake`). 1,619 objects and 27 shared headers become one `Windows.UI.Xaml.dll` (68 MB, 41 MB without names), with nothing in it that is not open.
It loads in nisse's Wine and on Windows, hands out its factories, and refuses a brush on a thread without the toolkit with the number Windows gives (8001010e). Checked with `tests/first.cpp`, side by side with Windows' own. That it
builds says nothing about whether it draws: much of what follows is a placeholder that says "not there".

What the parts that are not open gave, and what stands in their place now (all in `compat` and `seam.idl`, written from public reference and from how the core calls them):

| Part | Now | Real in |
|---|---|---|
| Line services (`Ptls6`), which break text into lines | a placeholder; nisse writes its own line maker over DirectWrite | step 4 |
| Composition beyond what Windows describes, and its helpers | types from nisse's Wine plus one interface of nisse's own (`INisseCompositor`) | step 4, in the engine |
| Islands, input sources, the queue, windows (`Microsoft.UI.Content`, `.Input`, `.Dispatching`, `.Windowing`) | described in `seam.idl`, on the Windows.UI side where that has the same | step 4 |
| DirectManipulation (touch scrolling) | the public description; the helper is a placeholder | step 4 |
| The rich edit's private messages and hosts | nisse's own numbers; needs the same in the engine | step 4 |
| About 45 small functions, WRL, ATL and trace headers | written anew; WRL tested against the reference on Windows and Wine | done |
| The list of texts and the theme files (`.mui`, `resources`) | not built yet | step 4 |

Not built: the controls for phones, which are a library of their own (`Windows.UI.Xaml.Phone`), and AppAnalysis, a tool for developers.

**2027-01-01, step 3, how:** Windows' interfaces were compared with WinUI's member by member (2,133 of them). 1,108 are the same. 157 have all members of Windows and more, or another order: with Windows' members first and in its order the
same object serves both, so nothing has to be translated. 370 are later versions (`I...2` and on) whose members WinUI has in its first version: for these small forwarders can be made by the generator, as WinUI does for its own. About 36
need work one by one (the largest are `IControl`, `IApplication` and `IWindow`), 62 are empty, and 400 are not in WinUI at all: ink, maps, the old media player, and controls that the WinUI 2 library also has.
What a program makes and the toolkit calls (`I...Overrides`) must not ask for more than Windows does, so those with more members are kept apart.

**2027-01-01, step 3, done.** An own program (`tests/object.cpp`) makes a brush, a text and a page out of its description, reads and changes them by Windows' numbers and in Windows' order, and prints the same 17 lines three times: with
Windows' toolkit, with nisse's on Windows, and with nisse's in Wine. Beyond it, `tests/numbers.cpp` asks for every public class (`tests/compare.py` puts the answers beside Windows'):

| | |
|---|---|
| Answers the same as Windows, in Wine | 1,759 |
| Classes that can be asked for but not made yet | 8: the text boxes (3), which need the rich edit's messages (step 4); the date and time controls (4), three of which were seen to miss `Windows.Globalization` in Wine; the island (step 4) |
| Classes that are not there | 187, of which 73 are maps and ink; the others are mostly WinUI 2's controls and the library for phones |
| Interfaces missing on classes that are there | 7 |

Found on the way and mended in the engine (patches 0074 and 0075): a list out of a boxed value belonged to the box although programs free it, and a theme could not be asked for its animations.
The theme files are nisse's own build of WinUI's open ones. Open: Wine's themes have no animations, so movements may be missing (Windows' answers are measured); the full list of classes on Windows itself ends at `Window`, which is step 4.

**2027-01-01, step 4, done.** An own program (`tests/island.cpp`) puts an island into an ordinary window, with a text and a button. In Wine it gives the same answers as on Windows, colors on the screen included: the page is there, the
button hears a click (from an assistive program, and a real one with the mouse), tilts and darkens while it is pressed, and comes back. `tests/surface.cpp` does the same for what the toolkit draws by itself.

- In the toolkit: the window an island lives in, mouse and keyboard input (a pen comes as a mouse), gestures, and the helper library, all nisse's own (`compat/content`, `compat/CompHelper`).
- In the engine, each with a test that has Windows' answers (patches 0076 to 0081): the other easing curves, the axes of fonts, recognizing gestures, pictures of visuals, perspective, and pop-ups that stay in front of their window.
- A flaw of step 3, found by this test and mended: twelve classes, `Control` among them, were known to programs by a go-between. A program that handed such an object back (to change its state, for example) made the toolkit read the wrong
  place and end. Now the interface a class is known by has Windows' members first and in its order, for every class (828 looked at); only other, later interfaces still have go-betweens.

Not in it yet, for when a program needs it: pens with pressure, panning with a finger, dragging and dropping, rounded corners of clips, the text boxes and the date controls (7 classes that cannot be made), and nisse's own line maker, which
still sets simple lines only. Checked later: other screen scales and the mouse wheel.

**2027-01-01, step 5, begun. The two further programs, named before iCUE's installer worked:** Windows Terminal (the plain zip from its makers' releases, MIT) and the settings window of PowerToys in a version from before its move to WinUI 3
(MIT). By their makers' descriptions both put the system's own toolkit into an ordinary window; to be confirmed from what they ask for before they count. Terminal needs text boxes for some of its parts, which nisse's build does not have yet: if
it stops there, that is a result, not a reason to choose another.

**2027-01-01, step 5, iCUE: done.** In a test machine Corsair's own installer ran from the first window to "Installation successful", and iCUE 5.54.46, installed by it, opens: Home, Dashboard, Settings, Help and the notices were opened by
mouse and are drawn without visible faults (Dashboard is an empty page; nothing in iCUE itself was compared with Windows). Nothing was made for this installer alone. It was not a fresh Windows folder: earlier tries had been made in it, and
before the last one Corsair's services and its folder in ProgramData were removed by hand. A run in a fresh one is still to be done. The two further programs are not begun (Bert, 2027-01-01: pause after iCUE and go over the status first).

What it took, in the order it was met:

- In the toolkit: `ColorHelper`, `Colors` and `FontWeights`; a second library for the newer controls out of Microsoft's WinUI 2 sources (MIT, commit ac13413), so far with `ProgressBar`, whose ten states are the same as Windows'. 82 of the
  187 missing classes are in those sources. nisse's line maker now breaks, aligns, justifies and trims lines: 63 of 68 cases are as on Windows.
- In the engine, as work in the workshop, not yet as patches and not reviewed: web requests and JSON, XML (`XmlLite`, `Windows.Data.Xml.Dom`), files and folders (`Windows.Storage`), hashes, the thread pool, `CoreWindow` and `CoreDispatcher` with
  priorities, kerning and justifying, `ControlServiceEx`, and a fault in remote calls: a pointer in a union that is not part of a structure made the sender reckon too little room, so the call was refused (1783).
- In nisse-dxvk: no time limit of five seconds for a software device. Compiling one program of the page took longer, and the window stayed black.

What does not work: Corsair's two kernel drivers cannot reach the hardware. So there are no sensors (the service for them ends with error 1114, and iCUE says so), and nothing for memory and mainboard. Whether a real Corsair device on USB is
found and can be set was not tried: no such device was in the test machine. The installer's log also has steps that failed without stopping it: WINDOWS-BUGS 23 and 24.
