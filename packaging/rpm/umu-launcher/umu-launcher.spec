# SPDX-License-Identifier: GPL-2.0-or-later
# umu-launcher for nisse (ledger N-927a, docs/windows-compat.md): the tool that runs a Proton build outside Steam. Fedora 44 does not ship it. This
# builds upstream's pinned tag with Fedora's own pyzstd and urllib3; upstream's spec downloads with wget during the build and numbers its release by the
# date, which a reproducible repo cannot use. The build needs the network for the crates of its Rust part (./needs-network).
%global debug_package %{nil}

Name:           umu-launcher
Version:        1.4.4
Release:        1%{?dist}.nisse1
Summary:        Runs a Proton build outside Steam
# upstream's own spec and the project's LICENSE file say GPL 3 (the file is the GNU GPL version 3 text, with no "or later" in the spec)
License:        GPL-3.0-only
URL:            https://github.com/Open-Wine-Components/umu-launcher
Source0:        umu-launcher-%{version}.tar.gz
BuildRequires:  meson >= 0.54.0
BuildRequires:  ninja-build
BuildRequires:  cmake
BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  scdoc
BuildRequires:  cargo
BuildRequires:  python3-devel
BuildRequires:  python3-build
BuildRequires:  python3-installer
BuildRequires:  python3-hatchling
BuildRequires:  python3-hatch-vcs
BuildRequires:  python3-wheel
BuildRequires:  python3-pyzstd
BuildRequires:  python3-xlib
BuildRequires:  python3-urllib3
BuildRequires:  libzstd-devel
BuildRequires:  make
Requires:       python3
Requires:       python3-xlib
Requires:       python3-pyzstd
Requires:       python3-urllib3
Recommends:     python3-cbor2
Recommends:     python3-xxhash
Recommends:     libzstd

%description
umu-launcher runs a Proton build outside Steam, the way Steam would, so a Windows program that is not a Steam game gets the same fixes. nisse uses it for
Windows programs that run better under Proton than under plain Wine.

%prep
%autosetup -n umu-launcher-%{version}

%build
./configure.sh --prefix=/usr --use-system-pyzstd --use-system-urllib
make

%install
make DESTDIR=%{buildroot} PYTHONDIR=%{python3_sitelib} install
%py3_shebang_fix %{buildroot}%{_bindir}/umu-run

%files
%license LICENSE
%{_bindir}/umu-run
%{_mandir}/man*/umu*
%{python3_sitelib}/umu*

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 1.4.4-1
- First nisse build of upstream tag 1.4.4 (N-927a), with Fedora's pyzstd and urllib3
