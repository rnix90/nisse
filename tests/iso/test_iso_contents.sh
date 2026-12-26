#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Inspect a built nisse live ISO (kiwi layout: /LiveOS/squashfs.img is an EROFS image holding the root filesystem;
# see docs/kiwi-spike.md). Run in the Fedora build VM:
#   tests/iso/test_iso_contents.sh out/nisse-live.iso
set -euo pipefail

failures=0
# NISSE_KEEP_GOING=1 lists every failure in one pass (a rebuild-and-rerun cycle is slow); the default stops at the first.
fail() { echo "FAIL: $*" >&2; if [ "${NISSE_KEEP_GOING:-}" = 1 ]; then failures=$((failures + 1)); return 0; fi; exit 1; }
iso="${1:?usage: test_iso_contents.sh ISO}"
[ -f "$iso" ] || fail "ISO not found: $iso"

# The volume id comes from the kiwi description, but a wrapper or a set-type-attr option could override it, so read it
# from the ISO itself.
fedora_base="$(tr -d '[:space:]' < "$(dirname "$0")/../../build/FEDORA_RELEASE")"
release="$(tr -d '[:space:]' < "$(dirname "$0")/../../build/PRODUCT_VERSION")"   # nisse's own version, not the Fedora base
xorriso -indev "$iso" -pvd_info 2>/dev/null | grep -q "^Volume Id *: *nisse-$release\$" \
    || fail "the ISO volume id is not nisse-$release"
# The boot menu finds the ISO by this label: it must match the volume id, and nothing may still say the Fedora base.
cfgs="$(mktemp -d)"
xorriso -osirrox on -indev "$iso" -extract /EFI/BOOT "$cfgs/efi" >/dev/null 2>&1
xorriso -osirrox on -indev "$iso" -extract /boot/grub2 "$cfgs/grub2" >/dev/null 2>&1
grep -rqh "root=live:CDLABEL=nisse-$release " "$cfgs" || { rm -rf "$cfgs"; fail "the boot menu does not boot from CDLABEL=nisse-$release"; }
if grep -rqh -E "nisse[- ]$fedora_base" "$cfgs"; then rm -rf "$cfgs"; fail "the boot menu still names the Fedora base ($fedora_base) as nisse's version"; fi
rm -rf "$cfgs"

work="$(mktemp -d)"
cleanup() { sudo umount "$work/merged" 2>/dev/null || true; sudo umount "$work/mnt" 2>/dev/null || true; sudo rm -rf "$work"; }
trap cleanup EXIT

xorriso -osirrox on -indev "$iso" -extract /LiveOS/squashfs.img "$work/root.erofs" >/dev/null 2>&1 \
    || fail "no /LiveOS/squashfs.img in the ISO"
mkdir "$work/mnt"
sudo mount -t erofs -o loop,ro "$work/root.erofs" "$work/mnt" || fail "the root image is not a mountable EROFS filesystem"
root="$work/mnt"
listing="$(sudo find "$root" -xdev -type f 2>/dev/null)"
# a query against the image's own package database (defined here, before the first block that uses it: the N-415a block once
# called it before it existed, and nothing noticed until the first rebuild that ran the test)
rpmq() { rpm --dbpath "$root/usr/lib/sysimage/rpm" "$@"; }

grep -qx 'ID=nisse' "$root/usr/lib/os-release" || fail "root filesystem os-release lacks ID=nisse"
[ -d "$root/usr/share/fonts/nunito" ] || fail "Nunito font directory missing"
[ -d "$root/usr/share/fonts/fira-code" ] || fail "Fira Code font directory missing (the nisse monospace font, ledger N-101)"
[ -d "$root/usr/share/fonts/typetogether-literata-fonts" ] || fail "Literata font directory missing (the nisse document font, ledger N-101)"
for scheme in NisseEmber NisseEmberLight; do
    [ -f "$root/usr/share/color-schemes/$scheme.colors" ] || fail "Plasma color scheme $scheme is missing (nisse-theme)"
done
for prog in nisse-hwroute nisse-daemon nisse-audit-hook nisse-guard-hook nisse-panel nisse-fetch-claude pw-dump; do
    # a here-string, not a pipe: under pipefail, grep -q exits early and printf dies of SIGPIPE on a long listing
    grep -qE "(^|/)usr/bin/$prog$" <<< "$listing" || fail "/usr/bin/$prog is missing from the ISO"
done
# GATE 2 (N-219): what the AI core installs. The daemon's hooks and settings, the machine-wide audit hook (terminal sessions,
# N-226), the protocol schema (N-220) and the pieces the panel needs (pw-dump for the microphone check, N-205).
for f in /usr/share/nisse/claude-settings.json /usr/share/nisse/daemon-protocol.schema.json /etc/claude-code/managed-settings.json          /usr/lib/systemd/user/nisse-daemon.service /usr/share/dbus-1/services/org.nisse.Daemon1.service; do
    [ -f "$root$f" ] || fail "$f is missing from the ISO (the AI core)"
done
python3 - "$root/etc/claude-code/managed-settings.json" "$root/usr/share/nisse/claude-settings.json" "$root/usr/share/nisse/daemon-protocol.schema.json" <<'PY' || fail "the AI core settings in the ISO are not what N-204, N-226 and N-220 say"
import json, sys
managed, daemon, schema = (json.load(open(p)) for p in sys.argv[1:4])
assert set(managed) == {"hooks", "extraKnownMarketplaces", "enabledPlugins"}, sorted(managed)
for e in ("PreToolUse", "PostToolUse"):
    cmds = [h["command"] for g in managed["hooks"][e] for h in g["hooks"]]
    assert cmds[0] == "/usr/bin/nisse-audit-hook --managed", cmds   # N-306b added the turn snapshot hook after it on PreToolUse
assert {e: [h["command"] for g in managed["hooks"][e] for h in g["hooks"]] for e in ("UserPromptSubmit", "Stop")} == {
    "UserPromptSubmit": ["/usr/bin/nisse-turn-hook"], "Stop": ["/usr/bin/nisse-turn-hook"]}
pre = [h for g in daemon["hooks"]["PreToolUse"] for h in g["hooks"]]
assert any(h["command"] == "/usr/bin/nisse-guard-hook" and h["timeout"] >= 1200 for h in pre), "the guardrail hold is in the daemon settings"
assert {"Session", "Approval", "AuditRecord", "Event", "EventsPage", "Device", "SignedRequest"} <= set(schema["definitions"])
PY
if grep -E '(^|/)claude$' <<< "$listing"; then
    fail "a file named claude is inside the ISO (Claude Code must not be bundled)"
fi

# The installer hook that routes hardware at install time (Anaconda runs everything in this directory).
[ -f "$root/usr/share/anaconda/post-scripts/90-nisse-hwroute.ks" ] \
    || fail "Anaconda post-script 90-nisse-hwroute.ks is missing"

# The Anaconda profile for ID=nisse (N-304). Anaconda matches profiles on the os-release ID only; without this file the
# installer fell back to LVM and an EFI directory called "default", and the boot loader step failed (N-303 finding).
prof="$root/etc/anaconda/profile.d/nisse.conf"
[ -f "$prof" ] || fail "the Anaconda profile /etc/anaconda/profile.d/nisse.conf is missing (N-304)"
grep -qx 'os_id = nisse' "$prof" || fail "the nisse profile must detect os_id = nisse"
grep -qx 'default_scheme = BTRFS' "$prof" || fail "the nisse profile must select BTRFS"
grep -qx 'ID=nisse' "$root/etc/os-release" || fail "os-release ID is not nisse (the profile is matched on it)"

