# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-private-network
Version:        0.1
Release:        2%{?dist}
Summary:        The private network step: Tailscale, Cloudflare WARP or a VPN file
License:        GPL-2.0-or-later
URL:            https://github.com/rnix90/nisse
BuildRequires:  cargo
BuildRequires:  gcc
Requires:       NetworkManager
Requires:       NetworkManager-openvpn
Requires:       NetworkManager-openconnect
Requires:       NetworkManager-vpnc
Requires:       wireguard-tools
Requires:       polkit
Requires:       libsecret
Requires:       kdialog
Requires:       konsole

Source1:        nisse-private-network-setup
Source2:        choice-private-network.toml
Source3:        nisse-private-network-first
Source4:        nisse-private-network.desktop
Source5:        nisse-private-network-first.desktop
Source6:        nisse-private-network-window

%description
Lets a person join a private network at setup or later: Tailscale and Cloudflare WARP (fetched when picked, from Fedora and from Cloudflare's own repository), or a WireGuard
or OpenVPN file they bring. The command shows whether it is up, brings it up in a terminal window the person can see, and puts the VPN files and proxy settings in the
setup migration file. A team name or key is kept in the wallet only. WireGuard and the OpenVPN, OpenConnect and VPNC plugins of NetworkManager come with this package and
do nothing until a profile is added.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-private-network

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-private-network %{buildroot}%{_bindir}/nisse-private-network
install -Dpm 0755 %{SOURCE1} %{buildroot}%{_libexecdir}/nisse/nisse-private-network-setup
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_datadir}/nisse/choices.d/81-private-network.toml
install -Dpm 0755 %{SOURCE3} %{buildroot}%{_libexecdir}/nisse/nisse-private-network-first
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_datadir}/applications/nisse-private-network.desktop
install -Dpm 0755 %{SOURCE6} %{buildroot}%{_libexecdir}/nisse/nisse-private-network-window
install -Dpm 0644 %{SOURCE5} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-private-network-first.desktop

%files
%license licenses/LICENSE
%{_bindir}/nisse-private-network
%{_libexecdir}/nisse/nisse-private-network-setup
%{_libexecdir}/nisse/nisse-private-network-first
%{_libexecdir}/nisse/nisse-private-network-window
%{_datadir}/nisse/choices.d/81-private-network.toml
%{_datadir}/applications/nisse-private-network.desktop
%config(noreplace) %{_sysconfdir}/xdg/autostart/nisse-private-network-first.desktop

%changelog
* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The proxy password's wallet service is started when nobody did (an automatic or fingerprint sign-in)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- The private network step: a setup choice (None, Tailscale, Cloudflare WARP, a VPN file), the command that shows and brings up the network, and the VPN files and proxy settings for the migration file (N-928)
