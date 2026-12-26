#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# AI Native on a screen that is too narrow is said loudly, in setup and on the desktop (Bert, 2026-12-26: it was picked on a 1024 pixel wide screen, the ordinary desktop came
# up, and nothing said why). The width is written in two places, which must agree, and what says it must be called.
set -u
cd "$(dirname "$0")/../.." || exit 1
failures=0
ok() { echo "ok: $1"; }
bad() { echo "FAIL: $1"; failures=$((failures + 1)); }
rule="$(sed -n 's/^pub const MIN_WIDTH: u32 = \([0-9]*\);.*/\1/p' services/crates/nisse-shellmode/src/lib.rs)"
toml=packaging/rpm/nisse-shell/choice-shell-mode.toml
[ -n "$rule" ] && grep -qx "min_width = $rule" "$toml" && ok "setup and the desktop use the same width ($rule)" || bad "the width in $toml is not the rule's ($rule)"
grep '^narrow = ' "$toml" | grep -q "$rule" && ok "setup's words name it" || bad "setup's words do not name $rule"
page=forks/nisse-setup/modules/choices/contents/ui/main.qml
grep -A6 'objectName: "narrowNotice"' "$page" | grep -q 'root.narrowNotice(choice.modelData, choice.Screen.width)' && ok "the questions page shows it" || bad "the questions page does not show it"
bin=services/crates/nisse-shellmode/src/bin/nisse-shell-mode.rs
sed -n '/^fn watch/,/^}/p' "$bin" | grep -q 'tell_if_narrow(paths, width, false' && ok "the watcher says it at login" || bad "the watcher does not say it"
sed -n '/\["set", which/,/\["system", answer\]/p' "$bin" | grep -q 'tell_if_narrow(&paths, screen_width(&paths), true' && ok "the switch says it" || bad "the switch does not say it"
sed -n '/^fn loud_notice/,/^}/p' "$bin" | grep -q '"--urgency", "critical"' && ok "it stays until it is closed" || bad "the notice goes away by itself"
[ "$failures" = 0 ] && echo "PASS: a narrow screen" || { echo "$failures failed"; exit 1; }
