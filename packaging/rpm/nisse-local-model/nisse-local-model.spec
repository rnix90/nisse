# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-local-model
Version:        0.1
Release:        3%{?dist}
Summary:        The service for nisse's local model
License:        GPL-2.0-or-later
BuildArch:      noarch
URL:            https://github.com/rnix90/nisse
Requires:       nisse-ollama
Requires:       nisse-model-qwen3-vl
Requires:       systemd
BuildRequires:  systemd-rpm-macros
%{?systemd_requires}

Source1:        nisse-ollama.socket
Source2:        nisse-ollama-proxy.service
Source3:        nisse-ollama.service
Source4:        nisse-ollama-wait
Source5:        85-nisse-local-model.preset
Source6:        backends.toml

%description
Starts nisse's local model only when something asks for it, on this computer's loopback address, and stops it after a quiet spell so it holds no
memory when nobody is asking.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_unitdir}/nisse-ollama.socket
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_unitdir}/nisse-ollama-proxy.service
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_unitdir}/nisse-ollama.service
install -Dpm 0755 %{SOURCE4} %{buildroot}%{_libexecdir}/nisse/nisse-ollama-wait
install -Dpm 0644 %{SOURCE5} %{buildroot}%{_presetdir}/85-nisse-local-model.preset
install -Dpm 0644 %{SOURCE6} %{buildroot}%{_sysconfdir}/nisse/backends.toml

%post
%systemd_post nisse-ollama.socket

%preun
%systemd_preun nisse-ollama.socket nisse-ollama-proxy.service nisse-ollama.service

%postun
%systemd_postun_with_restart nisse-ollama.socket

%files
%license licenses/LICENSE
%{_unitdir}/nisse-ollama.socket
%{_unitdir}/nisse-ollama-proxy.service
%{_unitdir}/nisse-ollama.service
%dir %{_libexecdir}/nisse
%{_libexecdir}/nisse/nisse-ollama-wait
%{_presetdir}/85-nisse-local-model.preset
%config(noreplace) %{_sysconfdir}/nisse/backends.toml

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Ships /etc/nisse/backends.toml: the Max account plus the local model it steps down to when the internet is away (N-923d)

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The server uses its own writable model folder linked to the baked-in files: Ollama 0.40 writes a metadata folder into its model folder and /usr is read-only

* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- First build: the on-demand service of the local model (N-923c)
