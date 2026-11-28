# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-ssh
Version:        0.1
Release:        1%{?dist}
Summary:        The SSH install choice
License:        GPL-2.0-or-later
BuildArch:      noarch
URL:            https://github.com/rnix90/nisse
Requires:       openssh-server
Requires:       firewalld
Requires:       systemd
Recommends:     nisse-choices

Source1:        choice-ssh.toml
Source2:        nisse-ssh-setup

%description
One install choice for the first-boot wizard: whether to enable SSH login.
It is off unless the person turns it on. Turned on, the SSH server accepts
only a login with a key (no password, no root account) and its port is open
only on connections marked as home in the firewall.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_datadir}/nisse/choices.d/60-ssh.toml
install -Dpm 0755 %{SOURCE2} %{buildroot}%{_libexecdir}/nisse/nisse-ssh-setup

%files
%license licenses/LICENSE
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/60-ssh.toml
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-ssh-setup

%changelog
* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the SSH install choice, off by default, key-only when on (N-517)
