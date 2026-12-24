// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The Map Network Drive form (N-901q part 2): a drive letter, the folder as Windows says it (\\server\share), an optional login, and the drives mapped already with a
// Disconnect button each. The state and the work are `store` (MountStore in the app, a stub in tests).
Rectangle {
    id: root
    property var store
    color: "#1b2330"

    function canFinish() {
        return folder.text.trim() !== "" && letter.currentText !== "" && (!login.checked || (user.text !== "" && password.text !== ""))
    }
    function finish() {
        if (!canFinish() || (root.store && root.store.busy)) return
        root.store.map(letter.currentText, folder.text, login.checked ? user.text : "", login.checked ? password.text : "", readOnly.checked)
    }
    Connections {
        target: root.store
        // the form is cleared after a drive was mapped, so a second one starts empty and no password stays in a field
        function onDone() { folder.text = ""; user.text = ""; password.text = ""; login.checked = false; readOnly.checked = false }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: root.width - 32
            x: 16
            y: 16
            spacing: 12

            Label {
                text: "Map Network Drive"
                font.pixelSize: 24
                font.bold: true
                color: "#f6f2e9"
            }
            Label {
                text: "Choose a drive letter and the folder to connect to. The drive is connected the first time it is used, so a computer that is switched off never slows the start."
                wrapMode: Text.Wrap
                color: "#d7d2c6"
                Layout.fillWidth: true
            }

            RowLayout {
                spacing: 10
                Label { text: "Drive:"; color: "#f6f2e9"; Layout.preferredWidth: 60 }
                ComboBox {
                    id: letter
                    objectName: "letter"
                    model: root.store ? root.store.freeLetters : []
                    displayText: currentText === "" ? "" : currentText + ":"
                    delegate: ItemDelegate { text: modelData + ":"; width: ListView.view ? ListView.view.width : 80 }
                    implicitWidth: 100
                }
            }
            RowLayout {
                spacing: 10
                Label { text: "Folder:"; color: "#f6f2e9"; Layout.preferredWidth: 60 }
                TextField {
                    id: folder
                    objectName: "folder"
                    Layout.fillWidth: true
                    placeholderText: "\\\\server\\share"
                    onAccepted: root.finish()
                }
            }
            Label {
                text: "For an NFS share type server:/export."
                color: "#9aa5b5"
                font.pixelSize: 12
                Layout.leftMargin: 70
            }
            CheckBox {
                id: login
                objectName: "login"
                text: "Connect using different credentials"
                contentItem: Label { text: login.text; color: "#f6f2e9"; leftPadding: login.indicator.width + login.spacing; verticalAlignment: Text.AlignVCenter }
            }
            GridLayout {
                visible: login.checked
                columns: 2
                columnSpacing: 10
                rowSpacing: 8
                Layout.leftMargin: 28
                Label { text: "User name:"; color: "#f6f2e9" }
                TextField { id: user; objectName: "user"; Layout.preferredWidth: 220 }
                Label { text: "Password:"; color: "#f6f2e9" }
                TextField { id: password; objectName: "password"; echoMode: TextInput.Password; Layout.preferredWidth: 220; onAccepted: root.finish() }
            }
            CheckBox {
                id: readOnly
                objectName: "readOnly"
                text: "Open the drive as read only"
                contentItem: Label { text: readOnly.text; color: "#f6f2e9"; leftPadding: readOnly.indicator.width + readOnly.spacing; verticalAlignment: Text.AlignVCenter }
            }

            Label {
                objectName: "error"
                visible: root.store && root.store.error !== ""
                text: root.store ? root.store.error : ""
                color: "#f28463"
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 8
                BusyIndicator { running: root.store && root.store.busy; visible: running; implicitWidth: 28; implicitHeight: 28 }
                Button {
                    objectName: "finish"
                    text: "Finish"
                    highlighted: true
                    enabled: root.canFinish() && !(root.store && root.store.busy)
                    onClicked: root.finish()
                }
            }

            Label {
                text: "Network drives"
                font.pixelSize: 18
                font.bold: true
                color: "#f6f2e9"
                Layout.topMargin: 12
            }
            Label {
                objectName: "failed"
                visible: root.store && root.store.failed
                text: "The list of network drives could not be read."
                color: "#f28463"
            }
            Label {
                objectName: "none"
                visible: root.store && !root.store.failed && root.store.drives.length === 0
                text: "No network drive is connected."
                color: "#d7d2c6"
            }
            Repeater {
                model: root.store ? root.store.drives : []
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: line.implicitHeight + 16
                    radius: 8
                    color: "#1f2937"
                    RowLayout {
                        id: line
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 10
                        spacing: 10
                        Label { objectName: "letter-" + row.modelData.name; text: (row.modelData.letter || "") + ":"; font.bold: true; color: "#f6f2e9"; Layout.preferredWidth: 28 }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                objectName: "where-" + row.modelData.name
                                text: row.modelData.kind === "smb" ? "\\\\" + row.modelData.server + "\\" + String(row.modelData.share).replace(/\//g, "\\") : row.modelData.server + ":" + row.modelData.share
                                color: "#f6f2e9"
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Label {
                                objectName: "state-" + row.modelData.name
                                text: (row.modelData.connected ? "Connected" : "Connects when used") + (row.modelData.read_only ? ", read only" : "")
                                color: "#9aa5b5"
                                font.pixelSize: 12
                            }
                        }
                        Button {
                            objectName: "disconnect-" + row.modelData.name
                            text: "Disconnect"
                            enabled: !(root.store && root.store.busy)
                            onClicked: root.store.disconnectDrive(row.modelData.name)
                        }
                    }
                }
            }
        }
    }
}
