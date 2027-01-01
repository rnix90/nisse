# The programs people miss most: the look (N-927p)

What stops each program on Bert's list, and which gap in Wine is behind it. Design: `docs/superpowers/specs/2026-12-29-nisse-windows-programs-design.md`. Nothing is fixed during the look.

## Step 1: what they ask for (begun 2026-12-29)

Read from the tables Windows itself reads to start a program (`tools/wine/asks.py`), compared with nisse's Wine 11.23-6. Nothing was started. What is not here cannot be seen this way: what
.NET code calls, Windows Runtime classes, and whether a function that is there does the right thing.

| Program | Installer without an account | Requests | Missing | |
|---|---|---|---|---|
| QuickBooks Desktop | yes, 1.1 GB | 262,107 | 201 | about half of them in `win32k.sys` and `gdi32`, which looks like a printer driver it brings, not the program itself |
| Power BI Desktop | yes, 653 MB | 91,609 | 42 | most of them in C++ libraries it brings itself |
| Affinity (one program for Photo, Designer, Publisher) | yes, 927 MB | 65,102 | 19 | |
| Fusion 360 | yes, 1.6 GB | 93,154 | 25 | has parts of AutoCAD in it (`acdb...`), so its fixes serve that too |
| Logitech G Hub | yes, 68 MB | 4,479 | 8 | |
| Razer Synapse | a small installer that fetches the rest | 896 | 2 | only that installer |
| Corsair iCUE | a small installer that fetches the rest | version 4 from its whole package installs and opens (2027-01-01); the small installer not yet | | |
| Nuendo | through Steinberg's download tool | not yet | | the program needs a license |
| LabVIEW | through NI's package manager | not yet | | |
| Tableau Desktop, Creative Cloud | the pages refuse a plain download | not yet | | |
| AutoCAD, SolidWorks, ArcGIS Pro, Pro Tools | with an account | not yet | | |

Missing for more than one (`asks.py table`), which makes them the first to close:

| Gap | Missing for |
|---|---|
| `RoTransformError`, `RoRevokeActivationFactories`, `RoUnregisterForApartmentShutdown` (Windows Runtime) | Affinity, Fusion 360, G Hub, Power BI, QuickBooks |
| `__FrameUnwindFilter`, `__GetPlatformExceptionInfo` (C++ and .NET in one program) | Affinity, G Hub, Power BI; an older one also QuickBooks |
| `_invoke_watson` through its `api-ms-win-crt` name; `_Throw_Cpp_error` and others of the C++ library | Affinity, G Hub, Power BI |
| WinUSB: eight functions that are only pretended (direct access to USB devices) | Fusion 360, QuickBooks |
| `d2d1` numbers 1 and 2 (Direct2D) | Affinity, Power BI |
| `prntvpt` numbers 4 and 9 (printing) | Fusion 360, QuickBooks |
| `DeriveAppContainerSidFromAppContainerName` | Fusion 360, QuickBooks |

The C++ libraries come with the programs, so their gaps count only where a program is made to use Wine's.

## Step 2: leads from others

What others report, as a hint to the gap behind it. Not checked here, and no patch is taken from it.

