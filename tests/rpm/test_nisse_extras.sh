#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-extras RPM (the menu of proprietary and third-party options, ledger N-507d). Run in the Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-extras
set -euo pipefail
cd "$(dirname "$0")/../.."

RPMS=out/rpmbuild/RPMS/x86_64
fail() { echo "FAIL: $*" >&2; exit 1; }
rpm_path="$(ls -v "$RPMS"/nisse-extras-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpm_path" ] || fail "nisse-extras RPM not found (run tools/rpm/build-rpm.sh nisse-extras)"

files="$(rpm -qlp "$rpm_path")"
for f in /usr/bin/nisse-extras /usr/share/nisse/choices.d/80-extras.toml; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "nisse-extras lacks $f"
done
for f in /usr/libexec/nisse/nisse-extras-retry /usr/lib/systemd/system/nisse-extras-retry.service /usr/lib/systemd/system-preset/85-nisse-extras.preset /usr/libexec/nisse/nisse-fetch-board /usr/share/nisse/choices.d/70-boards.toml /etc/profile.d/nisse-boards.sh /usr/share/nisse/extras.d/boards.pins /usr/libexec/nisse/nisse-browser-setup /usr/share/nisse/choices.d/85-browser.toml /etc/xdg/mimeapps.list /usr/libexec/nisse/nisse-fetch-ollama /usr/libexec/nisse/nisse-eye-setup /usr/share/nisse/choices.d/82-eye.toml /usr/share/nisse/extras.d/ollama.pins /usr/lib/systemd/system/nisse-ollama.service /usr/lib/sysusers.d/nisse-ollama.conf /usr/lib/systemd/system/nisse-eye-install.service /usr/lib/tmpfiles.d/nisse-extras.conf; do
    printf '%s'$'
' "$files" | grep -qxF "$f" || fail "nisse-extras lacks $f"
done
for id in openh264 codecs sunshine-full chrome firefox steam nvidia esp32 arduino pico stm32 tailscale warp; do
    printf '%s\n' "$files" | grep -qE "^/usr/share/nisse/extras.d/items/[0-9]+-$id\.toml$" || fail "no item manifest for $id"
    printf '%s\n' "$files" | grep -qxF "/usr/share/nisse/extras.d/terms/$id.txt" || fail "no terms text for $id"
done
for r in fedora-cisco-openh264 rpmfusion-free rpmfusion-nonfree lizardbyte google-chrome cloudflare-warp; do
    printf '%s\n' "$files" | grep -qxF "/usr/share/nisse/extras.d/repos/$r.toml" || fail "no repo manifest for $r"
done
echo "ok   the command, the choice manifest, thirteen items with terms and six repositories are in the package"

# what the package needs at run time
reqs="$(rpm -qp --requires "$rpm_path")"
for r in dnf rpm curl gnupg2 distribution-gpg-keys util-linux /usr/bin/notify-send; do
    printf '%s\n' "$reqs" | grep -qx "$r" || fail "nisse-extras does not require $r"
done
echo "ok   it requires dnf, rpm, curl, gnupg2, distribution-gpg-keys, runuser and notify-send"

# nothing third-party is shipped in the package itself: only manifests and the command
bad="$(printf '%s\n' "$files" | grep -v -E '^/usr/(bin/nisse-extras|share/(nisse/(choices|extras)\.d(/.*)?|licenses/.*))$|^/var/lib/nisse(/extras)?$|^/usr/share/nisse$|^/usr/libexec/nisse(/nisse-extras-retry)?$|^/usr/lib/systemd/system/nisse-extras-retry.service$|^/usr/lib/systemd/system-preset/85-nisse-extras.preset$|^/usr/libexec/nisse/nisse-fetch-board$|^/etc/profile.d/nisse-boards.sh$|^/usr/libexec/nisse/nisse-browser-setup$|^/etc/xdg/mimeapps.list$|^/usr/libexec/nisse/nisse-(fetch-ollama|eye-setup)$|^/usr/lib/systemd/system/nisse-(ollama|eye-install).service$|^/usr/lib/sysusers.d/nisse-ollama.conf$|^/usr/lib/tmpfiles.d/nisse-extras.conf$|^/usr/share/polkit-1/actions/org.nisse.eye.policy$' || true)"
[ -z "$bad" ] || fail "unexpected files in the package: $bad"
echo "ok   the package holds only the command and manifests"

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
rpm2cpio "$rpm_path" | (cd "$scratch" && cpio -idm --quiet 2>/dev/null)
[ -x "$scratch/usr/bin/nisse-extras" ] || fail "nisse-extras is not executable"
cmp -s "$scratch/usr/share/nisse/choices.d/80-extras.toml" packaging/rpm/nisse-extras/choice-extras.toml || fail "the choice manifest differs from its source"

