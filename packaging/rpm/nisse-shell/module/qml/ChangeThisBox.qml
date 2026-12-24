// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Layouts

// The small box "Change This" opens (N-940): the person says what to change about this section, and the text goes to the AI. What happens next (the live change, the
// Keep? Yes/No prompt that reverts by itself) is the change controller's; this box only collects the words.
Rectangle {
    id: root
    property string section
    property string hint: "What to Change Here"
    signal submitted(string text)
    signal closed

    function open() {
        visible = true
        field.forceActiveFocus()
    }

    visible: false
    color: Theme.surface2
    radius: 8
    implicitHeight: Theme.target + Theme.gap

    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.gap / 2
        spacing: Theme.gap / 2
        QQC.TextField {
            id: field
            Layout.fillWidth: true
            placeholderText: root.hint
            color: Theme.text
            placeholderTextColor: Theme.muted
            font.pixelSize: Theme.bodySize
            selectByMouse: true
            Accessible.name: "What to change in " + root.section
            background: Rectangle { color: "transparent" }
            onAccepted: send.clicked()
            Keys.onEscapePressed: root.closed()
        }
        NisseButton {
            id: send
            text: "Send"
            primary: true
            enabled: field.text.trim() !== ""
            opacity: enabled ? 1 : 0.5
            onClicked: {
                root.submitted(field.text.trim())
                field.clear()
            }
        }
        NisseButton {
            text: "Close"
            onClicked: root.closed()
        }
    }
    onClosed: visible = false
}
