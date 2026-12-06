// SPDX-License-Identifier: GPL-2.0-or-later
// Pictures of the Claude Code setup window in each state (N-515c). tests/e2e/test_welcome_window.sh fills in the placeholders and runs it with qml
// on Qt's offscreen platform; it saves one picture holding all the states, so one look shows them.
import QtQuick
import QtQuick.Controls
import "@QMLDIR@"

ApplicationWindow {
    id: win
    width: 1700
    height: 1450
    visible: true
    color: "#10161f"

    Component {
        id: stubComp
        QtObject {
            property string state: "checking"
            property string stage: ""
            property string message: ""
            property string detail: ""
            property string signInUrl: ""
            property string account: ""
            property int step: 1
            function install() {}
            function refresh() {}
            function startSignIn() {}
            function submitCode(c) {}
            function cancelSignIn() {}
            function signOut() {}
        }
    }

    readonly property var cases: [
        {state: "missing", step: 1},
        {state: "installing", stage: "downloading", step: 1},
        {state: "no-network", step: 1, message: "There is no network connection yet. Connect, then try again."},
        {state: "no-room", step: 1, message: "Claude Code needs about 900 MB of free space, and only 310 MB is free."},
        {state: "signed-out", step: 2},
        {state: "signing-in", step: 2, signInUrl: "https://claude.com/cai/oauth/authorize?code=true&client_id=abc"},
        {state: "wrong-code", step: 2, signInUrl: "https://claude.com/cai/oauth/authorize?code=true&client_id=abc", message: "That code did not work. Copy the whole code from the sign-in page and paste it again."},
        {state: "signed-in", step: 3, account: "person@example.com"},
        {state: "failed", step: 1, message: "The installer did not finish.", detail: "download failed"}
    ]

    Rectangle {
        id: sheet
        anchors.fill: parent
        color: "#10161f"
        Grid {
            anchors.fill: parent
            anchors.margins: 10
            columns: 3
            spacing: 10
            Repeater {
                model: win.cases
                delegate: ClaudeSetupView {
                    width: 540
                    height: 470
                    live: index === 0
                    setup: stubComp.createObject(win, modelData)
                }
            }
        }
    }

    Timer {
        interval: 1200
        running: true
        onTriggered: sheet.grabToImage(function (r) {
            r.saveToFile("@OUT@");
            Qt.quit();
        })
    }
}
