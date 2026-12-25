#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-lookandfeel RPM (the nisse global themes and the system defaults, ledger N-108). Run in the
# Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-lookandfeel
set -euo pipefail
cd "$(dirname "$0")/../.."

RPMS=out/rpmbuild/RPMS/noarch
fail() { echo "FAIL: $*" >&2; exit 1; }
rpm_path="$(ls -v "$RPMS"/nisse-lookandfeel-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpm_path" ] || fail "nisse-lookandfeel RPM not found (run tools/rpm/build-rpm.sh nisse-lookandfeel)"

files="$(rpm -qlp "$rpm_path")"
LAF=/usr/share/plasma/look-and-feel
for id in org.nisse.desktop org.nisse.desktop.light; do
    for f in metadata.json contents/defaults \
             contents/plasmoidsetupscripts/org.kde.plasma.kickoff.js \
             contents/plasmoidsetupscripts/org.kde.plasma.kicker.js \
             contents/plasmoidsetupscripts/org.kde.plasma.kickerdash.js; do
        printf '%s\n' "$files" | grep -qxF "$LAF/$id/$f" || fail "look-and-feel RPM lacks $LAF/$id/$f"
    done
done
printf '%s\n' "$files" | grep -qxF /etc/xdg/kdeglobals || fail "look-and-feel RPM lacks /etc/xdg/kdeglobals (the system default)"
echo "ok   both look-and-feel packages and the system default are in the package"
# N-515e: KWallet is told its first-use wizard is done, so that the login password makes and opens the wallet by itself
printf '%s\n' "$files" | grep -qxF /etc/xdg/kwalletrc || fail "look-and-feel RPM lacks /etc/xdg/kwalletrc (without it the first browser start opens KWallet's wizard)"
echo "ok   the wallet default is in the package"

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
rpm2cpio "$rpm_path" | (cd "$scratch" && cpio -idm --quiet 2>/dev/null)

# nothing in the package names Fedora's look-and-feel (it stays installed because plasma-workspace requires it,
# but it must never be our default or be copied into ours)
if grep -rqi "org.fedoraproject" "$scratch"; then fail "the package refers to a Fedora look-and-feel id"; fi
echo "ok   no Fedora look-and-feel id anywhere in the package"

# the wallet default, exactly the answers that make kwalletd create kdewallet from the login password and open it without the wizard
python3 - "$scratch/etc/xdg/kwalletrc" <<'PY' || fail "/etc/xdg/kwalletrc does not say what it should"
import configparser, sys
c = configparser.ConfigParser()
c.optionxform = str
c.read(sys.argv[1])
assert c.sections() == ["Wallet"], c.sections()
assert dict(c["Wallet"]) == {"Enabled": "true", "First Use": "false", "Use One Wallet": "true", "Default Wallet": "kdewallet",
                             "Close When Idle": "false"}, dict(c["Wallet"])
PY
echo "ok   it names one wallet, kdewallet, and says first use is done"

# metadata ids match their folders (Plasma ignores a package whose id and folder differ)
for id in org.nisse.desktop org.nisse.desktop.light; do
    got="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["KPlugin"]["Id"])' "$scratch$LAF/$id/metadata.json")"
    [ "$got" = "$id" ] || fail "$id/metadata.json has Id $got"
    python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); assert d["KPackageStructure"]=="Plasma/LookAndFeel"' \
        "$scratch$LAF/$id/metadata.json" || fail "$id/metadata.json is not a Plasma/LookAndFeel package"
done
echo "ok   metadata ids match the folders"

# the defaults each look applies: the nisse scheme (which must exist in nisse-theme's source), Breeze shapes (ledger N-106)
want() { # file section key value
    awk -v s="[$2]" -v k="$3" -F= '$0 == s {in_s=1; next} /^\[/ {in_s=0} in_s && $1 == k {print $2}' "$1" | grep -qxF "$4" \
        || fail "$1 lacks $3=$4 under $2"
}
dark="$scratch$LAF/org.nisse.desktop/contents/defaults"
light="$scratch$LAF/org.nisse.desktop.light/contents/defaults"
want "$dark"  'kdeglobals][General' ColorScheme NisseEmber
want "$light" 'kdeglobals][General' ColorScheme NisseEmberLight
want "$dark"  'kdeglobals][Icons'   Theme nisse_icons_dark
want "$light" 'kdeglobals][Icons'   Theme nisse_icons
for f in "$dark" "$light"; do
    want "$f" 'kdeglobals][KDE' widgetStyle Breeze
    want "$f" 'kwinrc][org.kde.kdecoration2' library org.kde.breeze
    want "$f" 'kwinrc][org.kde.kdecoration2' theme Breeze
    # (the splash is nisse's own since N-505: checked with the splash below)
    want "$f" 'kcminputrc][Mouse' cursorTheme nisse_cursors
