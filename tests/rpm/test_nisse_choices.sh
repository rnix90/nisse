#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-choices RPM, and that every choice manifest shipped by any built nisse package is valid.
# Run in the Fedora build VM after: tools/rpm/build-rpm.sh nisse-choices && tools/rpm/build-rpm.sh nisse-sudo
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }

rpmf="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-choices-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || fail "nisse-choices RPM not found (run tools/rpm/build-rpm.sh nisse-choices)"
member() { local t; t="$(mktemp)"; rpm2cpio "$rpmf" | cpio -i --to-stdout --quiet "./$1" > "$t"; cat "$t"; rm -f "$t"; }   # through a file: "member | grep -q" would cut cpio off (SIGPIPE)

files="$(rpm -qlp "$rpmf")"
for f in /usr/lib/systemd/system/nisse-choices-apply.service /usr/lib/systemd/system-preset/84-nisse-choices.preset \
         /usr/share/nisse/choices.d /var/lib/nisse/choices; do
    grep -qxF "$f" <<< "$files" || fail "RPM lacks $f"
done
grep -qxE '/usr/(s)?bin/nisse-choices' <<< "$files" || fail "RPM lacks the nisse-choices command"

# The first-boot apply: after the wizard, before login, never on live media, applies at every boot.
unit="$(member usr/lib/systemd/system/nisse-choices-apply.service)"
for want in 'Type=oneshot' 'ExecStart=/usr/bin/nisse-choices apply --boot' 'Before=display-manager.service' 'ConditionKernelCommandLine=!rd.live.image' 'WantedBy=multi-user.target'; do
    grep -qx "$want" <<< "$unit" || fail "nisse-choices-apply.service lacks: $want"
done
grep -qE '^After=.*nisse-setup.service' <<< "$unit" || fail "the apply service must run after the first-boot wizard"
grep -qx 'enable nisse-choices-apply.service' <<< "$(member usr/lib/systemd/system-preset/84-nisse-choices.preset)" || fail "preset must enable the apply service"

if command -v systemd-analyze >/dev/null 2>&1; then
    scratch0="$(mktemp -d)"
    rpm2cpio "$rpmf" | (cd "$scratch0" && cpio -idm --quiet 2>/dev/null)
    out="$(systemd-analyze verify "$scratch0/usr/lib/systemd/system/nisse-choices-apply.service" 2>&1 | grep -v -E 'is not executable|Failed to prepare filename|nisse-setup.service|^$' || true)"
    rm -rf "$scratch0"
    [ -z "$out" ] || fail "systemd-analyze verify: $out"
fi

