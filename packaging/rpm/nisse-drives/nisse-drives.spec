# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-drives
Version:        0.1
Release:        2%{?dist}
Summary:        Drive letters for the Windows-like experience
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cargo
BuildRequires:  gcc
Requires:       nisse-experience
Requires:       util-linux

%description
In the Windows-like Experience the disks of this computer get drive letters: C: is the system disk, then one letter per disk, remembered across restarts. A letter
is only a view: the real mount points and folders do not change. The letters are shown in a This PC folder of links and in the file manager's Places. In the Unix-like
Experience none of it is there. The computer's own boot partitions are not listed as drives in either.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-drives

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-drive-letters %{buildroot}%{_bindir}/nisse-drive-letters
install -Dpm 0755 %{nisse_root}/packaging/rpm/nisse-drives/20-drive-letters %{buildroot}%{_libexecdir}/nisse/experience.d/20-drive-letters
install -Dpm 0755 %{nisse_root}/packaging/rpm/nisse-drives/nisse-system-partition-hint %{buildroot}%{_libexecdir}/nisse/nisse-system-partition-hint
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-drives/90-nisse-system-partitions.rules %{buildroot}%{_udevrulesdir}/90-nisse-system-partitions.rules

%files
%license licenses/LICENSE
%{_bindir}/nisse-drive-letters
%{_libexecdir}/nisse/experience.d/20-drive-letters
%{_libexecdir}/nisse/nisse-system-partition-hint
%{_udevrulesdir}/90-nisse-system-partitions.rules

%changelog
* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The partitions /boot and /boot/efi are mounted from are not listed as drives (a udev rule and a fstab-reading helper), so the 2 GB boot partition no longer shows in the file manager (N-901q)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Drive letters for the Windows-like experience: C: the system disk, then one letter per disk, remembered; a This PC folder of links and lines in Places, all gone again in the Unix-like one (N-925b)