# The Konqi pictures of other packages are gnome pictures (N-406a). The nisse-avatars file trigger removes the Konqi and Katie
# user pictures and replaces three pictures that keep their names; it must have fired when the image was built.
av="$root/usr/share/plasma/avatars"
ls "$av" | grep -qiE 'konqi|katie' && fail "a Konqi or Katie user picture is still in the image: $(ls "$av" | grep -iE 'konqi|katie' | head -3 | tr '\n' ',')"
gnomes="$(ls "$av" | grep -c ' gnome\.png$' || true)"
[ "$gnomes" -ge 16 ] || fail "expected the 16 activity gnome pictures in $av, found $gnomes"
[ -f "$av/nisse.png" ] || fail "the plain gnome user picture nisse.png is missing"
[ -d "$av/photos" ] || fail "the photo avatars were removed"
# N-416 (Bert, 2026-12-07): KDE's own wallpaper collection (plasma-workspace-wallpapers) is left out. Next stays: plasma-breeze-common owns it.
# Fedora's own wallpaper (F44 and the link Default) is left out too. kde-settings-plasma, which stays, owns the link Fedora -> Default:
# it leads nowhere, so it is no wallpaper and is not counted.
extra=""
for w in "$root"/usr/share/wallpapers/*; do
    [ -e "$w" ] || continue
    case "$(basename "$w")" in nisse | Next) ;; *) extra="$extra$(basename "$w")," ;; esac
done
[ -z "$extra" ] || fail "wallpapers other than nisse's are in the image: $extra (KDE's and Fedora's wallpaper packages should be left out)"
rep="$root/usr/share/nisse/art-replacements"
# (the "Fedora loves KDE" sticker, fedora-loves-kde.svg, came from plasma-welcome-fedora, which went with the Welcome Center in N-508)
[ ! -e "$root/usr/share/icons/hicolor/scalable/apps/fedora-loves-kde.svg" ] || fail "fedora-loves-kde.svg is in the image: plasma-welcome-fedora should be gone (N-508)"
# mascot_konqi_3rdparty.svg came from the packages that went with the Welcome Center (N-508): when a file is there it must be nisse's, and it may be gone
mk="$root/usr/share/icons/hicolor/scalable/apps/mascot_konqi_3rdparty.svg"
if [ -e "$mk" ]; then cmp -s "$mk" "$rep/mascot_konqi_3rdparty.svg" || fail "mascot_konqi_3rdparty.svg is not the nisse replacement (the nisse-avatars trigger did not run)"; fi
kc="usr/share/plasma/packages/org.kde.plasmasetup.finished/contents/ui/konqi-calling.png"
cmp -s "$root/$kc" "$rep/konqi-calling.png" || fail "$kc is not the nisse replacement (the nisse-avatars trigger did not run)"
[ ! -e "$root/usr/share/plasma/packages/org.kde.plasmasetup.finished/contents/ui/konqi-calling.png.license" ] \
    || fail "the old konqi-calling.png licence file is still beside the new picture"

# The nisse wallpaper (N-407a): installed with a light and a dark picture for each size, and the default in both looks.
wp="$root/usr/share/wallpapers/nisse"
[ -f "$wp/metadata.json" ] || fail "the nisse wallpaper is missing ($wp)"
[ -f "$wp/contents/images/1920x1080.png" ] && [ -f "$wp/contents/images_dark/1920x1080.png" ] \
    || fail "the nisse wallpaper lacks its light or dark 1920x1080 picture"
for laf in org.nisse.desktop org.nisse.desktop.light; do
    awk '$0=="[Wallpaper]"{s=1;next} /^\[/{s=0} s&&$1=="Image=nisse"{f=1} END{exit !f}' "$root/usr/share/plasma/look-and-feel/$laf/contents/defaults" \
        || fail "$laf does not default to the nisse wallpaper (Image=nisse under [Wallpaper])"
done

# The login screen (N-503): Plasma Login Manager's distro defaults name the nisse wallpaper (its greeter already takes the colors, the font
# and the icons from /etc/xdg/kdeglobals). The display manager itself is enabled by nisse-release's preset.
lg="$root/usr/lib/plasmalogin/defaults.conf"
[ -f "$lg" ] || fail "the login screen default is missing (/usr/lib/plasmalogin/defaults.conf)"
awk '$0=="[Greeter][Wallpaper][org.kde.image][General]"{s=1;next} /^\[/{s=0} s&&$1=="Image=file:///usr/share/wallpapers/nisse"{f=1} END{exit !f}' "$lg"     || fail "the login screen does not default to the nisse wallpaper"
if rpmq -q kde-settings-plasmalogin >/dev/null 2>&1; then fail "kde-settings-plasmalogin is installed (it ships Fedora's login wallpaper at the same path)"; fi
[ -f "$root/usr/libexec/plasma-login-greeter" ] || fail "the image has no Plasma Login greeter (the login screen the nisse wallpaper is for)"
echo "ok   the login screen defaults to the nisse wallpaper"

# The lock screen and the logout screen (N-504): the lock screen's layout is plasma-desktop's, so only its wallpaper is nisse's (a system
# default); the logout screen is nisse's own copy in both looks.
lk="$root/etc/xdg/kscreenlockerrc"
[ -f "$lk" ] || fail "the lock screen default is missing (/etc/xdg/kscreenlockerrc)"
awk '$0=="[Greeter][Wallpaper][org.kde.image][General]"{s=1;next} /^\[/{s=0} s&&$1=="Image=file:///usr/share/wallpapers/nisse"{f=1} END{exit !f}' "$lk" || fail "the lock screen does not default to the nisse wallpaper"
for laf in org.nisse.desktop org.nisse.desktop.light; do
    for f in Logout.qml LogoutButton.qml timer.js; do
        [ -f "$root/usr/share/plasma/look-and-feel/$laf/contents/logout/$f" ] || fail "$laf has no contents/logout/$f (nisse's logout screen)"
    done
done
echo "ok   the lock screen defaults to the nisse wallpaper and both looks carry nisse's logout screen"

# The Plasma splash (N-505): both looks carry nisse's own (the n and the comet ring) and name it, and so does the system default; Breeze's (with
# "Plasma made by KDE" and the KDE logo) is not what either look uses.
for laf in org.nisse.desktop org.nisse.desktop.light; do
    for f in Splash.qml images/n.svg images/comet.svg; do
        [ -f "$root/usr/share/plasma/look-and-feel/$laf/contents/splash/$f" ] || fail "$laf has no contents/splash/$f (nisse's splash)"
    done
    awk '$0=="[ksplashrc][KSplash]"{s=1;next} /^\[/{s=0} s&&$1=="Theme=" want{f=1} END{exit !f}' want="$laf" "$root/usr/share/plasma/look-and-feel/$laf/contents/defaults"         || fail "$laf does not name its own splash (Theme=$laf under [ksplashrc][KSplash])"
done
grep -qx 'Theme=org.nisse.desktop' "$root/etc/xdg/ksplashrc" || fail "the system default does not name nisse's splash (/etc/xdg/ksplashrc)"
echo "ok   both looks and the system default use nisse's splash"

# The default apps (N-508, build/default-apps.txt, docs/default-apps.md): every dropped package is out of the image and its launcher
# entries with it, every added one is in, a hidden one is in but its entry says NoDisplay=true, and the mail suite is wired to nothing.
# tests/build/test_image_apps.sh proves the same from the dependency solver before the ISO is built; this is the image itself.
pkgs="$(rpm --root "$root" -qa --qf '%{NAME}\n' 2>/dev/null | sort -u)"
[ -n "$pkgs" ] || fail "could not read the package list of the image (rpm --root)"
apps_n=0
while IFS='|' read -r kind pkg app entries; do
    case "$kind" in ""|"#"*) continue ;; esac
    has=0; printf '%s\n' "$pkgs" | grep -qx -- "$pkg" && has=1
    case "$kind" in
        drop) [ "$has" = 0 ] || fail "$app ($pkg) is dropped (N-508) but is in the image"
              for e in $entries; do [ ! -e "$root/usr/share/applications/$e" ] || fail "the launcher entry $e of the dropped $app is in the image"; done;;
        add)  [ "$has" = 1 ] || fail "$app ($pkg) is an addition (N-508) but is not in the image"
              for e in $entries; do [ -f "$root/usr/share/applications/$e" ] || fail "$app is in the image without its launcher entry $e"; done;;
        hide) [ "$has" = 1 ] || fail "$app ($pkg) should stay in the image, hidden (N-508)"
              for e in $entries; do grep -qx 'NoDisplay=true' "$root/usr/share/applications/$e" || fail "the launcher entry $e is not hidden (the nisse-defaults file trigger did not run)"; done;;
    esac
    apps_n=$((apps_n + 1))
done < "$(dirname "$0")/../../build/default-apps.txt"
# the mail suite's one autostart is turned off by the system default, and nothing else of it autostarts
awk '$0=="[General]"{s=1;next} /^\[/{s=0} s&&$1=="Autostart=false"{f=1} END{exit !f}' "$root/etc/xdg/kalendaracrc" || fail "/etc/xdg/kalendaracrc does not turn Calendar Reminders off (N-508)"
pim_auto="$(ls "$root/etc/xdg/autostart" | grep -iE 'akonadi|kmail|kontact|korganizer|kalarm|kaddressbook|merkuro' || true)"
[ -z "$pim_auto" ] || fail "a mail suite program has an autostart entry: $pim_auto (N-508)"
echo "ok   the default apps: $apps_n packages checked (dropped out, added in, hidden hidden), the mail suite wired to nothing"
# N-510a: KMail reads light with icons that follow its scheme, and does not nag about its version
grep -qx 'ColorScheme=NisseEmberLight' "$root/etc/xdg/kmail2rc" 2>/dev/null || fail "/etc/xdg/kmail2rc does not give KMail the light Ember scheme (N-510a)"
grep -qx 'checkerVersionEnabled=false' "$root/etc/xdg/kmail2rc" || fail "/etc/xdg/kmail2rc leaves KMail's version nag on (N-510a)"
for t in nisse_icons nisse_icons_dark; do
    grep -qx 'FollowsColorScheme=true' "$root/usr/share/icons/$t/index.theme" || fail "$t does not follow an app's color scheme, so KMail's light toolbar keeps white icons (N-510a)"
done
echo "ok   KMail is light with readable icons and no version nag"

# Discover and the update path (N-508b, docs/discover-spike.md): no RPM backend, so nothing in Discover can apply an RPM update outside
# nisse-update; the Flatpak backend and Discover itself are in. (The package-level checks are the drop and add lines above.)
dpl="$root/usr/lib64/qt6/plugins"
[ -x "$root/usr/bin/plasma-discover" ] || fail "Discover is not in the image (N-508b)"
[ ! -e "$dpl/discover/packagekit-backend.so" ] || fail "Discover's PackageKit (RPM) backend is in the image (N-508b)"
[ ! -e "$dpl/discover-notifier/DiscoverPackageKitNotifier.so" ] || fail "Discover's notifier PackageKit part is in the image (N-508b)"
[ -e "$dpl/discover/flatpak-backend.so" ] || fail "Discover's Flatpak backend is not in the image (N-508b)"
echo "ok   Discover has its Flatpak backend and no RPM backend or RPM notifier"

# The default taskbar (N-508a): the layout both looks ship pins only apps that are in the image, and no browser. The pin list is read
# from the installed layout script itself, not from the repo, so it is what a new user really gets.
pin_n=0
for look in org.nisse.desktop org.nisse.desktop.light; do
    layout="$root/usr/share/plasma/look-and-feel/$look/contents/layouts/org.kde.plasma.desktop-layout.js"
    [ -f "$layout" ] || fail "$look has no panel layout in the image (N-508a)"
    pins="$(sed -n '/writeConfig("launchers"/,/\])/p' "$layout" | grep -o '"[a-z]*:[^"]*"' | tr -d '"')"
    [ -n "$pins" ] || fail "no pinned launchers found in the $look layout (N-508a)"
    for pin in $pins; do
        case "$pin" in
            applications:*) desk="${pin#applications:}" ;;
            preferred://filemanager) desk=org.kde.dolphin.desktop ;;
            *) fail "the $look layout pins $pin: not a kind of pin the default taskbar may have (no browser, N-508a)" ;;
        esac
        f="$root/usr/share/applications/$desk"
        [ -f "$f" ] || fail "the $look layout pins $pin, but the image has no $desk (N-508a)"
        if grep -q '^Categories=.*WebBrowser' "$f"; then fail "the $look layout pins a web browser: $pin (N-508a)"; fi
        grep -qx 'NoDisplay=true' "$f" && fail "the $look layout pins $pin, whose launcher is hidden (N-508a)"
        pin_n=$((pin_n + 1))
    done
done
echo "ok   the default taskbar: $pin_n pins in the two looks, each an installed app that shows, none a browser"

# The taskbar pins choice (N-508c, docs/taskbar-pins-spike.md): the manifest (a multi choice for the first-boot wizard, shown AFTER every other
# choice), the root-side step, the first-login step and its autostart entry, and the wizard's taskbar page after the choices page. The
# live session has no pins file, so it keeps the layout's four pins.
mf="$root/usr/share/nisse/choices.d/90-taskbar-pins.toml"
[ -f "$mf" ] || fail "the taskbar pins manifest is not in the image (N-508c)"
grep -q '^kind = "multi"' "$mf" || fail "the taskbar pins choice is not a multi choice (N-508c)"
top=0
for t in "$root"/usr/share/nisse/choices.d/*.toml; do
    [ "$t" = "$mf" ] && continue
    # a settings-only choice (stage "settings", for example basic-graphics at order 95) is not a first-boot question, so it cannot put an app on the list
    grep -q '^stage = "settings"' "$t" && continue
    o="$(sed -n 's/^order = \([0-9]*\)/\1/p' "$t")"
    [ -n "$o" ] && [ "$o" -gt "$top" ] && top="$o"
done
mo="$(sed -n 's/^order = \([0-9]*\)/\1/p' "$mf")"
[ "$mo" -gt "$top" ] || fail "the taskbar pins choice (order $mo) does not come after every other choice (highest other $top) (N-508c)"
for f in /usr/libexec/nisse/nisse-taskbar-pins /usr/libexec/nisse/nisse-apply-taskbar-pins; do
    [ -x "$root$f" ] || fail "$f is not in the image or not executable (N-508c)"
done
[ -f "$root/etc/xdg/autostart/nisse-taskbar-pins.desktop" ] || fail "the first-login autostart entry is not in the image (N-508c)"
[ ! -e "$root/etc/nisse/taskbar-pins" ] || fail "the image ships a taskbar pins file, so the live session would not keep the layout's pins (N-508c)"
tw="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["X-KDE-Weight"])' "$root/usr/share/plasma/packages/org.nisse.setup.taskbar/metadata.json" 2>/dev/null || echo 0)"
cw="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["X-KDE-Weight"])' "$root/usr/share/plasma/packages/org.nisse.setup.choices/metadata.json" 2>/dev/null || echo 0)"
{ [ "$tw" -gt "$cw" ] && [ "$tw" -lt 200 ]; } || fail "the wizard's taskbar page (weight $tw) is not after the choices page ($cw) and before Finished (N-508c)"
echo "ok   the taskbar pins choice is in the image, last in the choice order; its wizard page comes after the choices page; no pins file ships"

# The Sunshine and trustworthy network choices (N-507c, docs/streaming-spike.md): four manifests ordered before the taskbar pins, the three
# scripts, the autostart entry of the config seed; and nothing of what the choices set ships already switched on (no starter config, no
# state file), so a machine where nobody said yes has no Sunshine port open.
for m in 40-trusted-network 50-sunshine 51-sunshine-web-ui 52-sunshine-start; do
    [ -f "$root/usr/share/nisse/choices.d/$m.toml" ] || fail "the choice $m is not in the image (N-507c)"
    o="$(sed -n 's/^order = \([0-9]*\)/\1/p' "$root/usr/share/nisse/choices.d/$m.toml")"
    [ -n "$o" ] && [ "$o" -lt 90 ] || fail "the choice $m does not come before the taskbar pins (N-507c)"
done
for f in /usr/libexec/nisse/nisse-network-trust /usr/libexec/nisse/nisse-sunshine-setup /usr/libexec/nisse/nisse-apply-sunshine-config; do
    [ -x "$root$f" ] || fail "$f is not in the image or not executable (N-507c)"
done
[ -f "$root/etc/xdg/autostart/nisse-sunshine-config.desktop" ] || fail "the Sunshine config autostart entry is not in the image (N-507c)"
[ ! -e "$root/etc/nisse/sunshine.conf" ] && [ ! -e "$root/etc/nisse/sunshine-setup.state" ] || fail "the image ships a Sunshine starter config or state, so Sunshine would already be set up (N-507c)"
echo "ok   the Sunshine and trustworthy network choices are in the image, before the taskbar pins, and nothing of them ships switched on"

# Moonlight and Sunshine (N-507a, docs/streaming-spike.md): both are in the image; Sunshine is OFF (its user service is not enabled by
# anything in the image), its ports are closed (the default firewall zone is public and no zone has the sunshine service), and its binary
# carries no software H.264 or HEVC encoder (the clean-repo decision).
[ -x "$root/usr/bin/moonlight" ] || fail "Moonlight is not in the image (N-507a)"
[ -x "$root/usr/bin/sunshine" ] || fail "Sunshine is not in the image (N-507a)"
# N-923b: the local model. nisse's own CPU-only Ollama (not Fedora's, which has no /v1/messages) and the model files, with the model's license; nothing
# starts the server yet (N-923c adds the unit).
[ -x "$root/usr/bin/ollama" ] || fail "ollama is not in the image (N-923a)"
[ -d "$root/usr/lib/ollama" ] && ls "$root"/usr/lib/ollama/libggml-cpu-sse42.so >/dev/null 2>&1 || fail "Ollama's CPU libraries are not in the image (N-923a)"
[ -f "$root/usr/share/nisse/models/manifests/registry.ollama.ai/library/qwen3-vl/2b-instruct" ] || fail "the local model's manifest is not in the image (N-923b)"
[ "$(ls "$root"/usr/share/nisse/models/blobs/ 2>/dev/null | wc -l)" -eq 5 ] || fail "the local model's five blobs are not in the image (N-923b)"
grep -q "Apache License" "$root"/usr/share/licenses/nisse-model-qwen3-vl/LICENSE 2>/dev/null || fail "the local model's license text is not in the image (N-923b)"
# N-923c: the on-demand service. Only the front door socket is enabled; the server and proxy start on the first connection, bound to loopback.
for u in nisse-local-model.socket nisse-local-model-proxy.service nisse-local-model.service; do
    [ -f "$root/usr/lib/systemd/system/$u" ] || fail "$u is not in the image (N-923c)"
done
[ -L "$root/etc/systemd/system/sockets.target.wants/nisse-local-model.socket" ] || [ -L "$root/usr/lib/systemd/system/sockets.target.wants/nisse-local-model.socket" ] \
    || grep -q "^enable nisse-local-model.socket" "$root"/usr/lib/systemd/system-preset/85-nisse-local-model.preset 2>/dev/null || fail "nisse-local-model.socket is not enabled (N-923c)"
# Windows programs (N-927a): the runtime and its licenses are in the image
for d in opt/nisse/proton; do
    [ -d "$root/$d" ] || fail "$d is not in the image (N-927a)"
done
[ ! -e "$root/usr/share/nisse/steam-runtime" ] || fail "the Steam Runtime is in the image: it is not shipped, umu downloads it (question 13)"
ls "$root"/opt/nisse/proton/GE-Proton*/proton >/dev/null 2>&1 || fail "Proton-GE's proton script is not in the image (N-927a)"
[ -x "$root/usr/bin/umu-run" ] || fail "umu-run is not in the image (N-927a)"
[ -f "$root/usr/share/licenses/nisse-proton-ge/LICENSE" ] || fail "Proton-GE's license text is not in the image (N-927a)"
# N-927h: what Wine Mono asks for, 64-bit and 32-bit; without them no .NET program starts
for f in x86_64-w64-mingw32/sys-root/mingw/bin/iconv.dll i686-w64-mingw32/sys-root/mingw/bin/iconv.dll i686-w64-mingw32/sys-root/mingw/bin/libgcc_s_dw2-1.dll; do
    [ -f "$root/usr/$f" ] || fail "/usr/$f is not in the image, so .NET programs cannot start (N-927h)"
done
ls "$root"/usr/bin/wine "$root"/usr/bin/winetricks >/dev/null 2>&1 || fail "wine or winetricks is not in the image (N-927a)"
# N-927c: a double-click on a Windows program starts nisse-win-run
[ -x "$root/usr/bin/nisse-win-run" ] || fail "nisse-win-run is not in the image (N-927c)"
grep -q "^application/x-msi=nisse-win-run.desktop;" "$root/etc/xdg/kde-mimeapps.list" 2>/dev/null || fail "Windows programs do not open with nisse-win-run by default (N-927c)"
grep -q "^Exec=/usr/bin/nisse-win-run" "$root/usr/share/applications/nisse-win-run.desktop" 2>/dev/null || fail "nisse-win-run.desktop is not in the image (N-927c)"
grep -q "^ListenStream=127.0.0.1:11436" "$root/usr/lib/systemd/system/nisse-local-model.socket" || fail "the local model's socket is not on loopback only (N-923c)"
# N-923d: the system's default backends file, so that a person who set nothing up steps down to the local model with the internet away
grep -q '^offline = "local"' "$root/etc/nisse/backends.toml" 2>/dev/null || fail "/etc/nisse/backends.toml does not name the offline backend (N-923d)"
grep -q 'model = "qwen3-vl:2b-instruct"' "$root/etc/nisse/backends.toml" 2>/dev/null || fail "the default config's local model is not the one the image carries (N-923d)"
sun_unit=app-dev.lizardbyte.app.Sunshine.service
[ -f "$root/usr/lib/systemd/user/$sun_unit" ] || fail "Sunshine's user service file is not in the image (N-507a)"
if find "$root/etc/systemd/user" "$root/usr/lib/systemd/user" -name "$sun_unit" \( -type l -o -path '*.wants/*' -o -path '*.requires/*' \) 2>/dev/null | grep -q .; then
    fail "something in the image enables Sunshine's user service (N-507a)"
