# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}
# Rust binaries are built here with cargo (network needed); no separate debuginfo package.
%global debug_package %{nil}

Name:           nisse-choices
Version:        0.1
Release:        14%{?dist}
Summary:        nisse install choices: manifests, answers and one engine that applies them
License:        GPL-2.0-or-later
BuildRequires:  cargo
BuildRequires:  gcc
BuildRequires:  systemd-rpm-macros
%{?systemd_requires}
Requires:       polkit

Source1:        nisse-choices-apply.service
Source2:        84-nisse-choices.preset
Source3:        org.nisse.choices.policy
Source4:        10-nisse-choices.rules

%description
The framework behind the choices a person makes while installing nisse: how
administrator rights work today, more later (remote login, config import,
encryption and boot security, GPU and codec offers). Each feature ships a small
manifest in /usr/share/nisse/choices.d describing its choice; the first-boot
wizard, an installer script or an imported answers file records the answers in
/var/lib/nisse/choices; the nisse-choices command validates them and applies
them as root, once, and again whenever an answer changes. The answers file is
plain text that can be exported and imported.

%prep

%build
cd %{nisse_root}/services
cargo build --release --locked -p nisse-choices

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{nisse_root}/services/target/release/nisse-choices %{buildroot}%{_bindir}/nisse-choices
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_unitdir}/nisse-choices-apply.service
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_presetdir}/84-nisse-choices.preset
install -Dpm 0644 %{SOURCE3} %{buildroot}%{_datadir}/polkit-1/actions/org.nisse.choices.policy
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_datadir}/polkit-1/rules.d/10-nisse-choices.rules
install -dm 0755 %{buildroot}%{_datadir}/nisse/choices.d
install -dm 0755 %{buildroot}%{_sharedstatedir}/nisse/choices

%post
%systemd_post nisse-choices-apply.service

%preun
%systemd_preun nisse-choices-apply.service

%files
%license licenses/LICENSE
%{_bindir}/nisse-choices
%{_unitdir}/nisse-choices-apply.service
%{_presetdir}/84-nisse-choices.preset
%{_datadir}/polkit-1/actions/org.nisse.choices.policy
%{_datadir}/polkit-1/rules.d/10-nisse-choices.rules
%dir %{_datadir}/nisse/choices.d
%dir %{_sharedstatedir}/nisse
%dir %{_sharedstatedir}/nisse/choices

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- An option may name the narrowest screen it works on and the words for a narrower one (min_width, narrow)

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- A manifest may name a bool choice it depends on (depends_on), listed for the front-ends (N-901o)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- An option may say `needs` (the options-catalog item it installs), carried in the list for the wizard (N-901k)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- N-901d: a choice can have the stage settings (Settings only): the first-boot questions list firstboot and never show it

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- The password box shows the command that is being approved; anything but a plain id and value is refused (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- An apply waits for a change under way instead of running beside it (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- `change` says `changing` once it has taken the answer, and its lock is its owner's alone (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- `change ID VALUE` records and applies one answer, one at a time, and a polkit action lets the person at the computer run it after an administrator's password (N-306h)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- An option may carry `terms`, shown and accepted before it is applied; the default option may not (N-621)

* Fri Dec 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- `list --no-current` lists without running any status command, for a front-end that never shows the current value (N-306f)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- A manifest may opt out of the boot-time apply with `[apply] boot = false`, and the boot service runs `nisse-choices apply --boot` (N-507e)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- A manifest may give its apply command more time: `[apply] timeout_secs` (10 to 7200 seconds, default 120), for commands that are slow on purpose such as installing software (N-507d)

* Fri Nov 27 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- A new kind of choice, multi: a list of values (a TOML array in the answers file, the items joined by commas as the apply argument), for choices whose candidates are not known in advance, such as the taskbar pins (N-508c)

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the nisse-choices engine (list, set, unset, apply, export, import, validate) and its first-boot apply service (N-306c)
