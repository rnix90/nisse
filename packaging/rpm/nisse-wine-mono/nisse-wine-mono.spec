# SPDX-License-Identifier: GPL-2.0-or-later
# The .NET part of nisse's own Wine (ledger N-927p): Wine Mono as WineHQ releases it, with nisse's patches, in a folder only nisse's Wine looks into. Fedora's package stays Fedora's Wine's.
# Fedora builds its own without the drawing part of WPF, because that takes LLVM's Windows compiler, and puts a stand-in there; programs with WPF windows then end before they show one.
# Here the compiler that WineHQ ships with the source does it. What the patches are for is in their heads.
%global debug_package %{nil}
%global _build_id_links none
%undefine _auto_set_build_flags
# the Windows libraries are no libraries of this system
%global __strip /bin/true
%global __brp_mangle_shebangs %{nil}
%global __provides_exclude_from ^%{_datadir}/nisse/.*$
%global __requires_exclude_from ^%{_datadir}/nisse/.*$
%global monodir %{_datadir}/nisse/wine/mono

Name:           nisse-wine-mono
Version:        11.3.0
Release:        1%{?dist}.nisse1
Summary:        Runs the .NET part of Windows programs
License:        GPL-2.0-or-later AND LGPL-2.1-only AND MIT AND BSD-4-Clause-UC AND MS-PL AND MPL-1.1
URL:            https://gitlab.winehq.org/mono/wine-mono
Source0:        wine-mono-%{version}-src.tar.xz
# nisse's own: the Windows Runtime types, and what waits for their work
Source1:        Windows.cs
Source2:        WindowsRuntimeExtensions.cs
Source3:        winrt.make
Patch1:         0001-cominterop-ref-interfaces-go-both-ways.patch
Patch2:         0002-assembly-windows-runtime-types-come-from-one-library.patch
Patch3:         0003-metadata-compare-custom-modifiers-without-loading.patch
Patch4:         0004-corlib-the-version-of-the-sorting-rules.patch
Patch5:         0005-corlib-impersonate-zero-stops-impersonating.patch
Patch6:         0006-mini-call-on-a-proxy-goes-to-the-object.patch
Patch7:         0007-System-let-Windows-check-chains-of-certificates.patch
BuildArch:      noarch
ExclusiveArch:  x86_64 noarch

BuildRequires:  autoconf
BuildRequires:  automake
BuildRequires:  bc
BuildRequires:  cmake
BuildRequires:  dos2unix
BuildRequires:  gcc-c++
BuildRequires:  gettext
BuildRequires:  libgdiplus
BuildRequires:  libtool
BuildRequires:  make
BuildRequires:  python3
BuildRequires:  python3-setuptools
BuildRequires:  wine-core
BuildRequires:  wine-devel

%description
Many Windows programs are written for .NET. This is the open source .NET that comes with Wine, built for nisse's Wine with all of its drawing part and with fixes for the programs nisse is tested with.

%prep
%autosetup -p1 -n wine-mono-%{version}
mkdir winrt
cp -p %{SOURCE1} %{SOURCE2} %{SOURCE3} winrt/
sed -i 's/GENMDESC_PRG=python/GENMDESC_PRG=python3/' mono/mono/mini/Makefile.am.in

%build
# the compiler in llvm-mingw-* and all parts are the archive's own defaults
%make_build image

%install
mkdir -p %{buildroot}%{monodir}/wine-mono-%{version}
cp -rp image/* %{buildroot}%{monodir}/wine-mono-%{version}/
find %{buildroot}%{monodir} \( -name '*.dbg' -o -name '*.pdb' -o -name '*.debug' \) -delete

%files
%license COPYING mono/LICENSE
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/wine
%{monodir}

%changelog
* Tue Dec 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.3.0-1
- nisse's own Wine Mono: the windows of WPF programs are drawn, an object asked for by reference arrives, programs find the types of the Windows Runtime,
  and three faults that stopped programs with C++ in them, Affinity and Power BI Desktop, are gone (N-927p)
