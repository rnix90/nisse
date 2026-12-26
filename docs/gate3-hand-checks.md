# GATE 3 hand checks (N-313)

Everything here needs a real mouse, a real keyboard or an ear, so no harness can do it: synthetic clicks never land in these
virtual machines. The automated parts of the gate (ISO contents, screenshot regression, install-to-disk, the six real-machine tests,
the panel and daemon tests) are reported in the ledger entry of N-313.

**The three machines below were deleted on 2026-12-26 to free the disk.** `tools/vm/handcheck_prepare.sh` makes new ones from a fresh install.

Three machines are used. LIVE runs the newest ISO; HISTORY and BROKEN are installed disks of the same ISO, made by `tools/vm/handcheck_prepare.sh` (from Git Bash in the repo; each opens a window; `--audio` plays the sounds through
the host's speakers):

- **LIVE** boots the ISO itself: a fresh desktop, nothing installed. Used for the sidebar, the tray, the sound theme and the badge.

      tools/vm/run-vm.sh D:/nisse-build-vm/handcheck-1208/live.qcow2 --iso D:/nisse-build-vm/out/nisse-live.iso --audio

- **HISTORY** is a copy of the disk the install-to-disk test made, with two real package changes in its history. Used for System
  history and Undo (steps 15 to 19).

      tools/vm/run-vm.sh D:/nisse-build-vm/handcheck-1208/history.qcow2 --audio

- **BROKEN** is the same disk with an update applied that fails its own health check after the restart. Used for the watchdog's
  countdown notice (steps 20 to 23). Boot it, then log in within about three minutes (see that section).

      tools/vm/run-vm.sh D:/nisse-build-vm/handcheck-1208/broken.qcow2 --audio

On the two installed machines log in as the user the harness made (the name and password are in `D:/nisse-build-vm/inst-1208/harness-login.txt`;
a throwaway virtual machine). The disks are copies: closing a window and starting again from the same file continues where it
left off. To repeat a step from the start, copy both files of that machine back from `D:/nisse-build-vm/handcheck-1208/pristine/`.
Both disks are layers on `D:/nisse-build-vm/inst-1208/target.qcow2`, so that file has to stay where it is.

A mouse that is captured by a VM window is released with Ctrl+Alt+G.

To raise the approval notice for steps 12 and 13, open Konsole in the LIVE machine and paste this one line:

    busctl --user call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1 RequestApproval sssss "" "demo" "Bash" "Bash: git push origin main (outbound)" "{}"

## LIVE: the sidebar (N-415a)

| # | Do | Expect |
|---|---|---|
| 1 | Press Meta+N | the nisse sidebar slides in from the right edge |
| 2 | Type a few words | they appear in the chat input |
| 3 | Press Escape | the sidebar slides out |
| 4 | Click the pinned nisse icon in the taskbar (the sparkle) | the sidebar slides in; click again, it slides out |
| 5 | Open it, click into the chat field and type | the letters land in the chat |
| 6 | Push the pointer against the right edge of the screen | the sidebar shows (and it does not take the keyboard) |

## LIVE: the tray item (N-415b)

| # | Do | Expect |
|---|---|---|
| 7 | Click the nisse icon in the system tray | the sidebar slides in; click again, it slides out |
| 8 | Slide it in with the tray icon, then type | the letters reach the chat (the click's activation token) |
| 9 | Right-click the tray icon | a menu with **Open nisse**, **Pause AI** (and **Approvals (N)** while something waits) |
| 10 | Choose **Pause AI** | the tray icon changes to the paused look; the menu now says **Resume AI** |
| 11 | Choose **Resume AI** | the icon is back to idle |

## LIVE: notices, badge and sound (N-414)

| # | Do | Expect |
|---|---|---|
| 12 | Raise an approval notice with the command above, then click it | the sidebar opens on the Approvals page |
| 13 | Look at the pinned nisse icon while an approval waits | a small number badge |
| 14 | Listen: log in, log out, a needs-you notice, an error, a volume key | six sounds in the plucked-wood voice, two semitones down; tell me which you like and which you do not |

## INSTALLED: System history and Undo (N-311)

| # | Do | Expect |
|---|---|---|
| 15 | Open the panel, then Settings, then open **Undo System Changes** | rows for the package changes made in the preparation, newest first, grouped by day |
| 16 | Click **Undo** on the older row | the confirmation: what is undone, that home and data are not covered, that the computer restarts right away |
| 17 | Click **Cancel** | back to the list, nothing changed |
| 18 | Click **Undo** again and then **Undo and Restart** | the machine restarts and comes back with the package gone; Undo System Changes still lists that change, dimmed and marked Undone with no Undo button, under a new top row "Undo, 1 Change Undone" (N-311a) |
| 19 | `sudo nisse-sudo-mode limited`, open System history, press Undo and restart | the list opened without a password box; the Undo opens the password popup |

## INSTALLED: the watchdog's countdown notice (N-310)

The machine is prepared with an update that fails its own health check. The check fails at once, so the 60-second countdown
starts about 25 seconds after power-on; a check that hangs instead is given up after 180 seconds. Since N-310a a failed update is always
undone, so step 20 is seen only by someone already logged in.

| # | Do | Expect |
|---|---|---|
| 20 | Log in at once and wait (or watch with nisse-screen) | if logged in in time: a critical warning that the update failed its checks and is undone in 60 seconds, save your work, with no button (N-310a) |
| 21 | (dropped by N-310a: there is no Keep the Update button) | |
| 22 | Restart the machine, log in, and this time do not click | after 60 seconds the machine undoes the update and restarts |
| 23 | Log in again | one notice, once: nisse undid the last update, why, and that your files were not changed |

## Added with the setup and look tasks (N-515a, N-515c, N-517)

These need your own Claude account and a network, so they cannot be scripted. Steps 24 to 28 and 31 are on the LIVE machine; 29, 30 and 32 to 34 need an
installed machine (install with the installer, then go through the first-boot setup).

| # | Do this | You should see |
|---|---|---|
| 24 | On the LIVE desktop, double-click Install Claude Code (beside Install to Hard Drive) | a window called Claude Code Setup opens on step 1, with a note that this session runs from memory; the taskbar shows the nisse icon for it |
| 25 | Press Install Claude Code | the headline changes through "Checking the installation", "Downloading and installing Claude Code" and "Setting up the launcher" with a moving bar (no percentage); then step 2, Sign In |
| 26 | Press Sign In | your browser opens the Claude sign-in page once (not twice) and the window shows the link, Open Link, Copy Link and a box for the code |
| 27 | Paste a wrong code, then the right one from the page | the wrong one says it did not work and keeps the box; the right one ends on "You are signed in." with your account |
| 28 | Press Sign Out | back to step 2, signed out |
| 29 | On an installed machine with Claude Code missing or signed out, log in twice | the window opens at the first login only, never at the second |
| 30 | Start the installed machine with `tools/vm/run-vm.sh DISK.qcow2 --ssh 2222`. In the first-boot setup tick Enable SSH Login and mark the network as trusted (SSH only listens on a trusted network), finish, and put your public key in `~/.ssh/authorized_keys` in the guest (`tools/vm/serve_scripts.sh` can hand it a short script). Then on this computer try `ssh -p 2222 NAME@127.0.0.1` with the key, and with `-o PubkeyAuthentication=no` | the key works, the password is refused |
| 31 | On the LIVE machine open Install to Hard Drive and go through every page of the installer (language, date and time, installation method, storage, account, review), and watch the taskbar while it runs | every page is dark with the Ember orange header and no stock blue anywhere; the running installer has an icon on the taskbar (if it has none, say so: that is N-516b) |
| 32 | In the first-boot setup, on the choices page, pick Firefox under Web Browser and wait | the page waits while Firefox downloads, then goes on; on the desktop Firefox is installed and a web link (for example from Konsole: xdg-open https://example.org) opens in it |
| 33 | On the Extra Software page tick Cisco OpenH264 and press Install Selected; on the Development Boards page leave ESP32 ticked and press Install Selected | the progress list moves item by item; both pages let you go on when done; afterwards, in a new terminal, `get_idf` then `idf.py --version` works |
| 34 | After the first login | the Welcome to nisse tour opens once, its Sign In to Claude page has a button that opens the setup window, and nothing else opens at the same time |

## Results, 2026-12-08 (live ISO of 2026-12-08; a fresh install from it), by nisse-screen

| Steps | Result | Note |
|---|---|---|
| 27 | ok | a short code: "That code did not work." and the box stays; a refused full code: back to Sign In with "That code was not accepted. Press Sign In to get a new code." (N-515f) |
| 31 | ok | the last page has no Fedora feedback block (N-516d) |
| 32 | ok | Firefox was installed by the Web Browser choice (N-306i); then the options page held Next for a pending removal of it (N-306j, fixed after) |
| 33 | ok | ESP32 installed from the boards page; `get_idf` then `idf.py --version` says ESP-IDF v5.5.6 |
| 34 | ok | the tour alone at the first login (N-515g) |

## Results, 2026-12-07 (live ISO of 2026-12-07; HISTORY and BROKEN from handcheck-1207b)

Done by Claude at Bert's request, through nisse-screen inside each guest (its own pointer and keyboard, so the clicks land where
QEMU's do not), judged from screenshots. The big flows only (Bert, 2026-12-04). Each installed disk ran on a throwaway overlay.

| Steps | Result | Note |
|---|---|---|
| 24 | ok | the window opens on step 1 with the memory note and its own taskbar icon |
| 25 | ok | it installed in the live session, with the moving bar (N-515d fixed) |
| 26 | ok | one browser window, the sign-in page loaded, no wallet box and no kwalletd (N-515e fixed) |
| 27 | wrong | a wrong code returned to "not signed in" without a word and dropped the box (N-515f); the real sign-in was not tried (Bert's account) |
| 31 | ok | every page dark with the Ember header, switched-off fields dark (N-516a fixed), installed to an empty disk; the last page still shows Fedora's feedback QR code and link (N-516d) |
| 32 | wrong | Firefox was not installed: nisse-extras gives dnf a "--" that dnf5 refuses, and the choices page went on without a word (N-306i) |
| 33 | wrong | ESP32: the same dnf failure; the page said "Not everything could be installed" and blamed the network (N-306i) |
| 34 | wrong | the tour and the Claude Code Setup window open together at the first login, a race between the two autostarts (N-515g), seen on all three disks |
| 29 | ok | the second login opened nothing |
| 15-18 | ok | two rows under Yesterday, the confirmation, Cancel, then Undo and Restart: the package is gone and the list shows "Undo, 2 Changes Undone" with both rows dimmed and Undone (N-311a fixed) |
| 20-21 | wrong | cannot be seen: a failing check fails at once, so the countdown runs out about 85 seconds after power-on, before anyone can log in (N-310a) |
| 22 | ok | after 60 seconds the update was undone and the machine restarted by itself |
| 23 | ok | the notice was sent once at the next login (the person's marker holds the rollback time); it was gone before the first picture |

Also seen: the hand test disks were made before their first boot, so every undo also goes back before the first-boot setup, which
runs again (N-313b). Under WHPX a guest restart hangs the VM, as `tools/vm/vmserver.py` says; each restart was a power-cycle.

## Results, 2026-12-04 (live ISO of 2026-11-28; HISTORY from the 2026-11-21 install)

| Steps | Result | Note |
|---|---|---|
| 1-5, 7-13 | ok | |
| 6 | unclear | the pointer would not hold the screen edge in a VM window |
| 14 | ok | the sounds are liked |
| 15-17 | ok | |
| 18 | wrong | the undo worked after a power cycle, but the list looked unchanged (N-311a) and the notice text was false (N-311b) |
| 19-23 | not run | |
| 24 | ok | |
| 25 | wrong | no room left in the live session (N-515d); passed with a workaround |
| 26 | wrong | a KDE Wallet box held the sign-in page blank (N-515e) |
| 27 | ok | real sign-in; a wrong code was not tried |
| 28 | ok | |
| 29 | not run | |
| 30 | blocked | no choices in the first-boot setup (N-306f), and the VM takes no incoming connection (N-313a) |
| 31 | wrong | switched-off fields are mid-grey (N-516a); the taskbar icon is there (N-516b) |
| 32 | blocked | N-306f |
| 33 | not run | |
| 34 | ok | |

Also seen: a black rectangle over the boot screen, live and installed (N-502d). The first LIVE window stopped responding once and Windows closed it; it
did not happen again and the cause is not known.

Report each number as ok, wrong or unclear, with a word about what you saw. A wrong one is reopened as a lettered task and the gate
stays open until it passes.
