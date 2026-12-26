# SPDX-License-Identifier: GPL-2.0-or-later
# This spec is nisse's. It is modeled on Fedora's plasma-setup spec (same build requirements and file list); the program it
# builds is the nisse fork of KDE Plasma Setup in forks/nisse-setup (see forks/nisse-setup/UPSTREAM.md).
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

%global qt6_minver 6.6.0
%global kf6_minver 6.5.0

# KDE's internal names stay (QML module URIs, the translation catalogue): only system-visible names were renamed.
%global orgname org.kde.plasmasetup
%global setupname org.nisse.setup

# https://docs.fedoraproject.org/en-US/packaging-guidelines/#_compiler_flags
%global _hardened_build 1

# Build from the fork in this repository, not from a tarball.
%global _vpath_srcdir %{nisse_root}/forks/nisse-setup

Name:           nisse-setup
Version:        0.1
Release:        29%{?dist}
Summary:        nisse's first-boot setup wizard (a fork of KDE Plasma Setup)
License:        (GPL-2.0-or-later or GPL-3.0-or-later) and GPL-2.0-or-later and GPL-3.0-or-later and (LGPL-2.0-or-later or LGPL-3.0-or-later) and (LGPL-2.1-or-later or LGPL-3.0-or-later) and LGPL-2.1-or-later and BSD-2-Clause and CC0-1.0
URL:            https://github.com/rnix90/nisse

Source1:        86-nisse-setup.preset

BuildRequires:  cmake(Qt6Core) >= %{qt6_minver}
BuildRequires:  cmake(Qt6Gui) >= %{qt6_minver}
BuildRequires:  cmake(Qt6Qml) >= %{qt6_minver}
BuildRequires:  cmake(Qt6QuickControls2) >= %{qt6_minver}
BuildRequires:  cmake(Qt6Svg) >= %{qt6_minver}
BuildRequires:  cmake(Qt6Widgets) >= %{qt6_minver}
BuildRequires:  cmake(Qt6DBus) >= %{qt6_minver}
BuildRequires:  cmake(KF6I18n) >= %{kf6_minver}
BuildRequires:  cmake(KF6Package) >= %{kf6_minver}
BuildRequires:  cmake(KF6Auth) >= %{kf6_minver}
BuildRequires:  cmake(KF6CoreAddons) >= %{kf6_minver}
BuildRequires:  cmake(KF6Config) >= %{kf6_minver}
BuildRequires:  cmake(KF6Screen)
BuildRequires:  cmake(LibKWorkspace)
BuildRequires:  cracklib-devel
BuildRequires:  extra-cmake-modules >= %{kf6_minver}
BuildRequires:  gcc-c++
BuildRequires:  git-core
BuildRequires:  systemd-rpm-macros
BuildRequires:  kf6-rpm-macros
BuildRequires:  libappstream-glib
BuildRequires:  qt6qml(org.kde.plasma.private.kcm_keyboard)
%{?systemd_requires}

# Import From Another nisse (N-517b) runs nisse-machine
Requires:       nisse-daemon >= 0.1-40
# Unlock with This Computer's Chip (N-518d) runs nisse-tpm-unlock
Requires:       nisse-boot >= 0.1-5
Requires:       qt6qml(org.kde.plasma.private.kcm_keyboard)
Requires:       dbus-common
Requires:       kf6-filesystem
Requires:       kf6-kauth
# The landing page wallpaper and the look a new user gets (the two places nisse patches, forks/nisse-setup/NISSE-PATCHES.md)
Requires:       nisse-wallpaper
Requires:       nisse-lookandfeel
# the choices page lists with --no-current (N-306f)
Requires:       nisse-choices >= 0.1-5

# nisse-setup replaces KDE's wizard: other packages that need plasma-setup stay satisfied
Provides:       plasma-setup = 6.8.3
Provides:       plasma-setup%{?_isa} = 6.8.3
Obsoletes:      plasma-setup < 7

ExcludeArch:    %{ix86}

# Do not check .so files in an application-specific library directory
%global __provides_exclude_from ^%{_kf6_qmldir}/org/kde/plasmasetup/.*\\.so.*$

%description
The wizard that runs once at the first start of an installed nisse system,
before the login screen: language, keyboard, network, time zone, the
computer's name and the first user, who joins the administrator group. It is a
fork of KDE Plasma Setup with nisse's look, so a new user gets nisse's
wallpaper and theme. It runs as a special user that a polkit rule allows to
run a small root helper. It shows the choices that installed packages
declare, such as how administrator rights work, and writes
/etc/nisse-setup-done when it finishes so that it never runs again.

%prep

%build
# nisse's own tests run from tests/e2e (they need the real engine), not in the package build
%cmake_kf6 -DBUILD_TESTING=OFF
%cmake_build