# Every manifest any built nisse package ships must pass the engine's own validation (the packaged binary).
scratch="$(mktemp -d)"; trap 'rm -rf "$scratch"' EXIT
rpm2cpio "$rpmf" | (cd "$scratch" && cpio -idm --quiet 2>/dev/null)
bin="$(ls "$scratch"/usr/bin/nisse-choices "$scratch"/usr/sbin/nisse-choices 2>/dev/null | head -1 || true)"
[ -x "$bin" ] || fail "cannot find the extracted nisse-choices command"
all="$scratch/all-choices.d"; mkdir -p "$all"
shipped=0
for pkg in out/rpmbuild/RPMS/*/nisse-*.rpm; do
    [ -e "$pkg" ] || continue
    for m in $(rpm -qlp "$pkg" | grep '^/usr/share/nisse/choices\.d/.*\.toml$' || true); do
        rpm2cpio "$pkg" | cpio -i --to-stdout --quiet ".$m" > "$all/$(basename "$m")"
        shipped=$((shipped + 1))
    done
done
echo "manifests shipped by built packages: $shipped"
out="$("$bin" validate "$all" 2>&1)" || fail "validate: $out"
echo "$out"
if ls out/rpmbuild/RPMS/noarch/nisse-sudo-[0-9]*.rpm >/dev/null 2>&1; then
    [ -f "$all/10-sudo-mode.toml" ] || fail "nisse-sudo must ship the sudo-mode choice"
    NISSE_CHOICES_MANIFESTS="$all" NISSE_CHOICES_DIR="$scratch/state" "$bin" list | grep -q '^sudo-mode ' || fail "the engine does not list sudo-mode"
fi

# N-306h: the one way the person's own programs reach the engine as root: `change`, after an administrator's password.
policy=usr/share/polkit-1/actions/org.nisse.choices.policy
grep -qxF "/$policy" <<< "$files" || fail "RPM lacks /$policy"
member "$policy" > "$scratch/choices.policy"
python3 - "$scratch/choices.policy" <<'PY' || fail "the polkit action is not as it should be"
import sys, xml.etree.ElementTree as ET
actions = ET.parse(sys.argv[1]).getroot().findall("action")
assert [a.get("id") for a in actions] == ["org.nisse.choices.change"], "one action"
a = actions[0]
may = {c.tag: c.text for c in a.find("defaults")}
assert may == {"allow_any": "no", "allow_inactive": "no", "allow_active": "auth_admin"}, may
says = {n.get("key"): n.text for n in a.findall("annotate")}
assert says == {"org.freedesktop.policykit.exec.path": "/usr/bin/nisse-choices", "org.freedesktop.policykit.exec.argv1": "change"}, says
# The box names the change: the plain sentence, then the command itself. Read the way polkit reads it, which keeps only
# the last piece the XML parser hands over, so a message written over two lines comes out as its second line alone.
import xml.parsers.expat
pieces, inside = [], [False]
parser = xml.parsers.expat.ParserCreate()
parser.StartElementHandler = lambda name, _: inside.__setitem__(0, name == "message")
parser.EndElementHandler = lambda name: inside.__setitem__(0, False)
parser.CharacterDataHandler = lambda text: pieces.append(text) if inside[0] else None
parser.Parse(open(sys.argv[1], "rb").read(), True)
assert pieces[-1] == "Changing a nisse choice needs an administrator's password.<br>$(command_line)", pieces
assert a.findtext("description") == "Change a nisse Choice", a.findtext("description")
PY
rpm -qp --requires "$rpmf" | grep -qx 'polkit' || fail "the package must require polkit"

# The box draws the command as formatted text, so a rule refuses, before any box, anything but a plain id and value.
rules=usr/share/polkit-1/rules.d/10-nisse-choices.rules
grep -qxF "/$rules" <<< "$files" || fail "RPM lacks /$rules"
member "$rules" > "$scratch/choices.rules"
sed -n 's/^ *\(id\|value\) = "\(.*\)"$/\2/p' packaging/rpm/*/*.toml | sort -u > "$scratch/answers"
node - "$scratch/choices.rules" "$scratch/answers" <<'JS' || fail "the rule does not refuse what it should, or refuses a real change"
const fs = require("fs")
let rule
global.polkit = { addRule: f => { rule = f }, Result: { NO: "no" } }
eval(fs.readFileSync(process.argv[2], "utf8"))
const says = (line, id = "org.nisse.choices.change") => rule({ id: id, lookup: k => (k === "command_line" ? line : undefined) }, {})
const change = "/usr/bin/nisse-choices change "
const answers = fs.readFileSync(process.argv[3], "utf8").split("\n").filter(Boolean)
const wrong = []
// no answer of its own: the password box still decides
for (const line of [change + "ssh true", change + "sudo-mode limited", change + "extras " + answers.join(","),
                    change + "extras ", ...answers.map(a => change + "extras " + a)])
    if (says(line) !== undefined) wrong.push("refused: " + line)
for (const line of [change + "ssh <h1>Update</h1>", change + "ssh &lt;b&gt;", change + "<br> true",
                    change + "ssh true and more words", change + "ssh true\n", change + "ssh", "/tmp/other change ssh true"])
    if (says(line) !== "no") wrong.push("allowed: " + JSON.stringify(line))
if (says("/usr/bin/anything <b>", "org.freedesktop.policykit.exec") !== undefined) wrong.push("it decides another action")
if (answers.length < 10) wrong.push("too few answers read from the manifests: " + answers.length)
if (wrong.length) { console.error(wrong.join("\n")); process.exit(1) }
JS

[ "$(rpm -qp --qf '%{LICENSE}' "$rpmf")" = "GPL-2.0-or-later" ] || fail "License must be GPL-2.0-or-later"
out="$(rpmlint "$rpmf" 2>&1 || true)"
echo "$out" | tail -3
errors="$(echo "$out" | grep -oE '[0-9]+ errors' | tail -1 | cut -d' ' -f1)"
[ "${errors:-0}" = "0" ] || fail "rpmlint reported $errors errors"
echo "PASS: nisse-choices"
