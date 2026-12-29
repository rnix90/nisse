# Teams on nisse's own Wine: design (N-927m)

Status: approved (the drawing layer: way B; parts 2 to 6: "Yes, build it", Bert 2026-12-28); parts 1 to 5 built 2026-12-29. Written from a run of the real Teams (26334.1708.5530.6563) on nisse's own Wine, 2026-12-28.

## Why

Bert, 2026-12-26: the real Windows programs on nisse, not web versions and not a hidden Windows. 2026-12-28: after Outlook, the other Office programs, Teams first.

## What the run showed

Teams is a package (`MSTeams-x64.msix`, 300 MB): a program, 53 libraries, and its pages. Of 7,057 functions it asks Windows for, about fifteen are missing in Wine (`tools/wine/asks.py`).

| Step | Now |
|---|---|
| `MSTeamsSetup.exe`, the small download from Microsoft's page | fails: it is a .NET program that Wine Mono cannot load completely |
| The package unpacked where Windows puts it | starts |
| An identity as an installed package | not needed: Teams notices "not running packaged" and goes on |
| Four functions Wine lacked | written and measured on Windows (patches 0016 to 0019) |
| WebView2, Teams' pages, its component for calls | load and run |
| The sign-in | Teams asks for it silently and finds nobody, as it should |
| The main window | opens, with its first page, picture and buttons |
| "Sign in" | opens Microsoft's sign-in window; nothing was typed into it |

What it took after the four functions: `Windows.UI.Composition` (0020), a dispatcher queue (0021), the application's property set (0022), a Direct2D document for SVG pictures (0023 and 0024, both from
newer Wine), an answer to "is this property there" (0025), painting under a child window that only a compositor draws (0026), and drawing the SVG pictures (0027). With them the buttons for smaller,
larger and close are there and work; close puts Teams into the panel, as on Windows.

Seen and not yet right: the title bar is black where Teams' own color should be seen through the page. Teams lays a page with a transparent bar over a color it composes for the main window; how to
bring the two together depends on how the page is drawn on a real graphics card, which has not been tried (all of this ran without one). Not known: everything after the password, and calls.

Teams opens Microsoft's sign-in in the old Internet Explorer control, which is Wine Gecko here, and not in Edge as Outlook does. Its log says so ("OneAuth WebView2 enabled at startup: false"); there
is no public switch for it, and looking for one inside Teams' files is against the rules. The page works there: typing, the button and the answer from Microsoft's server. Its prompt is drawn twice until
one types.

In the real session (X11) three more faults showed and are fixed: what a program composes for its main window covered its pages (in 0020), a page stood too low after its window was made smaller (0028),
and hidden windows still painted, which came with Wine 11.23 itself (0029 to 0031, from newer Wine).

## The parts

1. **The drawing layer (`Windows.UI.Composition`).** Way B below: the one from `wine-altars`.
2. **Installing.** The person double-clicks what Microsoft's page gives them, `MSTeamsSetup.exe`, or a `MSTeams-x64.msix`. nisse knows both by what they say of themselves (a recipe with a new kind of
   step, `package`), and does what the small installer would do:
   - It fetches the package from Microsoft's fixed address (`https://go.microsoft.com/fwlink/?linkid=2196106`, 308 MB, which leads to the current version), with the progress in the panel.
   - It checks the package before a file of it is used: the signature inside (`AppxSignature.p7x`) leads to a Microsoft root certificate that comes with nisse, the publisher is
     "Microsoft Corporation", the signed checksum is that of the block list, and every file matches the block list. What does not match is thrown away, with a sentence that says so.
   - It unpacks it into Teams' own Windows folder, under `Program Files/WindowsApps/` and the package's full name, as Windows does (392 MB), after Edge WebView2, which the Office recipe installs already.
   Each program has its own Windows folder in nisse, so Teams does not share one with Office.
3. **Updating.** Teams updates itself through Windows' package service, which is not there. When Teams is started, at most once a day and in the background, nisse asks the same address whether the
   package is a newer one, fetches and checks it, and unpacks it beside the old. The next start takes the new one. The version before stays until the new one has shown its window once; when it does not,
   nisse goes back to it and says so in the audit log.
4. **The menu and the links.** One entry "Microsoft Teams" with its icon; `msteams:` links, which is what "Join" in a browser or a mail opens, go to it. The other addresses its package asks for (`tel:`,
   `sip:`, `callto:`) stay with what the person has chosen for them.
5. **The test.** `teams_check.py`, like `office_check.py`: from the double-click to the sign-in page, larger and smaller, open for ten minutes, closed into the panel, opened again; three times from
   nothing. No account.
6. **Bert's test.** Signing in, a chat, a call with sound, camera, sharing the screen. Sharing under Wayland is expected to need work of its own and is not part of the first version.

The new Outlook has the same shape (a package with WebView2) and comes after Teams, with parts 1 to 3 already there.

## The drawing layer: three ways

- **A. A small one of our own.** Only what Teams asks for: a container, colored areas and the simple animations of its loading screen and its title bar. Perhaps 1,500 lines, every one read, measured on
  Windows. Other programs that want more would need more. Whether it is enough shows only when it is there.
- **B. The one from `wine-altars`.** Complete enough for Word: over 20,000 lines under Wine's license, drawn with Direct2D. It has to be read before it goes in, which the rules of the design of N-927j
  ask for, and carried along with every new Wine. Its interface descriptions come from Windows' metadata files; that has to be checked against the rules.
- **C. First B as a trial, then decide.** B is built into a trial Wine that is never shipped, only to see what comes after the window. If Teams then works, A is written with that knowledge, or B is
  read and taken.

**Decided: B** (Bert, 2026-12-28: "Run the 20k line piece through a haiku review and implement it if nothing obviously problematic"). Four reviewers found nothing hidden, copied or made for one
program; they found ordinary bugs. All are fixed (marked "nisse:" in the code) and measured on Windows where Windows could be asked. Two pieces were left out: screen capture of visuals, which nothing
asks for, and a private interface for drawing into another process, whose source the project does not give.

## Not part of this

Signing in on behalf of anyone; answering for Microsoft's license or device checks; calls through a phone line; Teams' add-in in Outlook.
