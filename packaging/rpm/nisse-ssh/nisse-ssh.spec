# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-ssh
Version:        0.1
Release:        7%{?dist}
Summary:        The SSH install choice
License:        GPL-2.0-or-later
BuildArch:      noarch
URL:            https://github.com/rnix90/nisse
Requires:       openssh-server
Requires:       firewalld
Requires:       systemd
BuildRequires:  systemd-rpm-macros
%{?systemd_requires}
Recommends:     nisse-choices

Source1:        choice-ssh.toml
Source2:        nisse-ssh-setup
Source3:        84-nisse-ssh.preset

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
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_presetdir}/84-nisse-ssh.preset

%post
# openssh-server's own scriptlet ran first and applied Fedora's preset, which enables sshd; apply ours now so it ends up off
%systemd_post sshd.service

%files
%license licenses/LICENSE
%dir %{_datadir}/nisse
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/60-ssh.toml
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-ssh-setup
%{_presetdir}/84-nisse-ssh.preset

%changelog
* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- The Enable SSH Login text says that until a network is marked trustworthy nothing can reach it (it now starts On, N-901j)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- N-901j: Enable SSH Login starts On (key-only, trusted networks only)

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- Turning SSH login on restarts a running sshd, so the new settings apply (review N-812d)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- A start that failed leaves SSH off, and the recorded answer is always readable (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Asked by a person rather than root, status no longer says SSH login is off when it is on: the drop-in's folder is root's alone (N-306h)

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- A preset that disables sshd.service (Fedora's own preset enables it) and the script takes ssh out of the public zone, where the stock firewall has it (N-517)

* Sat Nov 28 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the SSH install choice, off by default, key-only when on (N-517)
