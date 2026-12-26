# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-boot
Version:        0.1
Release:        10%{?dist}
Summary:        Boot a snapshot from the GRUB menu, and fall back to one when boots keep failing
License:        GPL-2.0-or-later
BuildArch:      noarch
BuildRequires:  systemd-rpm-macros
Requires:       grub2-tools
Requires:       grub2-tools-minimal
Requires:       snapper
Requires:       /usr/bin/notify-send
Recommends:     nisse-choices
Requires:       util-linux-core
# nisse-tpm-unlock (N-518d): enrolls the chip, rebuilds the initramfs, and Settings runs it through pkexec
Requires:       /usr/bin/systemd-cryptenroll
Requires:       dracut
Requires:       /usr/bin/pkexec
%{?systemd_requires}

Source0:        nisse-boot
Source1:        nisse-boot-setup
Source2:        09_nisse_fallback
Source3:        11_nisse_snapshots
Source4:        nisse-boot-setup.service
Source5:        nisse-boot-sync.service
Source6:        nisse-boot-sync.path
Source7:        84-nisse-boot.preset
Source8:        nisse-boot.tmpfiles
Source9:        10-nisse-armed.conf
Source10:       09_nisse_menu
Source11:       30_nisse_firmware
Source12:       35_nisse_more_ways
Source26:       nisse-boot-pad
Source27:       nisse-boot-dual
Source28:       20_nisse_windows
Source13:       91-nisse-boot-menu.install
Source14:       98_nisse_menu_refresh
Source15:       nisse-tpm-unlock
Source16:       org.nisse.tpm-unlock.policy
Source17:       nisse-boot-menu.path
Source18:       nisse-boot-menu.service
Source19:       07_nisse_graphics
Source20:       10_nisse_basic
Source21:       nisse-gfx-good.service
Source22:       nisse-gfx-setup
Source23:       nisse-gfx-notice
Source24:       nisse-gfx-notice.desktop
Source25:       choice-basic-graphics.toml

%description
The backstop under nisse's rollback net. It adds a "Start from Earlier
Snapshots" entry to the GRUB menu that lists the newest snapshots that can
boot, each started with the kernel whose modules it holds. It also adds a boot
counter: when a safe update arms it and the next boots never finish, GRUB
starts the chosen snapshot by itself. A health check clears the counter once
the system is good.

It also writes the kernel rows of the boot menu in plain words: "nisse" starts
the newest kernel, and the older kernels and the rescue kernel are under "More
Ways to Start". The menu keeps Fedora's own list as its fallback.

