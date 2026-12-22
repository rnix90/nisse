# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-swap
Version:        0.1
Release:        1%{?dist}
Summary:        A disk swap file for computers with little memory
License:        GPL-2.0-or-later
BuildArch:      noarch
URL:            https://github.com/rnix90/nisse
BuildRequires:  systemd-rpm-macros
Requires:       util-linux
Requires:       btrfs-progs
%{?systemd_requires}

Source0:        nisse-swapfile
Source1:        nisse-swapfile.service
Source2:        86-nisse-swap.preset

%description
At every boot, on a computer with under 6 GB of memory, makes a swap file on the disk (as big as the memory, 4 GB at most) in addition to the compressed swap in
memory that Fedora already gives every install, at a lower priority so the compressed swap is used first. On btrfs the file is in its own subvolume (no snapshot
holds it). It does nothing on live media, when the computer already has swap on a disk, when the root is on an SD card or eMMC (swap wears them out), or when there
is not room for it, and it never fails the boot.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{SOURCE0} %{buildroot}%{_libexecdir}/nisse/nisse-swapfile
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_unitdir}/nisse-swapfile.service
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_presetdir}/86-nisse-swap.preset

%post
%systemd_post nisse-swapfile.service

%preun
%systemd_preun nisse-swapfile.service

%files
%license licenses/LICENSE
%{_libexecdir}/nisse/nisse-swapfile
%{_unitdir}/nisse-swapfile.service
%{_presetdir}/86-nisse-swap.preset

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- A swap file for computers with under 6 GB of memory, never on SD or eMMC (N-930a)
