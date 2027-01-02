# SPDX-License-Identifier: GPL-2.0-or-later
# nisse's own Wine (ledger N-927k, docs/superpowers/specs/2026-12-27-nisse-wine-design.md): the Wine and Wine-Staging release Fedora 44 ships, with the patches of patches/ on top,
# in /opt/nisse/wine beside Fedora's own. nisse-win-run starts programs with it. Every patch has its record in patches/SOURCES.toml (tools/wine/patches.py).
%global debug_package %{nil}
%global _build_id_links none
%global engine /opt/nisse/wine
# As in Fedora's wine package: its assembly code does not go through link-time optimization, and it does not run with the fortified C library
%global _lto_cflags %{nil}
%undefine _fortify_level
# the Windows libraries of the tree are no libraries of this system
%global __strip /bin/true
%global __brp_strip_lto %{nil}
%global __brp_strip_static_archive %{nil}
%global __provides_exclude_from ^%{engine}/.*$
%global __requires_exclude_from ^%{engine}/lib/wine/(i386|x86_64)-windows/.*$

Name:           nisse-wine-engine
Version:        11.23
Release:        28%{?dist}.nisse1
Summary:        The Wine nisse runs Windows programs with
License:        LGPL-2.1-or-later
URL:            https://github.com/rnix90/nisse
Source0:        wine-%{version}.tar.xz
Source1:        wine-staging-%{version}.tar.gz
Source2:        nisse-patches.tar
ExclusiveArch:  x86_64

BuildRequires:  autoconf
BuildRequires:  bison
BuildRequires:  flex
BuildRequires:  gcc
BuildRequires:  gettext-devel
BuildRequires:  make
BuildRequires:  mingw32-gcc
BuildRequires:  mingw64-gcc
BuildRequires:  perl-interpreter
BuildRequires:  python3
BuildRequires:  alsa-lib-devel
BuildRequires:  cups-devel
BuildRequires:  dbus-devel
BuildRequires:  fontconfig-devel
BuildRequires:  freetype-devel
BuildRequires:  gnutls-devel
BuildRequires:  gstreamer1-devel
BuildRequires:  gstreamer1-plugins-base-devel
BuildRequires:  krb5-devel
BuildRequires:  libattr-devel
BuildRequires:  libgphoto2-devel
BuildRequires:  libpcap-devel
BuildRequires:  libunwind-devel
BuildRequires:  libv4l-devel
BuildRequires:  libva-devel
BuildRequires:  libX11-devel
BuildRequires:  libXcomposite-devel
BuildRequires:  libXcursor-devel
BuildRequires:  libXdamage-devel
BuildRequires:  libXext-devel
BuildRequires:  libXi-devel
BuildRequires:  libXinerama-devel
BuildRequires:  libXrandr-devel
BuildRequires:  libXrender-devel
BuildRequires:  libXxf86vm-devel
BuildRequires:  libxkbcommon-devel
BuildRequires:  mesa-libEGL-devel
BuildRequires:  mesa-libGL-devel
BuildRequires:  ocl-icd-devel
BuildRequires:  opencl-headers
BuildRequires:  pcsc-lite-devel
BuildRequires:  pulseaudio-libs-devel
BuildRequires:  sane-backends-devel
BuildRequires:  SDL2-devel
BuildRequires:  systemd-devel
BuildRequires:  unixODBC-devel
BuildRequires:  vulkan-headers
BuildRequires:  vulkan-loader-devel
BuildRequires:  wayland-devel
BuildRequires:  pkgconfig(libusb-1.0)

# opened while it runs, so rpm does not see them (the list of Fedora's wine-core)
Requires:       cups-libs
Requires:       fontconfig
Requires:       freetype
Requires:       gnutls
Requires:       libXcomposite
Requires:       libXcursor
Requires:       libXdamage
Requires:       libXinerama
Requires:       libXrandr
Requires:       libXrender
Requires:       libpcap
Requires:       libv4l
Requires:       libva
Requires:       SDL2
Requires:       unixODBC
Requires:       vulkan-loader
# signing in with a Windows account (NTLM): Wine leaves that to this program of Samba, and without it even two programs on one computer cannot sign in to each other (N-927p)
Requires:       /usr/bin/ntlm_auth
# DXVK, which nisse-win-run puts into a program's folder; nisse's own makes swap chains for composition (N-927q)
Requires:       nisse-dxvk
# and what DXVK draws with on a computer without a graphics card (N-927o)
Requires:       nisse-software-vulkan
# .NET programs: this Wine looks for exactly this version of Wine Mono, and nisse's own (N-927p). Fedora's stays with Fedora's Wine, which asks for another version
Requires:       nisse-wine-mono = 11.3.0
# pages inside programs; the version is the one appwiz.cpl looks for, and without it Wine asks the person whether to download it (N-927l)
Requires:       mingw32-wine-gecko = 2.47.4
Requires:       mingw64-wine-gecko = 2.47.4

