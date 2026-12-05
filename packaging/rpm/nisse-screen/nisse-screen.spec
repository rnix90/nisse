# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-screen
Version:        0.1
Release:        3%{?dist}
Summary:        nisse screen control: an AI can see the screen and use the pointer and keyboard
License:        GPL-2.0-or-later
BuildRequires:  cargo
BuildRequires:  gcc
BuildRequires:  libxkbcommon-devel
BuildRequires:  systemd-rpm-macros
Requires:       libdrm
Requires:       spectacle
Requires:       systemd
Requires:       xkeyboard-config
%{?systemd_requires}

Source1:        nisse-screen.socket
Source2:        nisse-screen.service
Source3:        84-nisse-screen.preset

%description
A small service that lets an administrator's AI see what is on the computer's
screen and move the pointer, click and type, including on the first-boot, login
and lock screens. It answers only on a local socket, checks who is asking,
records every action in the journal without what was typed, and does nothing
while nisse's kill switch is engaged. The nisse-screen command is the same
service from a terminal. A second program offers it to Claude Code as tools.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-screen

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-screen %{buildroot}%{_bindir}/nisse-screen
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-screen-mcp %{buildroot}%{_bindir}/nisse-screen-mcp
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_unitdir}/nisse-screen.socket
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_unitdir}/nisse-screen.service
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_presetdir}/84-nisse-screen.preset

%post
%systemd_post nisse-screen.socket nisse-screen.service

%preun
%systemd_preun nisse-screen.socket nisse-screen.service

%postun
%systemd_postun_with_restart nisse-screen.service

%files
%license licenses/LICENSE
%{_bindir}/nisse-screen
%{_bindir}/nisse-screen-mcp
%{_unitdir}/nisse-screen.socket
%{_unitdir}/nisse-screen.service
%{_presetdir}/84-nisse-screen.preset

%changelog
* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Input on a real keyboard, mouse or touchscreen pauses the AI; it marks when an AI is using the screen and puts that mark up before judging an action (N-621)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- nisse-screen-mcp: the observe, look and act tools for Claude Code (N-621)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the screen service and its command (N-621)
