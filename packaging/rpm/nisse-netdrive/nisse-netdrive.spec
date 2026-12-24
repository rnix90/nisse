# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# The window is built here with CMake from the repo tree; no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-netdrive
Version:        0.1
Release:        1%{?dist}
Summary:        The Map Network Drive window
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
Requires:       qt6-qtdeclarative
Requires:       nisse-mounts
Requires:       nisse-experience

%description
A small window that maps a Windows share or an NFS export to a drive letter, and lists and disconnects the drives mapped already. In the Windows-like Experience it
is in the menu as Map Network Drive, in the right-click menu of folders and in the file manager's button on the taskbar; the Unix-like Experience does not show it.

%prep

%build
cmake -S %{nisse_root}/netdrive -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=%{_prefix} -DCMAKE_SKIP_RPATH=ON
cmake --build build --target nisse-netdrive

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 build/nisse-netdrive %{buildroot}%{_bindir}/nisse-netdrive
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-netdrive/nisse-netdrive.desktop %{buildroot}%{_datadir}/applications/nisse-netdrive.desktop
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-netdrive/nisse-map-network-drive.desktop %{buildroot}%{_datadir}/nisse/netdrive/nisse-map-network-drive.desktop
install -Dpm 0755 %{nisse_root}/packaging/rpm/nisse-netdrive/40-network-drive %{buildroot}%{_libexecdir}/nisse/experience.d/40-network-drive

%files
%license licenses/LICENSE
%{_bindir}/nisse-netdrive
%{_datadir}/applications/nisse-netdrive.desktop
%{_datadir}/nisse/netdrive/nisse-map-network-drive.desktop
%{_libexecdir}/nisse/experience.d/40-network-drive

%changelog
* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- The Map Network Drive window, its menu entry, right-click action and taskbar action for the Windows-like experience (N-901q)