%description
Wine runs Windows programs on Linux. This is nisse's own build of it, in a folder of its own beside Fedora's: the same release, with the patches that programs
nisse is tested with need. Where every patch comes from is in %{engine}/share/nisse-patches.

%prep
%setup -q -n wine-%{version}
tar -xzf %{SOURCE1} --strip-components=1
# patch 0020 brings a dcomp of its own; of Wine-Staging's only the part in dxgi stays
staging/patchinstall.py DESTDIR="$PWD" --all -W dcomp-DCompositionCreateDevice2
patch -p1 -F0 -s -i patches/dcomp-DCompositionCreateDevice2/0001-HACK-dxgi-Add-a-dxgi_factory_CreateSwapChainForComposi.patch
mkdir nisse-patches
tar -xf %{SOURCE2} -C nisse-patches
%{python3} - nisse-patches > nisse.series <<'PY'
import sys, tomllib
for e in sorted(tomllib.load(open(sys.argv[1] + "/SOURCES.toml", "rb")).get("patch", []), key=lambda e: e["file"]):
    if "wine" in e["engines"]:
        print(e["file"])
PY
while read -r p; do
    echo "nisse: $p"
    patch -p1 -F0 -s -i "nisse-patches/$p"
done < nisse.series

%build
export CFLAGS="-O2 -g1" LDFLAGS="-Wl,-z,now"
mkdir -p ../wine-build
cd ../wine-build
../wine-%{version}/configure --prefix=%{engine} --enable-archs=i386,x86_64 --disable-tests
%make_build

