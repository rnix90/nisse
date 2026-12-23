// SPDX-License-Identifier: GPL-2.0-or-later
// The "Set Up Your AI" window's content for a provider other than Claude (N-921g, docs/providers.md): three steps (Install, Sign In, Ready) and what the
// person does at each. `setup` is the ProviderSetup object; a test gives it a stand-in with the same properties.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    property var setup
    signal closeRequested

    // the Ember palette, dark set (assets/palette/ember.json)
    readonly property color ink: "#1b2330"
    readonly property color surface: "#222c3b"
    readonly property color surface2: "#2b3749"
    readonly property color paper: "#f6f2e9"
    readonly property color muted: "#aab1bd"
    readonly property color ember: "#e0623f"

    readonly property string state: setup ? setup.state : "checking"
    readonly property string name: setup ? setup.title : ""
    readonly property bool cloud: setup && setup.provider !== "local" && setup.provider !== "claude"
    readonly property var stepNames: ["Install", "Sign In", "Ready"]

    color: ink
    implicitWidth: 560
    implicitHeight: 480

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16

        ColumnLayout {
            spacing: 2
            Text {
                objectName: "title"
                text: "Set Up Your AI"
                color: root.paper
                font.pixelSize: 24
                font.bold: true
            }
            Text {
                objectName: "providerName"
                text: root.name
                color: root.muted
                font.pixelSize: 16
            }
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
                    Layout.fillWidth: true
                    implicitHeight: 34
                    radius: 17
                    color: current ? root.ember : root.surface2
                    Text {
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
                            return root.name + " is not installed yet.";
                        case "installing":
                            return "Downloading and installing " + root.name + ".";
                        case "no-network":
                            return "No network connection.";
                        case "no-room":
                            return "Not enough free space.";
                        case "failed":
                            return "Something went wrong.";
                        case "signed-out":
                            return root.name + " is installed. You are not signed in.";
                        case "signing-in":
                            return "Sign in in the window that opened.";
                        case "signed-in":
                            return "You are signed in.";
                        case "manual":
                            return root.name + " needs a manual install.";
                        case "elsewhere":
                            return "Nothing to sign in to here.";
                        default:
                            return "Checking " + root.name + ".";
                        }
                    }
                }
                Text {
                    objectName: "message"
                    Layout.fillWidth: true
                    visible: text.length > 0
                    wrapMode: Text.WordWrap
                    color: root.muted
                    font.pixelSize: 15
                    text: root.setup ? root.setup.message : ""
                }
                Text {
                    objectName: "detail"
                    Layout.fillWidth: true
                    visible: text.length > 0
                    wrapMode: Text.WordWrap
                    color: root.muted
                    font.pixelSize: 13
                    font.family: "monospace"
                    text: root.setup ? root.setup.detail : ""
                }
                Text {
                    objectName: "signInHelp"
                    Layout.fillWidth: true
                    visible: root.state === "signing-in"
                    wrapMode: Text.WordWrap
                    color: root.muted
                    font.pixelSize: 15
                    text: "A terminal window shows a code and an address. Open the address on any device, enter the code, then come back. This window finishes by itself."
                }
                // where the person's work goes, said once more here (it was in the terms at setup)
                Text {
                    objectName: "notice"
                    Layout.fillWidth: true
                    visible: root.cloud && root.state !== "elsewhere"
                    wrapMode: Text.WordWrap
                    color: root.muted
                    font.pixelSize: 14
                    text: "What you type and the files the AI reads are sent to " + root.name + "."
                }

                BusyIndicator {
                    objectName: "busy"
                    visible: root.state === "checking"
                    running: visible
                }
                ProgressBar {
                    objectName: "installBar"
                    Layout.fillWidth: true
                    visible: root.state === "installing"
                    indeterminate: true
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
                        text: "Install"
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
                        visible: root.state === "signing-in"
                        text: "Cancel"
                        onClicked: root.setup.cancelSignIn()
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
