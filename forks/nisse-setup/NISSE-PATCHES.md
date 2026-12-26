# nisse changes to Plasma Setup 6.8.3

One row per changed file. Newest at the bottom. `tests/repo/test_nisse_setup_fork.sh` checks this list against the git history.

| File | Change | Why |
|---|---|---|
| `src/qml/LandingComponent.qml` | the landing page wallpaper is `wallpapers/nisse/contents/images(_dark)/` (the nisse-wallpaper package); the welcome text says "Welcome to nisse" for desktop and mobile; the Begin Setup button has no Plasma logo and the bottom line is the fixed text "Powered by Fedora" (N-901g) | the first screen a person sees is nisse's, not KDE's Next wallpaper or "Plasma Desktop" |
| `src/qml/Main.qml` | window title "nisse Setup" (headline case, N-501c) | branding |
| `src/main.cpp` | about data name "nisse Setup", tagline "Make nisse yours", the autologin option text | branding (the application id `plasma-setup` is renamed in a later commit) |
| `modules/prepareutil/prepareutil.cpp` | the light and dark toggle applies `org.nisse.desktop` (dark, the default) and `org.nisse.desktop.light`; dark is recognised by the `NisseEmber` color scheme | a new user must get the nisse look, not Breeze (upstream) or the Fedora look (Fedora's patch) |
| `modules/prepareutil/colorssettings.kcfg` | the default color scheme is `NisseEmber` | nisse is dark by default |

## System-visible renames (scripted: `tools/fork/nisse_setup_rename.py`, decision of Bert 2026-11-18)

Only what is visible on an installed system changes; KDE's internal QML module URIs (`org.kde.plasmasetup...`, also in each module's
`X-KDE-ParentApp`), the C++ names and the macro names stay so a newer upstream merges easily. The script is idempotent and fails
loudly if a line moved; replay it onto a fresh upstream import before re-applying the look patches above.

| File | Change | Why |
|---|---|---|
| `files/nisse-setup.service.in` | renamed from `files/plasma-setup.service.in`; runs `nisse-setup-bootutil`, skipped once `/etc/nisse-setup-done` exists | the first-boot service is nisse's |
| `files/nisse-setup-polkit.rules` | renamed from `files/plasma-setup-polkit.rules`; the user is `nisse-setup`, the actions are `org.nisse.setup.*` | polkit lets only the wizard's user run the helper's actions |
| `files/nisse-setup-sysuser.conf` | renamed from `files/plasma-setup-sysuser.conf`; user `nisse-setup`, home `/run/nisse-setup` | the wizard's special user |
| `files/nisse-setup-tmpfiles.conf.in` | renamed from `files/plasma-setup-tmpfiles.conf.in`; everything under `/run/nisse-setup` | the wizard's home and session settings |
| `files/nisse-setup.desktop.in` | renamed from `files/plasma-setup.desktop.in`; runs `nisse-setup`, name "nisse Setup" | the autostart entry of the wizard's session |
| `files/nissesetuprc` | renamed from `files/plasmasetuprc`; installed as `/etc/xdg/nissesetuprc` | the wizard's admin config (the first user's groups) |
| `files/CMakeLists.txt` | installs the renamed files, the data directory is `nisse-setup` | follows the renames |
| `files/kglobalaccelrc` | comment only | follows the renames |
| `config-plasma-setup.h.cmake` | the flag file is `/etc/nisse-setup-done`, the config file `nissesetuprc` | the paths compiled into the programs |
| `src/auth/org.nisse.setup.actions` | renamed from `src/auth/org.kde.plasmasetup.actions`; domain and action ids are `org.nisse.setup.*` | the privileged helper's KAuth actions |
| `src/auth/CMakeLists.txt` | the helper is `nisse-setup-auth-helper` for the domain `org.nisse.setup` | the privileged helper |
| `src/auth/authhelper.cpp` | helper id `org.nisse.setup`, home `/run/nisse-setup`, autologin file `99-nisse-setup.conf`, the executable `nisse-setup` | the helper acts on the renamed paths |
| `src/auth/authhelper.h` | comment only | follows the renames |
| `src/accountcontroller.cpp` | calls the helper `org.nisse.setup` | the caller of the helper |
| `src/displayutil.cpp` | calls the helper `org.nisse.setup` | the caller of the helper |
| `src/initialstartutil.cpp` | calls the helper `org.nisse.setup`; recognises the user `nisse-setup` | the callers and the user check |
| `src/initialstartutil.h` | comment only | follows the renames |
| `src/bootutil/CMakeLists.txt` | the program is `nisse-setup-bootutil` | what the service runs |
| `src/bootutil/bootutil.cpp` | autologin file `99-nisse-setup.conf`, user `nisse-setup` | the display manager logs the wizard's user in |
| `src/bootutil/bootutil.h` | comment only | follows the renames |
| `src/main.cpp` | application id `nisse-setup` | the application's id |
| `src/CMakeLists.txt` | the program is `nisse-setup` | what is installed to libexec |
| `README.md` | the service, flag file and config file names | the docs follow the renames |