| Program | Reported | Points to |
|---|---|---|
| Affinity | Runs in prepared packages with Wine 10; help and some dialogs do not, for want of WebView2 ([installer project](https://github.com/ryzendew/Linux-Affinity-Installer), [review](https://itsfoss.com/affinity-on-linux/)) | WebView2, which runs in nisse's Wine |
| Photoshop, Creative Cloud | The installer needed work in MSHTML and MSXML3; the patches went into Wine-Staging 11.1 and 11.2 ([Phoronix](https://phoronix.com/news/wine-staging-11.1)), which nisse's Wine has | the next stop is unknown; nothing found on Premiere, After Effects and Illustrator |
| Fusion 360 | Signing in goes through the browser and back; errors of its web pages ([project](https://github.com/cryinkfly/Autodesk-Fusion-360-for-Linux)); a crash on opening with Wine 11.8 | links back into a program (done for Teams), Qt's web engine |
| Power BI Desktop | Crash at the start with Wine Mono; a trace names `Windows.Storage.StorageFile` ([bug 57410](https://list.winehq.org/archives/list/wine-bugs@list.winehq.org/thread/3TD3KK3JO5XKO5YITLQBLYVKGT6WWCNE)) | Windows Runtime classes, .NET Framework |
| AutoCAD | The 2025 installer stops at a few percent over an MSIX package ([bug 57745](https://list.winehq.org/archives/list/wine-bugs@list.winehq.org/thread/NHA7WGPBSMIKM75N2KVRQJ3433LACXMJ)) | Windows packages, which nisse unpacks for Teams already |
| ArcGIS Pro | Signing in does not come back into the program (versions 3.2 to 3.4) ([Esri community](https://community.esri.com/t5/arcgis-pro-questions/unable-to-sign-in-arcgis-pro/m-p/1583838)) | links back into a program |
| iCUE, Synapse, G Hub | Free Linux tools exist for many of the devices: OpenLinkHub, OpenRazer, libratbag with Piper, Solaar, OpenRGB; none covers everything the makers' programs do | a settings page of nisse's own over these tools |

## Step 3: starting them (2026-12-29)

In a test machine without a graphics card, with nisse's Wine 11.23-6 and no patch made for any of them. Accounts, trials and license numbers were left alone. One thing was changed on the
way, in the test machine only: Fedora's Wine Mono was replaced by the one WineHQ builds (gap 1).

| Program | How far it came | What stops it |
|---|---|---|
| Fusion 360 | installs, starts, and its "Sign In" opens the browser | nothing seen; the account is next |
| LabVIEW | installs, starts, and shows NI's page to sign in (2026-12-31) | the account is next. One small tool of the installer, `niceipsettings.exe`, ended with an error (not looked at yet) |
| Nuendo | Steinberg's download tool installs and starts | nothing seen; the account is next, and then a license |
| QuickBooks Desktop | the installer runs up to the license number | nothing seen; needs a license. Some of its text is cut off (gap 6) |
| Razer Synapse | the installer opens and then says "Server access" | not Wine: the ad blocker of the network the test ran in answers for `bespoke-analytics.razerapi.com` with 0.0.0.0 |
| Logitech G Hub | installs, starts and shows its main page, "Connect Your Logitech Gear" (2026-12-30) | devices: the driver work (N-941); its helper crashed once (`WINDOWS-BUGS.md`, 7) |
| Affinity | installs, starts, up to its sign-in | the account is next |
| Power BI Desktop | works: numbers typed in, loaded, and a chart made of them (below) | nothing seen; signing in was not tried |
| Corsair iCUE | its small installer ends before it shows anything; iCUE 4 itself works, without macros and not yet tried with a real device | gap 7 |
| Creative Cloud | its installer runs and shows Adobe's page to sign in, with a QR code and a link (2026-12-30) | signing in, by Bert with a free account |
| Tableau Desktop, AutoCAD, SolidWorks, ArcGIS Pro, Pro Tools | not started | no plain download, or an account first |

What is behind it, in the order proposed:

| | Gap | Seen with | Size |
|---|---|---|---|
| 1 | **The drawing part of WPF**, Windows' toolkit for .NET programs. The real one is open source (MIT, `dotnet/wpf`) and in Wine Mono, but Fedora leaves it out because it builds only with LLVM, and puts a stand-in there. nisse needs a Wine Mono of its own | Affinity, G Hub: their installers ended without a word, and opened with the real part. Synapse's and NI's were seen only with the real part | small: a package |
| 2 | **.NET drops a Windows object that a program asks for with `ref`**: Wine Mono hands it back only for `out` (`cominterop.c`, `MARSHAL_ACTION_CONV_OUT`). Read in the source, and it fits the trace; not yet proven by a fix | Power BI | small |
| 3 | **Wait completion packets** (`NtCreateWaitCompletionPacket` and its two companions) | the tray part of G Hub | medium |
| 4 | **`MFSENSORGROUP.dll`**, a library for cameras that Wine does not have at all | the background part of G Hub | small to begin with |
| 5 | **The descriptions of the Windows Runtime** (`.winmd`) that .NET programs read | Affinity (`Windows.Foundation.UniversalApiContract`); others with newer Windows features | large |
| 6 | **Text wider than on Windows**, so lines are cut off | QuickBooks; uneven letters in Affinity's and Steinberg's | medium |
| 7 | **XAML Islands** (`Windows.UI.Xaml.Hosting`), the modern toolkit inside Windows | the installer of iCUE | very large |

DirectComposition (N-927q) stopped none of them.

nisse's own side: the notice after a failure speaks of online games and anti-cheat for every program; and when nisse tries Fedora's Wine as the second engine, that one asks to download its own
version of Mono, a question nobody should see. A Wine Mono of nisse's own (gap 1) leaves Fedora's version to Fedora's Wine.

## Step 4: closing the gaps, .NET first (begun 2026-12-29)

nisse has a Wine Mono of its own now (`packaging/rpm/nisse-wine-mono`), with WPF's real drawing part and eight patches, and two more patches in its Wine. Every fix has a test program of nisse's own in
`tools/wine/tests/net`, whose right answers come from .NET Framework on Windows (`build.sh` builds and runs them there).

| Fix | Found with | Who else |
|---|---|---|
| The real drawing part of WPF (gap 1) | Affinity, G Hub | every program with WPF windows |
| An object asked for with `ref` arrives (gap 2) | Power BI | programs that call Windows' COM functions |
| The types of the Windows Runtime (gap 5), in one library to which Mono sends every such reference; what can be answered truthfully is, the rest says "class not registered" | Affinity, Power BI | programs with newer Windows features |
| No deadlock between Mono's two locks when it compares signatures with C++ marks | Affinity, about one start in 20 | programs with C++ and .NET together |
| Functions of an object in another application domain run where the object is, also when C++/CLI calls them | the database engine of Power BI | the same |
| Chains of certificates are built and checked by Windows' own function; Mono's knew no elliptic curves and said no to every server a program checked itself | Power BI (65 refused connections, then none) | every program that checks certificates itself |
| `System.Data.OleDb` works: Mono had empty classes; the library is Microsoft's own (MIT) | Power BI speaks to its database engine with it | programs that reach databases with OLE DB |
| `CompareInfo.Version`; `WindowsIdentity.Impersonate` with no token | Power BI | few |
| Wine: a native program that runs .NET inside itself gets its answers; a thread can act as the anonymous user | the database engine of Power BI | programs that host .NET |

**Affinity** starts up to its sign-in. **Power BI Desktop** opens its window, and its database engine (Microsoft Analysis Services) runs.

### Between .NET and the drawing (2026-12-30)

Bert, 2026-12-29: "When in doubt, go ahead and include something. It might be helpful in a future app." So a patch no longer needs a program that fails without it; it still needs its own test
with Windows' answers.

| Fix | Found with | Who else |
|---|---|---|
| Programs sign in to each other, and to servers, with the Windows account: Samba's `ntlm_auth` comes with nisse's Wine, and a server gets the token and the name of its client (it used to get its own token, whoever the client was) | Power BI and its database engine: eight sign-ins, encrypted messages | every .NET program with a NegotiateStream, programs that sign in to company servers |
| Wait completion packets: a completion port hears of events, timers and ended processes by itself. The functions follow the draft of a Wine developer, the server half is new, because the draft never heard of events set through the kernel's `ntsync` | Logitech G Hub | every program made with Go uses them for its timers when they are there |
| `mfsensorgroup.dll`, which tells who uses the cameras | Logitech G Hub | programs for webcams |
| `slc.dll` passes on the licensing functions (everything stays unlicensed) | Wine's own check | programs that ask for Windows' edition |

`tools/wine/probes.sh ENGINE` now runs all probes on an engine and compares them with Windows; what differs and may stands in `probes/known-differences.txt`, with the reason.

**What Power BI still needed** was the drawing of its page: Chromium said "IDXGIFactory2::CreateSwapChainForComposition failed: Not implemented" and ended. Telling it to do without did not help.

### Power BI Desktop works (2026-12-30)

From the start page to a report: numbers typed into "Enter data", loaded, and a column chart made of them by drag and drop, in a test machine without a graphics card. What it took after the
page was drawn (N-927q) was all between .NET and the old web control its dialogs are made with, and helps every program with a web page of the old kind in it:

| What | Where |
|---|---|
| Objects that tell their members themselves (`IReflect`), calls by name (`Type.InvokeMember`, `dynamic` in C#), `foreach` over a collection of COM, as scripts for Office do | Wine Mono 0011 to 0013 |
| A reference inside of a reference, several interfaces with one number, `DBNull`, lists of texts that come back filled | Wine Mono 0010, 0013 |
| The texts of .NET itself (`mscorlib.resources`): a program that asked for them ended at once | Wine Mono 0013 |
| `DocumentText` set while the page before it is told to be complete | Wine 0045 |
| `queryCommandSupported`, `KeyboardEvent.char`, the names of keys, the caret after a script set a text (10 came out as 01), all of a `textarea` | Wine 0046 to 0050 |

### LabVIEW comes to its sign-in (2026-12-31)

| What | Where |
|---|---|
| Events of COM objects for programs that carry the descriptions with them, which is what Visual Studio does by itself, and for those with the full libraries of Office | Wine Mono 0019, 0020 |
| Interfaces that can only be called by the numbers of their members (the page of a web control, much of Office): Mono jumped to anywhere | Wine Mono 0020 |
| COM objects are released in the thread they belong to, and at all when they were never cast to an interface | Wine Mono 0021 |
| The published numbers of a page's members, in the modern modes of pages too | Wine 0066 |
| The network of a company: Microsoft's own library, and the answer that there is none | Wine Mono 0018, Wine 0065 |
| Languages and dates that go from one part of a program to another; who signed a program | Wine Mono 0016, 0017 |
| Registry keys of 32-bit installers; an installer that goes on after a failure; the last picture of a window; the widths of letters | Wine 0061 to 0064, Wine Mono 0014 |

**Wine's own tests are run now too**, with the package before and the one with the patches: more than two million checks of the old web control, JavaScript, windows, messages and drawing.
They found three faults in nisse's patches that the own probes had not, all fixed the same day: a closed page was kept alive, `DocumentCompleted` came after `onload`, and the order of child
windows was told too late.
The design for that is `docs/superpowers/specs/2026-12-30-nisse-directcomposition-design.md` (N-927q).

**A page behind the report was shown in its place (found and fixed the same day, Wine 0060).** Power BI has five web pages on top of each other. After the one in front had made its drawing surface
anew, the window no longer counted as one with a picture, and the pages behind were painted over it. The probe `siblings` has the case now.

**Direct2D draws what Windows' does (part 7, 2026-12-30).** Windows has 66 effects, from blur to light and turbulence; a program could make 20 of them in Wine and saw 10. Now 65 can be made;
four of them (color management, HDR tone mapping, tables of three dimensions, histograms) still give their input as it is. How: 127 pictures were drawn on Windows, and the formulas were found from public standards of the W3C and from the measured colors. Two are only close (Brightness, HighlightsShadows).
Smooth edges, dashes and layers come from the wine-altars project; four reviewers read its 8,700 lines, and 13 mistakes they found are fixed, one of which let a program hang for ever.
