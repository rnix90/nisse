# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-streaming
Version:        0.1
Release:        7%{?dist}
Summary:        The Sunshine and trustworthy network install choices
License:        GPL-2.0-or-later
BuildArch:      noarch
URL:            https://github.com/rnix90/nisse
Requires:       firewalld
Requires:       NetworkManager
Requires:       systemd
Recommends:     nisse-choices
Recommends:     sunshine

Source1:        choice-trusted-network.toml
Source2:        choice-sunshine.toml
Source3:        choice-sunshine-web-ui.toml
Source4:        choice-sunshine-start.toml
Source5:        nisse-network-trust
Source6:        nisse-sunshine-setup
Source7:        nisse-apply-sunshine-config
Source8:        nisse-sunshine-config.desktop
# the same file as the sunshine package's (tests/rpm/test_nisse_streaming.sh compares them)
Source9:        sunshine.xml
Source10:       sunshine-not-in-setup.conf

%description
Four install choices for the first-boot wizard. One asks whether the computer
is on a trustworthy network, and if so marks its current connections as home
in the firewall. Three are about Sunshine, which streams the screen to a
Moonlight device: turning it on, who can open its settings page, and whether it
starts at login. Sunshine is off unless the person turns it on, and its ports
are only ever open on connections marked as home. The same home zone carries
KDE Connect's ports, so KDE Connect works on those connections and only there.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_datadir}/nisse/choices.d/40-trusted-network.toml
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_datadir}/nisse/choices.d/50-sunshine.toml
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_datadir}/nisse/choices.d/51-sunshine-web-ui.toml
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_datadir}/nisse/choices.d/52-sunshine-start.toml
install -Dpm 0755 %{SOURCE5} %{buildroot}%{_libexecdir}/nisse/nisse-network-trust
install -Dpm 0755 %{SOURCE6} %{buildroot}%{_libexecdir}/nisse/nisse-sunshine-setup
install -Dpm 0755 %{SOURCE7} %{buildroot}%{_libexecdir}/nisse/nisse-apply-sunshine-config
install -Dpm 0644 %{SOURCE8} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-sunshine-config.desktop
# kept here too: the Software Encoders option replaces the sunshine package, and with it the firewall service the home zone names
install -Dpm 0644 %{SOURCE9} %{buildroot}%{_sysconfdir}/firewalld/services/sunshine.xml
install -Dpm 0644 %{SOURCE10} %{buildroot}%{_userunitdir}/app-dev.lizardbyte.app.Sunshine.service.d/10-nisse-not-in-setup.conf

%files
%license licenses/LICENSE
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/40-trusted-network.toml
%{_datadir}/nisse/choices.d/50-sunshine.toml
%{_datadir}/nisse/choices.d/51-sunshine-web-ui.toml
%{_datadir}/nisse/choices.d/52-sunshine-start.toml
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-network-trust
%{_libexecdir}/nisse/nisse-sunshine-setup
%{_libexecdir}/nisse/nisse-apply-sunshine-config
%{_sysconfdir}/xdg/autostart/nisse-sunshine-config.desktop
%config(noreplace) %{_sysconfdir}/firewalld/services/sunshine.xml
%dir %{_userunitdir}/app-dev.lizardbyte.app.Sunshine.service.d
%{_userunitdir}/app-dev.lizardbyte.app.Sunshine.service.d/10-nisse-not-in-setup.conf

%changelog
* Thu Dec 24 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- Sunshine really stays out of the first-boot setup: the condition named KDE's setup account, and nisse's is nisse-setup, so its permission box came back (N-901o)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- Sunshine does not start in the first-boot setup session: its permission popup showed in front of the setup wizard (N-901o)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- N-901j: Enable Sunshine starts On (its ports still open only on networks marked trustworthy); Trustworthy Network stays Off

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- Keeps the Sunshine firewall service in /etc, so it outlives the sunshine package that Sunshine With Software Encoders replaces (review N-812d)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- The trustworthy network status no longer asks anyone but root for an administrator's password (N-306f)

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The home zone always carries the kdeconnect firewall service, whatever the trustworthy network answer, so KDE Connect works on connections marked as home and nowhere else; status says pending until it does

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the trustworthy network and Sunshine install choices (N-507c)