fi
if grep -rIl 'sunshine' "$root"/usr/lib/systemd/user-preset "$root"/etc/systemd/user-preset "$root"/usr/lib/systemd/system-preset 2>/dev/null | grep -q .; then
    fail "a systemd preset names Sunshine (N-507a)"
fi
[ -f "$root/usr/lib/firewalld/services/sunshine.xml" ] || fail "the sunshine firewalld service is not in the image (N-507a)"
sudo grep -qx 'DefaultZone=public' "$root/etc/firewalld/firewalld.conf" || fail "the default firewall zone is not public (N-507a: Sunshine's ports rely on it)"
if grep -rl 'sunshine' "$root/etc/firewalld" "$root/usr/lib/firewalld/zones" "$root/usr/lib/firewalld/policies" 2>/dev/null | grep -q .; then
    fail "a firewall zone or policy of the image has the sunshine service (N-507a)"
fi
if strings -a "$root/usr/bin/sunshine" | grep -qiE 'libx264|libx265|x264 |x265 |openh264'; then fail "Sunshine in the image carries x264, x265 or OpenH264 (N-507a)"; fi
echo "ok   Moonlight and Sunshine are in the image; Sunshine is off, its ports are closed (zone public, no zone has its service) and it carries no software H.264 or HEVC encoder"

# The menu of proprietary and third-party options (N-507d, docs/proprietary-options.md): the command, the catalog and the choice (ordered before
# the taskbar pins) are in the image, its wizard page comes after the choices page and before the taskbar page, the keys it relies on are
# there, and NOTHING it offers ships: no third-party repository file and none of the packages.
[ -x "$root/usr/bin/nisse-extras" ] || fail "nisse-extras is not in the image (N-507d)"
[ -f "$root/usr/share/nisse/choices.d/80-extras.toml" ] || fail "the extras choice is not in the image (N-507d)"
# the board families (N-514a): their choice comes before the options choice, the fetch script and its pins are there, and none of what they fetch ships
[ -f "$root/usr/share/nisse/choices.d/70-boards.toml" ] && [ -x "$root/usr/libexec/nisse/nisse-fetch-board" ] && [ -f "$root/usr/share/nisse/extras.d/boards.pins" ] || fail "the board families are not in the image (N-514a)"
[ ! -e "$root/opt/esp-idf" ] && [ ! -e "$root/opt/pico-sdk" ] && [ ! -e "$root/usr/local/bin/arduino-cli" ] && [ ! -e "$root/usr/local/bin/picotool" ] || fail "the image ships a board toolchain that is an option to tick (N-514a)"
o="$(sed -n 's/^order = \([0-9]*\)/\1/p' "$root/usr/share/nisse/choices.d/80-extras.toml")"
[ -n "$o" ] && [ "$o" -lt 90 ] || fail "the extras choice does not come before the taskbar pins (N-507d)"
NISSE_EXTRAS_DIR="$root/usr/share/nisse/extras.d" "$root/usr/bin/nisse-extras" validate | grep -q '13 options' || fail "the catalog in the image does not validate (N-507d)"
[ -f "$root/usr/share/plasma/packages/org.nisse.setup.extras/contents/ui/main.qml" ] || fail "the options page is not in the image (N-507d)"
for k in rpmfusion/RPM-GPG-KEY-rpmfusion-free-fedora-44 rpmfusion/RPM-GPG-KEY-rpmfusion-nonfree-fedora-44; do
    [ -f "$root/usr/share/distribution-gpg-keys/$k" ] || fail "the signing key $k is not in the image (N-507d)"
done
[ -x "$root/usr/bin/gpg" ] && [ -x "$root/usr/bin/curl" ] || fail "gpg or curl is missing: nisse-extras checks a downloaded key with them (N-507d)"
# Fedora's own fedora-workstation-repositories ships definitions for Chrome, Steam and the NVIDIA driver, all disabled: those are fine. What must not
# ship is a file nisse-extras writes, or any such repository enabled.
if ls "$root"/etc/yum.repos.d/ 2>/dev/null | grep -qiE 'nisse-extras|lizardbyte'; then fail "a repository file that nisse-extras writes ships in the image (N-507d)"; fi
if grep -liE '^enabled=1' "$root"/etc/yum.repos.d/*rpmfusion* "$root"/etc/yum.repos.d/*google* >/dev/null 2>&1; then fail "a third-party repository is enabled in the image (N-507d)"; fi
for p in google-chrome-stable steam akmod-nvidia xorg-x11-drv-nvidia libavcodec-freeworld mesa-va-drivers-freeworld Sunshine openh264; do
    if rpm --root "$root" -q "$p" >/dev/null 2>&1; then fail "the image ships $p, which is an option to tick (N-507d)"; fi
done
# N-507e: what the boot-time apply leaves out is applied by a service that runs once the network is online and is not ordered before the login screen
[ -x "$root/usr/libexec/nisse/nisse-extras-retry" ] || fail "the options retry script is not in the image (N-507e)"
if grep -q 'display-manager' "$root/usr/lib/systemd/system/nisse-extras-retry.service"; then fail "the options retry service is ordered around the display manager (N-507e)"; fi
grep -q 'ExecStart=/usr/bin/nisse-choices apply --boot' "$root/usr/lib/systemd/system/nisse-choices-apply.service" || fail "the boot apply service does not pass --boot (N-507e)"
[ ! -e "$root/var/lib/nisse/extras/state.json" ] || fail "the image ships an options state file, so something would count as installed (N-507d)"
# The dev toolchain (N-513, docs/dev-toolchain.md): the meta package is installed, its tools run, the Rust commands are the first-use shims (Rust itself is
# not on the image), and nothing personal is in the image.
case "$(rpmq -q nisse-devtools 2>/dev/null)" in nisse-devtools-*) ;; *) fail "nisse-devtools is not installed in the image (N-513)" ;; esac
for t in git gcc g++ make cmake ninja gdb clang clangd rg jq curl python3 uv node npm podman distrobox nvim esptool dfu-util picocom rustup-init nisse-rust-setup cargo rustc rust-analyzer; do
    [ -x "$root/usr/bin/$t" ] || fail "$t is not in the image (N-513)"
done
grep -q 'nisse-rust-setup' "$root/usr/bin/cargo" || fail "cargo in the image is not the first-use shim (N-513)"
[ ! -d "$root/usr/lib/rustlib" ] && [ ! -d "$root/usr/lib64/rustlib" ] || fail "the image ships Rust itself (N-513)"
[ -f "$root/etc/profile.d/nisse-rust.sh" ] || fail "the Rust profile snippet is not in the image (N-513)"
[ -f "$root/usr/lib/udev/rules.d/60-nisse-boards.rules" ] || fail "the board udev rules are not in the image (N-514)"
grep -q 'UserGroups=.*dialout' "$root/etc/xdg/nissesetuprc" || fail "the wizard does not add the first user to dialout (N-514)"
echo "ok   the dev toolchain is in the image (meta package, the tools, the first-use Rust shims) and Rust itself is not"
echo "ok   the options menu is in the image (command, ten-option catalog, choice before the taskbar pins, page), its keys are there, and nothing it offers ships"

# Every approved art asset (N-415): the path-by-path check of the whole manifest against the image.
art_n=0
while read -r path pkg task opts; do
    case "$path" in ""|"#"*) continue ;; esac
    case "$path" in
        */)
            min="${opts#min=}"; [ -n "$opts" ] || min=1
            # a folder that is not in the image at all counts as 0 files (find fails, and under pipefail that used to end the whole
            # test silently, so every check after this one never ran)
            have="$({ find "$root$path" -type f 2>/dev/null || true; } | wc -l)"
            [ "$have" -ge "$min" ] || fail "approved art ($task, $pkg): $path has $have files in the image, expected at least $min"
            ;;
        *)
            [ -e "$root$path" ] || fail "approved art ($task, $pkg): $path is not in the image"
            [ -f "$root$path" ] || fail "approved art ($task, $pkg): $path does not resolve to a file (a broken link?)"
            ;;
    esac
    art_n=$((art_n + 1))
done < "$(dirname "$0")/../rpm/approved-art.txt"
[ "$art_n" -ge 25 ] || fail "the approved-art manifest was read as only $art_n lines"
echo "ok   $art_n approved art paths are in the image"

# The nisse sound theme (N-414): a freedesktop sound theme that falls back to ocean, selected by the system default, with the names
# Plasma 6.6 asks for (the startkde event plays desktop-login, the volume feedback audio-volume-change, error events dialog-error...).
snd="$root/usr/share/sounds/nisse"
grep -qx 'Name=nisse' "$snd/index.theme" || fail "the nisse sound theme is missing ($snd/index.theme)"
grep -qx 'Inherits=ocean,freedesktop' "$snd/index.theme" || fail "the nisse sound theme must inherit ocean and freedesktop"
for n in desktop-login desktop-logout audio-volume-change dialog-error dialog-error-serious message-new-instant nisse-needs-you; do
    [ -f "$snd/stereo/$n.wav" ] || fail "the nisse sound theme lacks $n.wav (a missing file or a broken link)"
done
[ -f "$root/usr/share/sounds/ocean/index.theme" ] || fail "the ocean sound theme the nisse theme inherits is not installed"
awk '$0=="[Sounds]"{s=1;next} /^\[/{s=0} s&&$1=="Theme=nisse"{f=1} END{exit !f}' "$root/etc/xdg/kdeglobals" \
    || fail "/etc/xdg/kdeglobals does not select the nisse sound theme (Theme=nisse under [Sounds])"
# What plays desktop-login and desktop-logout on Plasma 6.6.4 (the image's version): the notifyrc events and the programs that emit
# them (their names are UTF-16 strings in the binaries). Plasma 6.8's plasma-startupsound.service does not exist here.
nrc="$root/usr/share/knotifications6/plasma_workspace.notifyrc"
[ -f "$nrc" ] || fail "plasma_workspace.notifyrc is missing"
grep -qx 'Sound=desktop-login' "$nrc" || fail "the startkde event no longer plays desktop-login"
grep -qx 'Sound=desktop-logout' "$nrc" || fail "the exitkde event no longer plays desktop-logout"
LC_ALL=C grep -qaP 's\x00t\x00a\x00r\x00t\x00k\x00d\x00e\x00' "$root/usr/bin/plasma_session" \
    || fail "plasma_session no longer emits the startkde event: nothing would play the login sound"
LC_ALL=C grep -qaP 'e\x00x\x00i\x00t\x00k\x00d\x00e\x00' "$root/usr/bin/ksmserver" \
    || fail "ksmserver no longer emits the exitkde event: nothing would play the logout sound"

# The panel is a docked sidebar that runs from login (N-415a): the layer-shell plugin it loads at run time is in the image, and the
# login autostart starts it closed.
case "$(rpmq -q layer-shell-qt 2>/dev/null)" in layer-shell-qt-*) ;; *) fail "layer-shell-qt is not installed (the sidebar is a layer-shell surface)" ;; esac
[ -f "$root/usr/lib64/qt6/plugins/wayland-shell-integration/liblayer-shell.so" ] || fail "the layer-shell plugin is missing: the panel would open as a normal window"
grep -qx 'Exec=nisse-panel --background' "$root/etc/xdg/autostart/nisse-panel-autostart.desktop" || fail "nothing starts the panel at login (/etc/xdg/autostart/nisse-panel-autostart.desktop)"

# The nisse cursor theme (N-408): the two logo cursors replaced, everything else inherited from Breeze, and the default in both looks.
cth="$root/usr/share/icons/nisse_cursors"
grep -qx 'Inherits=breeze_cursors' "$cth/index.theme" || fail "nisse_cursors must inherit breeze_cursors"
[ -f "$cth/cursors/x-cursor" ] && [ -f "$cth/cursors/wayland-cursor" ] || fail "nisse_cursors lacks x-cursor or wayland-cursor"
[ -d "$root/usr/share/icons/breeze_cursors/cursors" ] || fail "breeze_cursors is missing (nisse_cursors inherits it)"
for laf in org.nisse.desktop org.nisse.desktop.light; do
    grep -qx 'cursorTheme=nisse_cursors' "$root/usr/share/plasma/look-and-feel/$laf/contents/defaults" \
        || fail "$laf does not default to the nisse_cursors cursor theme"
done

# The nisse icon themes (N-409): overlays on Breeze with exactly three icons, the default in both looks and the system default;
# the installer icon (anaconda) is the logo on a disk.
for t in nisse_icons:breeze nisse_icons_dark:breeze-dark; do
    d="$root/usr/share/icons/${t%%:*}"
    grep -qx "Inherits=${t##*:}" "$d/index.theme" || fail "${t%%:*} must inherit ${t##*:}"
    for f in scalable/apps/preferences-system.svg scalable/apps/utilities-terminal.svg scalable/apps/org.fedoraproject.AnacondaInstaller.svg scalable/places/start-here-kde-plasma.svg; do
        [ -f "$d/$f" ] || fail "${t%%:*} lacks $f"
    done
    [ -d "$root/usr/share/icons/${t##*:}" ] || fail "the base icon theme ${t##*:} is missing"
done
grep -qx 'Theme=nisse_icons_dark' "$root/usr/share/plasma/look-and-feel/org.nisse.desktop/contents/defaults" || fail "the dark look does not default to nisse_icons_dark"
# N-516b: the running installer is slitherer, which names itself org.fedoraproject.AnacondaInstaller (its desktop file name and window
# icon); the taskbar shows that icon (live run 2026-12-07), so the name must stay the one liveinst.desktop and nisse's icon use.
strings "$root/usr/bin/slitherer" | grep -x 'org.fedoraproject.AnacondaInstaller' >/dev/null || fail "slitherer no longer names itself org.fedoraproject.AnacondaInstaller: the installer's taskbar icon would change (N-516b)"
grep -qx 'Icon=org.fedoraproject.AnacondaInstaller' "$root/usr/share/applications/liveinst.desktop" || fail "liveinst.desktop does not ask for the installer icon (N-516b)"
[ "$(rpm --root "$root" -qf --qf '%{NAME}' /usr/share/icons/hicolor/scalable/apps/org.fedoraproject.AnacondaInstaller.svg 2>/dev/null)" = nisse-branding ] \
    || fail "the installer icon org.fedoraproject.AnacondaInstaller is not nisse's (N-516b)"
