# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-screen
Version:        0.1
Release:        18%{?dist}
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
# xkbcli, which prints the keymap the desktop types with
Requires:       libxkbcommon-utils
# the AI tool asks a local eye model through it
Requires:       curl
# a saved password is one of nisse's secrets, looked up in the person's wallet (N-706)
Requires:       /usr/bin/secret-tool
# controls by name (N-612): the accessibility tree is read with GObject's D-Bus from python3
Requires:       python3-gobject
%{?systemd_requires}
Recommends:     nisse-choices

Source1:        nisse-screen.socket
Source2:        nisse-screen.service
Source3:        84-nisse-screen.preset
Source4:        choice-screen-remote.toml
Source5:        nisse-screen-remote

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
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_datadir}/nisse/choices.d/61-screen-remote.toml
install -Dpm 0755 %{SOURCE5} %{buildroot}%{_libexecdir}/nisse/nisse-screen-remote
install -dm 0755 %{buildroot}%{_sysconfdir}/nisse-screen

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
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/61-screen-remote.toml
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-screen-remote
%dir %{_sysconfdir}/nisse-screen

%changelog
* Fri Dec 25 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-18
- A question about a watched window's picture has the same context size as the ones about text, so a small computer does not load its model anew each time (N-940i)

* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-17
- The wallet's service is started when nobody did (an automatic or fingerprint sign-in), so saved passwords, keys and the move to a new computer work there too; a wallet that is switched off is said in plain words (N-706)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-16
- N-901j: Remote Screen Control starts On (it only works for a login over SSH)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-15
- A password field is known by its role's number: Qt names its role "text", so a saved password was refused in every password field (seen by the first real run of the N-812b check)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- Nothing is typed, pressed or clicked while a password box is up; the command line no longer types saved passwords; observe gives no picture of a session that took the screen meanwhile; one line end is dropped from a saved password and other control characters are refused; an accept error is waited out; every name for this computer counts as the local model's; the card fallback frees what it asks for and reads from the picture's offset (review N-812d)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- Nothing is typed, pressed or clicked while the confirmation box the daemon asks polkit for is the active window (N-812a)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- A saved password is typed only where the focus is a password field, when the accessibility tree can say (N-812b)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- Controls by name: the active window is one with a title (the on-screen keyboard's surface says it is active too), the newest app's of several (N-612)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- Controls by name: observe lists the active window's controls and act press presses one through the accessibility tree, after the screen service allows it (N-612)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- Saved passwords are nisse's secrets in the person's wallet: the screen tools look the value up by name and send it with the act; the service's own root-only store and its password commands are gone (N-706)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- The local model is asked only while nisse's own service holds its port.

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- Programs the service starts no longer hold its socket; a kill switch and a waiting approval get in and take effect
  while the AI is busy (N-621)
- Typing follows the keymap the desktop is using, variants included; saved passwords belong to the account's name

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- The AI tool can use a local model as its eye, which it asks through curl (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- Saved passwords the AI can type by name (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- Remote Screen Control as an install choice, off unless chosen (N-621)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Input on a real keyboard, mouse or touchscreen pauses the AI; it marks when an AI is using the screen and puts that mark up before judging an action (N-621)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- nisse-screen-mcp: the observe, look and act tools for Claude Code (N-621)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the screen service and its command (N-621)