done
for n in NisseEmber NisseEmberLight; do
    [ -f "assets/theme/color-schemes/$n.colors" ] || fail "defaults name scheme $n but assets/theme/color-schemes/$n.colors is missing"
done
echo "ok   defaults name the nisse schemes and the Breeze shapes"
# the nisse wallpaper is the default in both looks (N-407a); nisse-wallpaper installs /usr/share/wallpapers/nisse
want "$dark"  Wallpaper Image nisse
want "$light" Wallpaper Image nisse
rpm -qp --requires "$rpm_path" | grep -q nisse-wallpaper || fail "nisse-lookandfeel must require nisse-wallpaper (the default wallpaper it names)"
echo "ok   both looks default to the nisse wallpaper"
rpm -qp --requires "$rpm_path" | grep -q 'nisse-sounds' || fail "nisse-lookandfeel must require nisse-sounds (the sound theme the system default selects)"
echo "ok   the system default's sound theme package is required"
rpm -qp --requires "$rpm_path" | grep -q 'nisse-cursors' || fail "nisse-lookandfeel must require nisse-cursors (the default cursor theme it names)"
echo "ok   both looks default to the nisse cursors"
rpm -qp --requires "$rpm_path" | grep -q 'nisse-icons' || fail "nisse-lookandfeel must require nisse-icons (the default icon themes it names)"
echo "ok   both looks default to the nisse icon themes"

# the system default for every new user
g="$scratch/etc/xdg/kdeglobals"
want "$g" KDE LookAndFeelPackage org.nisse.desktop
want "$g" General ColorScheme NisseEmber
want "$g" KDE widgetStyle Breeze
grep -qE '^font=Nunito,' "$g" || fail "system default font is not Nunito"
grep -qE '^fixed=Fira Code,' "$g" || fail "system default monospace font is not Fira Code"
echo "ok   system default is the nisse dark look, Nunito and Fira Code"

# the login screen (N-503): Plasma Login Manager (Fedora 44's display manager) reads /usr/lib/plasmalogin/defaults.conf as the distro default
# for its greeter; the wallpaper there is what shows behind the clock and the password box. Its colors, font and icons already come from
# /etc/xdg/kdeglobals above, because the greeter is a Plasma session of its own.
printf '%s
' "$files" | grep -qxF /usr/lib/plasmalogin/defaults.conf || fail "look-and-feel RPM lacks /usr/lib/plasmalogin/defaults.conf (the login screen default)"
lg="$scratch/usr/lib/plasmalogin/defaults.conf"
want "$lg" Greeter WallpaperPluginId org.kde.image
want "$lg" 'Greeter][Wallpaper][org.kde.image][General' Image file:///usr/share/wallpapers/nisse
want "$lg" 'Greeter][Wallpaper][org.kde.image][General' PreviewImage file:///usr/share/wallpapers/nisse
[ -f assets/art/wallpaper/package/nisse/metadata.json ] || fail "the login screen names the wallpaper nisse, which nisse-wallpaper does not ship"
if grep -v '^#' "$lg" | grep -qiE 'fedora|/f4[0-9]|default[.]jx'; then fail "the login screen default names a Fedora wallpaper"; fi
echo "ok   the login screen shows the nisse wallpaper (Plasma Login defaults file)"
# Fedora's kde-settings-plasmalogin ships the same path (its wallpaper is Fedora's): the package must replace it, not collide with it.
# Whatever its version: "< 44" let Fedora's 44.0 through, and an installed nisse's update then failed on the file (N-308a).
rpm -qp --obsoletes "$rpm_path" | grep -qx 'kde-settings-plasmalogin' || fail "nisse-lookandfeel must obsolete every version of kde-settings-plasmalogin (it ships the same defaults.conf)"
rpm -qp --provides "$rpm_path" | grep -q '^kde-settings-plasmalogin' || fail "nisse-lookandfeel must provide kde-settings-plasmalogin (Plasma Login Manager recommends it)"
echo "ok   the package replaces Fedora's kde-settings-plasmalogin (same file)"

# the lock screen (N-504): its layout is plasma-desktop's and cannot be replaced by a look-and-feel (Bert: keep it), so the system default
# names the nisse wallpaper for it; the logout screen IS part of a look-and-feel, so both looks carry nisse's own restyled copy of Breeze's
printf '%s
' "$files" | grep -qxF /etc/xdg/kscreenlockerrc || fail "look-and-feel RPM lacks /etc/xdg/kscreenlockerrc (the lock screen default)"
lk="$scratch/etc/xdg/kscreenlockerrc"
want "$lk" Greeter WallpaperPlugin org.kde.image
want "$lk" 'Greeter][Wallpaper][org.kde.image][General' Image file:///usr/share/wallpapers/nisse
echo "ok   the lock screen shows the nisse wallpaper (system default kscreenlockerrc)"
for id in org.nisse.desktop org.nisse.desktop.light; do
    for f in Logout.qml LogoutButton.qml timer.js; do
        printf '%s
