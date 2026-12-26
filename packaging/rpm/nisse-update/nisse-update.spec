# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-update
Version:        0.1
Release:        15%{?dist}
Summary:        Update the system with a way back: snapshot, update, verify
License:        GPL-2.0-or-later
BuildArch:      noarch
BuildRequires:  systemd-rpm-macros
Requires:       dnf5
Requires:       snapper
Requires:       nisse-boot
Requires:       nisse-snapshots
Requires:       util-linux-core
Requires:       btrfs-progs
Requires:       /usr/bin/notify-send
# the person's Install of the waiting updates asks through polkit (N-704)
Requires:       polkit
Recommends:     nisse-hw
%{?systemd_requires}

Source0:        nisse-apply-updates
Source1:        nisse-health-check
Source6:        services-core.list
Source7:        nisse-health-check.service
Source8:        85-nisse-update.preset
Source9:        nisse-rollback
Source10:       nisse-update-watchdog
Source11:       nisse-update-notice
Source12:       nisse-update-watchdog.service
Source13:       nisse-update-notice.desktop
Source14:       90-nisse-pin.repo
Source15:       90-nisse-updates.conf
Source16:       nisse-auto-update
Source17:       nisse-update-check.service
Source18:       nisse-update-check.timer
Source19:       nisse-auto-update.service
Source20:       nisse-auto-update.timer
Source21:       org.nisse.update.policy
Source22:       11-nisse-update.rules
Source23:       nisse-update-now
Source24:       nisse-update-now.desktop

%description
The safe-apply flow. nisse-apply-updates takes a snapshot of the root file
system, keeps the hardware kernel and drivers in place, updates every package,
takes the paired snapshot and arms the boot counter on the first one. The
update then waits for the health check after the next boot. If the new system
never gets that far, GRUB starts the snapshot by itself. It reboots only when
asked, and it never arms or reboots after a failure.

The health check runs after the boot that follows an update: the boot reached
its target, the network stack works, the key services run and the display
session was reached. Each check is a small program in a folder, so other
packages can add their own. When all pass the update is verified and the boot
counter is cleared; when they do not, the result says which failed and why.

When they do not pass, or never finish within ten minutes, or GRUB had to
start the snapshot by itself, the watchdog tells the person with a notice and a
Cancel button, waits 60 seconds, and undoes the update: nisse-rollback puts a
writable copy of the snapshot in place of the root (snapper rollback does not
work on this layout), keeps the replaced root for inspection, and restarts.
The same command is the undo button's engine. An update that was rolled back is
not tried again until the repositories offer different versions.

Qt and Plasma stay at the versions the system was built with: they are left out
of Fedora's updates repository, and an update that needs the newer ones is
skipped instead of stopping the rest.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{SOURCE0} %{buildroot}%{_bindir}/nisse-apply-updates
install -Dpm 0755 %{SOURCE1} %{buildroot}%{_bindir}/nisse-health-check
install -Dpm 0755 %{nisse_root}/packaging/rpm/nisse-update/health.d/10-boot %{buildroot}%{_prefix}/lib/nisse/health.d/10-boot
install -Dpm 0755 %{nisse_root}/packaging/rpm/nisse-update/health.d/20-network %{buildroot}%{_prefix}/lib/nisse/health.d/20-network
install -Dpm 0755 %{nisse_root}/packaging/rpm/nisse-update/health.d/30-services %{buildroot}%{_prefix}/lib/nisse/health.d/30-services
install -Dpm 0755 %{nisse_root}/packaging/rpm/nisse-update/health.d/40-display %{buildroot}%{_prefix}/lib/nisse/health.d/40-display
install -Dpm 0644 %{SOURCE6} %{buildroot}%{_datadir}/nisse/health/services.d/00-core.list
install -Dpm 0644 %{SOURCE7} %{buildroot}%{_unitdir}/nisse-health-check.service
install -Dpm 0644 %{SOURCE8} %{buildroot}%{_presetdir}/85-nisse-update.preset
install -Dpm 0755 %{SOURCE9} %{buildroot}%{_bindir}/nisse-rollback
install -Dpm 0755 %{SOURCE10} %{buildroot}%{_bindir}/nisse-update-watchdog
install -Dpm 0755 %{SOURCE11} %{buildroot}%{_bindir}/nisse-update-notice
install -Dpm 0644 %{SOURCE12} %{buildroot}%{_unitdir}/nisse-update-watchdog.service
install -Dpm 0644 %{SOURCE13} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-update-notice.desktop
install -Dpm 0755 %{SOURCE16} %{buildroot}%{_bindir}/nisse-auto-update
install -Dpm 0644 %{SOURCE17} %{buildroot}%{_unitdir}/nisse-update-check.service
install -Dpm 0644 %{SOURCE18} %{buildroot}%{_unitdir}/nisse-update-check.timer
install -Dpm 0644 %{SOURCE19} %{buildroot}%{_unitdir}/nisse-auto-update.service
install -Dpm 0644 %{SOURCE20} %{buildroot}%{_unitdir}/nisse-auto-update.timer
install -Dpm 0644 %{SOURCE21} %{buildroot}%{_datadir}/polkit-1/actions/org.nisse.update.policy
install -Dpm 0644 %{SOURCE22} %{buildroot}%{_datadir}/polkit-1/rules.d/11-nisse-update.rules
install -Dpm 0644 %{SOURCE14} %{buildroot}%{_datadir}/dnf5/repos.override.d/90-nisse-pin.repo
install -Dpm 0644 %{SOURCE15} %{buildroot}%{_datadir}/dnf5/libdnf.conf.d/90-nisse-updates.conf
install -Dpm 0644 %{nisse_root}/docs/safe-apply.md %{buildroot}%{_docdir}/nisse-update/safe-apply.md
install -Dpm 0755 %{SOURCE23} %{buildroot}%{_bindir}/nisse-update-now
install -Dpm 0644 %{SOURCE24} %{buildroot}%{_datadir}/applications/nisse-update-now.desktop
install -d %{buildroot}%{_sharedstatedir}/nisse/update

