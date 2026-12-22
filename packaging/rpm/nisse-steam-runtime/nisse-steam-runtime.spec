# SPDX-License-Identifier: GPL-2.0-or-later
# The Steam Linux Runtime 4 image for nisse (ledger N-927a, docs/windows-compat.md): the container Proton-GE runs in (pressure-vessel plus a Debian-based
# platform). umu-launcher would download it into each person's home on first use; the ISO carries one pinned image so the first Windows program needs no
# internet. It is Valve's tree installed whole and unchanged under /usr/share/nisse/steam-runtime. How a person's own copy is seeded is the launcher's job
# (N-927c).
%global debug_package %{nil}
%global _build_id_links none
%global __os_install_post %{nil}
%global __strip /bin/true
%global _binary_payload w6.xzdio
AutoReqProv:    no

Name:           nisse-steam-runtime
Version:        4.0.20261110.268882
Release:        1%{?dist}.nisse1
Summary:        The Steam Linux Runtime 4 image Proton-GE runs in
# A Debian-based image of thousands of packages, each with its own license (their copyright files are in the tree, under files/share/doc and
# share/common-licenses); pressure-vessel and the steam-runtime tools are LGPL-2.1-or-later. NOT READ: whether Valve's terms allow redistributing the
# image on an ISO (asked of Bert, docs/planning/OVERNIGHT-QUESTIONS.md).
License:        LicenseRef-Steam-Runtime-bundle
URL:            https://gitlab.steamos.cloud/steamrt/steam-runtime-tools
Source0:        SteamLinuxRuntime_4-%{version}.tar.xz
ExclusiveArch:  x86_64

%description
The container runtime that Proton-GE runs Windows programs in. Valve publishes it for Steam; nisse carries one pinned copy so that the first Windows program
does not wait for a download.

%prep
%setup -q -n SteamLinuxRuntime_4

%build

%install
mkdir -p %{buildroot}%{_datadir}/nisse/steam-runtime
cp -a . %{buildroot}%{_datadir}/nisse/steam-runtime/SteamLinuxRuntime_4

%files
%{_datadir}/nisse/steam-runtime

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 4.0.20261110.268882-1
- First nisse build: Steam Linux Runtime 4, build 4.0.20261110.268882 (N-927a)
