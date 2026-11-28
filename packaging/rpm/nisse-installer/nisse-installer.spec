# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-installer
Version:        0.1
Release:        2%{?dist}
Summary:        The nisse profile for the Anaconda installer
License:        GPL-2.0-or-later
BuildArch:      noarch
Requires:       anaconda-core
Requires:       gzip
Requires:       python3

Source1:        nisse.conf
Source2:        nisse-installer-text

%description
The profile that makes the Anaconda installer treat nisse as itself.
It selects btrfs with compression and gives the system, home, log and
cache folders their own volumes, with the Fedora boot loader folder.
Anaconda picks a profile from the system identifier only, so without this
file an install of nisse fell back to another layout and failed.
It also rewrites the two phrases of the installer's page that name Fedora
so that they say nisse.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_sysconfdir}/anaconda/profile.d/nisse.conf
install -Dpm 0755 %{SOURCE2} %{buildroot}%{_libexecdir}/nisse/nisse-installer-text

%transfiletriggerin -- /usr/share/cockpit/anaconda-webui
%{_libexecdir}/nisse/nisse-installer-text || :

%posttrans
%{_libexecdir}/nisse/nisse-installer-text || :

%files
%license licenses/LICENSE
%config(noreplace) %{_sysconfdir}/anaconda/profile.d/nisse.conf
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-installer-text

%changelog
* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The installer's welcome title and disk space hint say nisse (a file trigger rewrites them in anaconda-webui's page bundle, N-516)

* Mon Nov 16 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the nisse profile (btrfs layout from the N-302 decision)
