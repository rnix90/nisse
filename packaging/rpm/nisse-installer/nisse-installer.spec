# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-installer
Version:        0.1
Release:        9%{?dist}
Summary:        The nisse profile for the Anaconda installer
License:        GPL-2.0-or-later
BuildArch:      noarch
Requires:       anaconda-core
Requires:       gzip
Requires:       python3
Requires:       kwin-wayland
Requires:       kdialog
Requires:       util-linux
BuildRequires:  systemd-rpm-macros

Source1:        nisse.conf
Source2:        nisse-installer-text
Source3:        nisse-install-mode
Source4:        nisse-install-session
Source5:        nisse-install-mode.service
Source6:        83-nisse-installer.preset
Source7:        nisse-install-client
Source8:        nisse-install-notice
Source9:        nisse-installer-icon

%description
The profile that makes the Anaconda installer treat nisse as itself.
It selects btrfs with compression and gives the system, home, log and
cache folders their own volumes, with the Fedora boot loader folder.
Anaconda picks a profile from the system identifier only, so without this
file an install of nisse fell back to another layout and failed.
It also rewrites the two phrases of the installer's page that name Fedora
so that they say nisse.
It also gives the end page a Restart button.

It also carries the install-only start: with nisse.install on the kernel
line (the live ISO's Install nisse row) the live session starts one that
runs only the installer on a bare compositor, without the Plasma desktop.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_sysconfdir}/anaconda/profile.d/nisse.conf
install -Dpm 0755 %{SOURCE2} %{buildroot}%{_libexecdir}/nisse/nisse-installer-text
install -Dpm 0755 %{SOURCE3} %{buildroot}%{_libexecdir}/nisse/nisse-install-mode
install -Dpm 0755 %{SOURCE4} %{buildroot}%{_libexecdir}/nisse/nisse-install-session
install -Dpm 0755 %{SOURCE7} %{buildroot}%{_libexecdir}/nisse/nisse-install-client
install -Dpm 0755 %{SOURCE8} %{buildroot}%{_libexecdir}/nisse/nisse-install-notice
install -Dpm 0755 %{SOURCE9} %{buildroot}%{_libexecdir}/nisse/nisse-installer-icon
install -Dpm 0644 %{SOURCE5} %{buildroot}%{_unitdir}/nisse-install-mode.service
install -Dpm 0644 %{SOURCE6} %{buildroot}%{_presetdir}/83-nisse-installer.preset
install -Dpm 0644 %{nisse_root}/docs/install-only-start.md %{buildroot}%{_docdir}/nisse-installer/install-only-start.md

%post
%systemd_post nisse-install-mode.service

%preun
%systemd_preun nisse-install-mode.service

%transfiletriggerin -- /usr/share/cockpit/anaconda-webui
%{_libexecdir}/nisse/nisse-installer-text || :

%transfiletriggerin -- /usr/share/applications/liveinst.desktop
%{_libexecdir}/nisse/nisse-installer-icon || :

%posttrans
%{_libexecdir}/nisse/nisse-installer-text || :
%{_libexecdir}/nisse/nisse-installer-icon || :

%files
%license licenses/LICENSE
%config(noreplace) %{_sysconfdir}/anaconda/profile.d/nisse.conf
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-installer-text
%{_libexecdir}/nisse/nisse-install-mode
%{_libexecdir}/nisse/nisse-install-session
%{_libexecdir}/nisse/nisse-install-client
%{_libexecdir}/nisse/nisse-install-notice
%{_libexecdir}/nisse/nisse-installer-icon
%{_unitdir}/nisse-install-mode.service
%{_presetdir}/83-nisse-installer.preset
%doc %{_docdir}/nisse-installer/install-only-start.md

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- The installer starts even when the notice about BitLocker cannot run; only Not Now stops it

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- The live desktop's Install to Hard Drive icon really opens the notice first: anaconda-live's file names the installer without its folder, so the rewrite never matched (N-901s)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- Before the installer opens beside a Windows locked with BitLocker, a notice says that Windows will ask for its recovery key, and how to be ready (N-901s)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- The install-only session started the installer and ended within a second (the login manager fell back to its greeter): Anaconda's viewer script needs DISPLAY and a display in the user manager's environment. KWin now runs with Xwayland and a small client hands the display over before it starts the installer (N-901n)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- The install-only start did nothing on the real image: it only knew /etc/sddm.conf and Fedora 44 uses Plasma Login Manager (/etc/plasmalogin.conf). It now changes whichever login config has the live autologin, and writes its session file to /usr/share/wayland-sessions

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- The installer's end page offers Restart; Exit to live desktop only when the installer was opened from a live session, not from the install-only start (N-901f)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- The install-only start (N-901e): with nisse.install on the kernel line, the live autologin goes to a session of only the installer on a bare compositor, with a polkit rule for the live user and that one action

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The installer's welcome title and disk space hint say nisse (a file trigger rewrites them in anaconda-webui's page bundle, N-516)

* Mon Nov 16 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the nisse profile (btrfs layout from the N-302 decision)