It also removes a setting from the GRUB environment that stops GRUB from
saving its own variables, which Fedora's boot counting needs. Nothing happens
on live media or on a root that is not btrfs.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -Dpm 0755 %{SOURCE0} %{buildroot}%{_bindir}/nisse-boot
install -Dpm 0755 %{SOURCE1} %{buildroot}%{_libexecdir}/nisse/nisse-boot-setup
install -Dpm 0755 %{SOURCE2} %{buildroot}%{_sysconfdir}/grub.d/09_nisse_fallback
install -Dpm 0755 %{SOURCE3} %{buildroot}%{_sysconfdir}/grub.d/11_nisse_snapshots
install -Dpm 0755 %{SOURCE10} %{buildroot}%{_sysconfdir}/grub.d/09_nisse_menu
install -Dpm 0755 %{SOURCE11} %{buildroot}%{_sysconfdir}/grub.d/30_nisse_firmware
install -Dpm 0755 %{SOURCE12} %{buildroot}%{_sysconfdir}/grub.d/35_nisse_more_ways
install -Dpm 0644 %{SOURCE26} %{buildroot}%{_libexecdir}/nisse/nisse-boot-pad
install -Dpm 0644 %{SOURCE27} %{buildroot}%{_libexecdir}/nisse/nisse-boot-dual
install -Dpm 0755 %{SOURCE28} %{buildroot}%{_sysconfdir}/grub.d/20_nisse_windows
install -Dpm 0755 %{SOURCE13} %{buildroot}%{_prefix}/lib/kernel/install.d/91-nisse-boot-menu.install
install -Dpm 0755 %{SOURCE14} %{buildroot}%{_sysconfdir}/grub.d/98_nisse_menu_refresh
install -Dpm 0755 %{SOURCE19} %{buildroot}%{_sysconfdir}/grub.d/07_nisse_graphics
install -Dpm 0755 %{SOURCE20} %{buildroot}%{_sysconfdir}/grub.d/10_nisse_basic
install -Dpm 0644 %{SOURCE21} %{buildroot}%{_unitdir}/nisse-gfx-good.service
install -Dpm 0755 %{SOURCE22} %{buildroot}%{_libexecdir}/nisse/nisse-gfx-setup
install -Dpm 0755 %{SOURCE23} %{buildroot}%{_libexecdir}/nisse/nisse-gfx-notice
install -Dpm 0644 %{SOURCE24} %{buildroot}%{_sysconfdir}/xdg/autostart/nisse-gfx-notice.desktop
install -Dpm 0644 %{SOURCE25} %{buildroot}%{_datadir}/nisse/choices.d/95-basic-graphics.toml
install -Dpm 0755 %{SOURCE15} %{buildroot}%{_libexecdir}/nisse/nisse-tpm-unlock
install -Dpm 0644 %{SOURCE16} %{buildroot}%{_datadir}/polkit-1/actions/org.nisse.tpm-unlock.policy
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_unitdir}/nisse-boot-setup.service
install -Dpm 0644 %{SOURCE5} %{buildroot}%{_unitdir}/nisse-boot-sync.service
install -Dpm 0644 %{SOURCE6} %{buildroot}%{_unitdir}/nisse-boot-sync.path
install -Dpm 0644 %{SOURCE17} %{buildroot}%{_unitdir}/nisse-boot-menu.path
install -Dpm 0644 %{SOURCE18} %{buildroot}%{_unitdir}/nisse-boot-menu.service
install -Dpm 0644 %{SOURCE7} %{buildroot}%{_presetdir}/84-nisse-boot.preset
install -Dpm 0644 %{SOURCE8} %{buildroot}%{_tmpfilesdir}/nisse-boot.conf
install -Dpm 0644 %{SOURCE9} %{buildroot}%{_userunitdir}/grub-boot-success.service.d/10-nisse-armed.conf
install -Dpm 0644 %{nisse_root}/docs/boot-recovery.md %{buildroot}%{_docdir}/nisse-boot/boot-recovery.md

%post
%systemd_post nisse-boot-setup.service nisse-boot-sync.path nisse-boot-menu.path nisse-gfx-good.service
systemd-tmpfiles --create %{_tmpfilesdir}/nisse-boot.conf >/dev/null 2>&1 || :

# Fedora's own firmware row would be a second one beside nisse's "Computer Settings" (30_nisse_firmware): switch it off now, and
# again whenever grub2-tools is installed or updated (an update gives the file back its mode)
%posttrans
chmod -x %{_sysconfdir}/grub.d/30_uefi-firmware >/dev/null 2>&1 || :

%triggerin -- grub2-tools
chmod -x %{_sysconfdir}/grub.d/30_uefi-firmware >/dev/null 2>&1 || :

%preun
%systemd_preun nisse-boot-setup.service nisse-boot-sync.path nisse-boot-menu.path nisse-gfx-good.service

