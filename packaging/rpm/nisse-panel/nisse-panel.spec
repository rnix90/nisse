# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# The panel is built straight from the repo tree with CMake; no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-panel
Version:        0.1
Release:        72%{?dist}
Summary:        nisse panel: chat with the AI that looks after this computer
License:        GPL-2.0-or-later
BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
# the sidebar is a layer-shell surface (N-415a)
BuildRequires:  layer-shell-qt-devel
# KDE's idle detection: the panel tells the quiet updater when the person is away (N-704)
BuildRequires:  kf6-kidletime-devel
# the undone changes and the undo rows of System History come from the daemon (N-311a)
Requires:       nisse-daemon >= 0.1-38
# Settings' Unlock with This Computer's Chip (N-518d) runs nisse-tpm-unlock
Requires:       nisse-boot >= 0.1-5
Requires:       kf6-kidletime
# the quiet updater's counts and the polkit action Install asks through (N-704)
Requires:       nisse-update >= 0.1-10
Requires:       qt6-qtdeclarative
# the layer-shell plugin is loaded at run time, not linked, so it is not found by the automatic dependencies
Requires:       layer-shell-qt
# the tray item's six state icons (nisse-tray-<state>-symbolic) are installed by nisse-branding from 0.2-6 (N-415)
Requires:       nisse-branding >= 0.2-6
Requires:       hicolor-icon-theme
# The desktop notice for a waiting approval is held back while a microphone is in use; that is read with pw-dump.
Requires:       pipewire-utils
# Settings changes a setup choice through pkexec and nisse-choices (N-306h)
Requires:       /usr/bin/pkexec
Recommends:     nisse-choices >= 0.1-8
# the setup banner's Open Setup button starts nisse-welcome (N-515c)
Recommends:     nisse-welcome

Source1:        nisse-panel.desktop
Source2:        nisse-panel-autostart.desktop

%description
The nisse panel, a docked sidebar on the right screen edge. It runs from
login, shows a tray item and slides out on the tray click, Meta+N, a notice
or the pointer at the edge. It has chat tabs for several sessions at once,
an approvals view, an audit log view and the active backend. It talks to
nisse-daemon over D-Bus and sends a desktop notice when an approval is
waiting and you are not looking at the panel, except while a microphone is
in use.

%prep

%build
cmake -S %{nisse_root}/panel -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=%{_prefix} -DCMAKE_SKIP_RPATH=ON
cmake --build build --target nisse-panel

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 build/nisse-panel %{buildroot}%{_bindir}/nisse-panel
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_datadir}/applications/nisse-panel.desktop
# started at login by KDE, with the sidebar closed (a second launch toggles the running one)
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-panel-autostart.desktop
# the default global shortcut (Meta+N) is read from the desktop file in this directory, as for Konsole's Ctrl+Alt+T
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_datadir}/kglobalaccel/nisse-panel.desktop
# the panel's own icon (N-409a): the three-star sparkle, at every size and scalable
install -d %{buildroot}%{_datadir}/icons
cp -a %{nisse_root}/assets/art/assistant/hicolor %{buildroot}%{_datadir}/icons/hicolor
find %{buildroot}%{_datadir}/icons/hicolor -type f -exec chmod 0644 {} +
find %{buildroot}%{_datadir}/icons/hicolor -type d -exec chmod 0755 {} +