%install
%cmake_install
%find_lang %{orgname} --all-name
rm -fv %{buildroot}%{_kf6_libdir}/libcomponentspluginplugin.a
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_presetdir}/86-nisse-setup.preset
mkdir -p licenses
cp -p %{_vpath_srcdir}/LICENSES/* licenses/

%preun
%systemd_preun nisse-setup.service

%post
%systemd_post nisse-setup.service

%postun
%systemd_postun nisse-setup.service

%files -f %{orgname}.lang
%license licenses/*
%config(noreplace) %{_sysconfdir}/xdg/nissesetuprc
%{_libexecdir}/nisse-setup*
%{_kf6_libexecdir}/kauth/nisse-setup*
%{_kf6_qmldir}/org/kde/plasmasetup/
%{_kf6_plugindir}/packagestructure/plasmasetup.so
%{_kf6_datadir}/plasma/packages/%{orgname}.*/
%{_kf6_datadir}/plasma/packages/%{setupname}.*/
%{_kf6_qmldir}/org/nisse/
%license %{_kf6_datadir}/plasma/packages/%{orgname}.finished/contents/ui/konqi-calling.png.license
%{_unitdir}/nisse-setup*
%{_sysusersdir}/nisse-setup*
%{_tmpfilesdir}/nisse-setup*
%{_presetdir}/86-nisse-setup.preset
%{_datadir}/dbus-1/*/%{setupname}.*
%{_datadir}/polkit-1/actions/%{setupname}.*
%{_datadir}/polkit-1/rules.d/nisse-setup*
%{_datadir}/qlogging-categories6/plasmasetup.categories
%{_datadir}/nisse-setup/

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-29
- An option that needs a wider screen than this one says so in a warning under it (AI Native)
- The terms box on the questions page has a margin on every side and keeps clear of its scroll bar, as the options page already did; on both the text lines up with the title (N-901t)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-28
- The setup account starts none of the five newer programs meant for a person (experience, graphics and hardware notices, handheld, private network) nor the shell mode service, and its desktop is always the plain one

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-27
- Back is greyed with Next while an install or download runs; a choice that depends on another (Sunshine's options) is greyed out while that one is off (N-901o)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-26
- N-901l: the Options page shows progress, a stall question with the log, and Cancel for the item being installed

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-25
- N-901k: the Options page ticks what the earlier picks need (picking Google Chrome as the browser opens it with Chrome ticked)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-24
- N-901j: the questions page no longer greys out while an answer applies: answers queue (one at a time) and only the row being applied shows a busy mark and is held

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-23
- N-901i: the wizard's page card is at least 36 x 30 grid units (upstream's 40% x 70% was 410 x 420 px on the mini PC's 1024 x 600 panel); the Taskbar Apps list is a Tab stop with arrow keys and Space (its rows took no focus, so a keyboard could not reach them)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-22
- N-901g and N-901i: the Begin Setup button has no Plasma logo and the landing page says Powered by Fedora; the Taskbar Apps page has one scroll bar (its list fills the page) and the terms dialog has padding and keeps its text clear of the scroll bar

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-21
- Review N-812d: the helper waits as long as the slowest choice apply, a refused answer is not shown as chosen, and the pages show they are busy

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-20
- The chip unlock page asks for a boot menu password too, typed twice, and hands it to nisse-tpm-unlock (N-518f)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-19
- Review of Milestone 2: the import and chip unlock helpers are waited for to the end and a wait that runs out is a failure, never a success

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-18
- Unlock with This Computer's Chip: a page after the import page, shown only with an encrypted disk and a TPM 2.0 chip; the disk passphrase goes straight to nisse-tpm-unlock (N-518d)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-17
- Import From Another nisse only stages the file and fills in the choices: setup creates the account only when it ends, so the apps, keys, settings and passwords come in at the person's first login (N-517b)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-16
- Import From Another nisse: a page after the keyboard page that brings another nisse's choices, apps, keys and settings over and seals its passwords for the first login (N-517b)

* Tue Dec 08 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-15
- An option the machine already has starts ticked, so the browser chosen earlier in setup is not a pending removal (N-306j)

* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- The setup account's hidden autostart entries are plain 0644 files (N-310a)

* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- The choices page shows a failed choice's message where it can be seen; the options pages no longer blame the network (N-306i)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- The choices, options, boards and taskbar pages show each name with a help button for its explanation, not a paragraph under it (N-518a)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- The box that shows an option's terms opens and wraps its text, and tabbing really keeps the focused control in view: both sat outside the window (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- A page whose list fails to load says so and offers Try Again instead of disappearing, and tabbing keeps the focused control in view (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- The choices page asks for Accept before applying an option that carries terms, the local eye model (N-621)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- The setup's temporary account starts nothing meant for a person: no nisse autostart or service, no Claude Code download, no KDE Connect, no update notifier (N-306g)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- The choices page lists without running status commands: one of them asked for a password, the list timed out and a fresh install showed no choices (N-306f)
- The choices, options, boards and taskbar pages can be scrolled: everything below the first screenful was out of reach (N-306f)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- The development boards page (org.nisse.setup.boards, weight 155): the options page made a component (OptionsPage) that serves both the proprietary options and the board families, each with its own choice and menu of the catalog; the board families are ticked from the answer, so ESP32 starts ticked (N-514a)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- The first user the wizard creates joins dialout as well as wheel, so development boards on serial ports work in every kind of session (N-514)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- The proprietary and third-party options page (org.nisse.setup.extras, weight 160, after the choices page and before the taskbar page): a checkbox per option from `nisse-extras list` with its source, license and terms, an Accept dialog for the ones that carry a license, an Install Selected button that applies the answer in the background, and a progress list (N-507d); the taskbar page lists only the taskbar pins choice

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- The taskbar page (org.nisse.setup.taskbar, weight 170, after the choices page): a checkbox per installed app for a multi choice, listed when the page opens (N-508c); the root helper passes an empty value and a list of up to 4096 characters on to the engine

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The choices page (org.nisse.setup.choices, weight 150) and the root helper action org.nisse.setup.setchoice that records and applies one install choice through nisse-choices (N-306e)

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the nisse fork of KDE Plasma Setup 6.8.3 (forks/nisse-setup), with nisse's look and nisse-owned system names (N-306d)
