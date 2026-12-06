# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-plymouth
Version:        0.1
Release:        3%{?dist}
Summary:        The nisse boot screen
License:        GPL-2.0-or-later
BuildArch:      noarch
Requires:       plymouth
Requires:       plymouth-scripts
Requires:       plymouth-plugin-script
Requires:       dracut

Source1:        50-nisse-splash-handover.conf
Source2:        nisse-splash-handover.service
Source3:        nisse-splash-handover

%description
The nisse boot screen for Plymouth: solid Ink, the stacked nisse logo and a
slim bar with three Ember blocks sliding through it. It is a Plymouth script
theme (it also asks for an encrypted disk's password in the same style). Its
words are set in Nunito: a dracut module puts the theme's Nunito where Plymouth
reads its one font. The pictures are drawn by a script from the nisse palette
and kept in the nisse repository. A first install makes it the default theme;
an upgrade leaves a theme the administrator chose alone. The splash stays on
the screen until the login screen or the desktop takes it: the login manager
deactivates Plymouth instead of waiting for it to quit, and a small service
quits it once the compositor has the screen.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -d %{buildroot}%{_datadir}/plymouth/themes
cp -a %{nisse_root}/assets/art/plymouth/nisse %{buildroot}%{_datadir}/plymouth/themes/nisse
find %{buildroot}%{_datadir}/plymouth/themes/nisse -type f -exec chmod 0644 {} +
install -d %{buildroot}%{_prefix}/lib/dracut/modules.d/46nisse-plymouth %{buildroot}%{_prefix}/lib/dracut/dracut.conf.d
install -pm 0755 %{nisse_root}/packaging/rpm/nisse-plymouth/module-setup.sh %{buildroot}%{_prefix}/lib/dracut/modules.d/46nisse-plymouth/module-setup.sh
install -pm 0644 %{nisse_root}/packaging/rpm/nisse-plymouth/50-nisse-plymouth.conf %{buildroot}%{_prefix}/lib/dracut/dracut.conf.d/50-nisse-plymouth.conf
install -pm 0644 %{nisse_root}/assets/fonts/Nunito/OFL.txt licenses/OFL.txt
find %{buildroot}%{_datadir}/plymouth/themes/nisse -type d -exec chmod 0755 {} +
# the handover from the splash to the login screen (N-502e)
install -Dpm 0644 %{SOURCE1} %{buildroot}%{_prefix}/lib/systemd/system/plasmalogin.service.d/50-nisse-splash-handover.conf
install -Dpm 0644 %{SOURCE2} %{buildroot}%{_prefix}/lib/systemd/system/nisse-splash-handover.service
install -Dpm 0755 %{SOURCE3} %{buildroot}%{_libexecdir}/nisse/nisse-splash-handover

%post
# Only on a first install: a later upgrade must not undo a theme the administrator chose. No initramfs rebuild here: the image
# build and the installer build the initramfs after the packages are in, and they read this setting.
if [ "$1" -eq 1 ] && [ -x /usr/bin/plymouth-set-default-theme ]; then
    /usr/bin/plymouth-set-default-theme nisse || :
fi

%files
%license licenses/LICENSE
%license licenses/OFL.txt
%{_datadir}/plymouth/themes/nisse
%{_prefix}/lib/dracut/modules.d/46nisse-plymouth
%{_prefix}/lib/dracut/dracut.conf.d/50-nisse-plymouth.conf
%dir %{_prefix}/lib/systemd/system/plasmalogin.service.d
%{_prefix}/lib/systemd/system/plasmalogin.service.d/50-nisse-splash-handover.conf
%{_prefix}/lib/systemd/system/nisse-splash-handover.service
%{_libexecdir}/nisse/nisse-splash-handover

%changelog
* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-3
- The splash stays until the login screen or the desktop takes the screen: the login manager deactivates Plymouth and nisse-splash-handover quits it (N-502e)

* Wed Nov 25 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-2
- The boot screen's words are set in Nunito (a static Regular in the theme, a dracut module that puts it where Plymouth reads its font) and every message and prompt ends with punctuation (N-501a)

* Wed Nov 25 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package: the nisse Plymouth script theme (logo, sliding-block bar, password prompt), made the default theme on first install
