# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-shell
Version:        0.1
Release:        19%{?dist}
Summary:        The AI Native shell: three columns instead of a desktop
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cargo
BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  kf6-kconfig-devel
BuildRequires:  systemd-rpm-macros
Requires:       plasma-workspace
Requires:       kf6-kconfig
Requires:       qt6-qtdeclarative
Requires:       kf6-kirigami
# the Applications column starts an entry with `gio launch`
Requires:       glib2
Requires:       libnotify

%description
A Plasma shell package for nisse: the applications, what needs the person, and the AI in three columns instead of a desktop with icons. The mode manager
(nisse-shell-mode) picks it, or the base desktop, from the install answer, the person's own preference and the screen width (at least 1080 pixels for AI Native).
Windows stay open while the shell is switched.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-shellmode
cd %{nisse_root}/packaging/rpm/nisse-shell/module
cmake -S . -B %{_builddir}/nisse-shell-module -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=%{_prefix}
cmake --build %{_builddir}/nisse-shell-module

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-shell-mode %{buildroot}%{_bindir}/nisse-shell-mode
shell=%{nisse_root}/packaging/rpm/nisse-shell
install -Dpm 0644 $shell/shell/org.nisse.shell/metadata.json %{buildroot}%{_datadir}/plasma/shells/org.nisse.shell/metadata.json
install -Dpm 0644 $shell/shell/org.nisse.shell/contents/defaults %{buildroot}%{_datadir}/plasma/shells/org.nisse.shell/contents/defaults
install -Dpm 0644 $shell/shell/org.nisse.shell/contents/layout.js %{buildroot}%{_datadir}/plasma/shells/org.nisse.shell/contents/layout.js
install -Dpm 0644 $shell/containment/org.nisse.columns/metadata.json %{buildroot}%{_datadir}/plasma/plasmoids/org.nisse.columns/metadata.json
install -Dpm 0644 $shell/containment/org.nisse.columns/contents/ui/main.qml %{buildroot}%{_datadir}/plasma/plasmoids/org.nisse.columns/contents/ui/main.qml
for f in metadata.json contents/ui/main.qml; do
    install -Dpm 0644 $shell/modetoggle/org.nisse.modetoggle/$f %{buildroot}%{_datadir}/plasma/plasmoids/org.nisse.modetoggle/$f
done
install -Dpm 0644 $shell/containment/org.nisse.columns/contents/config/main.xml %{buildroot}%{_datadir}/plasma/plasmoids/org.nisse.columns/contents/config/main.xml
DESTDIR=%{buildroot} cmake --install %{_builddir}/nisse-shell-module
for w in new-messages todo schedule automations; do
    for f in manifest.json Widget.qml; do
        install -Dpm 0644 $shell/widgets/$w/$f %{buildroot}%{_datadir}/nisse/shell/widgets/$w/$f
    done
