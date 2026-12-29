# SPDX-License-Identifier: GPL-2.0-or-later
# Mesa's Vulkan driver that draws with the processor (lavapipe), with what Windows programs need of it (ledger N-927o). It is only for programs nisse-win-run starts on a computer without a
# graphics card: the file that tells of it lies where the Vulkan loader does not look by itself, so Fedora's Mesa stays the one of everybody else.
# The patches are nisse's own; why each is there is in its head.
%global debug_package %{nil}
%global _build_id_links none
# only what is named below, not every part of Mesa that could be built
%global __meson_auto_features auto
%global __provides_exclude_from ^%{_libdir}/nisse/.*$

Name:           nisse-software-vulkan
Version:        26.3.3
Release:        1%{?dist}.nisse1
Summary:        Stands in for a graphics card when Windows programs need one
License:        MIT AND BSD-3-Clause AND SGI-B-2.0
URL:            https://mesa3d.org
Source0:        mesa-%{version}.tar.xz
Patch1:         0001-lavapipe-hand-on-semaphores-as-opaque-fds.patch
Patch2:         0002-lavapipe-give-render-targets-a-function-to-write-with.patch
ExclusiveArch:  x86_64

BuildRequires:  bison
BuildRequires:  flex
BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  glslang
BuildRequires:  meson >= 1.4.0
BuildRequires:  python3-mako
BuildRequires:  python3-packaging
BuildRequires:  python3-pyyaml
BuildRequires:  clang-devel
BuildRequires:  elfutils-libelf-devel
BuildRequires:  expat-devel
BuildRequires:  libdisplay-info-devel
BuildRequires:  libdrm-devel
BuildRequires:  libX11-devel
BuildRequires:  libxcb-devel
BuildRequires:  libXext-devel
BuildRequires:  libXfixes-devel
BuildRequires:  libXrandr-devel
BuildRequires:  libxshmfence-devel
BuildRequires:  libzstd-devel
BuildRequires:  llvm-devel
BuildRequires:  spirv-tools-devel
BuildRequires:  systemd-devel
BuildRequires:  xcb-util-keysyms-devel
BuildRequires:  zlib-ng-compat-devel
Requires:       vulkan-loader

%description
Some Windows programs, Microsoft Office among them, draw their text only with a graphics card. Where there is none, as in a virtual machine or with a very old card, this package lets the processor do
that work. It is the software driver of the Mesa project with two small changes. Games need a real card.

%prep
%autosetup -p1 -n mesa-%{version}

%build
# X11 only: that is how nisse's Wine shows its windows
%meson -Dvulkan-drivers=swrast -Dgallium-drivers=llvmpipe -Dplatforms=x11 -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dgles1=disabled -Dgles2=disabled -Dopengl=false \
    -Dllvm=enabled -Dshared-llvm=enabled -Dvideo-codecs= -Dbuild-tests=false
%meson_build

%install
install -D -m 755 %{_vpath_builddir}/src/gallium/targets/lavapipe/libvulkan_lvp.so %{buildroot}%{_libdir}/nisse/libvulkan_lvp.so
mkdir -p %{buildroot}%{_datadir}/nisse/vulkan
cat > %{buildroot}%{_datadir}/nisse/vulkan/software.json <<'JSON'
{
    "ICD": {
        "api_version": "1.4.335",
        "library_arch": "64",
        "library_path": "%{_libdir}/nisse/libvulkan_lvp.so"
    },
    "file_format_version": "1.0.1"
}
JSON

%files
%license docs/license.rst licenses/MIT
%{_libdir}/nisse
%{_datadir}/nisse/vulkan

%changelog
* Tue Dec 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 26.3.3-1
- Mesa's software driver, able to share pictures between two devices: Office shows its text on a computer without a graphics card (N-927o)