%install
cd ../wine-build
%make_install
# made for people who build Windows programs, not for running them
rm -rf %{buildroot}%{engine}/include %{buildroot}%{engine}/lib/wine/*/*.a %{buildroot}%{engine}/share/man %{buildroot}%{engine}/share/applications
rm -f %{buildroot}%{engine}/bin/{widl,winebuild,winecpp,winedump,wineg++,winegcc,winemaker,wmc,wrc,function_grep.pl}
find %{buildroot}%{engine}/lib/wine/x86_64-unix -name '*.so' -exec /usr/bin/strip --strip-unneeded {} +
find %{buildroot}%{engine}/lib/wine/x86_64-windows -type f -exec x86_64-w64-mingw32-strip --strip-debug {} +
find %{buildroot}%{engine}/lib/wine/i386-windows -type f -exec i686-w64-mingw32-strip --strip-debug {} +
# nisse's Wine Mono, where this Wine looks for its own
ln -s /usr/share/nisse/wine/mono %{buildroot}%{engine}/share/wine/mono
mkdir -p %{buildroot}%{engine}/share/nisse-patches
cp -p ../wine-%{version}/nisse-patches/* %{buildroot}%{engine}/share/nisse-patches/

%files
%license COPYING.LIB LICENSE
%dir /opt/nisse
%{engine}

%changelog
* Sat Jan 02 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-28
- The sixth round of the gap fill: eleven groups of wrong answers, among them commands of file types, lists of files to delete, attributes of files, tree views, pictures in memory and the formatted text of installers (N-927u)
- A file can be hidden and read-only at the same time

* Sat Jan 02 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-27
- HKEY_CLASSES_ROOT shows the classes of the user over those of the machine, as on Windows; component categories, ProgIDs and RegGetValue follow its rules (N-927u)
- The patches for ole32, oleaut32, shell32 and mf of 11.23-26 were earlier drafts; they are now the tested versions
- A toolbar with a negative number of buttons no longer crashes when a picture is added

* Sat Jan 02 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-26
- The fifth round of the gap fill: thirteen groups of wrong answers, among them soft icon edges, rich text, updates of embedded objects, topologies of players and type libraries (N-927u)

* Sat Jan 02 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-25
- The fourth round of the gap fill: eleven groups of wrong answers in functions that exist, among them paths of shortcuts, files in rich text fields and database numbers; names of 32-bit functions are found in builds without debug data (N-927u)

* Sat Jan 02 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-24
- The third round of the gap fill, second half: 73 functions in eight groups, among them power schemes and the error objects of the Windows Runtime (N-927u)

* Fri Jan 01 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-23
- The third round of the gap fill, first half: 62 functions in seven groups, and variants in 32-bit calls have the bytes of Windows (N-927u)

* Fri Jan 01 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-22
- The second round of the gap fill: 106 functions in thirteen groups, and two faults of plain Wine: two service managers after wineboot -i, and a crash of wineserver when a program ends the holder of its own job (N-927u)

* Fri Jan 01 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-21
- The first round of the gap fill: 54 functions programs ask for, in eight DLLs (N-927u)

* Fri Jan 01 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-20
- Animations know all curves of Windows 11 (N-927t)
- Text can be set by the axes of a font (N-927t)
- Taps, holds, drags and movements of several fingers are recognized (N-927t)
- Visuals can be used as pictures, and are drawn in perspective (N-927t)
- A window that gets the focus stays behind its own pop-ups (N-927t)

* Fri Jan 01 2027 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-19
- Values in a box say what they are, and a list out of a box belongs to the program that asked for it (N-927t)
- Questions about a theme's animations get an answer (N-927t)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-18
- Services of programs get the time Windows gives them, and find the services they need running (N-927t)
- A service can start others while it starts itself (N-927t)
- Programs that ask for the devices of the computer get all that Windows says of them (N-927t)
- Programs can walk through the tree of devices (N-927t)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-17
- Programs that read messages from a pipe in parts get all of them, and may wait for one call inside another (N-927t)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-16
- Programs find the USB devices of the computer (N-927t)
- Programs that go through a list of devices find its end (N-927t)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-15
- What 32-bit installers write into the registry is found by the programs (N-927p)
- Programs can read and change the pages they show, also modern ones (N-927p)
- Programs that ask for the network of a company are told when there is none (N-927p)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-14
- Letters that are moved together have the widths of Windows, so that texts fit (N-927p)
- An installer can go on after one of its packages has failed (N-927p)

* Thu Dec 31 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-13
- What a program painted last is always seen: some windows seemed to hang until the mouse was moved (N-927p)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-12
- Pages in programs are shown the way the program asks for: Adobe's sign-in page appears (N-927p)
- Programs find the network cards of the computer (N-927p)
- A page in front stays in front when it draws anew: Power BI Desktop shows its report (N-927q)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-11
- What begins to glide later stays where it is until then (N-927q)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-10
- Lines and shapes in programs have smooth edges, dashes and round ends (N-927q)
- All the effects programs draw pictures with are there: blur, shadow, blending, light, color and 50 more (N-927q)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-9
- What programs draw straight into the composition of a window is seen (N-927q)
- A picture that one program part draws and another shows is seen, as browsers do it with video (N-927q)
- What programs let glide or fade moves (N-927q)
- Pages in programs take less of the processor on a computer without a graphics card, and all clocks for pictures go together (N-927q)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-8
- Windows put together with DirectComposition are drawn: Power BI Desktop, and web pages inside of programs (N-927q)
- Windows with pictures of the graphics card cover each other as on Windows, and the last picture of a window is no longer lost (N-927q)
- A program that hosts .NET can ask whether it runs, and with what (N-927p)
- Web pages of the old kind inside of programs: editors in them start, keys have the names pages expect, the caret stays where it belongs, and text fields can do all they should (N-927p)

* Tue Dec 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-7
- .NET programs run with nisse's own Wine Mono (N-927p)
- The database engine of Power BI Desktop starts (N-927p)
- Programs can sign in with the Windows account, to each other and to servers (N-927p)
- A completion port hears of events, timers and ended processes by itself, which Logitech G Hub needs (N-927p)
- The library that tells who uses the cameras is there, which Logitech G Hub needs too (N-927p)

* Tue Dec 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-6
- Teams' title bar is no longer black: what a program composes behind its pages is seen through them (N-927m)
- Needs nisse's software graphics card, so Office shows its text on a computer without a real one (N-927o)

* Tue Dec 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-5
- Word, Excel and PowerPoint open files from a drive, and a cross fade between two colors is drawn (N-927m)

* Mon Dec 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-4
- What lies under the pages of a program no longer covers them, a page stays in its place when its window is made smaller, and hidden windows paint nothing (N-927m)

* Mon Dec 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-3
- Twelve patches for Teams: its window opens, its buttons work and "Sign in" shows Microsoft's page; the color of its title bar is missing (N-927m)
- Needs the 32-bit libraries that Wine Mono asks for, so 32-bit .NET programs start

* Mon Dec 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-2
- The first fifteen patches: Office installs, Outlook opens and shows Microsoft's sign-in page, and Windows programs get their entries in the menu (N-927l)
- Needs Wine Gecko 2.47.4, which the web pages inside Windows programs use

* Sun Dec 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.23-1
- First build: Wine and Wine-Staging 11.23 in /opt/nisse/wine, no patches yet (N-927k)
