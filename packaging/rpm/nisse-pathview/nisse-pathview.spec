# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-pathview
Version:        0.1
Release:        2%{?dist}
Summary:        Real paths and Windows-style text for nisse's Windows-like experience
License:        GPL-2.0-or-later
BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
Requires:       qt6-qtbase

%description
A small Qt library with the one translation between real paths and Windows-style
text (C:\Users\you, D:\, This PC), for a person in the Windows-like experience.
The panel, the patched kf6-kio (folder bar, file dialogs) and the patched Dolphin
(titles, tooltips) all say the same thing through it. For the Unix-like experience
it changes nothing.

%package devel
Summary:        Headers for nisse-pathview
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       qt6-qtbase-devel

%description devel
The header and pkg-config file for programs that use nisse-pathview.

%prep

%build
cmake -S %{nisse_root}/pathview -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=%{_prefix} -DCMAKE_INSTALL_LIBDIR=%{_lib}
cmake --build build

%check
cd build
QT_QPA_PLATFORM=offscreen ctest --output-on-failure

%install
DESTDIR=%{buildroot} cmake --install build
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE

%files
%license licenses/LICENSE
%{_libdir}/libnisse-pathview.so.0*

%files devel
%{_includedir}/nisse/pathview.h
%{_libdir}/libnisse-pathview.so
%{_libdir}/pkgconfig/nisse-pathview.pc

%changelog
* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- A trailing separator the person typed stays when a Windows-style path becomes a real one (the folder boxes of kf6-kio and dolphin read back what they wrote) (N-925k)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the shared translation between real paths and Windows-style text (N-925j)