grep -qx 'Theme=nisse_icons' "$root/usr/share/plasma/look-and-feel/org.nisse.desktop.light/contents/defaults" || fail "the light look does not default to nisse_icons"
grep -qx 'Theme=nisse_icons_dark' "$root/etc/xdg/kdeglobals" || fail "/etc/xdg/kdeglobals does not default to nisse_icons_dark"
grep -q 'id="drive"' "$root/usr/share/icons/hicolor/scalable/apps/anaconda.svg" || fail "the anaconda icon is not the logo on a disk"

# The AI panel app's icon is the three-star sparkle (N-409a), at every size; the taskbar's two nisse entries are the Start disc and it.
grep -qx 'Icon=nisse-assistant' "$root/usr/share/applications/nisse-panel.desktop" || fail "nisse-panel.desktop does not use the nisse-assistant icon"
for f in scalable/apps/nisse-assistant.svg 48x48/apps/nisse-assistant.png 16x16/apps/nisse-assistant.png 512x512/apps/nisse-assistant.png; do
    [ -f "$root/usr/share/icons/hicolor/$f" ] || fail "the assistant icon $f is missing from hicolor"
done
launchers="$(grep -v '^ *//' "$root/usr/share/plasma/look-and-feel/org.nisse.desktop/contents/layouts/org.kde.plasma.desktop-layout.js" | grep -o 'applications:[a-zA-Z.-]*\.desktop\|preferred://[a-z]*' | tr '\n' ' ')"
case "$launchers" in "applications:nisse-panel.desktop preferred://filemanager applications:org.kde.konsole.desktop applications:systemsettings.desktop ") ;; *) fail "the pinned taskbar launchers changed: $launchers" ;; esac

# The live desktop's Install to Hard Drive launcher (N-410): liveinst.desktop names an icon that must resolve, or the launcher shows a
# blank page. It is the working pickaxe, shipped by nisse-branding in place of fedora-logos' icon.
inst_icon="$(sed -n 's/^Icon=//p' "$root/usr/share/applications/liveinst.desktop" | head -1)"
[ -n "$inst_icon" ] || fail "liveinst.desktop names no icon"
[ -f "$root/usr/share/icons/hicolor/scalable/apps/$inst_icon.svg" ] || fail "the icon liveinst.desktop names ($inst_icon) does not exist in hicolor: the launcher would show a blank page"
grep -q 'id="pickaxe"' "$root/usr/share/icons/hicolor/scalable/apps/$inst_icon.svg" || fail "the installer launcher icon is not the working pickaxe"

# The live session itself: livesys creates the live user and sets up autologin; without these units the ISO boots to
# a login prompt instead of the desktop (Fedora enables them through its own preset file, which nisse-release replaced).
for u in livesys.service livesys-late.service; do
    # -L, not -e: the enable symlink's target is absolute (/usr/lib/...), so -e would resolve it on the host
    [ -L "$root/etc/systemd/system/multi-user.target.wants/$u" ] || fail "$u is not enabled in the image"
done

# Presets: every unit the nisse presets enable must be enabled once the image applies its presets. The static image only
# has the units whose package scriptlets preset them; systemd applies the rest (preset-all) at the live system's first
# boot, so simulate that on a writable overlay of the image. Units of packages that are not installed are skipped and
# listed. 80-nisse-desktop sorts first and wins.
mkdir "$work/upper" "$work/ovwork" "$work/merged"
sudo mount -t overlay overlay -o "lowerdir=$root,upperdir=$work/upper,workdir=$work/ovwork" "$work/merged" \
    || fail "cannot mount an overlay on the image"
merged="$work/merged"
sudo systemctl --root="$merged" preset-all >/dev/null 2>&1 || fail "systemctl preset-all failed on the image"
sudo systemctl --root="$merged" --global preset-all >/dev/null 2>&1 || fail "systemctl --global preset-all failed on the image"
presets="$(dirname "$0")/../../packaging/rpm/nisse-release"
disabled_by_nisse="$(sed -n 's/^disable \([^*]*\)$/\1/p' "$presets/80-nisse-desktop.preset")"
skipped=""; checked=0
while read -r unit; do
    grep -qxF "$unit" <<< "$disabled_by_nisse" && continue
    if [ ! -e "$root/usr/lib/systemd/system/$unit" ]; then skipped="$skipped $unit"; continue; fi
    state="$(sudo systemctl --root="$merged" is-enabled "$unit" 2>/dev/null || true)"
    case "$state" in
        enabled|enabled-runtime|alias|static|indirect|generated) checked=$((checked + 1)) ;;
        *) fail "$unit is enabled by the preset but is '$state' after the image applies its presets" ;;
    esac
done < <(cat "$presets/80-nisse-desktop.preset" "$presets/85-display-manager.preset" "$presets/90-default.preset" |
         sed -n 's/^enable \([^*[:space:]]*\)$/\1/p' | sort -u)
echo "presets: $checked enabled units checked in the image; not installed, skipped:${skipped:- none}" | fold -w 150

# N-507e: the options retry service is enabled by its preset
state="$(sudo systemctl --root="$merged" is-enabled nisse-eye-install.service 2>/dev/null || true)"
case "$state" in enabled | enabled-runtime) ;; *) fail "nisse-eye-install.service is '$state' after the image applies its presets, expected enabled (N-621)" ;; esac
state="$(sudo systemctl --root="$merged" is-enabled nisse-extras-retry.service 2>/dev/null || true)"
case "$state" in enabled | enabled-runtime) ;; *) fail "nisse-extras-retry.service is '$state' after the image applies its presets, expected enabled (N-507e)" ;; esac

# An SSH server is opt-in: after the presets are applied sshd must not be enabled.
ssh_state="$(sudo systemctl --root="$merged" is-enabled sshd.service 2>/dev/null || true)"
case "$ssh_state" in
    enabled|enabled-runtime) fail "sshd.service is enabled by default in the image" ;;
esac

# The same for the user preset (a desktop session's PipeWire, WirePlumber, xdg-user-dirs): --global reads the user units.
for unit in wireplumber.service pipewire-pulse.socket xdg-user-dirs.service; do
    [ -e "$root/usr/lib/systemd/user/$unit" ] || fail "user unit $unit is not installed in the image"
    state="$(sudo systemctl --root="$merged" --global is-enabled "$unit" 2>/dev/null || true)"
    [ "$state" = enabled ] || fail "user unit $unit is '$state' in the image, expected enabled"
done

# The image as it is, not the overlay above: the first boot applies the system presets, but nothing ever applies the presets of the person's session, so a nisse unit
# that its own package did not enable stays off for good (AI Native's was, found 2026-12-25; the overlay hid it).
nisse_units="$(sed -n 's/^enable //p' "$root"/usr/lib/systemd/user-preset/8[1-9]-nisse*.preset)"
[ -n "$nisse_units" ] || fail "no nisse preset for the person's session in the image"
for unit in $nisse_units; do
    state="$(sudo systemctl --root="$root" --global is-enabled "$unit" 2>/dev/null || true)"
    [ "$state" = enabled ] || fail "$unit is '$state' in the image itself: no session would ever start it"
done

# Package database checks: the release-repo-only decision (Qt 6.10) and Fedora's KDE release package is gone.
case "$(rpmq -qf /usr/bin/pw-dump 2>/dev/null)" in pipewire-utils-*) ;; *) fail "pw-dump is not from pipewire-utils" ;; esac
qt="$(rpmq -q --qf '%{version}' qt6-qtbase 2>/dev/null)" || fail "qt6-qtbase is not installed in the image"
case "$qt" in 6.10*) ;; *) fail "qt6-qtbase is $qt, expected 6.10.x (release repo only, no updates)";; esac
if rpmq -q fedora-release-kde >/dev/null 2>&1; then fail "fedora-release-kde is installed (nisse must use nisse-release)"; fi
# N-902: Fedora's remix rules name fedora-release-notes with fedora-logos and fedora-release as packages a remix removes
if rpmq -q fedora-release-notes >/dev/null 2>&1; then fail "fedora-release-notes is installed: a remix replaces it (N-902, docs/remix-compliance.md)"; fi
rpmq -q nisse-release >/dev/null 2>&1 || fail "nisse-release is not installed"

# Fedora's placeholder art (generic-logos: the hot dog on the start button, About page and installer) must be gone, and
# every path it owned must be either replaced by nisse-branding or deliberately dropped (tests/rpm/placeholder-paths.txt).
for pkg in generic-logos fedora-logos; do
    if rpmq -q "$pkg" >/dev/null 2>&1; then fail "$pkg is installed: Fedora's placeholder art is in the image"; fi
done
manifest="$(dirname "$0")/../rpm/placeholder-paths.txt"
replaced=0
while read -r kind path sha spec; do
    owner="$(rpmq -qf "$path" 2>/dev/null)" || fail "the replacement for $path is missing from the image"
    case "$owner" in nisse-branding-*) ;; *) fail "$path is owned by $owner, not nisse-branding" ;; esac
    if [ "$sha" != symlink ]; then
        [ -f "$root$path" ] || fail "$path is not a file in the image"
        now="$(sudo sha256sum "$root$path" | cut -c1-16)"
        [ "$now" != "$sha" ] || fail "$path is still Fedora's placeholder (sha256 $sha)"
    fi
    replaced=$((replaced + 1))
done < <(grep '^R ' "$manifest")
while read -r kind path sha reason; do
    [ ! -e "$root$path" ] || fail "$path (dropped placeholder: $reason) is still in the image"
done < <(grep '^D ' "$manifest")
# The About page's picture is whatever kde-settings' kcm-about-distrorc names, and the start button's icon is `start-here`
# (Fedora's look-and-feel setup script): both must resolve to nisse-branding files, whatever the Fedora packages do next.
about_logo="$(sed -n 's/^LogoPath=//p' "$root/etc/xdg/kcm-about-distrorc" 2>/dev/null | head -1)"
[ -n "$about_logo" ] || fail "no LogoPath in /etc/xdg/kcm-about-distrorc (how does the About page pick its logo?)"
case "$(rpmq -qf "$about_logo" 2>/dev/null)" in nisse-branding-*) ;; *) fail "the About page logo $about_logo is not a nisse-branding file" ;; esac
case "$(rpmq -qf /usr/share/icons/hicolor/scalable/apps/start-here.svg 2>/dev/null)" in nisse-branding-*) ;; *) fail "the start button icon start-here.svg is not a nisse-branding file" ;; esac
# The installer's look (ledger N-411): cockpit takes the Anaconda WebUI's colors and logo from the folder named after os-release ID.
for f in branding.css logo.png favicon.ico apple-touch-icon.png; do
    [ -f "$root/usr/share/cockpit/branding/nisse/$f" ] || fail "the installer branding folder lacks $f"
done
grep -qx 'ID=nisse' "$root/etc/os-release" || grep -qx 'ID=nisse' "$root/usr/lib/os-release" || fail "os-release ID is not nisse, so cockpit would not pick the nisse branding folder"
grep -qF '#e0623f' "$root/usr/share/cockpit/branding/nisse/branding.css" || fail "the installer branding has no Ember"
# N-516c: the upstream texts Bert marked are reworded in the image (the nisse-defaults file trigger ran when the image was built)
rebrand="$root/usr/share/nisse/rebrand.txt"
[ -f "$rebrand" ] || fail "the image has no /usr/share/nisse/rebrand.txt"
while IFS='|' read -r path field text; do
    case "$path" in '#'* | '') continue ;; esac
    [ -f "$root$path" ] || { fail "a reworded file is missing from the image: $path"; continue; }
    case "$path" in
        *.desktop) grep -qxF "$field=$text" "$root$path" || fail "$path still has its upstream $field (expected: $text)" ;;
        *) grep -qF "<$field>$text</$field>" "$root$path" || fail "$path still has its upstream <$field> (expected: $text)" ;;
    esac
done < "$rebrand"
grep -q '<name>KDE Plasma Desktop</name>\|<name>Fedora Linux</name>' "$root/usr/share/metainfo/org.kde.plasmashell.metainfo.xml" "$root/usr/share/metainfo/org.fedoraproject.fedora.metainfo.xml" \
    && fail "KDE Plasma Desktop or Fedora Linux is still shown as the system's name"
echo "branding: the marked upstream texts read as nisse (N-516c)"
# N-516d: the last page's Fedora feedback block (QR code and forum link) is hidden
grep -qF '.feedback-section' "$root/usr/share/cockpit/branding/nisse/branding.css" || fail "the installer still shows Fedora's feedback block (no .feedback-section rule)"
echo "installer look: the nisse cockpit branding folder is in the image and matches the os-release ID, with no Fedora feedback block"

echo "placeholder art: $replaced paths replaced by nisse-branding, $(grep -c '^D ' "$manifest") dropped, generic-logos absent"

# The nisse global themes (ledger N-108). Fedora's look-and-feel package stays installed because plasma-workspace
# requires it at an exact version, so the test is about the DEFAULT: nisse's file is the first one the session reads,
# and it names a nisse look, whatever Fedora's kde-settings profile still says further down the search path.
for id in org.nisse.desktop org.nisse.desktop.light; do
    [ -f "$root/usr/share/plasma/look-and-feel/$id/metadata.json" ] || fail "look-and-feel $id missing from the image"
done
case "$(rpmq -qf /etc/xdg/kdeglobals 2>/dev/null)" in nisse-lookandfeel-*) ;; *) fail "/etc/xdg/kdeglobals is not owned by nisse-lookandfeel" ;; esac
grep -qx 'LookAndFeelPackage=org.nisse.desktop' "$root/etc/xdg/kdeglobals" || fail "the system default look-and-feel is not org.nisse.desktop"
grep -qx 'ColorScheme=NisseEmber' "$root/etc/xdg/kdeglobals" || fail "the system default color scheme is not NisseEmber"
grep -qE '^ *XDG_CONFIG_DIRS=/etc/xdg:/usr/share/kde-settings' "$root/etc/xdg/plasma-workspace/env/env.sh" \
    || fail "Fedora's session env no longer searches /etc/xdg before its own profile: nisse's system default would lose"
echo "look and feel: org.nisse.desktop is the system default, Fedora's profile is searched after it"

