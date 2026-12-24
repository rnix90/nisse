// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// "Change This" for the desktop itself (N-940g, level 3). It is here and not on the desktop because the desktop is what changes: this panel is a program of its own and stays,
// so Keep? can always be answered. The daemon starts the desktop again with the change and takes it back by itself when it does not load or nobody answers.
ColumnLayout {
    id: root
    property var client
    property string state_: "idle"      // idle, working (the AI is at it), keep (the new desktop is up)
    property int secondsLeft: 0
    property string note: ""
    readonly property string explanation: "The AI can rebuild the desktop you see: move things, add some, take some away. It works on a copy, and the desktop starts again with it. "
        + "If it does not load, or you do not answer Keep? in 30 seconds, the old one comes back. Meta+Ctrl+Backspace brings back the desktop as nisse ships it, at any time. "
        + "An update of nisse can set your version aside."

    spacing: 6

    function ask(text) {
        note = ""
        if (text.trim() === "")
            return
        var error = client.changeDesktop(text.trim())
        if (error !== "") {
            note = error
            return
        }
        field.text = ""
        state_ = "working"
    }

    function answer(keep) {
        var error = client.keepChange(keep)
        state_ = "idle"
        note = error !== "" ? error : keep ? "Kept. Undo goes back one step." : "The old desktop is back."
    }

    Connections {
        target: root.client
        function onChangeReady(section, seconds) {
            if (section !== "shell")
                return
            root.secondsLeft = seconds
            root.note = ""
            root.state_ = "keep"
        }
        function onChangeReverted(section, why) {
            if (section !== "shell")
                return
            root.state_ = "idle"
            root.note = why
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: root.state_ === "keep" && root.secondsLeft > 0
        onTriggered: root.secondsLeft -= 1
    }

    RowLayout {
        Layout.fillWidth: true
        visible: root.state_ === "idle"
        TextField {
            id: field
            objectName: "desktopRequest"
            Layout.fillWidth: true
            placeholderText: "What to Change About the Desktop"
            onAccepted: root.ask(text)
        }
        Button {
            objectName: "desktopSend"
            text: "Send"
            enabled: field.text.trim() !== ""
            onClicked: root.ask(field.text)
        }
        Button {
            objectName: "desktopUndo"
            text: "Undo"
            onClicked: root.note = root.client.undoDesktop() || "The desktop before the last change is back."
        }
    }

    Label {
        objectName: "desktopWorking"
        visible: root.state_ === "working"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: "Working on your desktop. It starts again when the change is ready."
    }

    RowLayout {
        Layout.fillWidth: true
        visible: root.state_ === "keep"
        Label {
            objectName: "desktopKeep"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "Keep this desktop? The old one returns in " + root.secondsLeft + " seconds."
        }
        Button {
            objectName: "desktopYes"
            text: "Yes"
            onClicked: root.answer(true)
        }
        Button {
            objectName: "desktopNo"
            text: "No"
            onClicked: root.answer(false)
        }
    }

    Label {
        objectName: "desktopNote"
        Layout.fillWidth: true
        visible: root.note !== ""
        wrapMode: Text.Wrap
        text: root.note
    }
}
