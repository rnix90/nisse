// SPDX-License-Identifier: GPL-2.0-or-later
// The AI picker of the live session (N-901n item 2, N-921g): one neutral list in place of the install-Claude-Code window. The installed system picks on the setup
// page instead; this is for a session that has no setup page, and for a person who wants another AI.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    // set to a sentence when a pick could not be saved
    property string problem: ""
    signal picked(string name)

    readonly property color ink: "#1b2330"
    readonly property color surface: "#222c3b"
    readonly property color paper: "#f6f2e9"
    readonly property color muted: "#aab1bd"
    readonly property color alertText: "#ff7a88"
    readonly property var picks: [
        {value: "claude", title: "Claude", line: "Anthropic's Claude, signed in with your Claude account."},
        {value: "openai", title: "OpenAI", line: "OpenAI's Codex, signed in with your ChatGPT account."},
        {value: "google", title: "Google", line: "Google's Antigravity, signed in with your Google account."},
        {value: "xai", title: "xAI Grok Build", line: "xAI's Grok Build, signed in with your xAI account."},
        {value: "api", title: "Other API Key", line: "Another company's AI, such as DeepSeek, with a key you paste in."},
        {value: "local", title: "Local Model", line: "A small AI that runs on this computer. Nothing leaves it."}
    ]

    color: ink
    implicitWidth: 560
    implicitHeight: 560

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 12

        Text {
            objectName: "title"
            text: "Set Up Your AI"
            color: root.paper
            font.pixelSize: 24
            font.bold: true
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: root.muted
            font.pixelSize: 15
            text: "Pick the AI that works for you. You can change it later in Settings."
        }
        Text {
            objectName: "notice"
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: root.muted
            font.pixelSize: 13
            text: "Except for the local model, what you type and the files the AI reads are sent to the company you pick."
        }
        Text {
            objectName: "problem"
            Layout.fillWidth: true
            visible: root.problem.length > 0
            wrapMode: Text.WordWrap
            color: root.alertText
            font.pixelSize: 14
            text: root.problem
        }

        Repeater {
            model: root.picks
            delegate: RowLayout {
                Layout.fillWidth: true
                spacing: 12
                EmberButton {
                    objectName: "pick_" + modelData.value
                    Layout.preferredWidth: 170
                    implicitHeight: 48
                    text: modelData.title
                    primary: index === 0
                    onClicked: root.picked(modelData.value)
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: root.muted
                    font.pixelSize: 14
                    text: modelData.line
                }
            }
        }
        Item {
            Layout.fillHeight: true
        }
    }
}
