# SPDX-License-Identifier: GPL-2.0-or-later
%{!?nisse_root:%global nisse_root %(echo "$PWD")}

Name:           nisse-branding
Version:        0.2
Release:        8%{?dist}
Summary:        nisse logo, icons and system artwork
License:        GPL-2.0-or-later
BuildArch:      noarch
Requires:       hicolor-icon-theme
# This package IS the system logo package: it replaces Fedora's generic-logos (the placeholder with the hot dog)
# and fedora-logos, and ships nisse art under the file names the rest of the system looks for.
Provides:       system-logos = %{version}-%{release}
Conflicts:      generic-logos
Conflicts:      fedora-logos

%description
The nisse logo as freedesktop icons (distributor-logo-nisse at every size,
scalable and symbolic) and nisse's artwork for the places Fedora's
placeholder branding used to appear: the start button, the About page, the
installer (Anaconda) and the boot media. The list of replaced files is kept
with the sources of this package.

%prep

%build

%install
mkdir -p licenses
install -pm 0644 %{nisse_root}/LICENSE licenses/LICENSE
install -d %{buildroot}%{_datadir}/icons
cp -a %{nisse_root}/assets/logo/linux/hicolor %{buildroot}%{_datadir}/icons/
# the nisse n (a small monogram, the nisse panel app's own icon): its own tree, merged into the same icon theme
cp -a %{nisse_root}/assets/logo/n/hicolor/. %{buildroot}%{_datadir}/icons/hicolor/
# the six panel tray icons (N-413, installed by N-415): symbolic, so Plasma colors them like the panel text
install -d %{buildroot}%{_datadir}/icons/hicolor/scalable/status
install -pm 0644 %{nisse_root}/assets/art/tray/svg/nisse-tray-*-symbolic.svg %{buildroot}%{_datadir}/icons/hicolor/scalable/status/
# the replacement artwork: assets/logo/system mirrors the file system (see tools/logo/build_system.py)
cp -a %{nisse_root}/assets/logo/system/usr %{buildroot}/
mkdir -p %{buildroot}/usr/share/icons/hicolor/scalable/places
ln -s ../apps/start-here.svg %{buildroot}/usr/share/icons/hicolor/scalable/places/start-here.svg

%files
%license licenses/LICENSE
%{_datadir}/icons/hicolor/*/apps/distributor-logo-nisse*
%{_datadir}/icons/hicolor/*/apps/nisse-n*
%{_datadir}/icons/hicolor/scalable/status/nisse-tray-*-symbolic.svg
# directories that only generic-logos used to own
%dir /usr/share/icons/oxygen
%dir /usr/share/icons/oxygen/48x48
%dir /usr/share/icons/oxygen/48x48/apps
%dir /usr/share/pixmaps/bootloader
%dir /usr/share/cockpit
%dir /usr/share/cockpit/branding
%dir /usr/share/cockpit/branding/nisse
/usr/share/anaconda/boot/splash.png
/usr/share/anaconda/boot/syslinux-splash.png
/usr/share/anaconda/pixmaps/anaconda_header.png
/usr/share/anaconda/pixmaps/progress_first.png
/usr/share/anaconda/pixmaps/sidebar-bg.png
/usr/share/anaconda/pixmaps/sidebar-logo.png
/usr/share/anaconda/pixmaps/splash.png
/usr/share/anaconda/pixmaps/topbar-bg.png
/usr/share/icons/hicolor/48x48/apps/anaconda.png
/usr/share/icons/hicolor/scalable/apps/anaconda.svg
/usr/share/icons/hicolor/scalable/apps/org.fedoraproject.AnacondaInstaller.svg
/usr/share/icons/hicolor/scalable/apps/fedora-logo-icon.svg
/usr/share/icons/hicolor/scalable/apps/fedora-logo-sprite.svg
/usr/share/icons/hicolor/scalable/apps/start-here.svg
/usr/share/icons/oxygen/48x48/apps/anaconda.png
/usr/share/cockpit/branding/nisse/branding.css
/usr/share/cockpit/branding/nisse/logo.png
/usr/share/cockpit/branding/nisse/favicon.ico
/usr/share/cockpit/branding/nisse/apple-touch-icon.png
/usr/share/pixmaps/bootloader/fedora.icns
/usr/share/pixmaps/fedora-logo-small.png
/usr/share/pixmaps/fedora-logo-sprite.svg
/usr/share/pixmaps/fedora-logo.png
/usr/share/pixmaps/system-logo-white.png
/usr/share/icons/hicolor/scalable/places/start-here.svg

%changelog
* Mon Dec 07 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-8
- The installer's last page no longer shows Fedora's feedback QR code and forum link (N-516d)

* Sun Dec 06 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-7
- The installer's switched-off fields are dark and dimmed like its panels, not mid-grey (N-516a)

* Thu Nov 19 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-6
- Add the six panel tray icons (nisse-tray-idle, busy, needs-you, unread, paused and offline, symbolic) in hicolor status

* Thu Nov 19 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-5
- The installer (the Anaconda WebUI) gets the nisse look: a cockpit branding folder named after the os-release ID with the Ember palette for both looks and the nisse logo; Fedora's unused gnome-splash is no longer shipped (N-411)

* Wed Nov 18 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-4
- Add org.fedoraproject.AnacondaInstaller (the live desktop's Install to Hard Drive icon, a working pickaxe)

* Tue Nov 17 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-3
- The installer icon (anaconda) is the nisse logo on a disk

* Sun Nov 15 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-2
- Add the nisse n (a tipped hat on the wordmark's n) as the icon nisse-n, at every size, scalable and symbolic

* Wed Nov 04 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.2-1
- Replace Fedora's generic-logos placeholder art with nisse artwork (start button, About page, installer, boot media); provide system-logos and conflict with generic-logos and fedora-logos

* Thu Oct 29 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.1-1
- Initial package
