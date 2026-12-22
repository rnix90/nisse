// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The card in the empty Chat area while the AI is not set up (N-515h): what to do next, and one big button that opens the setup window. The words
// and the state come from `setup` (AiSetup in the app, a stub in tests); the card has no rules of its own.
Rectangle {
    id: root
    property var setup

    objectName: "setupCard"
    visible: setup !== null && setup !== undefined && setup.cardVisible === true
    width: Math.min(parent ? parent.width - 24 : 340, 340)
    implicitHeight: content.implicitHeight + 32
    radius: 10
    color: "#2f4f6f"
    border.color: "#4f7396"
    border.width: 1

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        Label {
            objectName: "setupHeadline"
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.pixelSize: 20
            font.bold: true
            color: "#f6f2e9"
            text: root.setup ? root.setup.headline : ""
        }

        Label {
            objectName: "setupSentence"
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: "#f6f2e9"
            text: root.setup ? root.setup.sentence : ""
        }

        Button {
            objectName: "setupButton"
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            font.pixelSize: 16
            font.bold: true
            text: root.setup ? root.setup.button : ""
            contentItem: Label {
                text: parent.text
                font: parent.font
                color: "#1b2230"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: 6
                color: parent.down ? "#c4512f" : parent.hovered ? "#ee7452" : "#e0623f"
            }
            onClicked: root.setup.open()
        }
    }
}
