# SPDX-License-Identifier: GPL-2.0-or-later
# The Windows runtime for nisse (ledger N-927a, docs/windows-compat.md): one package that pulls everything a Windows program needs. Fedora's Wine with its
# Mono, DXVK and winetricks; umu-launcher; and the pinned Proton-GE and Steam Runtime (on the ISO, Bert's choice). The launcher, the prefixes and the
# doctor are later parts (N-927b to N-927g) and have their own packages.
Name:           nisse-wine
Version:        0.1
Release:        2%{?dist}
Summary:        The Windows program runtime for nisse
License:        GPL-2.0-or-later
BuildArch:      noarch
URL:            https://github.com/rnix90/nisse
Requires:       wine-core
Requires:       wine-mono
Requires:       wine-dxvk
Requires:       winetricks
Requires:       umu-launcher
Requires:       nisse-proton-ge
# Not nisse-steam-runtime: Bert decided on 2026-12-22 that the Steam Runtime is not shipped. umu downloads it for each person on the first Proton launch.

%description
Everything nisse needs to run a Windows program: Wine with its Mono and DXVK, winetricks, umu-launcher, and Proton-GE. The Steam Runtime that Proton runs in is downloaded by umu on the first Proton launch.

%prep

%build

%install

%files

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- No longer requires nisse-steam-runtime: the Steam Runtime is not shipped on the ISO, umu downloads it on the first Proton launch (question 13)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- First build: the Windows runtime in one package (N-927a)
