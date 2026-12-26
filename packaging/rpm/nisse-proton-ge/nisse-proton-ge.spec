# SPDX-License-Identifier: GPL-2.0-or-later
# Proton-GE for nisse (ledger N-927a, docs/windows-compat.md): GloriousEggroll's build of Valve's Proton, which runs a Windows program the way Steam would. The
# ISO carries one pinned build (Bert's choice, 2026-12-22); updates come as a newer version of this package. It is the vendor's prebuilt tree, installed whole
# and unchanged under /opt/nisse/proton, and run through umu-launcher by PROTONPATH. Not under /usr: Proton runs in a container with a /usr of its own, which
# does not show the computer's, so from there "proton" was not found (N-927h, 2026-12-26).
%global debug_package %{nil}
%global _build_id_links none
%global __os_install_post %{nil}
%global __strip /bin/true
%global _binary_payload w6.xzdio
AutoReqProv:    no
%global tag GE-Proton11-19

Name:           nisse-proton-ge
Version:        11.19
Release:        2%{?dist}.nisse1
Summary:        Proton-GE, a Windows compatibility layer, for nisse
# Valve's Proton is BSD-3-Clause. The tree bundles Wine and vkd3d-proton (LGPL-2.1), DXVK and FAudio (zlib), GStreamer (LGPL-2), Rust libraries (MIT), fonts
# (SIL OFL 1.1, and the Ume fonts' own license), wine-mono and wine-gecko (their own mixes), and a SoundFont with its own license. The LICENSE file of the
# release lists them; it was read for this package (docs/windows-compat.md has the list for the license manifest of N-918).
License:        BSD-3-Clause AND LGPL-2.1-or-later AND Zlib AND MIT AND OFL-1.1 AND LicenseRef-Proton-GE-bundle
URL:            https://github.com/GloriousEggroll/proton-ge-custom
Source0:        %{tag}-x86_64.tar.gz
ExclusiveArch:  x86_64

%description
Proton-GE runs Windows programs and games on Linux, with Wine, DXVK and vkd3d-proton built in. nisse uses it, through umu-launcher, for programs that run
better under Proton than under plain Wine.

%prep
%setup -q -n %{tag}-x86_64

%build

%install
mkdir -p %{buildroot}/opt/nisse/proton
cp -a . %{buildroot}/opt/nisse/proton/%{tag}-x86_64
# the license files are installed as license files, and stay in the tree too, where the tool expects its own folder
mkdir -p %{buildroot}%{_licensedir}/%{name}
install -pm 0644 LICENSE LICENSE.OFL %{buildroot}%{_licensedir}/%{name}/
install -pm 0644 files/share/soundfonts/GeneralUser-GS-LICENSE.txt %{buildroot}%{_licensedir}/%{name}/

%files
%license %{_licensedir}/%{name}/LICENSE
%license %{_licensedir}/%{name}/LICENSE.OFL
%license %{_licensedir}/%{name}/GeneralUser-GS-LICENSE.txt
%dir /opt/nisse
/opt/nisse/proton

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.19-2
- Installed under /opt/nisse/proton: the container Proton runs in cannot see /usr, so no program started (N-927h)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 11.19-1
- First nisse build: GE-Proton11-19 (N-927a)
