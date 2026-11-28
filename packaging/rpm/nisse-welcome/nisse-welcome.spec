# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Built straight from the repo tree with CMake; no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-welcome
Version:        0.1
Release:        1%{?dist}
Summary:        The Claude Code setup window
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
Requires:       qt6-qtdeclarative
# the install step runs nisse-fetch-claude
Requires:       nisse-firstboot
Recommends:     nisse-panel

Source1:        nisse-claude-setup.desktop
Source2:        nisse-claude-setup-autostart.desktop
Source3:        nisse-install-claude-code.desktop
Source4:        nisse-live-desktop.desktop
Source5:        nisse-live-desktop

%description
A small window with three steps: install Claude Code, sign in to it, and see
that it is ready. It works without the nisse daemon or the panel. It opens by
itself at the first login while Claude Code is missing or signed out, once, and
by hand from the menu, from the panel's status line or from the live desktop.

%prep

%build
cmake -S %{nisse_root}/welcome -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=%{_prefix} -DCMAKE_SKIP_RPATH=ON
cmake --build build --target nisse-welcome

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 build/nisse-welcome %{buildroot}%{_bindir}/nisse-welcome
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_datadir}/applications/nisse-claude-setup.desktop
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-claude-setup-autostart.desktop
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_datadir}/nisse/live/nisse-install-claude-code.desktop
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-live-desktop.desktop
install -Dpm 0755 %{SOURCE5} %{buildroot}%{_libexecdir}/nisse/nisse-live-desktop

%files
%license licenses/LICENSE
%{_bindir}/nisse-welcome
%{_datadir}/applications/nisse-claude-setup.desktop
%{_sysconfdir}/xdg/autostart/nisse-claude-setup-autostart.desktop
%{_sysconfdir}/xdg/autostart/nisse-live-desktop.desktop
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/live
%{_datadir}/nisse/live/nisse-install-claude-code.desktop
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-live-desktop

%changelog
* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the Claude Code setup window (install, sign in, ready), its login autostart and the live desktop's Install Claude Code icon (N-515c, N-515a)
