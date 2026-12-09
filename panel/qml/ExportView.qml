// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Export This Machine (N-517b, per N-517a): the setup choices, the panel and AI settings, the apps installed after setup,
// the wallet's passwords, SSH and GPG keys and Chromium's logins and cookies, in one file encrypted with a passphrase, for
// another nisse's setup (the page after the keyboard page). A USB stick is suggested first; the passphrase is asked twice and never kept.
ColumnLayout {
    id: root
    // shown behind the help button beside "Export This Machine" in Settings
    readonly property string explanation: "Saves this computer's choices, settings, apps, passwords, keys and browser logins in "
        + "one file locked with a passphrase. On a new nisse, choose Import From Another nisse in setup, after the keyboard page."
    property var exporter
    property string suggested: ""
    property bool busy: false
    property string errorText: ""
    property string noteText: ""

    spacing: 6

    function run() {
        errorText = ""
        noteText = ""
        var refused = exporter.start(path.text, pass.text, again.text)
        if (refused !== "") {
            errorText = refused
            return
        }
        busy = true
    }

    Connections {
        target: root.exporter ? root.exporter : null
        ignoreUnknownSignals: true
        function onFinished(ok, summary) {
            root.busy = false
            pass.clear()
            again.clear()
            if (ok)
                root.noteText = summary
            else
                root.errorText = summary
        }
    }

    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: path
            objectName: "exportPath"
            Layout.fillWidth: true
            text: root.suggested
            placeholderText: "Export File"
        }
        Button {
            objectName: "exportChoose"
            text: "Choose"
            onClicked: chooser.open()
        }
    }
    TextField {
        id: pass
        objectName: "exportPass"
        Layout.fillWidth: true
        echoMode: TextInput.Password
        placeholderText: "Passphrase"
    }
    TextField {
        id: again
        objectName: "exportAgain"
        Layout.fillWidth: true
        echoMode: TextInput.Password
        placeholderText: "Passphrase Again"
    }
    RowLayout {
        Layout.fillWidth: true
        Item { Layout.fillWidth: true }
        Button {
            objectName: "exportRun"
            text: root.busy ? "Exporting" : "Export"
            enabled: !root.busy && path.text !== "" && pass.text !== "" && again.text !== ""
            onClicked: root.run()
        }
    }
    Label {
        objectName: "exportNote"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        visible: text !== ""
        text: root.noteText
    }
    Label {
        objectName: "exportError"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: "#c0392b"
        visible: text !== ""
        text: root.errorText
    }

    FileDialog {
        id: chooser
        fileMode: FileDialog.SaveFile
        nameFilters: ["nisse Export (*.nisse)"]
        currentFolder: root.suggested !== "" ? "file://" + root.suggested.substring(0, root.suggested.lastIndexOf("/")) : ""
        onAccepted: path.text = decodeURIComponent(String(selectedFile).replace("file://", ""))
    }
}
