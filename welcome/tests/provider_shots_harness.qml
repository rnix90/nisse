// SPDX-License-Identifier: GPL-2.0-or-later
// Pictures of the "Set Up Your AI" window for the other providers (N-921g), on a 1024x600 screen (the smallest panel nisse supports, N-901i): the window as it
// opens there, in each state. A script fills in the placeholders and runs it with qml on Qt's offscreen platform; one picture holds the states.
import QtQuick
import QtQuick.Controls
import "@QMLDIR@"

ApplicationWindow {
    id: win
    width: 1024
    height: 1200
    visible: true
    color: "#10161f"

    Component {
        id: stubComp
        QtObject {
            property string provider: "openai"
            property string title: "OpenAI"
            property string state: "checking"
            property string stage: ""
            property string message: ""
            property string detail: ""
            property int step: 1
            function install() {}
            function refresh() {}
            function startSignIn() {}
            function cancelSignIn() {}
            function saveKey(a, m, k, o) { return "" }
        }
    }

    readonly property var cases: [
        {provider: "api", title: "Other API Key", state: "needs-key", step: 2},
        {provider: "api", title: "Other API Key", state: "key-saved", step: 3},
        {provider: "openai", title: "OpenAI", state: "signed-out", step: 2},
        {provider: "xai", title: "xAI Grok Build", state: "missing", step: 1}
    ]

    Rectangle {
        id: sheet
        anchors.fill: parent
        color: "#10161f"
        Grid {
            anchors.fill: parent
            columns: 2
            Repeater {
                model: win.cases
                delegate: Item {
                    width: 512
                    height: 600
                    ProviderSetupView {
                        anchors.centerIn: parent
                        width: 500
                        height: 480
                        setup: stubComp.createObject(win, modelData)
                    }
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