# The default panel layout (ledger N-109): both looks carry the script, and the nisse panel app it pins really exists.
for id in org.nisse.desktop org.nisse.desktop.light; do
    f="$root/usr/share/plasma/look-and-feel/$id/contents/layouts/org.kde.plasma.desktop-layout.js"
    [ -f "$f" ] || fail "$id has no default panel layout script"
    grep -q 'applications:nisse-panel.desktop' "$f" || fail "the $id layout does not pin the nisse panel app"
done
case "$(rpmq -qf /usr/share/applications/nisse-panel.desktop 2>/dev/null)" in nisse-panel-*) ;; *) fail "nisse-panel.desktop is not owned by nisse-panel" ;; esac
echo "panel layout: both looks pin the nisse panel app first"

# The approved desktop defaults (docs/defaults.md, ledger N-111). Night Light and Meta+N are ours; the rest are Fedora's
# or Plasma's values kept on purpose, so assert that Fedora's kde-settings still ships them.
prof="$root/usr/share/kde-settings/kde-profile/default/xdg"
case "$(rpmq -qf /etc/xdg/kwinrc 2>/dev/null)" in nisse-defaults-*) ;; *) fail "/etc/xdg/kwinrc is not owned by nisse-defaults" ;; esac
grep -qx 'Active=true' "$root/etc/xdg/kwinrc" || fail "Night Light is not on by default"
grep -qx 'NightTemperature=4500' "$root/etc/xdg/kwinrc" || fail "the Night Light night temperature is not 4500"
grep -qx 'SingleClick=false' "$prof/kdeglobals" || fail "Fedora no longer sets double-click (approved default 1)"
grep -qx 'loginMode=default' "$prof/ksmserverrc" || fail "Fedora no longer starts sessions empty (approved default 7)"
grep -q 'exclude folders.*=\$HOME' "$prof/baloofilerc" || fail "Fedora no longer excludes the home folder from indexing (approved default 8)"
grep -qx 'VirtualKeyboardEnabled=true' "$prof/kwinrc" || fail "Fedora no longer enables the on-screen keyboard (approved default 9)"
grep -qx 'X-KDE-Shortcuts=Meta+N' "$root/usr/share/kglobalaccel/nisse-panel.desktop" || fail "Meta+N is not the nisse panel's default shortcut"
echo "defaults: Night Light on at 4500 K, Meta+N for the panel, Fedora's kept values still in place"

# The terminal (ledger N-112): the nisse scheme and profile are in the image, and the default profile names them.
for f in /usr/share/konsole/NisseEmber.colorscheme /usr/share/konsole/Nisse.profile; do
    [ -f "$root$f" ] || fail "$f missing from the image"
done
grep -qx 'DefaultProfile=Nisse.profile' "$root/usr/share/kde-settings/kde-profile/default/xdg/konsolerc" || fail "the default Konsole profile is not Nisse.profile"
case "$(rpmq -qf /etc/xdg/konsolerc 2>/dev/null)" in konsole-part-*) ;; *) fail "/etc/xdg/konsolerc is no longer owned by konsole-part (Fedora changed where it keeps Konsole's defaults)" ;; esac
echo "terminal: the nisse scheme and profile are the Konsole default"

# Rollback block 2 (ledger N-305): the snapshot package is in the image with its dnf5 hook, scripts and presets, and
# snapper plus the actions plugin it needs are there. The live image must not carry a snapper root config: the setup unit
# makes it at first boot of an installed btrfs system only.
case "$(rpmq -q nisse-snapshots 2>/dev/null)" in nisse-snapshots-*) ;; *) fail "nisse-snapshots is not installed in the image" ;; esac
for p in snapper libdnf5-plugin-actions btrfs-progs; do rpmq -q "$p" >/dev/null 2>&1 || fail "$p is not installed (nisse-snapshots needs it)"; done
for f in /usr/libexec/nisse/nisse-snapshot-hook /usr/libexec/nisse/nisse-snapshot-setup /usr/libexec/nisse/nisse-snapshot-prune /usr/libexec/nisse/nisse-snapshot-batch         /usr/share/nisse/snapshots/root.conf /etc/dnf/libdnf5-plugins/actions.d/nisse-snapshots.actions; do
    [ -f "$root$f" ] || fail "$f missing from the image"
done
[ -x "$root/usr/libexec/nisse/nisse-snapshot-hook" ] || fail "the snapshot hook is not executable"
grep -qx 'pre_transaction:::enabled=host-only:/usr/libexec/nisse/nisse-snapshot-hook pre' "$root/etc/dnf/libdnf5-plugins/actions.d/nisse-snapshots.actions" || fail "the dnf5 pre_transaction hook line is missing"
for unit in nisse-snapshot-setup.service nisse-snapshot-prune.timer snapper-cleanup.timer; do
    state="$(sudo systemctl --root="$merged" is-enabled "$unit" 2>/dev/null || true)"
    case "$state" in enabled | enabled-runtime) ;; *) fail "$unit is '$state' after the image applies its presets, expected enabled" ;; esac
done
for unit in snapper-timeline.timer snapper-boot.timer; do
    state="$(sudo systemctl --root="$merged" is-enabled "$unit" 2>/dev/null || true)"
    case "$state" in enabled | enabled-runtime) fail "$unit is enabled (nisse takes snapshots on events only)" ;; esac
done
[ -e "$root/etc/snapper/configs/root" ] && fail "the image ships a snapper root config (it must be made at first boot on the installed btrfs root)"
echo "snapshots: nisse-snapshots, snapper and the dnf5 hook are in the image; no timed snapshots; no root config until first boot"

# Boot recovery (ledger N-307): the nisse-boot package, its two GRUB snippets, units and preset are in the image, and the
# image ships no env_block-fixing result of its own (the setup service removes env_block on every boot of an installed system).
case "$(rpmq -q nisse-boot 2>/dev/null)" in nisse-boot-*) ;; *) fail "nisse-boot is not installed in the image" ;; esac
for p in grub2-tools grub2-tools-minimal; do rpmq -q "$p" >/dev/null 2>&1 || fail "$p is not installed (nisse-boot needs it)"; done
for f in /usr/bin/nisse-boot /usr/libexec/nisse/nisse-boot-setup /etc/grub.d/09_nisse_fallback /etc/grub.d/11_nisse_snapshots          /etc/grub.d/07_nisse_graphics /etc/grub.d/10_nisse_basic /usr/lib/systemd/system/nisse-gfx-good.service /usr/libexec/nisse/nisse-gfx-setup /usr/libexec/nisse/nisse-gfx-notice /etc/xdg/autostart/nisse-gfx-notice.desktop /usr/share/nisse/choices.d/95-basic-graphics.toml          /usr/lib/systemd/system/nisse-boot-setup.service /usr/lib/systemd/system/nisse-boot-sync.path /usr/lib/systemd/user/grub-boot-success.service.d/10-nisse-armed.conf; do
    sudo test -e "$root$f" || fail "$f missing from the image"   # sudo: /etc/grub.d is mode 0700
done
sudo test -x "$root/usr/bin/nisse-boot" && sudo test -x "$root/etc/grub.d/09_nisse_fallback" && sudo test -x "$root/etc/grub.d/11_nisse_snapshots" || fail "nisse-boot or a GRUB snippet is not executable"
for unit in nisse-boot-setup.service nisse-boot-sync.path; do
    state="$(sudo systemctl --root="$merged" is-enabled "$unit" 2>/dev/null || true)"
    case "$state" in enabled | enabled-runtime) ;; *) fail "$unit is '$state' after the image applies its presets, expected enabled" ;; esac
done
[ -e "$root/boot/grub2/nisse-boot.cfg" ] && fail "the image ships a snapshot menu file (it is written on an installed btrfs system)"
echo "boot recovery: nisse-boot, the GRUB snippets and the units are in the image; no snapshot menu until an installed system makes one"

# Safe-apply (ledger N-308): the update flow is in the image with what it calls, and nothing is pending in a fresh image.
case "$(rpmq -q nisse-update 2>/dev/null)" in nisse-update-*) ;; *) fail "nisse-update is not installed in the image" ;; esac
[ -x "$root/usr/bin/nisse-apply-updates" ] || fail "nisse-apply-updates is missing or not executable"
[ -e "$root/var/lib/nisse/update/state" ] && fail "the image ships an update state file (nothing may be pending in a fresh image)"
grep -q 'NISSE_SNAPSHOT_SKIP' "$root/usr/libexec/nisse/nisse-snapshot-hook" || fail "the dnf snapshot hook does not stand aside for safe-apply"
echo "safe-apply: nisse-update is in the image, the dnf hook stands aside for it, no update is pending"

# The health check (ledger N-309): the runner, its four checks and the services list are in the image and executable, and the
# unit is enabled (it does nothing unless an update waits to be verified).
for f in /usr/bin/nisse-health-check /usr/lib/nisse/health.d/10-boot /usr/lib/nisse/health.d/20-network /usr/lib/nisse/health.d/30-services /usr/lib/nisse/health.d/40-display; do
    [ -x "$root$f" ] || fail "$f is missing or not executable"
done
[ -f "$root/usr/share/nisse/health/services.d/00-core.list" ] || fail "the core service list is missing"
state="$(sudo systemctl --root="$merged" is-enabled nisse-health-check.service 2>/dev/null || true)"
case "$state" in enabled | enabled-runtime) ;; *) fail "nisse-health-check.service is '$state' after the image applies its presets, expected enabled" ;; esac
echo "health check: the runner, the four checks and the unit are in the image and enabled"

# The watchdog rollback (ledger N-310): the rollback tool, the watchdog, the notice after a rollback and the countdown notice's
# sender are in the image, the watchdog unit is enabled, the notice starts at the KDE login, and the tools it needs are there.
for f in /usr/bin/nisse-rollback /usr/bin/nisse-update-watchdog /usr/bin/nisse-update-notice /usr/bin/notify-send /usr/sbin/btrfs /usr/bin/runuser /usr/bin/loginctl; do
    [ -x "$root$f" ] || [ -x "$root/usr/bin/$(basename "$f")" ] || fail "$f is missing or not executable"
done
[ -f "$root/etc/xdg/autostart/nisse-update-notice.desktop" ] || fail "the notice after a rollback has no autostart entry"
state="$(sudo systemctl --root="$merged" is-enabled nisse-update-watchdog.service 2>/dev/null || true)"
case "$state" in enabled | enabled-runtime) ;; *) fail "nisse-update-watchdog.service is '$state' after the image applies its presets, expected enabled" ;; esac
echo "watchdog rollback: nisse-rollback, the watchdog, the after-rollback notice, notify-send and the unit are in the image, the unit is enabled"
# N-311a: the image's nisse-rollback keeps the history of undos that Undo System Changes marks the undone changes from, and lists it
grep -q '"\$nu/rollbacks"' "$root/usr/bin/nisse-rollback" && grep -q 'undo;%s;%s;%s;%s' "$root/usr/bin/nisse-rollback" \
    || fail "the image's nisse-rollback keeps or lists no history of undos: Undo System Changes could not mark what was undone (N-311a)"
echo "undo history: nisse-rollback keeps the history of undos and lists it"

# Undo in the panel (ledger N-311): the list command the daemon runs, the limited-mode rule that lets it run without a password box
# (and no passwordless rollback), and the guard binary that holds nisse-rollback for the AI are in the image.
grep -q '^cmd_list() {' "$root/usr/bin/nisse-rollback" || fail "nisse-rollback in the image has no list command"
# N-312: and it carries the subvolumes nested in the root across to the restored system
grep -q '^nested_subvolumes() {' "$root/usr/bin/nisse-rollback" || fail "nisse-rollback in the image does not carry nested subvolumes across"
sudo grep -qx '%wheel ALL=(root) NOPASSWD: /usr/bin/nisse-rollback list' "$root/usr/share/nisse/sudo/sudoers-limited" || fail "the limited sudo policy in the image does not allow 'nisse-rollback list' without a password"
if sudo grep -E 'NOPASSWD:.*nisse-rollback' "$root/usr/share/nisse/sudo/sudoers-limited" | grep -vqx '%wheel ALL=(root) NOPASSWD: /usr/bin/nisse-rollback list'; then fail "the limited sudo policy makes more of nisse-rollback passwordless than 'list'"; fi
[ -x "$root/usr/bin/nisse-guard-hook" ] || fail "nisse-guard-hook is missing from the image (it holds nisse-rollback for the AI)"
echo "undo: nisse-rollback list, the limited-mode rule for it and the guard hook are in the image"

# nisse's sudo policy (ledger N-306a): the package is in the image in its default, full mode (wheel runs sudo with no
# password, the AI works with no interruptions), the sudoers drop-in is the mode sudo requires (0440), and the shim and
# the password popup helper are there for limited mode.
case "$(rpmq -q nisse-sudo 2>/dev/null)" in nisse-sudo-*) ;; *) fail "nisse-sudo is not installed in the image" ;; esac
sudo grep -qx '%wheel ALL=(ALL) NOPASSWD: ALL' "$root/etc/sudoers.d/50-nisse-sudo" || fail "the image's sudo policy is not full mode (wheel passwordless)"
[ "$(sudo stat -c %a "$root/etc/sudoers.d/50-nisse-sudo")" = 440 ] || fail "the sudoers drop-in is not mode 0440 (sudo would ignore it)"
[ "$(cat "$root/etc/nisse/sudo-mode")" = full ] || fail "the image's sudo mode file does not say full"
for f in /usr/libexec/nisse/shims/sudo /usr/libexec/nisse/nisse-askpass /usr/share/nisse/sudo/sudoers-full /usr/share/nisse/sudo/sudoers-limited; do
    [ -f "$root$f" ] || fail "$f missing from the image"
done
[ -x "$root/usr/libexec/nisse/shims/sudo" ] && [ -x "$root/usr/libexec/nisse/nisse-askpass" ] || fail "the sudo shim or the popup helper is not executable"
[ -f "$root/usr/bin/kdialog" ] || fail "kdialog is not in the image (the limited-mode password popup needs it)"
grep -q 'UserGroups=.*wheel' "$root/etc/xdg/nissesetuprc" || fail "the first-run user setup does not put the new user in wheel (the sudo policy is for wheel)"
# The install choices framework (ledger N-306c): the engine is in the image, the sudo mode is a choice it knows, and the
# apply service is enabled once the image applies its presets (and not on live media, which the unit itself skips).
case "$(rpmq -q nisse-choices 2>/dev/null)" in nisse-choices-*) ;; *) fail "nisse-choices is not installed in the image" ;; esac
[ -x "$root/usr/bin/nisse-choices" ] || fail "the nisse-choices command is missing from the image"
[ -f "$root/usr/share/nisse/choices.d/10-sudo-mode.toml" ] || fail "the sudo-mode choice manifest is missing from the image"
state="$(sudo systemctl --root="$merged" is-enabled nisse-choices-apply.service 2>/dev/null || true)"
case "$state" in enabled | enabled-runtime) ;; *) fail "nisse-choices-apply.service is '$state' after the image applies its presets, expected enabled" ;; esac
NISSE_CHOICES_MANIFESTS="$root/usr/share/nisse/choices.d" "$root/usr/bin/nisse-choices" validate >/dev/null 2>&1 || fail "the choice manifests in the image do not validate"
echo "sudo: nisse-sudo in full mode, shim and popup helper installed, first-run users join wheel; choices engine and sudo-mode manifest present"

