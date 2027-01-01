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
Release:        7%{?dist}.nisse1
Summary:        Runs the .NET part of Windows programs
License:        GPL-2.0-or-later AND LGPL-2.1-only AND MIT AND BSD-4-Clause-UC AND MS-PL AND MPL-1.1
URL:            https://gitlab.winehq.org/mono/wine-mono
Source0:        wine-mono-%{version}-src.tar.xz
# nisse's own: the Windows Runtime types, and what waits for their work
Source1:        Windows.cs
Source2:        WindowsRuntimeExtensions.cs
Source3:        winrt.make
# OLE DB: Microsoft's library for newer versions of .NET, and what is needed to build it here
Source4:        corefx-3.1.32.tar.gz
Source5:        oledb.make
Source6:        oledb-texts.py
Source7:        OleDbFormat.cs
Source8:        OleDbForwards.cs
Source9:        directory.make
Source10:       directory.cs
# WCF: Microsoft's own, of which Mono carries the code, with the texts of its version for newer .NET
Source11:       wcf.make
Source12:       wcf-prepare.py
Source13:       wcf.cs
Source14:       wcf-measured.resx
Source15:       Strings.resx
Patch1:         0001-cominterop-ref-interfaces-go-both-ways.patch
Patch2:         0002-assembly-windows-runtime-types-come-from-one-library.patch
Patch3:         0003-metadata-compare-custom-modifiers-without-loading.patch
Patch4:         0004-corlib-the-version-of-the-sorting-rules.patch
Patch5:         0005-corlib-impersonate-zero-stops-impersonating.patch
Patch6:         0006-mini-call-on-a-proxy-goes-to-the-object.patch
Patch7:         0007-System-let-Windows-check-chains-of-certificates.patch
Patch8:         0008-System.Data-OLE-DB-is-Microsofts-own-library.patch
Patch9:         0009-corlib-cultures-that-are-not-in-the-table.patch
Patch10:        0010-cominterop-what-Internet-Explorer-gives-to-a-listener.patch
Patch11:        0011-cominterop-objects-that-describe-themselves.patch
Patch12:        0012-corlib-call-objects-of-COM-by-name.patch
Patch13:        0013-corlib-foreach-dynamic-and-the-texts-of-mscorlib.patch
Patch14:        0014-PresentationNative-break-lines-by-the-widths-that-are-drawn.patch
Patch15:        0015-System.ServiceProcess-how-a-service-is-started.patch
Patch16:        0016-corlib-the-evidence-of-an-assembly.patch
Patch17:        0017-corlib-a-culture-that-was-serialized.patch
Patch18:        0018-System.DirectoryServices-are-Microsofts-own-libraries.patch
Patch19:        0019-cominterop-events-of-COM-without-a-library.patch
Patch20:        0020-cominterop-interfaces-that-can-only-be-called-late.patch
Patch21:        0021-cominterop-release-in-the-thread-of-the-object.patch
Patch22:        0022-System-the-counters-of-processes.patch
Patch23:        0023-corlib-overlapped-calls-to-Windows.patch
Patch24:        0024-System.Core-sets-of-performance-counters.patch
Patch25:        0025-System.Configuration-sections-with-collections.patch
Patch26:        0026-corlib-what-a-program-may-do.patch
Patch27:        0027-System-extended-protection.patch
Patch28:        0028-marshal-critical-handles.patch
Patch29:        0029-friends-of-WCF.patch
Patch30:        0030-System.Net-HttpListener-as-on-Windows.patch
Patch31:        0031-WCF-is-Microsofts-own.patch
Patch32:        0032-certificates-with-handles-of-Windows.patch
Patch33:        0033-Environment.UserInteractive-as-on-Windows.patch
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
BuildRequires:  wine-common
BuildRequires:  wine-core
BuildRequires:  wine-devel

%description
Many Windows programs are written for .NET. This is the open source .NET that comes with Wine, built for nisse's Wine with all of its drawing part and with fixes for the programs nisse is tested with.

%prep
%setup -q -n wine-mono-%{version}
mkdir oledb
tar -C oledb --strip-components=1 -xzf %{SOURCE4} corefx-3.1.32/LICENSE.TXT corefx-3.1.32/src/System.Data.OleDb/src corefx-3.1.32/src/Common/src/Interop/Windows/Interop.Libraries.cs \
    corefx-3.1.32/src/Common/src/System/Data/Common/MultipartIdentifier.cs
cp -p %{SOURCE5} %{SOURCE6} %{SOURCE7} %{SOURCE8} oledb/
mkdir directory
tar -C directory --strip-components=1 -xzf %{SOURCE4} corefx-3.1.32/src/System.DirectoryServices/src corefx-3.1.32/src/System.DirectoryServices.Protocols/src
cp -p %{SOURCE9} %{SOURCE10} directory/
mkdir wcf
cp -p %{SOURCE11} %{SOURCE12} %{SOURCE13} %{SOURCE14} %{SOURCE15} wcf/
%autopatch -p1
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
%license COPYING mono/LICENSE oledb/LICENSE.TXT
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/wine
%{monodir}

%changelog
* Fri Jan 01 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.3.0-7
- Services that can also be started by hand know which of the two it was, and run (N-927t)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.3.0-6
- Certificates and their stores can be handed to the libraries of Windows, and come from there (N-927t)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.3.0-5
- Programs and their services talk to each other as on Windows: WCF is Microsoft's own code, with named pipes, sign-in, settings from files, discovery and routing (N-927t)
- Calls to Windows that go on in the background, critical handles and sets of performance counters work (N-927t)
- A program that answers web requests is told what is wrong with its address, as on Windows (N-927t)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.3.0-4
- Dates and numbers keep their language when parts of a program hand them to each other (N-927p)
- Libraries can ask who signed a program (N-927p)
- Programs can ask for the network of a company, and are told when there is none (N-927p)
- Programs hear the events of Office and of web pages, call what can only be called by number, and let go of such objects (N-927p)
- Programs can ask how much memory and time a program uses, and which one started it (N-927t)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.3.0-3
- Texts in programs made with WPF keep their last word (N-927p)
- Programs can ask how a service is started; the web server of LabVIEW needs that (N-927p)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.3.0-2
- All languages and countries Windows knows, 95 more than before; Power BI Desktop stopped without one of them (N-927p)
- Programs and the old kind of web page in them can talk to each other, and programs can call others by name, as scripts for Office do (N-927p)
- A program that asks for the texts of .NET no longer ends at once (N-927p)

* Tue Dec 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.3.0-1
- nisse's own Wine Mono: the windows of WPF programs are drawn, an object asked for by reference arrives, programs find the types of the Windows Runtime, databases are reached with OLE DB,
  and three faults that stopped programs with C++ in them, Affinity and Power BI Desktop, are gone (N-927p)