%post
%systemd_post nisse-health-check.service nisse-update-watchdog.service nisse-update-check.timer nisse-auto-update.timer

%preun
%systemd_preun nisse-health-check.service nisse-update-watchdog.service nisse-update-check.timer nisse-auto-update.timer

%files
%license licenses/LICENSE
%doc %{_docdir}/nisse-update/safe-apply.md
%{_bindir}/nisse-apply-updates
%{_datadir}/dnf5/repos.override.d/90-nisse-pin.repo
%{_datadir}/dnf5/libdnf.conf.d/90-nisse-updates.conf
%{_bindir}/nisse-health-check
%{_bindir}/nisse-rollback
%{_bindir}/nisse-update-watchdog
%{_bindir}/nisse-update-notice
%{_bindir}/nisse-auto-update
%{_bindir}/nisse-update-now
%{_datadir}/applications/nisse-update-now.desktop
%{_prefix}/lib/nisse/health.d/10-boot
%{_prefix}/lib/nisse/health.d/20-network
%{_prefix}/lib/nisse/health.d/30-services
%{_prefix}/lib/nisse/health.d/40-display
%{_datadir}/nisse/health/services.d/00-core.list
%{_unitdir}/nisse-health-check.service
%{_unitdir}/nisse-update-watchdog.service
%{_unitdir}/nisse-update-check.service
%{_unitdir}/nisse-update-check.timer
%{_unitdir}/nisse-auto-update.service
%{_unitdir}/nisse-auto-update.timer
%{_datadir}/polkit-1/actions/org.nisse.update.policy
%{_datadir}/polkit-1/rules.d/11-nisse-update.rules
%{_presetdir}/85-nisse-update.preset
%config(noreplace) %{_sysconfdir}/xdg/autostart/nisse-update-notice.desktop
%dir %{_sharedstatedir}/nisse/update

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-15
- "Update nisse" says when it was not allowed to, and how it ended is shown in AI Native too

* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-14
- "Update nisse" in the menu looks for updates now, installs them with a way back and offers the restart (N-905)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-13
- A polkit rule lets only the panel's own command through to the Install Updates box: no dnf arguments, no formatted text (review of Milestone 2)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-12
- The login screen no longer counts as a desktop in use: only a person's own sessions hold the security updates (found on a real machine)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-11
- The quiet updater passes --dnf-arg and its value as two words, as safe-apply takes them (found on a real machine)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- The quiet updater: the waiting updates are counted daily, the security ones applied through safe-apply when every desktop session has been idle 15 minutes and the computer is on power; the person's Install of the rest asks through polkit (N-704)

* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- A failed update is always undone: the warning has no Keep the Update button and says to save one's work (N-310a)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- The notice after a rollback says what really happened: a person's own undo, a rollback by hand, or a failed update undone (N-311b)
- Each of those notices is one short sentence (N-518a)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- nisse-rollback keeps a history of its rollbacks (when, to which snapshot, the newest snapshot then, why), carried into the restored root, and list prints it, so System History marks what each undo undid (N-311a)

* Sat Dec 05 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- An installed nisse can update: Qt and Plasma are held at the versions it was built with, and what needs the newer ones is skipped instead of stopping the whole upgrade (N-308a)

* Sat Nov 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- nisse-rollback carries every subvolume nested in the root across to the restored system, and says so; one it cannot place is left in the kept old root and named (N-312)

* Sat Nov 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- nisse-rollback list: the snapshots nisse made, for the panel's undo list (N-311)

* Sat Nov 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- Add the watchdog rollback (N-310): nisse-rollback (swap a copy of a snapshot in for the root subvolume), the watchdog
  with its countdown notice and Cancel button, the notice after a rollback, and the rule that a rolled-back update is
  not tried again until dnf offers different versions


* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- Add the health check: nisse-health-check, its four checks and the unit (N-309)

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: nisse-apply-updates, the safe-apply flow (N-308)