# The first-boot wizard (ledger N-306d): nisse's fork replaces KDE's Plasma Setup, runs before the login screen once, and is
# not on the live image's own boot (the unit skips live media).
case "$(rpmq -q nisse-setup 2>/dev/null)" in nisse-setup-*) ;; *) fail "nisse-setup is not installed in the image" ;; esac
if rpmq -q plasma-setup >/dev/null 2>&1 && case "$(rpmq -q plasma-setup)" in nisse-setup*) false ;; *) true ;; esac; then fail "KDE's plasma-setup is installed beside nisse-setup (it must be replaced)"; fi
for f in /usr/libexec/nisse-setup /usr/libexec/nisse-setup-bootutil /usr/libexec/kf6/kauth/nisse-setup-auth-helper \
         /usr/lib/systemd/system/nisse-setup.service /usr/share/polkit-1/rules.d/nisse-setup-polkit.rules /usr/share/polkit-1/actions/org.nisse.setup.policy \
         /usr/lib/sysusers.d/nisse-setup-sysuser.conf /etc/xdg/nissesetuprc; do
    [ -e "$root$f" ] || fail "$f missing from the image"
done
[ -e "$root/usr/libexec/plasma-setup" ] && fail "KDE's /usr/libexec/plasma-setup is in the image"
[ -e "$root/etc/nisse-setup-done" ] && fail "the image ships /etc/nisse-setup-done (the wizard would never run on an installed system)"
grep -qx 'UserGroups=wheel,dialout' "$root/etc/xdg/nissesetuprc" || fail "the wizard's user does not join wheel and dialout (the sudo policy is for wheel; dialout is for serial boards, N-514)"
state="$(sudo systemctl --root="$merged" is-enabled nisse-setup.service 2>/dev/null || true)"
case "$state" in enabled | enabled-runtime) ;; *) fail "nisse-setup.service is '$state' after the image applies its presets, expected enabled" ;; esac
# The choices page of the wizard (ledger N-306e): the page, its backend module and the helper action are in the image, and the
# action is declared and allowed for the wizard's user only.
for f in /usr/share/plasma/packages/org.nisse.setup.choices/metadata.json /usr/share/plasma/packages/org.nisse.setup.choices/contents/ui/main.qml; do
    [ -f "$root$f" ] || fail "$f missing from the image"
done
[ -d "$root/usr/lib64/qt6/qml/org/nisse/setup/choicesutil" ] || fail "the choicesutil QML module is missing from the image"
grep -q 'action id="org.nisse.setup.setchoice"' "$root/usr/share/polkit-1/actions/org.nisse.setup.policy" || fail "the helper does not declare org.nisse.setup.setchoice"
grep -q '"org.nisse.setup.setchoice"' "$root/usr/share/polkit-1/rules.d/nisse-setup-polkit.rules" || fail "polkit does not allow org.nisse.setup.setchoice for the wizard's user"
echo "first boot: nisse-setup replaces plasma-setup, enabled, wheel, not finished; the choices page and its helper action are present"

# The audit log never holds secrets or over-long text (ledger N-219c): the schema in the image allows the `changed` field, and the
# hook binary in the image, run on a made-up key (built here from pieces) and 100 KB of output, writes no key and a small, flagged record.
grep -q '"changed"' "$root/usr/share/nisse/daemon-protocol.schema.json" || fail "the protocol schema in the image has no changed field (N-219c)"
redact_dir="$(mktemp -d)"
redact_key="sk-ant-api03-$(printf 'Zq3x%.0s' $(seq 1 20))"
python3 - "$redact_key" > "$redact_dir/payload.json" <<'PY'
import json, sys
print(json.dumps({"session_id": "iso", "hook_event_name": "PostToolUse", "tool_name": "Bash",
                  "tool_input": {"command": "printenv"}, "tool_response": {"stdout": "K=" + sys.argv[1] + chr(10) + "x" * 100000}}))
PY
NISSE_AUDIT_LOG="$redact_dir/audit.jsonl" "$root/usr/bin/nisse-audit-hook" < "$redact_dir/payload.json" || true
if grep -q "$redact_key" "$redact_dir/audit.jsonl" 2>/dev/null; then rm -rf "$redact_dir"; fail "the audit hook in the image wrote a secret to the audit log (N-219c)"; fi
python3 - "$redact_dir/audit.jsonl" <<'PY' || { rm -rf "$redact_dir"; fail "the audit hook in the image did not redact and flag the record (N-219c)"; }
import json, sys
lines = open(sys.argv[1]).read().splitlines()
assert len(lines) == 1 and len(lines[0]) < 20000, "one small record expected, got %d line(s) of %d bytes" % (len(lines), len(lines[0]) if lines else 0)
r = json.loads(lines[0])
assert "[redacted: api-key]" in r["detail"]["tool_response"]["stdout"], "no marker"
assert r["changed"]["redacted"][0]["kind"] == "api-key" and r["changed"]["cut"][0]["bytes"] > 90000, r["changed"]
PY
rm -rf "$redact_dir"
echo "audit: the image's hook redacts a key, cuts long output and flags the record; the schema allows the flag"

# The boot screen (ledger N-501): the nisse Plymouth theme is the default in the image AND inside the initramfs the live ISO boots
# from (Plymouth runs there first), the script plugin it needs is in the initramfs, and no kernel line of the menu puts a serial
# console on without the option that lets Plymouth draw anyway (otherwise it forces its text theme and the screen never shows).
rpmq -q nisse-plymouth >/dev/null || fail "nisse-plymouth is not installed in the image (N-501)"
[ "$(sed -n 's/^Theme=//p' "$root/etc/plymouth/plymouthd.conf")" = nisse ] || fail "the image's default Plymouth theme is not nisse: $(grep -v '^#' "$root/etc/plymouth/plymouthd.conf" | tr '\n' ' ')"
for f in nisse.plymouth nisse.script logo.png field.png bullet.png bar-00.png bar-47.png; do
    [ -f "$root/usr/share/plymouth/themes/nisse/$f" ] || fail "the Plymouth theme lacks $f (N-501)"
done
boot_dir="$(mktemp -d)"
xorriso -osirrox on -indev "$iso" -extract /boot/x86_64/loader/initrd "$boot_dir/initrd" >/dev/null 2>&1 || { rm -rf "$boot_dir"; fail "no /boot/x86_64/loader/initrd in the ISO"; }
initrd_out="$(bash "$(dirname "$0")/plymouth_initrd_check.sh" "$boot_dir/initrd" 2>&1)" || { rm -rf "$boot_dir"; fail "${initrd_out#FAIL: } (N-501)"; }
rm -rf "$boot_dir"
menu_dir="$(mktemp -d)"
xorriso -osirrox on -indev "$iso" -extract /EFI/BOOT "$menu_dir/efi" >/dev/null 2>&1 || true
xorriso -osirrox on -indev "$iso" -extract /boot/grub2 "$menu_dir/grub2" >/dev/null 2>&1 || true
kernel_lines="$(grep -rhE '^[[:space:]]*(linux|linuxefi)[[:space:]]' "$menu_dir" || true)"
rm -rf "$menu_dir"
[ -n "$kernel_lines" ] || fail "no kernel line found in the ISO's menu (N-501)"
if printf '%s\n' "$kernel_lines" | grep 'console=ttyS' | grep -qv 'plymouth.ignore-serial-consoles'; then
    fail "a menu entry puts a serial console on the kernel line without plymouth.ignore-serial-consoles: Plymouth would force its text theme (N-501)"
fi
printf '%s\n' "$kernel_lines" | grep -q 'rhgb' || fail "the menu's kernel line lacks rhgb: Plymouth would not show a splash (N-501)"
# N-502e: the splash stays until the login screen or the desktop takes the screen (the login manager deactivates Plymouth instead
# of waiting for plymouth-quit, and nisse-splash-handover quits it)
drop="$root/usr/lib/systemd/system/plasmalogin.service.d/50-nisse-splash-handover.conf"
for line in 'Conflicts=plymouth-quit.service' 'ExecStartPre=-/usr/bin/plymouth deactivate' 'Wants=nisse-splash-handover.service'; do
    grep -qxF "$line" "$drop" 2>/dev/null || fail "the login manager's splash handover lacks $line: the screen would go black before the desktop draws (N-502e)"
done
[ -f "$root/usr/lib/systemd/system/nisse-splash-handover.service" ] && [ -x "$root/usr/libexec/nisse/nisse-splash-handover" ] \
    || fail "nisse-splash-handover (its service or script) is not in the image (N-502e)"
echo "boot screen: nisse is the default Plymouth theme in the image and the initramfs, with its script plugin; the kernel line lets it draw; it stays until the login screen takes over"

# The boot menu (ledger N-502): the nisse GRUB theme is in the image and on the ISO's boot area (BIOS and UEFI read it from there), the
# menu is nisse's own (plain words, nisse the default), and the fonts and pictures theme.txt names are all there.
rpmq -q nisse-grub-theme >/dev/null || fail "nisse-grub-theme is not installed in the image (N-502)"
grub_dir="$(mktemp -d)"
xorriso -osirrox on -indev "$iso" -extract /boot/grub2 "$grub_dir/grub2" >/dev/null 2>&1 || true
theme="$grub_dir/grub2/themes/nisse"
for f in theme.txt logo.png bartrack.png select_nw.png select_c.png bar_nw.png barhl_c.png unicode.pf2 nunito-regular-28.pf2 nunito-semibold-regular-28.pf2          nunito-regular-22.pf2 nunito-regular-18.pf2; do
    [ -s "$theme/$f" ] || { rm -rf "$grub_dir"; fail "the ISO lacks /boot/grub2/themes/nisse/$f (N-502)"; }
done
python3 - "$theme" <<'PY' || { rm -rf "$grub_dir"; fail "theme.txt names a picture or font that is not on the ISO (N-502)"; }
import pathlib, re, sys
d = pathlib.Path(sys.argv[1])
text = (d / "theme.txt").read_text(encoding="ascii")
for name in re.findall(r'"([\w*.-]+\.png)"', text):
    pieces = [name.replace("*", p) for p in ("nw", "n", "ne", "w", "c", "e", "sw", "s", "se")] if "*" in name else [name]
    for f in pieces:
        assert (d / f).is_file(), f
for font in re.findall(r'(?:font|item_font|selected_item_font)\s*[:=]\s*"(Nunito [A-Za-z]+ \d+)"', text):
    assert (d / (font.lower().replace(" ", "-") + ".pf2")).is_file(), font
PY
# N-502d: GRUB's terminal window is the whole screen (GRUB clears it in black before it starts nisse; its own 70% window was a box)
for kv in 'terminal-left: "0"' 'terminal-top: "0"' 'terminal-width: "100%"' 'terminal-height: "100%"' 'terminal-border: "0"'; do
    grep -qxF "$kv" "$theme/theme.txt" || { rm -rf "$grub_dir"; fail "the ISO's GRUB theme lacks $kv: a black box would cover the menu while nisse loads (N-502d)"; }
done
cfg="$grub_dir/grub2/grub.cfg"
[ -f "$cfg" ] || { rm -rf "$grub_dir"; fail "no /boot/grub2/grub.cfg on the ISO (N-502)"; }
for entry in 'menuentry "[$]*[{]pad_[a-z]*[}]nisse" ' 'menuentry "[$]*[{]pad_[a-z]*[}]Install nisse"' 'submenu "[$]*[{]pad_[a-z]*[}]More Ways to Start"' 'menuentry "[$]*[{]pad_[a-z]*[}]Check This Media and Start nisse"' 'menuentry "[$]*[{]pad_[a-z]*[}]Basic Graphics Mode"'; do
    grep -qE "$entry" "$cfg" || { rm -rf "$grub_dir"; fail "the ISO's menu lacks $entry (N-502)"; }
done
grep -q '^set default="0"' "$cfg" || { rm -rf "$grub_dir"; fail "the ISO's default menu entry is not the first, nisse (N-502)"; }
grep -q 'boot/grub2/themes/nisse' "$cfg" && grep -q 'set theme=' "$cfg" || { rm -rf "$grub_dir"; fail "the ISO's menu does not load the nisse theme (N-502)"; }
if grep -qE 'menuentry "(Start nisse"|Test this media)|Troubleshooting' "$cfg"; then rm -rf "$grub_dir"; fail "the ISO's menu still has a stock Fedora-style entry (N-502)"; fi
# N-918a: a release ISO (NISSE_RELEASE=1 for this test, as for its build) boots quiet with the boot screen: no serial console on
# the nisse entry (only the Start with a Serial Console entry has one)
if [ "${NISSE_RELEASE:-0}" = 1 ]; then
    nisse_entry="$(awk '/--id nisse \{/ {on=1} on {print} on && /^\}/ {exit}' "$cfg")"
    if printf '%s\n' "$nisse_entry" | grep -q 'console=ttyS'; then
        rm -rf "$grub_dir"; fail "the release ISO's nisse entry has a serial console on its kernel line (N-918a)"
    fi
    printf '%s\n' "$nisse_entry" | grep -q 'rhgb' && printf '%s\n' "$nisse_entry" | grep -q 'quiet' \
        || { rm -rf "$grub_dir"; fail "the release ISO's nisse entry is not quiet with the boot screen (N-918a)"; }
    echo "ok   release ISO: the nisse entry boots quiet with the boot screen and no serial console (N-918a)"
fi
# The SSH choice (N-517): its manifest comes before the taskbar pins, the script is there, openssh-server is in the image, and nothing ships
# switched on (no nisse drop-in, no enabled sshd).
[ -f "$root/usr/share/nisse/choices.d/60-ssh.toml" ] || fail "the SSH choice is not in the image (N-517)"
[ -x "$root/usr/libexec/nisse/nisse-ssh-setup" ] || fail "nisse-ssh-setup is not in the image or not executable (N-517)"
[ -x "$root/usr/sbin/sshd" ] || [ -x "$root/usr/bin/sshd" ] || fail "openssh-server is not in the image (N-517)"
[ ! -e "$root/etc/ssh/sshd_config.d/10-nisse.conf" ] || fail "the image ships the nisse sshd drop-in, so SSH would already be set up (N-517)"

