// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Setup from the person's own description (N-708): what they want on this computer, in their own words. Run Setup hands it to
// the daemon (RunSetup), which keeps it on this computer only and starts a chat titled Setup with the approved preamble (N-707)
// first; the progress and the summary are in that chat. Running it again after a change is the same button.
ColumnLayout {
    id: root
    // shown behind the help button beside "Set up from a Description" in Settings
    readonly property string explanation: "Describe what you want on this computer, such as the apps you use, your printer or "
        + "your network, and Claude sets it up in a chat called Setup. The description stays on this computer. Never put a "
        + "password in it: Claude asks for those in a password box."
    property var client
    property string errorText: ""
    property string noteText: ""

    signal setupStarted(string id)

    spacing: 6

    function load() {
        if (client && client.setupPrompt)
            prompt.text = client.setupPrompt()
    }

    function run() {
        errorText = ""
        noteText = ""
        var answer = client.runSetup(prompt.text)
        if (answer.indexOf("error:") === 0) {
            errorText = answer.substring(6).trim()
            return
        }
        noteText = "Setup is running in the chat called Setup."
        root.setupStarted(answer)
    }

    Component.onCompleted: load()

    Connections {
        target: root.client ? root.client : null
        ignoreUnknownSignals: true
        function onReconnected() { root.load() }
    }

    ScrollView {
        Layout.fillWidth: true
        Layout.preferredHeight: 140
        TextArea {
            id: prompt
            objectName: "setupPrompt"
            wrapMode: TextEdit.Wrap
            placeholderText: "Install the apps I use for photos, set up my printer, and ..."
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Item { Layout.fillWidth: true }
        Button {
            objectName: "setupRun"
            text: "Run Setup"
            enabled: prompt.text.trim() !== ""
            onClicked: root.run()
        }
    }

    Label {
        objectName: "setupNote"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        opacity: 0.8
        visible: text !== ""
        text: root.noteText
    }

    Label {
        objectName: "setupError"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: "#c0392b"
        visible: text !== ""
        text: root.errorText
    }
}
