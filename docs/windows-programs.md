# The programs people miss most: the look (N-927p)

What stops each program on Bert's list, and which gap in Wine is behind it. Design: `docs/superpowers/specs/2026-12-29-nisse-windows-programs-design.md`. Nothing is fixed during the look.

## Step 1: what they ask for (begun 2026-12-29)

Read from the tables Windows itself reads to start a program (`tools/wine/asks.py`, 64-bit parts), compared with nisse's Wine 11.23-6. Nothing was started. What is not here cannot be seen this way: what
.NET code calls, Windows Runtime classes, and whether a function that is there does the right thing.

| Program | Installer without an account | Requests | Missing | |
|---|---|---|---|---|
| Affinity (one program for Photo, Designer, Publisher) | yes, 927 MB | 65,095 | 19 | |
| Power BI Desktop | yes, 653 MB | 43,997 | 42 | most of them in C++ libraries it brings itself |
| Logitech G Hub | yes, 68 MB | 10,380 | 8 | |
| Fusion 360 | yes, 1.6 GB | 2,668 | 4 | only the installer's part; the program itself comes packed in another way |
| QuickBooks Desktop | yes, 1.1 GB | not yet | | |
| Razer Synapse | a small installer that fetches the rest | not yet | | |
| Corsair iCUE | a small installer that fetches the rest | not yet | | |
| Nuendo | through Steinberg's download tool | not yet | | the program needs a license |
| LabVIEW | through NI's package manager | not yet | | |
| Tableau Desktop, Creative Cloud | the pages refuse a plain download | not yet | | |
| AutoCAD, SolidWorks, ArcGIS Pro, Pro Tools | with an account | not yet | | |

Missing for more than one of the four, which makes them the first to close:

| Gap | Missing for |
|---|---|
| `RoTransformError`, `RoRevokeActivationFactories`, `RoUnregisterForApartmentShutdown` (Windows Runtime) | Power BI, Affinity, G Hub, Fusion 360 |
| `_invoke_watson` through its `api-ms-win-crt` name | Power BI, Affinity, G Hub, Fusion 360 |
| `__FrameUnwindFilter`, `__GetPlatformExceptionInfo` (C++ and .NET in one program) | Power BI, Affinity, G Hub |
| `d2d1` numbers 1 and 2 (Direct2D) | Power BI, Affinity |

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