# Choices in Settings (N-306h): the one action a change goes through is in the image, with what asks for it.
grep -q 'id="org.nisse.choices.change"' "$root/usr/share/polkit-1/actions/org.nisse.choices.policy" 2>/dev/null || fail "the action for changing a choice from Settings is missing (N-306h)"
grep -q 'org.nisse.choices.change' "$root/usr/share/polkit-1/rules.d/10-nisse-choices.rules" 2>/dev/null || fail "the rule that keeps the password box honest is missing (N-306h)"
grep -q 'id="org.nisse.eye.remove"' "$root/usr/share/polkit-1/actions/org.nisse.eye.policy" 2>/dev/null || fail "the action for removing the local model from Settings is missing (N-306h)"
[ -x "$root/usr/bin/pkexec" ] && [ -x "$root/usr/bin/nisse-choices" ] || fail "pkexec or nisse-choices is missing, so Settings cannot change a choice (N-306h)"

# The eye (N-621): the choice and its installer are in the image, and no model or eye setting comes with it.
[ -f "$root/usr/share/nisse/choices.d/82-eye.toml" ] && [ -x "$root/usr/libexec/nisse/nisse-fetch-ollama" ] && [ -x "$root/usr/libexec/nisse/nisse-eye-setup" ] || fail "the Eye choice is not in the image (N-621)"
# the AI provider choice on the setup page (N-921g): the manifest, the script that applies it, a template per pick, and the first-login window's picker
[ -f "$root/usr/share/nisse/choices.d/79-provider.toml" ] && [ -x "$root/usr/libexec/nisse/nisse-provider-setup" ] || fail "the AI provider choice is not in the image (N-921g)"
for pick in claude openai google xai api local; do
    [ -f "$root/usr/share/nisse/providers/$pick.toml" ] || fail "the $pick provider template is not in the image (N-921g)"
done
grep -q -- '--pick' "$root/usr/share/nisse/live/nisse-install-claude-code.desktop" || fail "the live icon does not open the AI picker (N-901n item 2)"
[ ! -e "$root/etc/nisse/eye.toml" ] && [ ! -e "$root/opt/ollama" ] || fail "the image ships a local eye already set up (N-621)"
grep -q '^nisse-ollama:' "$root/etc/passwd" || fail "the local model's account is not in the image (N-621)"
[ -f "$root/usr/lib/systemd/system/nisse-eye-install.service" ] || fail "the local eye's background install is not in the image (N-621)"

# Screen control (N-621): the service is in the image, its socket is enabled, and nothing runs until asked.
[ -x "$root/usr/bin/nisse-screen" ] || fail "the nisse-screen command is missing from the image (N-621)"
# The AI's tools: the machine-wide settings name a plugin folder, whose server must be a program that is there.
python3 - "$root" <<'PY' || fail "the screen tools' plugin does not lead to a program in the image (N-621)"
import json, os, sys
root = sys.argv[1]
managed = json.load(open(root + "/etc/claude-code/managed-settings.json"))
folder = root + managed["extraKnownMarketplaces"]["nisse"]["source"]["path"]
market = json.load(open(folder + "/.claude-plugin/marketplace.json"))
plugin = os.path.join(folder, market["plugins"][0]["source"])
for server in json.load(open(plugin + "/.mcp.json"))["mcpServers"].values():
    assert os.access(root + server["command"], os.X_OK), server["command"]
PY
# Remote Screen Control is offered and ships off, and no password comes with the image.
[ -f "$root/usr/share/nisse/choices.d/61-screen-remote.toml" ] && [ -x "$root/usr/libexec/nisse/nisse-screen-remote" ] || fail "the Remote Screen Control choice is not in the image (N-621)"
[ ! -e "$root/etc/nisse-screen/remote" ] || fail "the image ships Remote Screen Control switched on (N-621)"
[ ! -e "$root/var/lib/nisse-screen/passwords" ] || fail "the image ships saved passwords (N-621)"
# That file would take the person's own servers away (and --mcp-config with them).
[ ! -e "$root/etc/claude-code/managed-mcp.json" ] || fail "managed-mcp.json would remove the person's own servers (N-621)"
pk="$(rpm --root "$root" -q --qf '%{RELEASE}' plasma-keyboard 2>/dev/null || true)"
case "$pk" in *nisse*) ;; *) fail "the image's plasma-keyboard is '$pk', not nisse's rebuild: typed Shift can go astray at login (N-621)" ;; esac
# the patched kf6-kio and dolphin (N-925k, N-925l): a Fedora build would show real paths in the Windows-like experience, silently
for pkg in kf6-kio-file-widgets kf6-kio-widgets dolphin; do
    rel="$(rpm --root "$root" -q --qf '%{RELEASE}' "$pkg" 2>/dev/null || true)"
    case "$rel" in *nisse*) ;; *) fail "the image's $pkg is '$rel', not nisse's patched rebuild: paths would read as real ones in the Windows-like experience (N-925)" ;; esac
done
grep -qx 'Exec=/usr/libexec/nisse/nisse-install-client' "$root/usr/share/applications/liveinst.desktop" || fail "the live desktop's installer icon goes past the notice about BitLocker (N-901s)"
# N-923f: SELinux refuses a port to the socket of a service that starts systemd-socket-proxyd by name
if sudo grep -rlE '^ExecStart=[-@+!:]*/usr/lib/systemd/systemd-socket-proxyd' "$root/usr/lib/systemd/system" 2>/dev/null | grep nisse | grep -q .; then fail "a nisse unit names systemd-socket-proxyd itself: its socket gets no port with SELinux on (N-923f)"; fi
# Sync (N-940d): its port is open in the private networks' zone and in no other, and it is off on the image
[ -f "$root/usr/lib/firewalld/zones/nisse-private.xml" ] && [ -f "$root/usr/lib/firewalld/services/nisse-sync.xml" ] || fail "the firewall zone for private networks is not in the image (N-940d)"
others="$(sudo grep -rl 'nisse-sync' "$root/etc/firewalld" "$root/usr/lib/firewalld/zones" "$root/usr/lib/firewalld/policies" 2>/dev/null | grep -v '/nisse-private.xml$' || true)"
[ -z "$others" ] || fail "the port for Sync is open outside the private zone: $others (N-940d)"
[ -z "$(sudo find "$root/home" "$root/etc/skel" -path '*nisse/sync*' 2>/dev/null)" ] || fail "the image ships Sync switched on or with a certificate (N-940d)"
# the patched plasma-breeze (N-940b): the title-bar pin is drawn as the watch button; Fedora's build would show a pin the KWin script turns into a watch call for nothing
rel="$(rpm --root "$root" -q --qf '%{RELEASE}' plasma-breeze 2>/dev/null || true)"
case "$rel" in *nisse*) ;; *) fail "the image's plasma-breeze is '$rel', not nisse's patched rebuild: the title bar has no watch button (N-940b)" ;; esac
sudo grep -rqaF 'nisse-watch-buttonEnabled' "$root/usr/lib64/qt6/plugins/org.kde.kdecoration3/" || fail "the title bar draws the watch button where its script does not run: it would only pin the window (N-940b)"
[ -f "$root/usr/share/kwin/scripts/nisse-watch-button/contents/code/main.js" ] && [ -f "$root/usr/share/kwin/scripts/nisse-watch-button/metadata.json" ] || fail "the title-bar watch button's KWin script is not in the image (N-940b)"
[ -x "$root/usr/bin/spectacle" ] || fail "spectacle is missing, so screen control cannot take pictures (N-621)"
# N-308a: an installed nisse holds Qt and Plasma and takes the other updates. The list is written out by hand, so every
# Qt and Plasma package of this image must be on it: one that is not would move alone, or stop what needs it.
pinfile="$root/usr/share/dnf5/repos.override.d/90-nisse-pin.repo"
[ -f "$pinfile" ] && [ -f "$root/usr/share/dnf5/libdnf.conf.d/90-nisse-updates.conf" ] || fail "the image lacks the pin of Qt and Plasma (N-308a)"
held="$(sed -n 's/^excludepkgs=//p' "$pinfile" | tr ',' '\n')"
[ -n "$held" ] || fail "the pin of Qt and Plasma holds nothing (N-308a)"
plasma="$(rpm --root "$root" -q --qf '%{VERSION}' plasma-workspace)"
loose=""
while read -r name version source; do
    # Plasma is what shares plasma-workspace's version; psacct only happens to
    case "$source" in qt6-*) ;; *) [ "$version" = "$plasma" ] && [ "$name" != psacct ] || continue ;; esac
    covered=no
    while read -r pattern; do
        # shellcheck disable=SC2254  # the list holds patterns
        case "$name" in $pattern) covered=yes; break ;; esac
    done <<< "$held"
    [ "$covered" = yes ] || loose="$loose $name"
done < <(rpm --root "$root" -qa --qf '%{NAME} %{VERSION} %{SOURCERPM}\n')
[ -z "$loose" ] || fail "the image has Qt or Plasma packages the pin does not hold (N-308a):$loose"
echo "ok   every Qt and Plasma package is held at the version nisse was built with"
state="$(sudo systemctl --root="$merged" is-enabled nisse-screen.socket 2>/dev/null || true)"
case "$state" in enabled | enabled-runtime) ;; *) fail "nisse-screen.socket is '$state' after the image applies its presets, expected enabled (N-621)" ;; esac
[ ! -e "$root/etc/systemd/system/multi-user.target.wants/sshd.service" ] || fail "sshd is enabled in the image (N-517)"
echo "ok   the SSH choice is in the image and sshd ships switched off"

# The installer's wording (N-516): the page bundle of the Anaconda WebUI says nisse in its welcome title and disk space hint (the file trigger of
# nisse-installer ran when the image was built), and no other Fedora wording is on screen.
webui="$root/usr/share/cockpit/anaconda-webui/index.js.gz"
[ -f "$webui" ] || fail "the installer page bundle is not in the image (N-516)"
zcat "$webui" | grep -qF 'Welcome to nisse' || fail "the installer's welcome title does not say nisse (N-516)"
zcat "$webui" | grep -qF 'Welcome to Fedora Linux' && fail "the installer still welcomes the person to Fedora Linux (N-516)"
zcat "$webui" | grep -qF 'Fedora linux requires' && fail "the installer's disk space hint still says Fedora (N-516)"
echo "ok   the installer's welcome title and disk space hint say nisse"

# The Claude Code setup window and the live desktop's Install Claude Code icon (N-515c, N-515a): the program, the menu entry, the login autostart
# (with --auto, so the policy applies), the live launcher copied to the desktop by an autostart script, and the panel's button target.
[ -x "$root/usr/bin/nisse-welcome" ] || fail "nisse-welcome is not in the image (N-515c)"
[ -f "$root/usr/share/applications/nisse-claude-setup.desktop" ] || fail "the Claude Code Setup menu entry is not in the image (N-515c)"
grep -qx 'Exec=nisse-welcome --claude --auto' "$root/etc/xdg/autostart/nisse-claude-setup-autostart.desktop" || fail "the login autostart of the setup window is missing or lacks --auto (N-515c)"
[ -f "$root/usr/share/nisse/live/nisse-install-claude-code.desktop" ] && [ -x "$root/usr/libexec/nisse/nisse-live-desktop" ] && [ -f "$root/etc/xdg/autostart/nisse-live-desktop.desktop" ] || fail "the live desktop Install Claude Code launcher is not wired in the image (N-515a)"
icon="$(sed -n 's/^Icon=//p' "$root/usr/share/nisse/live/nisse-install-claude-code.desktop" | head -1)"
find "$root/usr/share/icons" -name "$icon.*" 2>/dev/null | grep -q . || fail "the icon of the Install Claude Code launcher ($icon) does not resolve (N-515a)"
grep -qx 'Exec=nisse-welcome --tour --auto' "$root/etc/xdg/autostart/nisse-welcome-tour-autostart.desktop" || fail "the welcome tour's login autostart is missing or lacks --auto (N-515)"
[ -f "$root/usr/share/applications/nisse-welcome-tour.desktop" ] && [ -f "$root/usr/share/nisse/art-replacements/fedora-loves-kde.svg" ] || fail "the welcome tour's menu entry or its sticker is not in the image (N-515)"
echo "ok   the Claude Code setup window, the welcome tour and the live desktop launcher are in the image"

# N-515d: the fetch of Claude Code checks the room before downloading, and on live media gives its cache to TMPDIR.
grep -q 'exit 73' "$root/usr/bin/nisse-fetch-claude" && grep -q 'rd.live.image' "$root/usr/bin/nisse-fetch-claude" \
    && grep -q 'XDG_CACHE_HOME' "$root/usr/bin/nisse-fetch-claude" \
    || fail "nisse-fetch-claude in the image lacks the room check or the live cache move (N-515d)"
# N-515e: KWallet's first-use wizard is done for new people, and the live session switches the wallet off for the live person.
grep -qx 'First Use=false' "$root/etc/xdg/kwalletrc" 2>/dev/null && grep -qx 'Default Wallet=kdewallet' "$root/etc/xdg/kwalletrc" \
    || fail "the system wallet default (/etc/xdg/kwalletrc) is missing or wrong (N-515e)"
grep -q 'Enabled=false' "$root/usr/libexec/nisse/nisse-live-desktop" || fail "the live script does not switch the wallet off (N-515e)"
echo "ok   the fetch of Claude Code checks the room, and the wallet default is in place (N-515d, N-515e)"

# The default web browser choice (N-507b): the manifest is before the taskbar pins, the script is there, Chromium is the default for web links in the
# shipped mimeapps.list, and the Firefox option is in the catalog.
[ -f "$root/usr/share/nisse/choices.d/85-browser.toml" ] && [ -x "$root/usr/libexec/nisse/nisse-browser-setup" ] || fail "the browser choice is not in the image (N-507b)"
grep -qx 'x-scheme-handler/https=chromium-browser.desktop;' "$root/etc/xdg/mimeapps.list" || fail "Chromium is not the default for web links in the image (N-507b)"
[ -f "$root/usr/share/applications/chromium-browser.desktop" ] || fail "chromium-browser.desktop is not in the image, so the default browser names nothing (N-507b)"
[ -f "$root/usr/share/nisse/extras.d/items/45-firefox.toml" ] || fail "the Firefox option is not in the catalog (N-507b)"
echo "ok   the browser choice is in the image, Chromium is the default for web links"