%files
%license licenses/LICENSE
%{_bindir}/nisse-panel
%{_datadir}/applications/nisse-panel.desktop
%config(noreplace) %{_sysconfdir}/xdg/autostart/nisse-panel-autostart.desktop
%{_datadir}/kglobalaccel/nisse-panel.desktop
%{_datadir}/icons/hicolor/*/apps/nisse-assistant.*

%changelog
* Sun Dec 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-72
- What Windows programs are doing is really shown: the panel stopped asking once Claude Code was installed (N-927g)
- Approvals: the cards are no longer made anew each time the list is read, which could swallow a click on Approve
- A long Windows install says how much has arrived, and a line about a Windows program has no Open Setup button (N-927k)

* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-71
- In AI Native the panel follows the screen's width when the scale or the monitor changes

* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-70
- The terms and removal boxes in Settings have a margin on every side (N-901t)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-69
- One line at the top of every page in place of five rows: which AI answers, how free it is, what is used, and Stop All AI, which now stands out (N-901r)
- The AI's questions are answered in the chat they belong to, in plain words, with Allow and Don't Allow; the Approvals page shows the buttons at once
- Settings opens on eight groups that say what is chosen; the audit log speaks plainly and folds its filters away

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-68
- A conversation with the local model is there again after a sign-in; it looked empty although it was kept (N-923f)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-67
- Change the desktop itself from Settings while AI Native is on, with Keep? in the panel (N-940g)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-66
- OpenAI-Style Address on an api backend in Settings (N-921j)
- While Claude Code waits for a network, the card says the local model can already be asked (N-923f)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-65
- Sync in Settings: the switch and why it waits, and a code to scan when a phone or tablet is paired (N-940d)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-64
- Settings has a Network Drives part for the Unix-like experience: a button that opens the Map Network Drive window (N-929)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-63
- The tray tooltip says when the private network picked at setup is down; picking a private network in Settings opens the window that connects it (N-928)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-62
- The Set Up card asks for an Other API Key person's key until it is saved; changing Your AI in Settings clears the person's own earlier pick and opens the Set Up Your AI window (N-921g)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-61
- A trailing separator the person typed stays when a Windows-style path becomes a real one (the folder boxes of kf6-kio and dolphin read back what they wrote) (N-925k)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-60
- The Windows-style path translation is libnisse-pathview's, built into the panel from the same sources (N-925j)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-59
- The Set Up card follows the provider picked at setup (N-921g): for OpenAI, Google and xAI Grok Build it reads "Set Up Your AI" or "Sign In to NAME" and checks the program and the sign-in mark, never Claude Code; the local model and Other API Key show no card

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-58
- The chat shows that the AI is working and what it is doing, keeps the newest line in view while a reply grows (unless the person scrolled up), and says when an action waits for the person's OK, with a Review button (N-901p)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-57
- Pinned as the third column the panel is exactly a third of the screen, and goes back to its own width when unpinned (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-56
- A pinned mode for the AI Native shell: the panel stays out as the third column and reserves its width (SetPinned and Pin over D-Bus, the --pinned flag) (N-940)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-55
- Settings: an Allow Tools switch on every Ollama backend, greyed out under 7 billion parameters with the reason, and the kind gemini is now antigravity (N-923k, N-921d)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-54
- Replies from the assistant show Windows-style paths (C:\Users\you\Documents, which is /home/you/Documents) for a person in the Windows-like experience (N-925e)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-53
- Settings shows and changes a person's own experience (Windows-like or Unix-like) with no password box (N-925a)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-52
- The panel's line while Windows programs are being prepared or a missing library is being added (N-927g)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-51
- Settings offers Never Send Pictures to Claude when a local model is named for offline use, since it can be the eye (N-923e)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-50
- Settings: renaming the backend the AI steps down to offline follows it, and removing it clears the setting (N-923d)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-49
- N-921b and N-921f: Settings offers the provider kinds, says Provider account, and has a key box (to the wallet) and a DeepSeek address button for an API backend; the Eye route never offers a provider

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-48
- N-515h: a big card in the empty Chat area while Claude Code is missing or signed out, with one button that opens the setup window

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-47
- N-415c: a sidebar the pointer opened at the screen edge slides away half a second after the pointer leaves it, unless text is typed in the Ask box or a click gave it the keyboard; any other way of opening still stays open

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-46
- N-901d: the Choices section lists every stage, so a Settings-only choice (Basic Graphics Mode) shows

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-45
- Review N-812d: the tray's menu no longer resumes; a press of the panel's own controls holds off confirmed calls; the password box is not covered; a secret is saved only after the box is answered; no duplicate bubbles; the audit filters and the export are right; slow checks no longer hold up the panel; windowed mode has one instance; a clicked notice hands over the keyboard; Settings says what a saved login password can answer

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-44
- The calls the daemon confirms with the person's password wait up to two minutes for the box, not five seconds (N-812a)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-43
- A secret Claude asks for that is already saved asks before it is replaced (N-812c)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-42
- Settings' chip unlock asks for a boot menu password too, typed twice (N-518f)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-41
- Review of Milestone 2: a chip unlock helper that cannot start ends the attempt in words, and the switch stays usable

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-40
- Settings: Unlock with This Computer's Chip, shown only with an encrypted disk and a TPM 2.0 chip; on and off through pkexec, the disk passphrase on the helper's standard input (N-518d)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-39
- Export This Machine in Settings: the choices, settings, apps, passwords, keys and browser logins in one file locked with a passphrase (N-517b)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-38
- Setup in Settings: the person's own description of what to set up, run as a chat titled Setup, which the panel then shows (N-708)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-37
- The panel tells the quiet updater when the person has been away (KDE's idle detection) and offers the updates that wait for them once a day, with Install and Later (N-704)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-36
- Saved Passwords became Secrets: every secret by area without a value, nisse's own added and removed there; when Claude asks for a secret the Approvals page shows a password box (N-706)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-35
- Settings lists the AI's quiet jobs, each with its last result and a Stop button (N-701)

* Tue Dec 08 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-34
- The help buttons in Settings are nisse's own, with the help icon at a set size; most of Kirigami's drew a faint dot (N-518b)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-33
- The "nisse needs you" notice closes once every approval it announced was answered or expired (N-205a)
- Settings shows each name with a help button for its explanation instead of a paragraph; shorter empty notes (N-518a)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-32
- System History keeps an undone change, dimmed and marked Undone with no Undo button, and shows a row for each undo (N-311a)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-31
- The setup sentence says when Claude Code is not installed yet for lack of free space (N-515d)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-30
- Choices: Apply goes by what is installed now, ticks survive a refresh, arrow keys open a drop-down, and the list is read again when the sidebar opens (N-306h)
- Settings: Remove Local Model deletes the kept local model, with an administrator's password (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-29
- Under Plasma's Breeze style, which has its own wheel handler, scrolling still changed drop-downs: the panel's drop-downs now switch it off (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-28
- Scrolling no longer changes a drop-down or number box under the pointer, and the sidebar steps behind the password box of a choice change (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-27
- Settings has a Choices section: what setup asked can be changed later, after an administrator's password (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-26
- The device name hint names nobody

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-25
- The Eye setting and Never Send Pictures to Claude (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-24
- Saved Passwords in the settings (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-23
- Says AI Is Using the Screen in the tray and beside Stop All AI (N-621)

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-22
- The Claude Code line of the status banner has an Open Setup button that starts the setup window (N-515c)

* Wed Nov 25 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-21
- The audit view shows a note on a record the log redacted or cut, and says it is not the full record (N-219c)

* Sat Nov 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-20
- System history in Settings: the changes nisse made, grouped by day, each with an Undo button and a confirmation that says home and data are not covered and that the computer restarts (N-311)

* Fri Nov 20 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-19
- A tray item (a StatusNotifierItem on the session bus, N-415b): the icon follows the daemon's state (offline, needs you, paused, busy,
  unread, idle, in that order of priority), the tooltip and the menu carry the approvals count, a click slides the sidebar, and the right-click
  menu opens it, opens the approvals or pauses and resumes the AI (the kill switch). --demo-tray STATE[:N] forces a state

* Thu Nov 19 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-18
- The panel is a docked sidebar on the right screen edge (layer-shell, N-415a): one instance that starts at login, closed; the tray click,
  Meta+N, a notice click and the pointer at the edge open it; it stays open until closed and floats over windows. A second launch toggles it

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-17
- The panel's own icon is the three-star sparkle (nisse-assistant), flat and in the nisse colors; it ships the icon at every size

* Sun Nov 15 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-16
- The panel's own icon is the nisse n (a tipped hat on the wordmark's n), no longer the start button's hat

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-15
- --page N opens the panel on a page (for the screenshots in the live image)

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- Paired devices in the settings tab

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- A restored tab shows its earlier messages; a reconnect catches up on missed events; a cut-off reply no longer leaves the tab waiting

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- Waiting for connection and daemon restarting states; Claude Code not installed yet line

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- Searchable audit view with export

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- Settings tab

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- Stop all AI button and banner

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- Usage in the status bar

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- Backend picker per session tab

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- Remote access switch

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- Reload-after-reboot toggle and the library button

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- Taskbar badge: the number of approvals waiting

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Tabs for concurrent sessions (named by date and time until renamed)

* Sat Nov 14 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- Approvals view, desktop notice for a waiting approval (not while a microphone is in use)

* Thu Oct 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package
