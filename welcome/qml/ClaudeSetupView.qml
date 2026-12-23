// SPDX-License-Identifier: GPL-2.0-or-later
// The Claude Code setup window's content (N-515c, docs/claude-code-setup.md): three steps (Install, Sign In, Ready) and what the person does at each.
// `setup` is the ClaudeSetup object; a test gives it a stand-in with the same properties.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    property var setup
    // a live session runs from memory: say so before the install (N-515a)
    property bool live: false
    signal closeRequested
    signal openLinkRequested(string url)
    signal copyLinkRequested(string url)

    // the Ember palette, dark set (assets/palette/ember.json)
    readonly property color ink: "#1b2330"
    readonly property color surface: "#222c3b"
    readonly property color surface2: "#2b3749"
    readonly property color divider: "#354156"
    readonly property color paper: "#f6f2e9"
    readonly property color muted: "#aab1bd"
    readonly property color ember: "#e0623f"
    readonly property color emberText: "#f28463"
    readonly property color alertText: "#ff7a88"

    readonly property string state: setup ? setup.state : "checking"
    readonly property var stepNames: ["Install", "Sign In", "Ready"]

    color: ink
    implicitWidth: 560
    implicitHeight: 480

    function stageText(stage) {
        if (stage === "downloading")
            return "Downloading and installing Claude Code.";
        if (stage === "finishing")
            return "Setting up the launcher.";
        return "Checking the installation.";
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16

        Text {
            text: "Claude Code Setup"
            color: root.paper
            font.pixelSize: 24
            font.bold: true
        }

        // where the person is
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: root.stepNames
                delegate: Rectangle {
                    objectName: "stepChip"
                    readonly property bool current: root.setup && root.setup.step === index + 1
                    readonly property bool past: root.setup && root.setup.step > index + 1
                    property alias label: chipText.text
                    Layout.fillWidth: true
                    implicitHeight: 34
                    radius: 17
                    color: current ? root.ember : root.surface2
                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: (index + 1) + "  " + modelData + (past ? "  (done)" : "")
                        color: current ? root.ink : (past ? root.paper : root.muted)
                        font.pixelSize: 14
                        font.bold: current
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: root.surface
            radius: 10

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 12

                Text {
                    objectName: "headline"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: root.paper
                    font.pixelSize: 18
                    text: {
                        switch (root.state) {
                        case "missing":
                            return "Claude Code is not installed yet.";
                        case "installing":
                            return root.stageText(root.setup.stage);
                        case "no-network":
                            return "No network connection.";
                        case "no-room":
                            return "Not enough free space.";
                        case "failed":
                            return "Something went wrong.";
                        case "signed-out":
                            return "Claude Code is installed. You are not signed in.";
                        case "signing-in":
                        case "wrong-code":
                            return "Sign in with your browser.";
                        case "signed-in":
                            return "You are signed in.";
                        default:
                            return "Checking Claude Code.";
                        }
                    }
                }

                // what the program said, in a sentence
                Text {
                    objectName: "message"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    visible: text.length > 0
                    // signed-out carries a sentence only when a code was refused (N-515f), and that is an alert too
                    color: root.state === "wrong-code" || root.state === "failed" || root.state === "signed-out" ? root.alertText : root.muted
                    font.pixelSize: 14
                    text: root.setup ? root.setup.message : ""
                }
                Text {
                    objectName: "detail"
                    Layout.fillWidth: true
                    wrapMode: Text.WrapAnywhere
                    visible: text.length > 0
                    color: root.muted
                    font.family: "monospace"
                    font.pixelSize: 12
                    text: root.setup ? root.setup.detail : ""
                }

                Text {
                    objectName: "liveNote"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    visible: root.live && root.state === "missing"
                    color: root.muted
                    font.pixelSize: 14
                    text: "This session runs from memory, so Claude Code is gone when the computer restarts."
                }

                Text {
                    objectName: "signInHelp"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    visible: root.state === "signing-in" || root.state === "wrong-code"
                    color: root.muted
                    font.pixelSize: 14
                    text: "Your browser should have opened the sign-in page. Sign in there, copy the code it shows and paste it below."
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.state === "signing-in" || root.state === "wrong-code"
                    TextField {
                        objectName: "linkField"
                        color: root.paper
                        background: Rectangle { color: root.surface2; radius: 6 }
                        Layout.fillWidth: true
                        readOnly: true
                        selectByMouse: true
                        text: root.setup ? root.setup.signInUrl : ""
                    }
                    EmberButton {
                        objectName: "openLinkButton"
                        text: "Open Link"
                        onClicked: root.openLinkRequested(root.setup.signInUrl)
                    }
                    EmberButton {
                        objectName: "copyLinkButton"
                        text: "Copy Link"
                        onClicked: root.copyLinkRequested(root.setup.signInUrl)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.state === "signing-in" || root.state === "wrong-code"
                    TextField {
                        id: code
                        objectName: "codeField"
                        color: root.paper
                        placeholderTextColor: root.muted
                        background: Rectangle { color: root.surface2; radius: 6; border.width: code.activeFocus ? 2 : 0; border.color: root.ember }
                        Layout.fillWidth: true
                        placeholderText: "Paste the code here"
                        selectByMouse: true
                        onAccepted: continueButton.clicked()
                    }
                    // one click puts the clipboard in the field: no right-click menu or key combination needed (N-901o)
                    EmberButton {
                        objectName: "pasteButton"
                        text: "Paste"
                        onClicked: {
                            code.forceActiveFocus();
                            code.paste();
                        }
                    }
                    EmberButton {
                        id: continueButton
                        objectName: "continueButton"
                        text: "Continue"
                        primary: true
                        enabled: code.text.trim().length > 0
                        onClicked: {
                            root.setup.submitCode(code.text);
                            code.text = "";
                        }
                    }
                }

                Text {
                    objectName: "account"
                    Layout.fillWidth: true
                    visible: root.state === "signed-in" && text.length > 0
                    color: root.paper
                    font.pixelSize: 16
                    text: root.setup && root.setup.account.length > 0 ? "Account: " + root.setup.account : ""
                }

                BusyIndicator {
                    palette.dark: root.ember
                    objectName: "busy"
                    visible: root.state === "checking"
                    running: visible
                }
                ProgressBar {
                    objectName: "installBar"
                    Layout.fillWidth: true
                    visible: root.state === "installing"
                    indeterminate: true // the installer gives stages, never a percentage
                    background: Rectangle {
                        implicitHeight: 6
                        radius: 3
                        color: root.surface2
                    }
                    contentItem: Item {
                        implicitHeight: 6
                        // the moving block of an indeterminate bar, in Ember (the stock one is blue)
                        Rectangle {
                            id: sweep
                            width: parent.width / 4
                            height: parent.height
                            radius: 3
                            color: root.ember
                            SequentialAnimation on x {
                                loops: Animation.Infinite
                                running: root.state === "installing"
                                NumberAnimation { from: 0; to: sweep.parent.width - sweep.width; duration: 900; easing.type: Easing.InOutQuad }
                                NumberAnimation { from: sweep.parent.width - sweep.width; to: 0; duration: 900; easing.type: Easing.InOutQuad }
                            }
                        }
                    }
                }

                Item {
                    Layout.fillHeight: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    EmberButton {
                        objectName: "installButton"
                        visible: root.state === "missing"
                        text: "Install Claude Code"
                        primary: true
                        onClicked: root.setup.install()
                    }
                    EmberButton {
                        objectName: "retryButton"
                        visible: root.state === "no-network" || root.state === "no-room" || root.state === "failed"
                        text: "Try Again"
                        primary: true
                        onClicked: root.setup.step === 1 ? root.setup.install() : root.setup.refresh()
                    }
                    EmberButton {
                        objectName: "signInButton"
                        visible: root.state === "signed-out"
                        text: "Sign In"
                        primary: true
                        onClicked: root.setup.startSignIn()
                    }
                    EmberButton {
                        objectName: "cancelButton"
                        visible: root.state === "signing-in" || root.state === "wrong-code"
                        text: "Cancel"
                        onClicked: root.setup.cancelSignIn()
                    }
                    EmberButton {
                        objectName: "signOutButton"
                        visible: root.state === "signed-in"
                        text: "Sign Out"
                        onClicked: root.setup.signOut()
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    EmberButton {
                        objectName: "closeButton"
                        text: "Close"
                        onClicked: root.closeRequested()
                    }
                }
            }
        }
    }
}