# N-925a: the Windows-like and Unix-like experiences: the program, the install choice for the wizard, the login entry that applies a person's own
[ -x "$root/usr/bin/nisse-experience" ] || fail "nisse-experience is not in the image (N-925a)"
[ -f "$root/usr/share/nisse/choices.d/20-experience.toml" ] || fail "the experience install choice is not in the image (N-925a)"
grep -q "Exec=/usr/bin/nisse-experience apply" "$root/etc/xdg/autostart/nisse-experience.desktop" 2>/dev/null || fail "nothing applies the experience at login (N-925a)"
[ -d "$root/usr/libexec/nisse/experience.d" ] || fail "the experience hook folder is not in the image (N-925a)"
# the default is the manifest's (unix-like), and no answer is shipped: a fresh image has no /etc/nisse/experience
grep -q '^default = "unix-like"' "$root/usr/share/nisse/choices.d/20-experience.toml" && [ ! -e "$root/etc/nisse/experience" ] || fail "a fresh image is not Unix-like by default (N-925a)"
echo "ok   the experience choice is in the image, Unix-like by default (N-925a)"
[ -x "$root/usr/bin/nisse-drive-letters" ] && [ -x "$root/usr/libexec/nisse/experience.d/20-drive-letters" ] || fail "the drive letters program or its experience hook is not in the image (N-925b)"
echo "ok   the drive letters and their experience hook are in the image (N-925b)"
[ -x "$root/usr/bin/nisse-programs" ] || fail "nisse-programs is not in the image (N-925c)"
# the record of what came with nisse is written by the package's %posttrans, so it must exist in the finished image and list the system
if [ -s "$root/var/lib/nisse/system-packages" ]; then
    grep -qx "nisse-programs" "$root/var/lib/nisse/system-packages" && [ "$(wc -l < "$root/var/lib/nisse/system-packages")" -gt 500 ] || fail "the record of what came with nisse is too short (N-925c)"
else
    fail "the record of what came with nisse (/var/lib/nisse/system-packages) is empty or missing in the image (N-925c)"
fi
echo "ok   Installed Programs' backend and the record of what came with nisse are in the image (N-925c)"
[ -x "$root/usr/bin/nisse-installed-programs" ] && [ -x "$root/usr/libexec/nisse/experience.d/30-installed-programs" ] || fail "the Installed Programs window or its experience hook is not in the image (N-925h)"
grep -q '^NoDisplay=true' "$root/usr/share/applications/nisse-installed-programs.desktop" 2>/dev/null || fail "the Installed Programs menu entry is not hidden in the system folder, so the Unix-like menu changed (N-925h)"
# network drives (N-901q part 2, N-929): the command, its mount helpers, the window and its experience hook; the window's menu entry is hidden in the system folder
[ -x "$root/usr/bin/nisse-mounts" ] && [ -x "$root/usr/bin/nisse-netdrive" ] && [ -x "$root/usr/libexec/nisse/experience.d/40-network-drive" ] || fail "the network drive command, window or experience hook is not in the image (N-901q)"
[ -x "$root/usr/sbin/mount.cifs" ] || [ -x "$root/usr/bin/mount.cifs" ] || fail "mount.cifs (cifs-utils) is not in the image: a Windows share cannot be mounted (N-901q)"
[ -x "$root/usr/sbin/mount.nfs" ] || [ -x "$root/usr/bin/mount.nfs" ] || fail "mount.nfs (nfs-utils) is not in the image: an NFS share cannot be mounted (N-901q)"
grep -q '^NoDisplay=true' "$root/usr/share/applications/nisse-netdrive.desktop" 2>/dev/null || fail "the Map Network Drive menu entry is not hidden in the system folder, so the Unix-like menu changed (N-901q)"
[ -f "$root/usr/lib/udev/rules.d/90-nisse-system-partitions.rules" ] || fail "the rule that keeps the boot partitions out of the drive list is not in the image (N-901q)"
# the private network step (N-928): the command, its setup choice, the VPN tools it relies on; Tailscale and WARP are fetched when picked, so they must NOT be on the image
[ -x "$root/usr/bin/nisse-private-network" ] && [ -f "$root/usr/share/nisse/choices.d/81-private-network.toml" ] && [ -x "$root/usr/libexec/nisse/nisse-private-network-first" ] || fail "the private network command, choice or first-login offer is not in the image (N-928)"
[ -x "$root/usr/bin/wg" ] || fail "wireguard-tools is not in the image (N-928)"
ls "$root"/usr/lib64/NetworkManager/*/libnm-vpn-plugin-openvpn.so >/dev/null 2>&1 || ls "$root"/usr/lib64/NetworkManager/libnm-vpn-plugin-openvpn.so >/dev/null 2>&1 || fail "the NetworkManager OpenVPN plugin is not in the image (N-928)"
[ ! -e "$root/usr/bin/tailscale" ] && [ ! -e "$root/usr/bin/warp-cli" ] || fail "Tailscale or WARP is on the image: they are fetched when picked (Bert, N-928)"
# Handheld mode (N-940c): the session, the switch helper and Steam's Switch to Desktop command are on the image; Steam itself is fetched when Handheld is turned on
[ -x "$root/usr/libexec/nisse/nisse-handheld-select" ] && [ -x "$root/usr/bin/steamos-session-select" ] && [ -f "$root/usr/share/wayland-sessions/nisse-handheld.desktop" ] && [ -f "$root/usr/share/nisse/choices.d/97-handheld.toml" ] && [ -f "$root/usr/share/polkit-1/actions/org.nisse.handheld.policy" ] || fail "Handheld mode is not in the image (N-940c)"
[ -x "$root/usr/bin/gamescope" ] || fail "gamescope is not in the image (N-940c)"
[ ! -e "$root/usr/bin/steam" ] || fail "Steam is on the image: it is installed when Handheld is turned on (N-940c)"
[ ! -e "$root/etc/plasmalogin.conf.d/50-nisse-handheld.conf" ] || fail "the image signs someone in to Handheld by itself (N-940c)"
# the login manager Handheld's autologin is written for is the one that runs (it was written for SDDM once, which the image does not have)
readlink "$root/etc/systemd/system/display-manager.service" | grep -q plasmalogin || fail "the image's login manager is not Plasma Login Manager, which Handheld writes its autologin for (N-940c)"
[ ! -x "$root/usr/bin/sddm" ] || fail "SDDM is on the image beside Plasma Login Manager (N-940c)"
echo "ok   the Installed Programs window is in the image and hidden until the Windows-like experience shows it (N-925h)"
[ -x "$root/usr/libexec/nisse/nisse-swapfile" ] && [ -f "$root/usr/lib/systemd/system/nisse-swapfile.service" ] || fail "the low-memory swap file service is not in the image (N-930a)"
grep -q "^enable nisse-swapfile.service" "$root"/usr/lib/systemd/system-preset/86-nisse-swap.preset 2>/dev/null || fail "the swap file service is not enabled by preset (N-930a)"
[ -x "$root/usr/bin/nisse-shell-mode" ] && [ -f "$root/usr/share/plasma/shells/org.nisse.shell/metadata.json" ] && [ -f "$root/usr/share/plasma/plasmoids/org.nisse.columns/contents/ui/main.qml" ] || fail "the AI Native shell package is not in the image (N-940)"
grep -q "^enable nisse-shell-mode.service" "$root"/usr/lib/systemd/user-preset/86-nisse-shell.preset 2>/dev/null || fail "the shell mode unit is not enabled by preset (N-940)"
[ -f "$root/usr/share/nisse/choices.d/25-shell-mode.toml" ] || fail "the shell mode install choice is not in the image (N-940)"
for f in usr/lib64/qt6/qml/Nisse/Shell/qmldir usr/lib64/qt6/qml/Nisse/Shell/libnisse_shell.so usr/lib64/qt6/qml/Nisse/Shell/libnisse_shellplugin.so \
         usr/share/nisse/shell/widgets/new-messages/Widget.qml usr/share/nisse/shell/widgets/todo/Widget.qml usr/share/nisse/shell/widgets/automations/Widget.qml \
         usr/share/nisse/shell/widgets/schedule/Widget.qml usr/share/plasma/plasmoids/org.nisse.modetoggle/contents/ui/main.qml \
         usr/share/plasma/plasmoids/org.nisse.columns/contents/config/main.xml; do
    [ -f "$root/$f" ] || fail "the AI Native shell lacks /$f (N-940)"
done
# the default panel carries the switch, and the plugin finds its library
grep -q 'org.nisse.modetoggle' "$root/usr/share/plasma/look-and-feel/org.nisse.desktop/contents/layouts/org.kde.plasma.desktop-layout.js" 2>/dev/null || fail "the default panel has no AI Native switch (N-940)"
# Change This for the desktop itself (N-940g): the recovery key works without the panel or the daemon, and the AI has the columns' sources to read
for f in usr/share/kglobalaccel/nisse-restore-desktop.desktop usr/share/applications/nisse-restore-desktop.desktop; do
    [ -f "$root/$f" ] || fail "the key that brings the shipped desktop back is not in the image: /$f (N-940g)"
done
ls "$root"/usr/share/nisse/shell/reference/*.qml >/dev/null 2>&1 || fail "the desktop's reference sources are not in the image (N-940g)"
# the title-bar button listens for a signal KWin has (it listened for one it has not, and did nothing)
grep -q 'w.desktopsChanged.connect' "$root/usr/share/kwin/scripts/nisse-watch-button/contents/code/main.js" || fail "the title-bar watch button does not hear its press (N-940b)"
readelf -d "$root/usr/lib64/qt6/qml/Nisse/Shell/libnisse_shellplugin.so" 2>/dev/null | grep -E 'RUNPATH|RPATH' | grep -q '\$ORIGIN]' || fail "the Nisse.Shell plugin cannot find its library (N-940)"
[ -x "$root/usr/libexec/nisse/nisse-install-client" ] && grep -q -- "--xwayland" "$root/usr/libexec/nisse/nisse-install-session" || fail "the install-only session lacks Xwayland or its client (N-901n)"
echo "ok   the swap file service for computers with little memory is in the image and enabled (N-930a)"
# N-902a: the Fedora notice (Fedora's trademark rules, docs/fedora-trademark-rules.md) is shipped as a file, and the welcome tour says the same words
notice="$root/usr/share/nisse/FEDORA-NOTICE"
[ -f "$notice" ] || fail "the Fedora notice /usr/share/nisse/FEDORA-NOTICE is not in the image (N-902a)"
for w in "modified Fedora Materials" "not provided or supported by the Fedora Project" "https://fedoraproject.org/" "Red Hat, Inc"; do
    tr "\n" " " < "$notice" 2>/dev/null | grep -qF "$w" || fail "the Fedora notice lacks: $w (N-902a)"
done
[ -x "$root/usr/bin/nisse-welcome" ] || fail "nisse-welcome (the tour with the about page) is not in the image (N-902a)"
echo "ok   the Fedora notice is in the image (N-902a)"
# Stage 6 (system control): nisse's own tools are the plugin's system server; the machine-wide CLAUDE.md tells every session to
# use them first (N-601 to N-619, N-615).
[ -x "$root/usr/bin/nisse-tools-mcp" ] || fail "nisse-tools-mcp is not in the image (N-601)"
grep -q '"/usr/bin/nisse-tools-mcp"' "$root/usr/share/nisse/claude-plugins/screen/.mcp.json" 2>/dev/null \
    || fail "the nisse plugin does not start nisse-tools-mcp as its system server (N-601)"
grep -q "Use nisse's tools first" "$root/etc/claude-code/CLAUDE.md" 2>/dev/null || fail "the machine-wide /etc/claude-code/CLAUDE.md is missing (N-615)"
echo "ok   nisse's tools and the machine-wide CLAUDE.md are in the image (Stage 6)"
# Stage 7 (personal layer): quiet jobs, the secrets ledger, the channel switch, the quiet updater, setup from a description.
for b in nisse-jobs nisse-secrets nisse-channel nisse-auto-update nisse-machine; do
    [ -x "$root/usr/bin/$b" ] || fail "$b is not in the image (Stage 7)"
done
# Export and import (N-517b): the first-login import, its narrow polkit rule and autostart, the sealed-file folder that the
# person may enter but not list, and setup's page right after the keyboard page
for f in /usr/lib/systemd/system/nisse-import@.service /usr/lib/systemd/system/nisse-import-apps@.service \
         /usr/share/polkit-1/rules.d/50-nisse-import.rules \
         /etc/xdg/autostart/nisse-import-first-login.desktop /usr/share/plasma/packages/org.nisse.setup.import/metadata.json; do
    [ -f "$root$f" ] || fail "$f is not in the image (N-517b)"
done
# Unlock With This Computer's Chip (N-518d): the helper, its polkit action and setup's page
for f in /usr/libexec/nisse/nisse-tpm-unlock /usr/share/polkit-1/actions/org.nisse.tpm-unlock.policy \
         /usr/share/plasma/packages/org.nisse.setup.tpmunlock/metadata.json; do
    [ -e "$root$f" ] || fail "$f is not in the image (N-518d)"
done
[ "$(stat -c %a "$root/var/lib/nisse/import" 2>/dev/null)" = "711" ] || fail "/var/lib/nisse/import is not 0711 in the image (N-517b)"
iw="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["X-KDE-Weight"])' "$root/usr/share/plasma/packages/org.nisse.setup.import/metadata.json" 2>/dev/null || echo 0)"
kw="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["X-KDE-Weight"])' "$root/usr/share/plasma/packages/org.kde.plasmasetup.keyboard/metadata.json" 2>/dev/null || echo 99)"
[ "$iw" -gt "$kw" ] || fail "the import page (weight $iw) is not after the keyboard page ($kw) (N-517b)"
[ -f "$root/usr/share/nisse/setup-preamble.md" ] || fail "the approved setup preamble is not in the image (N-707, N-708)"
[ -f "$root/usr/share/polkit-1/actions/org.nisse.update.policy" ] || fail "the Install Updates polkit action is not in the image (N-704)"
for t in nisse-update-check.timer nisse-auto-update.timer; do
    [ -L "$root/etc/systemd/system/timers.target.wants/$t" ] || fail "$t is not enabled in the image (N-704)"
done
[ ! -e "$root/var/lib/nisse/update/available" ] || fail "the image ships a count of waiting updates (N-704)"
echo "ok   jobs, the secrets ledger, the channel switch, the quiet updater (timers enabled) and the setup preamble are in the image (Stage 7)"

rm -rf "$grub_dir"
echo "boot menu: the nisse GRUB theme (pictures, fonts, theme.txt) is on the ISO and in the image; the menu is nisse, More Ways to Start, in plain words"

[ "$failures" = 0 ] || { echo "FAIL: $failures assertion(s) failed (NISSE_KEEP_GOING)" >&2; exit 1; }
echo "PASS: ISO contents ($iso), Qt $qt"