# the installed command accepts the installed catalog, and the engine accepts the choice manifest
NISSE_EXTRAS_DIR="$scratch/usr/share/nisse/extras.d" "$scratch/usr/bin/nisse-extras" validate | grep -q "13 options" || fail "the shipped catalog does not validate"
echo "ok   the installed command validates the installed catalog"
engine="$(ls services/target/debug/nisse-choices services/target/release/nisse-choices 2>/dev/null | head -1 || true)"
if [ -n "$engine" ]; then
    "$engine" validate "$scratch/usr/share/nisse/choices.d" >/dev/null || fail "nisse-choices validate rejects the extras manifest"
    echo "ok   the extras manifest passes nisse-choices validate"
else
    echo "note: no built nisse-choices here (cargo build -p nisse-choices in services/): the manifest was not validated by the engine"
fi

# the choice sits before the taskbar pins, whose page lists what this installs
order="$(sed -n 's/^order = //p' "$scratch/usr/share/nisse/choices.d/80-extras.toml")"
border="$(sed -n 's/^order = //p' "$scratch/usr/share/nisse/choices.d/70-boards.toml")"
[ "$border" -lt "$order" ] || fail "the boards choice (order $border) must come before the options choice ($order)"
cmp -s "$scratch/usr/share/nisse/choices.d/70-boards.toml" packaging/rpm/nisse-extras/choice-boards.toml || fail "the boards manifest differs from its source"
cmp -s <(tail -n +2 "$scratch/usr/libexec/nisse/nisse-fetch-board") <(tail -n +2 packaging/rpm/nisse-extras/nisse-fetch-board) || fail "nisse-fetch-board differs from its source"
[ "$order" -lt 90 ] || fail "the extras choice (order $order) must come before the taskbar pins (90)"
echo "ok   the extras choice is ordered before the taskbar pins"

# the one way Settings deletes the kept local model: its own action, an administrator's password every time (N-306h)
python3 - "$scratch/usr/share/polkit-1/actions/org.nisse.eye.policy" <<'PY' || fail "the polkit action for removing the local model is not as it should be"
import sys, xml.etree.ElementTree as ET
actions = ET.parse(sys.argv[1]).getroot().findall("action")
assert [a.get("id") for a in actions] == ["org.nisse.eye.remove"], "one action"
a = actions[0]
may = {c.tag: c.text for c in a.find("defaults")}
assert may == {"allow_any": "no", "allow_inactive": "no", "allow_active": "auth_admin"}, may
says = {n.get("key"): n.text for n in a.findall("annotate")}
assert says == {"org.freedesktop.policykit.exec.path": "/usr/libexec/nisse/nisse-eye-setup", "org.freedesktop.policykit.exec.argv1": "remove"}, says
assert a.findtext("description") == "Remove the Local Model", a.findtext("description")
assert a.findtext("message") == "Removing the local model needs an administrator's password.", a.findtext("message")
PY
printf '%s
' "$reqs" | grep -qx 'polkit' || fail "nisse-extras does not require polkit"
echo "ok   removing the local model has its own password-protected action"

# review N-812d: the model server nisse-fetch-ollama enables is stopped and disabled when the package goes
# N-901l: the folder the page asks Cancel through is made at every boot, open to every local person to create a file in and to nobody to remove another's
tf="$scratch/tmpfiles"
mkdir -p "$tf"
(cd "$tf" && rpm2cpio "$OLDPWD/$rpm_path" | cpio -idm --quiet 2>/dev/null)
grep -qxE 'd /run/nisse-extras 1777 root root -' "$tf/usr/lib/tmpfiles.d/nisse-extras.conf" 2>/dev/null || fail "no tmpfiles.d line makes /run/nisse-extras with the sticky bit (the Cancel request)"

scripts="$(rpm -qp --scripts "$rpm_path")"
printf '%s' "$scripts" | sed -n '/^preuninstall/,/^[a-z]* *scriptlet/p' | grep -q 'nisse-ollama.service' || fail "removing nisse-extras leaves nisse-ollama.service running"
echo "ok   removing the package stops the model server"

# the Eye's two answers are named for what they are, not for one AI (Bert's install notes, N-901o: the AI may not be Claude)
eye="$scratch/usr/share/nisse/choices.d/82-eye.toml"
grep -q '^title = "Cloud Model"$' "$eye" || fail "the Eye's first answer is not called Cloud Model"
grep -q '^title = "Local Model"$' "$eye" || fail "the Eye's second answer is not called Local Model"
grep -q 'title = "Claude"' "$eye" && fail "the Eye still names Claude"
echo "ok   the Eye says Cloud Model or Local Model"

command -v rpmlint >/dev/null && { rpmlint "$rpm_path" 2>&1 | tail -5; }
echo "PASS: nisse-extras"
