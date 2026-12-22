#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-515h: "built, tested, never called": the card in the empty Chat area is wired from the app to the chat, and its button reaches the setup window.
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

m=panel/src/main.cpp
grep -q 'AiSetup aiSetup;' "$m" && grep -q 'setContextProperty(QStringLiteral("aiSetup"), &aiSetup)' "$m" && ok "main.cpp makes the AiSetup and gives it to the QML" || bad "main.cpp does not make or expose aiSetup"
grep -q 'setBackend(client.backendLabel())' "$m" && grep -q 'setInstallSentence(client.setupText())' "$m" && ok "it is fed the backend and the daemon's word about the install" || bad "AiSetup is not fed the backend and the install sentence"
grep -q 'aiSetup.refresh()' "$m" && ok "it looks again whenever the panel comes out" || bad "nothing refreshes AiSetup"
grep -q 'setup: typeof aiSetup' panel/qml/Main.qml && grep -q 'setup: root.setup' panel/qml/SessionTabs.qml && grep -q 'setup: root.setup' panel/qml/ChatView.qml && ok "Main passes it through the tabs to every chat" || bad "the setup object does not reach ChatView"
grep -q 'onClicked: root.setup.open()' panel/qml/SetupCard.qml && grep -q '"--claude"' panel/src/AiSetup.cpp && grep -q 'nisse-welcome' panel/src/AiSetup.cpp && ok "the button runs nisse-welcome --claude, the window the banner opens" || bad "the button does not open the setup window"
grep -q 'nisse-welcome' panel/src/DaemonClient.cpp && ok "the banner's Open Setup runs the same program" || bad "the banner no longer opens nisse-welcome"
grep -q 'qml/SetupCard.qml' panel/CMakeLists.txt && grep -q 'src/AiSetup.cpp' panel/CMakeLists.txt && ok "the card and its class are in the build" || bad "SetupCard or AiSetup is not in CMakeLists"
LC_ALL=C grep -qP '[^\x00-\x7F]' panel/src/AiSetup.* panel/qml/SetupCard.qml panel/tests/tst_aisetup.cpp panel/tests/tst_setupcard.qml && bad "non-ASCII in the card's files" || ok "ASCII only"

echo
[ "$failures" = 0 ] && echo "PASS: the setup card is wired" || { echo "$failures failed"; exit 1; }
