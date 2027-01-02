# Filling the gaps between nisse's Wine and Windows, in bulk (N-927u)

Bert, 2027-01-01: "Let's do a more generic comprehensive gap fill. Research innovative ways to examine different gaps between our compatibility stack and windows, then run them in parallel VMs to start spawning a mass of haiku sub agents to patch them in bulk."
Decided by Bert the same day: straight to mass, no pilot, until Bert stops it; Windows' answers come from Windows Sandbox.

## What was measured (2027-01-01)

| | Windows 11 | nisse's Wine |
|---|---|---|
| System DLLs | 3,732 | 491 of them |
| Functions in those 491 | 64,723 | 8,623 missing |
| Modern (WinRT) classes | 4,815 | 804 |
| COM classes out of System32 | 6,358 | about 580 |
| `todo_wine` in Wine's own tests | | 8,711 |
| Lines that report an empty function | | 10,266 |

The programs of one ordinary computer ask for 13,596 system functions; 1,445 are missing and 601 are empty. The count is rough: many are debug libraries or Windows' own inner ones (`dui70.dll` alone has 434). High on the list: WinUSB, ESENT, the
64-bit helpers of `ole32` and `oleaut32`, private namespaces, trace events (`tdh.dll`).

## Ways to find gaps

1. **Demand:** import tables of programs against our `.spec` files, most wanted first. Works (first version outside the repo). This is where the mass work starts.
2. **Wine's own marks:** every `todo_wine` is a failing test with Windows' answer in it.
3. **Shape:** make every class on both sides, ask for all published interfaces, compare.
4. **Twin runs:** small tests written from Microsoft's public documentation, run on both sides.
5. **Borrowed test suites:** open programs' own tests (Python, Qt, SDL); what passes on Windows and fails here is a gap.
6. **Use:** which empty functions the 17 programs of N-927p really reach.

## How a gap is filled

One Linux VM with about 8 lanes (a copy of the tree, a Wine folder and a screen each), because the computer has 8 cores and two large VMs ran out of memory before. Windows Sandbox gives the answers; generated tests never run on Bert's own Windows.

1. The queue gives a lane one small group of functions that belong together. No two lanes work in one DLL at a time.
2. A first agent (Haiku) writes the test from public documentation. It runs in the Sandbox; the answers are kept. It must fail on our Wine.
3. A second agent writes the code. It gets the test and the answers and may not change either.
4. A machine check: builds for 64 and 32 bits, the new test passes, no test of that DLL and of the DLLs that use it fails that did not fail before, ASCII, license header.
5. A third agent tries to break it: wrong arguments, memory, threads, answers made up to fit the test.
6. What passes is read and joined by the main session, one patch for each group. What fails twice goes to a list, not around again.

**Kept from Haiku:** `ntdll`, `win32u`, `server/`, `rpcrt4`, sign-in and certificates, and everything that checks a signature or a license. Drivers wait for N-941.

**Rules for every agent:** the allowed sources of the Wine fork only (Microsoft's public documentation, free headers and sources, Wine's tests, own measurements). Nothing remembered from Windows' source or from looking inside Microsoft's files. A function that
cannot be done honestly stays an empty one that says so; an invented success is worse than a gap. No paid tools, no web services with accounts.

**Every patch is still read before it goes into the package** ("reviewed patches only", Bert). HOLD stays as it is.

Wine itself does not take code written by language models (its maintainers, 2026). So these patches stay in nisse's fork, and the plan to offer earlier ones to Wine is dropped unless the rule changes.

## Order

1. The engine work of N-927t becomes a fixed starting point, so that new patches stay apart from it.
2. Queue, lanes, Sandbox runner, machine check; each with a test.
3. Mass work on the demand list, then ways 2 to 6.

After each round Bert gets: filled, failed, the tokens used, and what programs gained. It runs until Bert stops it.

## Rounds

| Round | Groups | Functions filled | Not filled | Tokens | Time of the agents |
|---|---|---|---|---|---|
| 1 | 8 | 54 | changing neighbors and routes, values of power plans | 5.9 M | 71 min |
| 2 | 15 | 106, and two faults of plain Wine (two service managers after `wineboot -i`; `wineserver` crashed when a program ended the holder of its own job) | bcp47langs and webservices (no usable test), registry transactions, local groups and users, color matching, polygons of touch targets, `UrlCache` containers, `STGMEDIUM` in 64-bit calls, three media functions | 12.4 M | 95 min |
| 3 | 17, of which 15 are in | 135, and variants in 32-bit calls with the bytes of Windows | elscore (no usable patch), magnification (written, but the picture ignores zoom, colors and the list of windows), private namespaces, the selected driver, events and channels, WSD addresses and messages, `PowerEnumerate`, formatting of properties for display, `IsWindowInDestroy` and `GetWindowBand` | 18.7 M | 170 min |
| 4 | 13, of which 11 are in | 2 functions, and 595 cases in Wine's own tests that were marked as wrong and are right now: rich text files, lists, indexed pictures, monikers, shortcuts, addresses, event log handles, links, database numbers, device properties | text measuring of gdiplus (trial edits only, with new faults); three functions of the C++ runtime (the Sandbox has no such runtime to ask) | 7.5 M | 52 min |
| 5 | 13, all in after repairs | 420 cases that Wine's own tests marked as wrong: rich text, metafiles, soft icons, cached elements, updates of embedded objects, the explorer browser, media types, sizes of registry values, component costs, connections, topologies, palettes, dual interfaces | scroll position after a text was replaced, `EM_FORMATRANGE`, files with GDI records alone, provider of the non-client area, filters of record sets, pixel formats below 8 bits, `IUnknown` inside a 32-bit type library | 9.9 M | 85 min |
| 6 | 13, of which 11 are in | 306 cases that Wine's own tests marked as wrong: commands of file types, lists of files to delete and rename, attributes of items, toolbars, tree views, pictures in memory, bounds of paths, ProgIDs, property values, places of file dialogs, formatted text of installers; and one fault of plain Wine (hidden and read-only together) | combo boxes (needs user32), metadata writers of pictures (no usable table), `%i` in commands, a wildcard in a missing folder, navigation root of a file dialog, custom end caps, text to a date | 10.9 M | 122 min |