## The install choices page (N-306e; nisse's code, in nisse-owned files and a few hooks into upstream's)

New files are nisse's own (GPL-2.0-or-later, `SPDX-FileCopyrightText: 2026 nisse`); upstream's files only get the hooks that call them.

| File | Change | Why |
|---|---|---|
| `src/auth/choiceset.h` | new: validates a choice id and an answer, then runs `nisse-choices set` and `apply --id` | what the root helper does for the page, testable without KAuth |
| `src/auth/choiceset.cpp` | new: the implementation (no shell, a time limit on the apply, one plain line for a failure) | the helper's logic |
| `src/auth/authhelper.h` | declares the action `setchoice` | the helper's new action |
| `src/auth/authhelper.cpp` | implements `setchoice` by calling `NisseChoices::setAndApply` | the helper's new action |
| `src/auth/CMakeLists.txt` | builds `choiceset.cpp` into the helper | follows the new files |
| `src/auth/org.nisse.setup.actions` | declares `org.nisse.setup.setchoice` (Policy=no: only the polkit rule's user may use it) | KAuth needs the action declared |
| `files/nisse-setup-polkit.rules` | the wizard's user may run `org.nisse.setup.setchoice` | the page must be allowed to ask |
| `modules/CMakeLists.txt` | builds the utility module and installs the page package `org.nisse.setup.choices` | follows the new module |
| `modules/choicesutil/CMakeLists.txt` | new: the QML utility module `org.nisse.setup.choicesutil` | the page's backend |
| `modules/choicesutil/choiceslisting.h` | new: reads `nisse-choices list --json` | the page's data |
| `modules/choicesutil/choiceslisting.cpp` | new: the parser, which gives no choices and a reason for any bad input | the page's data |
| `modules/choicesutil/choicesutil.h` | new: the singleton the page binds to (choices, count, error, setChoice, reload); it lists with `--no-current` (N-306f) | the page's backend |
| `modules/choicesutil/choicesutil.cpp` | new: runs the engine to list, and the KAuth action to answer | the page's backend |
| `modules/choices/CMakeLists.txt` | new: the page's QML module | follows the page |
| `modules/choices/metadata.json` | new: a KDE/PlasmaSetup page `org.nisse.setup.choices`, weight 150 (after Wi-Fi, before Finished) | where the page sits in the wizard |
| `modules/choices/metadata.json.license` | new: licence of the metadata | REUSE convention |
| `modules/choices/contents/ui/main.qml` | new: the page (a block per choice: radio buttons for an enum, a switch for a bool, a field for a text; hidden with no choices) | the page |
| `tests/CMakeLists.txt` | new: builds and registers the two tests | nisse's tests |
| `tests/choiceset_test.cpp` | new: the helper's logic against a fake engine and, with `NISSE_CHOICES_REAL`, the real one | nisse's tests |
| `tests/choiceslisting_test.cpp` | new: the parser | nisse's tests |
| `CMakeLists.txt` | adds the tests directory when testing is on | nisse's tests |
| `modules/choicesutil/launcherlisting.h` | new (N-508c): `listLaunchers`, the apps the taskbar page offers | the taskbar page's data |
| `modules/choicesutil/launcherlisting.cpp` | new (N-508c): reads the launchers a menu would show (applications only, not NoDisplay or Hidden, for KDE, TryExec present, the first folder wins), by name, after the two default entries | the taskbar page's data |
| `modules/taskbar/CMakeLists.txt` | new (N-508c): the taskbar page's QML module | follows the page |
| `modules/taskbar/metadata.json` | new (N-508c): a KDE/PlasmaSetup page `org.nisse.setup.taskbar`, weight 170 (after the choices page, before Finished) | the list of apps is built after the earlier choices |
| `modules/taskbar/metadata.json.license` | new (N-508c): licence of the metadata | REUSE convention |
| `modules/taskbar/contents/ui/main.qml` | new (N-508c): the page: a search field and a checkbox per installed app for each multi choice, listed when the page opens | the taskbar pins choice |
| `tests/launcherlisting_test.cpp` | new (N-508c): the launcher listing | nisse's tests |
| `modules/taskbar/contents/ui/pins.js` | new (N-508c): the tick logic of the taskbar page (a newly ticked app goes to the end, an unticked one is dropped, the answer is the items joined by commas) | testable on its own |
| `tests/tst_pins.qml` | new (N-508c): QtTest checks of `pins.js`, run by `tests/e2e/test_nisse_setup_taskbar_page.sh` | nisse's tests |
| `modules/choices/contents/ui/main.qml` | N-508c: leaves multi choices to the taskbar page | follows the new page |
| `modules/choicesutil/choiceslisting.cpp` | N-508c: reads a multi choice (a list of strings) | the taskbar pins choice |
| `modules/choicesutil/choicesutil.cpp` | N-508c: `launchers()` for the taskbar page; a multi answer is kept as a list | the taskbar pins choice |
| `src/auth/choiceset.cpp` | N-508c: an empty value and up to 4096 characters are passed on to the engine, which validates strictly | a list of pins and an empty list |
| `modules/choicesutil/extraslisting.h` | new (N-507d): `parseExtras` and `parseProgress`, what the options page reads | the options page's data |
| `modules/choicesutil/extraslisting.cpp` | new (N-507d): reads `nisse-extras list` and the progress file; a bad listing gives no options and a reason | the options page's data |
| `modules/choicesutil/choicesutil.h` | N-507d: `extras`, `busy`, `applyChoice` (an answer applied in the background), `reloadExtras`, `extrasProgress` | the options page, whose answer installs software for minutes |
| `modules/choicesutil/choicesutil.cpp` | N-507d: runs `nisse-extras list`, reads its progress file, and applies an answer without blocking the window (with an hour for the helper to answer) | the options page |
| `modules/extras/CMakeLists.txt` | new (N-507d): the options page's QML module | follows the page |
| `modules/extras/metadata.json` | new (N-507d): a KDE/PlasmaSetup page `org.nisse.setup.extras`, weight 160 (after the choices page, before the taskbar page) | what it installs must be there when the taskbar page lists apps |
| `modules/extras/metadata.json.license` | new (N-507d): licence of the metadata | REUSE convention |
| `modules/extras/contents/ui/main.qml` | new (N-507d): the page: a checkbox per option with its source, license and terms, an Accept dialog for the ones that carry a license, Install Selected and a progress list | the proprietary options menu |
| `modules/extras/contents/ui/extras.js` | new (N-507d): the page's logic (the answer in catalog order, ticks, progress counts), kept out of the QML so it can be tested | the proprietary options menu |
| `modules/taskbar/contents/ui/main.qml` | N-507d: only the taskbar pins choice is a taskbar list (the options choice is a list too) | the options page |
| `tests/extraslisting_test.cpp` | new (N-507d): QtTest checks of the options parsers | nisse's tests |
| `tests/tst_extras.qml` | new (N-507d): QtTest checks of `extras.js`, run by `tests/e2e/test_nisse_setup_extras_page.sh` | nisse's tests |
| `modules/boards/CMakeLists.txt` | new (N-514a): the boards page's QML module | follows the page |
| `modules/boards/metadata.json` | new (N-514a): a KDE/PlasmaSetup page `org.nisse.setup.boards`, weight 155 (after the choices page, before the options page) | the development board families |
| `modules/boards/metadata.json.license` | new (N-514a): licence of the metadata | REUSE convention |
| `modules/boards/contents/ui/main.qml` | new (N-514a): the options page component with the boards choice and menu | the development board families |
| `modules/extras/contents/ui/OptionsPage.qml` | new (N-514a): the options page of N-507d as a component for one choice and one menu of the catalog (`choiceId`, `group`) | one component for both menus |
| `modules/extras/contents/ui/main.qml` | N-514a: now only the options page component with the extras choice and menu | one component for both menus |
| `modules/choices/contents/ui/main.qml` | N-621: an option that carries terms is shown with an Accept dialog before it is applied | the local eye model includes proprietary libraries |
| `modules/choicesutil/choiceslisting.cpp` | N-621: reads an option's terms | the Accept dialog |
| `modules/choicesutil/choicesutil.h`, `choicesutil.cpp` | N-306h: `listingFailed` and `extrasFailed`: the program is there and did not give a usable list | a failed list is said, not hidden |
| `modules/choices/contents/ui/main.qml`, `modules/extras/contents/ui/OptionsPage.qml` | N-306h: a failed list shows "Choices couldn't load." and Try Again, and Next passes | the person learns that something was not asked |
| `modules/choices/contents/ui/FocusFollower.qml` | new (N-306h): scrolls a page to whatever has the keyboard focus; used by the choices, options, boards and taskbar pages | Tab moved the focus out of sight |
| `modules/extras/contents/ui/extras.js` | N-514a: `initial`, `installedIds` and `inGroup`, so a page starts from the answer (ESP32 ticked) and shows one menu | one component for both menus |
| `modules/choicesutil/extraslisting.cpp` | N-514a: reads the `group` of each option (extras when absent) | one component for both menus |
| `modules/choicesutil/extraslisting.h` | N-514a: documents `group` | one component for both menus |
| `CMakeLists.txt` | the minimum versions are the release repository's Qt 6.10 and Frameworks 6.25 (upstream: 6.11 and 6.30) | the image is Fedora 44 release only; it builds and links on those (2026-11-19). Re-check the first-boot run at the ISO gate |

## A page object is in no window (N-306h)

`SetupModule` is a plain object: the wizard shows only its `contentItem`, so anything a page declares beside it is in no
window. A dialog or an item of a nisse page names its parent under `root.contentItem`. The stand-ins in
`tests/e2e` make page objects the same way, so a page that forgets this fails there.

## The setup account runs nothing meant for a person (N-306g)

`files/nisse-setup-tmpfiles.conf.in` hides, in the setup account's home only, the autostart entries of nisse, KDE Connect and
Discover's update notifier, and masks nisse's user services. Upstream has no such lines. A new nisse autostart entry or user
service needs a line there: `tests/repo/test_setup_account_quiet.sh` says so.

## Explanations behind help buttons (N-518a)

Bert, 2026-12-06: on screen just a good name or question, the explanation in a tooltip or behind More Info. On nisse's own pages (`modules/choices`, `modules/extras/contents/ui/OptionsPage.qml`, used by the options and boards pages, and `modules/taskbar`) a choice's, an option's and an item's description is no longer a line under its name: it is the `toolTipText` of a `Kirigami.ContextualHelpButton` beside the name, shown on hover and on click, tap or the keyboard, and read by a screen reader. The warnings and the Read Terms buttons stay on screen. Upstream's pages are unchanged. `tests/e2e/test_nisse_setup_choices_page.sh` checks that every description is behind a help button and none is a line.

## Import From Another nisse (N-517b; nisse's code, in nisse-owned files and a few hooks into upstream's)

| File | Change | Why |
|---|---|---|
| `src/auth/machineimport.h` | new: `nisse-machine stage` (the rest happens at the person's first login, as setup creates the account only when it ends), the answer in words | what the root helper does for the import |
| `src/auth/machineimport.cpp` | new: the implementation (the passphrase on stdin, one plain line for a failure) | the helper's logic |
| `src/auth/authhelper.h` | declares the action `importmachine` | the helper's new action |
| `src/auth/authhelper.cpp` | implements `importmachine` by calling `NisseImport::run` | the helper's new action |
| `src/auth/CMakeLists.txt` | builds `machineimport.cpp` into the helper | follows the new files |
| `src/auth/org.nisse.setup.actions` | declares `org.nisse.setup.importmachine` (Policy=no: only the polkit rule's user may use it) | KAuth needs the action |
| `files/nisse-setup-polkit.rules` | the wizard's user may run `org.nisse.setup.importmachine` | the page must be allowed to ask |
| `modules/CMakeLists.txt` | builds the utility module and installs the page package `org.nisse.setup.import` | follows the new module |
| `modules/importutil/CMakeLists.txt` | new: the QML utility module `org.nisse.setup.importutil` | the page's backend |
| `modules/importutil/importutil.h` | new: the KAuth call, a USB stick suggested first | the page's backend |
| `modules/importutil/importutil.cpp` | new: the implementation | the page's backend |
| `modules/import/CMakeLists.txt` | new: the page's QML module | the page |
| `modules/import/metadata.json` | new: the page, weight 7: after the keyboard page so the passphrase is typed with the person's layout | the page |
| `modules/import/metadata.json.license` | new: its license | the page |
| `modules/import/contents/ui/main.qml` | new: the file, the passphrase, Import, what was imported | the page |
| `files/nisse-setup-tmpfiles.conf.in` | hides nisse's first-login import autostart in the setup account's home | the setup account runs nothing meant for a person |
| `tests/machineimport_test.cpp`, `tests/CMakeLists.txt` | new test of the helper's logic | TDD |

## Unlock with This Computer's Chip (N-518d; nisse's code, in nisse-owned files and a few hooks into upstream's)

| File | Change | Why |
|---|---|---|
| `src/auth/tpmunlock.h` | new: `nisse-tpm-unlock enable` with two lines on stdin (the disk passphrase and a boot menu password that locks GRUB's editor, N-518f), its answer in words | what the root helper does for the page |
| `src/auth/tpmunlock.cpp` | new: the implementation | the helper's logic |
| `src/auth/authhelper.h` | declares the action `tpmunlock` | the helper's new action |
| `src/auth/authhelper.cpp` | implements `tpmunlock` by calling `NisseTpm::enable` | the helper's new action |
| `src/auth/CMakeLists.txt` | builds `tpmunlock.cpp` into the helper | follows the new files |
| `src/auth/org.nisse.setup.actions` | declares `org.nisse.setup.tpmunlock` (Policy=no: only the polkit rule's user may use it) | KAuth needs the action |
| `files/nisse-setup-polkit.rules` | the wizard's user may run `org.nisse.setup.tpmunlock` | the page must be allowed to ask |
| `modules/CMakeLists.txt` | builds the utility module and installs the page package `org.nisse.setup.tpmunlock` | follows the new module |
| `modules/tpmutil/CMakeLists.txt` | new: the QML utility module `org.nisse.setup.tpmutil` | the page's backend |
| `modules/tpmutil/tpmutil.h` | new: whether the page is offered (`nisse-tpm-unlock status`), the KAuth call | the page's backend |
| `modules/tpmutil/tpmutil.cpp` | new: the implementation | the page's backend |
| `modules/tpmunlock/CMakeLists.txt` | new: the page's QML module | the page |
| `modules/tpmunlock/metadata.json` | new: the page, weight 8, after Import From Another nisse | the page |
| `modules/tpmunlock/metadata.json.license` | new: its license | the page |
| `modules/tpmunlock/contents/ui/main.qml` | new: shown only with LUKS2 and a TPM 2.0; the disk passphrase, a boot menu password typed twice, Turn On | the page |
| `modules/importutil/importutil.h` | its comment follows N-517b's ruling 2 (the rest at the first login) | no stale claim |
| `tests/tpmunlock_test.cpp`, `tests/CMakeLists.txt` | new test of the helper's logic | TDD |
| `src/qml/Wizard.qml`, `src/qml/cardsize.js`, `src/CMakeLists.txt` | the page card is sized by `cardsize.js` (at least 36 x 30 grid units, one grid unit from the screen edges, upstream's 40% x 70% on a big screen) instead of a fixed 40% x 70% (N-901i) | on the mini PC's 1024 x 600 panel upstream's card was 410 x 420 px: pages clipped and text ran off the edge |
| `tests/tst_cardsize.qml` | new (N-901i): QtTest checks of `cardsize.js`, run by `tests/e2e/test_nisse_setup_card.sh` | nisse's tests |
| `modules/choicesutil/applyqueue.cpp`, `modules/choicesutil/applyqueue.h` | new (N-901j): the queue behind `applyChoice` (one answer at a time, a waiting answer to the same choice replaced) | the questions page stays usable while an answer applies |
| `tests/applyqueue_test.cpp`, `tests/CMakeLists.txt` | new (N-901j): QtTest checks of the queue | nisse's tests |
| `modules/choicesutil/choicesutil.cpp`, `modules/choicesutil/choicesutil.h`, `modules/choicesutil/CMakeLists.txt` | `applyChoice` queues; new `pending` property (the choices with an answer running or waiting) (N-901j) | the page marks only the row being applied |
| `modules/choices/contents/ui/main.qml`, `modules/taskbar/contents/ui/main.qml` | the page is no longer disabled as a whole while an answer applies: a busy mark and held controls on the one row (N-901j) | Bert: the page must never grey out |
| `modules/extras/contents/ui/extras.js`, `modules/extras/contents/ui/OptionsPage.qml`, `modules/choicesutil/choiceslisting.cpp`, `tests/tst_extras.qml`, `tests/choiceslisting_test.cpp` | an option's `needs` (the options-catalog item it installs) is read from the list and the Options page ticks what the picked options need (N-901k) | picking Google Chrome as the browser opened the Options page with Chrome unticked, a pending removal |
| `modules/choicesutil/extraslisting.cpp`, `modules/choicesutil/extraslisting.h`, `modules/choicesutil/choicesutil.cpp`, `modules/choicesutil/choicesutil.h`, `modules/extras/contents/ui/extras.js`, `modules/extras/contents/ui/OptionsPage.qml`, `tests/extraslisting_test.cpp`, `tests/tst_extras.qml` | N-901l: the progress list shows a bar with the amount and time for each item that installs, asks "No progress for a minute. Still working, or stuck?" with Show Log, and has Cancel (`cancelInstall` writes the request file the install looks for; what was stopped is taken out of the answer so it is not tried again) | Bert could not tell how far an install was or whether it had stalled (first boot on the mini PC) |
| `src/components/setupmodule.h`, `src/components/setupmodule.cpp`, `src/qml/Wizard.qml`, `modules/choices/contents/ui/main.qml`, `modules/extras/contents/ui/OptionsPage.qml` | new `backEnabled` on a page: Back is greyed with Next while an install or download runs (N-901o) | Bert's install notes |
| `modules/choicesutil/choiceslisting.cpp`, `modules/choices/contents/ui/main.qml`, `tests/choiceslisting_test.cpp` | a choice may name another (`depends_on`) and is greyed out while that one is off: Sunshine's options while Sunshine is off (N-901o) | Bert's install notes |
| `modules/choices/contents/ui/main.qml` | the terms box has padding on every side and its text keeps clear of the scroll bar (N-901t) | Bert on the mini PC, 2026-12-26: the text touched the edge of the box |
| `modules/choicesutil/choiceslisting.cpp`, `modules/choices/contents/ui/main.qml`, `tests/choiceslisting_test.cpp` | an option may name the narrowest screen it works on and the words for a narrower one (`min_width`, `narrow`), shown as a warning under it while it is the answer (N-940j) | Bert picked AI Native on a 1024 pixel wide screen and nothing said it could not start |