done
install -Dpm 0644 $shell/kwin/nisse-watch-button/metadata.json %{buildroot}%{_datadir}/kwin/scripts/nisse-watch-button/metadata.json
install -Dpm 0644 $shell/kwin/nisse-watch-button/contents/code/main.js %{buildroot}%{_datadir}/kwin/scripts/nisse-watch-button/contents/code/main.js
install -Dpm 0644 $shell/nisse-restore-desktop.desktop %{buildroot}%{_datadir}/applications/nisse-restore-desktop.desktop
# the default global shortcut is read from the desktop file in this directory
install -Dpm 0644 $shell/nisse-restore-desktop.desktop %{buildroot}%{_datadir}/kglobalaccel/nisse-restore-desktop.desktop
# for the AI to read when it changes the desktop itself (N-940g): the columns are compiled into the module
for f in $shell/module/qml/*.qml; do install -Dpm 0644 $f %{buildroot}%{_datadir}/nisse/shell/reference/$(basename $f); done
install -Dpm 0644 $shell/choice-shell-mode.toml %{buildroot}%{_datadir}/nisse/choices.d/25-shell-mode.toml
install -Dpm 0644 $shell/nisse-shell-mode.service %{buildroot}%{_userunitdir}/nisse-shell-mode.service
install -Dpm 0644 $shell/plasma-plasmashell-prepare.conf %{buildroot}%{_userunitdir}/plasma-plasmashell.service.d/10-nisse-shell-mode.conf
install -Dpm 0644 $shell/86-nisse-shell.preset %{buildroot}%{_prefix}/lib/systemd/user-preset/86-nisse-shell.preset

%post
%systemd_user_post nisse-shell-mode.service

%preun
%systemd_user_preun nisse-shell-mode.service

%files
%license licenses/LICENSE
%{_bindir}/nisse-shell-mode
%{_datadir}/plasma/shells/org.nisse.shell
%{_datadir}/plasma/plasmoids/org.nisse.columns
%{_datadir}/plasma/plasmoids/org.nisse.modetoggle
%{_libdir}/qt6/qml/Nisse/Shell
%{_datadir}/nisse/shell/widgets
%{_datadir}/nisse/shell/reference
%{_datadir}/applications/nisse-restore-desktop.desktop
%{_datadir}/kglobalaccel/nisse-restore-desktop.desktop
%{_datadir}/kwin/scripts/nisse-watch-button
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/25-shell-mode.toml
%{_userunitdir}/nisse-shell-mode.service
%dir %{_userunitdir}/plasma-plasmashell.service.d
%{_userunitdir}/plasma-plasmashell.service.d/10-nisse-shell-mode.conf
%{_prefix}/lib/systemd/user-preset/86-nisse-shell.preset

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-19
- The notice about a narrow screen is shorter and comes after the private network's, so both fit on a small screen

* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-18
- The notice about a narrow screen waits until nisse's own first window is closed; notices have nisse's icon and not a blank page

* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-17
- AI Native on a screen that is too narrow: a notice that stays says why the Traditional Desktop is there, at the login and when the switch is pressed; setup says it where AI Native is picked

* Fri Dec 25 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-16
- The Schedule box shows what is coming up, by day, with Hide, Undo and a form to add an event; it is on by default (N-940i)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-15
- AI Native starts on an installed computer: the service that follows the choice made in setup was never enabled (N-940)
- The mode is written before Plasma's shell starts: switching it at the login crashed the shell (N-940)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- The headings of the AI Native desktop's three columns stand on one line (N-901r)
- The title-bar watch button works: it listened for a signal KWin does not have (N-940b)
- It lights only when the app really is on the watch list, not when the daemon did not answer (N-940b)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- Change This for the desktop itself: the person's own version of it, which does not outlive an update of nisse that it does not fit, and Meta+Ctrl+Backspace to bring the shipped one back (N-940g)
- The mode manager starts Plasma's shell again through its own unit (N-940g)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- Widget choices are kept by the daemon and shared with a paired phone; a message seen on another device says so and has no View or Respond here (N-940d)
- The title-bar watch button names an app the way the watch list does, so its windows are read (N-940b)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- Change This level 2: the look file (order, width shares, text size, spacing, accent) read by the Look singleton, the Applications column's Change This icon with its own Keep? bar (N-940g)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- The title-bar watch button's KWin script (a press on the pin slot becomes WatchApp or UnwatchApp, and every window's button follows the watch list); the mode manager loads it and sets the title-bar layout in AI Native (N-940b)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- The Meta key (Plasma's Activate Application Launcher) puts the cursor in the Applications filter, after minimizing any window that covers the columns (N-940h)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- The toast rule works on a live session: the window count hides minimized windows with the right filter (the other one kept only the minimized, so the count stayed 0), and Do Not Disturb is lifted by assigning undefined (its reset function cannot be called from QML); the three columns are the same width; the toast rule counts windows on every screen; New Messages buttons wrap instead of being cut off (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- The toast rule, the watch-an-app question for small computers, and the watch mode (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- Change This in the Actions column with the Keep? bar and its countdown (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- The AI Native switch: a panel icon that turns the AI Native desktop on or off (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- The three columns: applications list, the four default widgets and the Change This icon (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- The Nisse.Shell QML module: the applications list, the inbox rows and the widget loader (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The mode manager pins the nisse panel as the third column in AI Native and unpins it everywhere else (N-940)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- The AI Native shell package, its three-column containment frame, the install choice and the mode manager with its user unit (N-940)
