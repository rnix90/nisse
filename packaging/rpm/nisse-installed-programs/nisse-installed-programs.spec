# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# The window is built here with CMake from the repo tree; no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-installed-programs
Version:        0.1
Release:        1%{?dist}
Summary:        The Installed Programs window
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
Requires:       qt6-qtdeclarative
Requires:       nisse-programs
Requires:       nisse-experience

%description
A small window that lists the programs installed on this computer, with a search field, and removes the ones the person added (what came with nisse stays, with the reason
under it). In the Windows-like Experience it is in the menu as Installed Programs; the Unix-like Experience does not show it.

%prep

%build
cmake -S %{nisse_root}/programs -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=%{_prefix} -DCMAKE_SKIP_RPATH=ON
cmake --build build --target nisse-installed-programs

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 build/nisse-installed-programs %{buildroot}%{_bindir}/nisse-installed-programs
install -Dpm 0644 %{nisse_root}/packaging/rpm/nisse-installed-programs/nisse-installed-programs.desktop %{buildroot}%{_datadir}/applications/nisse-installed-programs.desktop
install -Dpm 0755 %{nisse_root}/packaging/rpm/nisse-installed-programs/30-installed-programs %{buildroot}%{_libexecdir}/nisse/experience.d/30-installed-programs

%files
%license licenses/LICENSE
%{_bindir}/nisse-installed-programs
%{_datadir}/applications/nisse-installed-programs.desktop
%{_libexecdir}/nisse/experience.d/30-installed-programs

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- The Installed Programs window and its menu entry for the Windows-like experience (N-925h)