%files
%license licenses/LICENSE
%doc %{_docdir}/nisse-boot/boot-recovery.md
%{_bindir}/nisse-boot
%{_libexecdir}/nisse/nisse-boot-setup
%{_libexecdir}/nisse/nisse-tpm-unlock
%{_libexecdir}/nisse/nisse-gfx-setup
%{_libexecdir}/nisse/nisse-gfx-notice
%{_libexecdir}/nisse/nisse-boot-pad
%{_libexecdir}/nisse/nisse-boot-dual
%{_sysconfdir}/grub.d/20_nisse_windows
%dir %{_datadir}/nisse/choices.d
%{_datadir}/nisse/choices.d/95-basic-graphics.toml
%config(noreplace) %{_sysconfdir}/xdg/autostart/nisse-gfx-notice.desktop
%{_datadir}/polkit-1/actions/org.nisse.tpm-unlock.policy
%{_sysconfdir}/grub.d/07_nisse_graphics
%{_sysconfdir}/grub.d/09_nisse_fallback
%{_sysconfdir}/grub.d/09_nisse_menu
%{_sysconfdir}/grub.d/10_nisse_basic
%{_sysconfdir}/grub.d/11_nisse_snapshots
%{_sysconfdir}/grub.d/30_nisse_firmware
%{_sysconfdir}/grub.d/35_nisse_more_ways
%{_sysconfdir}/grub.d/98_nisse_menu_refresh
%{_prefix}/lib/kernel/install.d/91-nisse-boot-menu.install
%{_unitdir}/nisse-boot-setup.service
%{_unitdir}/nisse-boot-sync.service
%{_unitdir}/nisse-boot-sync.path
%{_unitdir}/nisse-boot-menu.path
%{_unitdir}/nisse-boot-menu.service
%{_unitdir}/nisse-gfx-good.service
%{_presetdir}/84-nisse-boot.preset
%{_tmpfilesdir}/nisse-boot.conf
%{_userunitdir}/grub-boot-success.service.d/10-nisse-armed.conf
%ghost %attr(0755,root,root) %dir /var/lib/nisse/boot

%changelog
* Sat Dec 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-10
- The boot document names no computer of ours

* Wed Dec 23 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-9
- Beside Windows the boot menu is three rows (nisse, Windows, More Ways to Start); Windows starts after 5 seconds unless /etc/nisse/dual-boot.conf says otherwise (N-901s)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-8
- N-901m: with Secure Boot on, GRUB draws the menu in its own font, so the titles are padded to center in that font; the padding helper picks the count by the machine's Secure Boot state

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-7
- Basic graphics (N-901d), the system side: nisse-boot gfx sync (every boot: the state for the notice, the Settings answer when GRUB switched by itself), a Settings-only choice "Basic Graphics Mode" with its helper, and a notice at login that says why; the Start from Earlier Snapshots submenu moved into More Ways to Start (the menu stays four rows with the new Basic Graphics Mode row)

* Mon Dec 21 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-6
- Basic graphics by itself (N-901d): 07_nisse_graphics counts starts that were cut short and starts the third with nomodeset; nisse-gfx-good.service marks a start good; a "Basic Graphics Mode" row with the b key (10_nisse_basic, nisse-boot menu); nisse-boot gfx

* Thu Dec 10 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-5
- nisse-boot lock-editing and unlock-editing: a GRUB superuser password so editing a boot entry asks for it and booting does not; nisse's own boot rows are --unrestricted; the chip unlock takes the disk passphrase and a boot menu password and locks GRUB editing with it (N-518f, review of Milestone 2 finding 8)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-4
- nisse-boot-menu.path refreshes the boot menu's copy of the boot entries when they change (grubby --args), not one boot late (review of Milestone 2)

* Wed Dec 09 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- nisse-tpm-unlock: the encrypted root disk opened with the TPM 2.0 chip (systemd-cryptenroll, PCR 7), its crypttab option and the tpm2-tss initramfs module, on and off; a polkit action for Settings (N-518d)

* Thu Nov 26 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The themed boot menu (N-502): nisse writes the kernel rows itself (nisse-boot menu, 09_nisse_menu, 35_nisse_more_ways, 98_nisse_menu_refresh, a kernel-install plugin), "Computer Settings", "Start from Earlier Snapshots" and "Go Back to the Last Good Version"

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: nisse-boot, the GRUB snippets, the snapshot menu and the boot counter fallback (N-307)