' "$files" | grep -qxF "$LAF/$id/contents/logout/$f" || fail "$id lacks contents/logout/$f (nisse's logout screen)"
        cmp -s "$scratch$LAF/$id/contents/logout/$f" "assets/theme/lookandfeel/logout/$f" || fail "$id logout/$f differs from assets/theme/lookandfeel/logout/$f"
    done
done
grep -q 'What would you like to do?' assets/theme/lookandfeel/logout/Logout.qml || fail "the logout screen lacks the question"
if grep -q 'org.kde.breeze.components' assets/theme/lookandfeel/logout/*.qml; then fail "the logout screen must not depend on Breeze's private components"; fi
if grep -q 'color: "black"' assets/theme/lookandfeel/logout/Logout.qml; then fail "the logout veil must use the look's own background, not black"; fi
echo "ok   both looks carry nisse's logout screen (one source, no Breeze components, a veil in the look's color)"

# the Plasma splash (N-505): nisse's own, in both looks (one source): the n and the comet ring, Ink or Paper from the color scheme, no text.
# Until now both looks named Breeze's splash, which says "Plasma made by KDE" and shows KDE's logo.
for id in org.nisse.desktop org.nisse.desktop.light; do
    for f in Splash.qml images/n.svg images/comet.svg; do
        printf '%s
' "$files" | grep -qxF "$LAF/$id/contents/splash/$f" || fail "$id lacks contents/splash/$f (nisse's splash)"
    done
    cmp -s "$scratch$LAF/$id/contents/splash/Splash.qml" assets/theme/lookandfeel/splash/Splash.qml || fail "$id splash/Splash.qml differs from assets/theme/lookandfeel/splash/Splash.qml"
    cmp -s "$scratch$LAF/$id/contents/splash/images/n.svg" assets/logo/n/svg/nisse-n-reverse.svg || fail "$id splash/images/n.svg is not the approved n (assets/logo/n/svg/nisse-n-reverse.svg)"
    cmp -s "$scratch$LAF/$id/contents/splash/images/comet.svg" assets/art/comet/svg/nisse-comet.svg || fail "$id splash/images/comet.svg is not the approved comet (assets/art/comet/svg/nisse-comet.svg)"
done
want "$dark"  'ksplashrc][KSplash' Theme org.nisse.desktop
want "$light" 'ksplashrc][KSplash' Theme org.nisse.desktop.light
printf '%s
' "$files" | grep -qxF /etc/xdg/ksplashrc || fail "look-and-feel RPM lacks /etc/xdg/ksplashrc (the splash system default)"
want "$scratch/etc/xdg/ksplashrc" KSplash Theme org.nisse.desktop
sp=assets/theme/lookandfeel/splash/Splash.qml
if grep -qiE 'kde\.svgz|plasma\.svgz|Plasma made by|i18n|Text *\{|Label *\{' "$sp"; then fail "the splash must show no text and no KDE logo"; fi
grep -q 'RotationAnimator' "$sp" || fail "the splash comet does not turn (no RotationAnimator)"
grep -q 'onStageChanged' "$sp" || fail "the splash does not follow Plasma's start stages"
echo "ok   both looks carry nisse's splash (the n and the comet), name it, and the system default names it"

# the start button icon script is Fedora's, unchanged in effect: it sets the icon to start-here, which nisse-branding owns
for id in org.nisse.desktop org.nisse.desktop.light; do
    for p in kickoff kicker kickerdash; do
        cmp -s "$scratch$LAF/$id/contents/plasmoidsetupscripts/org.kde.plasma.$p.js" assets/theme/lookandfeel/start-here-icon.js \
            || fail "$id $p setup script differs from assets/theme/lookandfeel/start-here-icon.js"
    done
done
# and the layout itself writes it where the launcher is created, so nothing else has to (N-901o)
grep -q 'kickoff.writeConfig("icon", "start-here")' assets/theme/lookandfeel/layout.js || fail "layout.js does not set the start button icon where it creates the launcher"
grep -qF 'kickoff.writeConfig("popupHeight", gridUnit * 30)' assets/theme/lookandfeel/layout.js || fail "the app menu opens at Plasma's own height, where its category list just misses fitting"
grep -q 'writeConfig("icon", "start-here")' assets/theme/lookandfeel/start-here-icon.js || fail "start-here-icon.js does not set the start-here icon"
echo "ok   start button setup scripts match the one source file"

# the default panel layout (ledger N-109): the same script in both looks, pinning the nisse panel app first
src=assets/theme/lookandfeel/layout.js
for id in org.nisse.desktop org.nisse.desktop.light; do
    f="$scratch$LAF/$id/contents/layouts/org.kde.plasma.desktop-layout.js"
    [ -f "$f" ] || fail "$id has no contents/layouts/org.kde.plasma.desktop-layout.js"
    cmp -s "$f" "$src" || fail "$id layout differs from $src"
done
launchers="$(sed -n '/writeConfig("launchers"/,/\])/p' "$src" | grep -o '"[a-z]*:[^"]*"' | tr -d '"' | tr '\n' ' ')"
[ "$launchers" = "applications:nisse-panel.desktop preferred://filemanager applications:org.kde.konsole.desktop applications:systemsettings.desktop " ] \
    || fail "pinned launchers are not, in order: nisse-panel, file manager, terminal, System Settings (got: $launchers)"
# N-508a: no browser is pinned by default (Bert, 2026-11-15; the live session pins exactly these four, the installer lets the user tick more, N-508c)
if printf '%s\n' "$launchers" | grep -q -i -E 'browser|firefox|chromium|chrome|brave|falkon|epiphany|vivaldi|opera'; then
    fail "a browser is pinned by default (got: $launchers)"
fi
grep -q 'addWidget("org.kde.plasma.kickoff")' "$src" || fail "layout lacks the start button"
# N-940: the AI Native switch is in the default panel, and the package that ships it is required
grep -q 'addWidget("org.nisse.modetoggle")' "$src" || fail "layout lacks the AI Native switch"
grep -q '^Requires:.*nisse-shell' packaging/rpm/nisse-lookandfeel/nisse-lookandfeel.spec || fail "nisse-lookandfeel does not require nisse-shell, which ships the switch"
for w in systemtray digitalclock showdesktop; do grep -q "addWidget(\"org.kde.plasma.$w\")" "$src" || fail "layout lacks $w"; done
if grep -v '^//' "$src" | grep -q -i -E 'pager|discover'; then fail "layout must not add the pager or Discover (approved N-109)"; fi
# the pinned nisse entry must name a desktop file that nisse-panel really ships
grep -q 'nisse-panel.desktop' packaging/rpm/nisse-panel/nisse-panel.spec || fail "nisse-panel does not ship nisse-panel.desktop"
echo "ok   both looks carry the default panel layout, nisse panel app pinned first"

# the taskbar pins choice (N-508c): the manifest, the root-side step, the first-login step and its autostart entry
for f in /usr/share/nisse/choices.d/90-taskbar-pins.toml /usr/libexec/nisse/nisse-taskbar-pins /usr/libexec/nisse/nisse-apply-taskbar-pins \
         /etc/xdg/autostart/nisse-taskbar-pins.desktop; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "look-and-feel RPM lacks $f (the taskbar pins choice)"
done
for f in /usr/libexec/nisse/nisse-taskbar-pins /usr/libexec/nisse/nisse-apply-taskbar-pins; do
    [ -x "$scratch$f" ] || fail "$f is not executable"
done
cmp -s "$scratch/usr/share/nisse/choices.d/90-taskbar-pins.toml" packaging/rpm/nisse-lookandfeel/choice-taskbar-pins.toml \
    || fail "the shipped taskbar pins manifest differs from its source"
engine="$(ls services/target/debug/nisse-choices services/target/release/nisse-choices 2>/dev/null | head -1 || true)"
if [ -n "$engine" ]; then
    "$engine" validate "$scratch/usr/share/nisse/choices.d" >/dev/null || fail "nisse-choices validate rejects the shipped manifest"
    echo "ok   the taskbar pins manifest passes nisse-choices validate"
else
    echo "note: no built nisse-choices here (cargo build -p nisse-choices in services/): the manifest was not validated by the engine"
fi
echo "ok   the taskbar pins choice (manifest, apply step, first-login step, autostart entry) is in the package"

[ "$(rpm -qp --qf '%{LICENSE}' "$rpm_path")" = "GPL-2.0-or-later" ] || fail "look-and-feel License must be GPL-2.0-or-later"
[ "$(rpm -qp --qf '%{ARCH}' "$rpm_path")" = "noarch" ] || fail "look-and-feel must be noarch"
req="$(rpm -qp --requires "$rpm_path")"
for dep in nisse-theme plasma-workspace; do
    printf '%s\n' "$req" | grep -qxE "$dep( .*)?" || fail "look-and-feel RPM must require $dep"
done
echo "ok   requires nisse-theme and plasma-workspace"

out="$(rpmlint "$rpm_path" 2>&1 || true)"
echo "$out" | tail -3
errors="$(echo "$out" | grep -oE '[0-9]+ errors' | tail -1 | cut -d' ' -f1)"
[ "${errors:-0}" = "0" ] || fail "rpmlint reported $errors errors"

echo "PASS: look-and-feel"
