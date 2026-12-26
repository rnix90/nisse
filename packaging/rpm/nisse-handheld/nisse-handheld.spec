# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
Name:           nisse-handheld
Version:        0.1
Release:        3%{?dist}
Summary:        Handheld mode: Steam Big Picture on its own, set up from Settings
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildArch:      noarch
Requires:       gamescope
Requires:       polkit
Requires:       plasma-login-manager
Requires:       systemd
Requires:       libnotify

Source1:        nisse-handheld-select
Source2:        nisse-handheld-setup
Source3:        nisse-handheld-session
Source4:        steamos-session-select
Source5:        nisse-handheld-rearm
Source6:        nisse-handheld-return
Source7:        nisse-handheld.desktop
Source8:        nisse-handheld-return.desktop
Source9:        nisse-handheld-rearm.desktop
Source10:       org.nisse.handheld.policy
Source11:       choice-handheld.toml

%description
Adds the Handheld session (Steam Big Picture in gamescope, with no desktop behind it) and the Handheld choice of Settings that turns it on. Steam itself is not in this package:
the options catalog installs it from RPM Fusion when Handheld is turned on. Steam's Switch to Desktop (steamos-session-select) opens the person's desktop and leaves Handheld on.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{SOURCE1} %{buildroot}%{_libexecdir}/nisse/nisse-handheld-select
install -Dpm 0755 %{SOURCE2} %{buildroot}%{_libexecdir}/nisse/nisse-handheld-setup
install -Dpm 0755 %{SOURCE3} %{buildroot}%{_libexecdir}/nisse/nisse-handheld-session
install -Dpm 0755 %{SOURCE4} %{buildroot}%{_bindir}/steamos-session-select
install -Dpm 0755 %{SOURCE5} %{buildroot}%{_libexecdir}/nisse/nisse-handheld-rearm
install -Dpm 0755 %{SOURCE6} %{buildroot}%{_libexecdir}/nisse/nisse-handheld-return
install -Dpm 0644 %{SOURCE7} %{buildroot}%{_datadir}/wayland-sessions/nisse-handheld.desktop
install -Dpm 0644 %{SOURCE8} %{buildroot}%{_datadir}/applications/nisse-handheld-return.desktop
install -Dpm 0644 %{SOURCE9} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-handheld-rearm.desktop
install -Dpm 0644 %{SOURCE10} %{buildroot}%{_datadir}/polkit-1/actions/org.nisse.handheld.policy
install -Dpm 0644 %{SOURCE11} %{buildroot}%{_datadir}/nisse/choices.d/97-handheld.toml

%files
%license licenses/LICENSE
%{_libexecdir}/nisse/nisse-handheld-select
%{_libexecdir}/nisse/nisse-handheld-setup
%{_libexecdir}/nisse/nisse-handheld-session
%{_libexecdir}/nisse/nisse-handheld-rearm
%{_libexecdir}/nisse/nisse-handheld-return
%{_bindir}/steamos-session-select
%{_datadir}/wayland-sessions/nisse-handheld.desktop
%{_datadir}/applications/nisse-handheld-return.desktop
%config(noreplace) %{_sysconfdir}/xdg/autostart/nisse-handheld-rearm.desktop
%{_datadir}/polkit-1/actions/org.nisse.handheld.policy
%{_datadir}/nisse/choices.d/97-handheld.toml

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- The notice has nisse's icon and not a blank page

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- Handheld starts by itself on the real image: its autologin was written for SDDM, and Fedora 44 signs in with Plasma Login Manager (N-940c)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Handheld mode: the session, the Settings choice, Switch to Desktop and Return to Handheld (N-940c)
