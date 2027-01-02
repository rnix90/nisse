# SPDX-License-Identifier: GPL-2.0-or-later
# DXVK for nisse's Wine (ledger N-927q): Direct3D 8 to 11 for Windows programs, drawn with Vulkan. The released sources with one change of nisse's own, a swap chain for composition, which web pages
# inside programs (WebView2) cannot do without. It is for programs nisse-win-run starts with nisse's Wine; Proton-GE and Fedora's Wine keep theirs.
%global debug_package %{nil}
%global _build_id_links none
# the libraries are Windows', nothing on this computer links to them
AutoReqProv:    no
%global __os_install_post %{nil}
%global c_dxvk     83247ae03db742faee609d31619a86dcdbfe0a3e
%global c_vulkan   6802bb4733b63ed5efd3adb308a6c885ef180ea1
%global c_spirv    04f10f650d514df88b76d25e83db360142c7b174
%global c_display  e31831929007a7b46c4150a43597a2ba73d0db76
%global c_dxbc     2ecf5bc90a18faf8ed54d2e54f5bb973fdfc445f
%global c_spirv2   c8ad050fcb29e42a2f57d9f59e97488f465c436d

Name:           nisse-dxvk
Version:        3.2.1
Release:        5%{?dist}.nisse1
Summary:        Direct3D for Windows programs on nisse's Wine
License:        Zlib AND MIT AND Apache-2.0
URL:            https://github.com/doitsujin/dxvk
Source0:        dxvk-%{c_dxvk}.tar.gz
Source1:        vulkan-headers-%{c_vulkan}.tar.gz
Source2:        spirv-headers-%{c_spirv}.tar.gz
Source3:        libdisplay-info-%{c_display}.tar.gz
Source4:        dxbc-spirv-%{c_dxbc}.tar.gz
Source5:        dxbc-spirv-headers-%{c_spirv2}.tar.gz
Patch1:         0001-dxgi-d3d11-swap-chains-for-composition.patch
Patch2:         0002-dxgi-swap-chains-for-the-handle-of-a-composition-surface.patch
Patch3:         0003-dxgi-the-vertical-blank-in-the-beat-of-the-desktop.patch
Patch4:         0004-dxvk-no-time-limit-for-a-software-device.patch
Patch5:         0005-d3d11-devices-and-surfaces-for-the-windows-runtime.patch
BuildArch:      noarch
ExclusiveArch:  x86_64 noarch

BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  glslang
BuildRequires:  meson
BuildRequires:  mingw32-gcc-c++
BuildRequires:  mingw32-winpthreads-static
BuildRequires:  mingw64-gcc-c++
BuildRequires:  mingw64-winpthreads-static
BuildRequires:  python3

%description
Windows programs draw with Direct3D. DXVK turns that into Vulkan, which graphics cards on Linux speak. This is the released version with one addition of nisse's: programs can hand over pictures for
composition, the way web pages inside Windows programs are shown.

%prep
%autosetup -p1 -n dxvk-%{c_dxvk}
unpack() { rm -rf "$2"; mkdir -p "$2"; tar -xzf "$1" -C "$2" --strip-components=1; }
unpack %{SOURCE1} include/vulkan
unpack %{SOURCE2} include/spirv
unpack %{SOURCE3} subprojects/libdisplay-info
unpack %{SOURCE4} subprojects/dxbc-spirv
unpack %{SOURCE5} subprojects/dxbc-spirv/submodules/spirv_headers
# what the release calls itself, and that it is not the same any more
sed -i "s/version : '3.2.1'/version : '3.2.1-nisse'/" meson.build

%build
# the flags of rpm are for programs of Linux, and the compiler for Windows does not know them all
unset CFLAGS CXXFLAGS FFLAGS FCFLAGS LDFLAGS LT_SYS_LIBRARY_PATH
for a in 64 32; do
    meson setup --cross-file build-win$a.txt --buildtype release build$a
    meson compile -C build$a %{?_smp_mflags}
done

%install
for a in 64:x86_64-windows 32:i386-windows; do
    d=%{buildroot}%{_datadir}/nisse/wine/dxvk/${a#*:}
    mkdir -p "$d"
    find build${a%%%%:*}/src -name '*.dll' -exec install -pm 0644 -t "$d" {} +
    # meson strips only what it installs itself
    case $a in 64:*) strip=x86_64-w64-mingw32-strip ;; *) strip=i686-w64-mingw32-strip ;; esac
    $strip --strip-unneeded "$d"/*.dll
done
echo "%{version}-%{release}" > %{buildroot}%{_datadir}/nisse/wine/dxvk/version
mkdir -p licenses
cp LICENSE licenses/LICENSE.dxvk
cp include/vulkan/LICENSE.md licenses/LICENSE.vulkan-headers
cp include/spirv/LICENSE licenses/LICENSE.spirv-headers
cp subprojects/libdisplay-info/LICENSE licenses/LICENSE.libdisplay-info
cp subprojects/dxbc-spirv/LICENSE licenses/LICENSE.dxbc-spirv

%files
%license licenses/*
%{_datadir}/nisse/wine/dxvk

%changelog
* Sat Jan 02 2027 Bert <266182601+rnix90@users.noreply.github.com> - 3.2.1-5
- Programs can hand their graphics device to the Windows Runtime, for screen capture and video (N-927u)

* Fri Jan 01 2027 Bert <266182601+rnix90@users.noreply.github.com> - 3.2.1-4
- Windows of programs do not stay black on computers without a graphics card (N-927t)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 3.2.1-3
- Programs that wait for the display wait as long as they should (N-927q)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 3.2.1-2
- A program can hand pictures to another one by a handle, as browsers do it with video (N-927q)

* Wed Dec 30 2026 Bert <266182601+rnix90@users.noreply.github.com> - 3.2.1-1
- nisse's own build of DXVK: programs can make swap chains for composition, which WebView2 needs (N-927q)