What round 2 taught the briefs: a formula is found only when every input moves alone; marshal functions need a full context; state that several functions share is changed for all or for none; a parameter that is not handled gets a FIXME;
a test asks `GAP_LEFT` before it calls a function that was left out. Reading and measuring again by the main session changed nine of the thirteen groups, so that step stays.

What round 3 taught: a program's own object must never be taken for one of ours; an exception that Windows ends inside a call has to be tested without a handler; a function that reports success has to do what it says, so a picture or a sound is looked at and not only asked for.
Whether the patches fit is asked of the source of the package (`tools/wine/gaps/series.sh`), not of a lane: the first package of this round did not build because of that. An empty function that said yes is replaced only when the new one knows at least what programs ask for: `powrprof` first knew 8 settings, now 69.
In builds with debug data `dbghelp` does not read the export list of a library, so tests start from an ordinary function there.

What round 4 taught: the cases Wine marks as wrong in its own tests are a good list, and cheap (about 0.6 M tokens for a group). But the mark only says what one case needs, not the rule. Two groups passed every check with a wrong rule (a relative path in a shortcut;
code page before byte order mark in a text file), and about 100 more questions to Windows showed it. The shortcut patch was still wrong after the first repair: it was only asked with one flag. So a group of this kind gets a table of inputs measured first, and the code follows the table.
`CreateDirect3D11DeviceFromDXGIDevice` and its surface twin are in Wine's `d3d11`; DXVK's `d3d11` takes that place in an installation, so it has them too (`nisse-dxvk` 3.2.1-5).

What round 5 taught: a table of measured answers first, code second, works: all thirteen groups came in. But the gates were too strict, and that was a mistake of the main session, not of the workers: a mark in a data table could not be switched off, and a row that stays wrong could not be named.
A worker learned one answer by heart (a reference of -1 in a type library) instead of the rule. A change of what is stored needs a question to Windows about every way out of the store. A library made from the sources of another one has to be rebuilt with it (`comctl32_v6`).
Package 11.23-26 held the first drafts of four groups: a copy step put the files of the workers over the repaired ones, and only the tests on the finished package showed it. `pack.py` now refuses when the patches do not say the same as the tested commits, and the gap tests run on each finished package before it is pushed.
One question of this round led to a fault of plain Wine that no mark named as what it is: `HKEY_CLASSES_ROOT` showed only the classes of the machine. Programs that were installed for one user registered themselves, and nobody found them. Patch 0163 puts both parts together by the measured rules.
The gate had a blind spot in all five rounds: a unit of Wine's tests that crashes prints no failure, and was counted as a unit that ran. All 41 changed libraries were run again for crashes, and the 226 comparisons on the finished package 11.23-27 are all the same as Windows: one was new (a toolbar with a negative number of buttons, patch 0166), the others are older or come from what a lane lacks (codecs, a network).

What round 6 taught: five of the eleven groups still had a wrong rule when the workers were done, which more probes of the main session showed. Attributes of a file are given only when they are asked for; that was right in the worker's table, because its file was neither hidden nor read-only.
So a table needs a case in which each answer could come out different, not only more inputs. Two groups that share an answer (the attributes of a folder, and `SHGetFileInfo`) have to be tried together after they are joined: each was right alone.
One of these probes led to a fault of plain Wine again: a file that became read-only could not get or lose its hidden mark (patch 0178). The Sandbox stopped answering late in the round, so some attacks never got an answer; the main session's probes took their place.
The tests on the finished package 11.23-28 found one more: 32-bit Windows writes an infinity as `1.#INF`, 64-bit as `inf`; only the 64-bit answers had been read. After the repair all 284 comparisons are the same as Windows.
Not done beside patch 0178: Windows keeps the read-only mark of a directory too, Wine ignores it. Upstream Wine had no repair for either (looked up 2027-01-02). Before a round the folders of its libraries in the lanes are compared with the source of the package, and groups whose library differs there wait (`iertutil`).
