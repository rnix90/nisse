// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import org.kde.kirigami as Kirigami

import org.kde.plasmasetup.components as PlasmaSetupComponents

import org.nisse.setup.importutil

/**
 * Import From Another nisse (N-517b, per N-517a): a file made by Export This Machine on another nisse and its passphrase. The
 * choices are filled in now; the apps, keys, settings and passwords come in at the person's first login, in the background
 * (Bert's idea, 2026-12-09; setup creates the account only when it ends). Skipping it is just going on. The file picker looks on a USB stick first. After the keyboard page, so the
 * passphrase is typed with the person's own layout.
 */
PlasmaSetupComponents.SetupModule {
    id: root

    available: true

    contentItem: ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        contentHeight: column.implicitHeight + Kirigami.Units.gridUnit * 2

        Item {
            width: Math.min(scroll.availableWidth, Kirigami.Units.gridUnit * 30)
            height: Math.max(scroll.availableHeight, column.implicitHeight + Kirigami.Units.gridUnit * 2)
            anchors.horizontalCenter: parent.horizontalCenter

            ColumnLayout {
                id: column
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                spacing: Kirigami.Units.gridUnit

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    text: i18nc("@info:usagetip", "Moving from another nisse? Choose the file its Settings exported. Or press Next to start fresh.")
                }

                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: path
                        objectName: "importPath"
                        Layout.fillWidth: true
                        enabled: !ImportUtil.busy
                        placeholderText: i18nc("@info:placeholder", "The exported file")
                    }
                    Button {
                        objectName: "importChoose"
                        enabled: !ImportUtil.busy
                        text: i18nc("@action:button", "Choose")
                        onClicked: chooser.open()
                    }
                }

                TextField {
                    id: pass
                    objectName: "importPass"
                    Layout.fillWidth: true
                    enabled: !ImportUtil.busy
                    echoMode: TextInput.Password
                    placeholderText: i18nc("@info:placeholder", "Passphrase")
                }

                Button {
                    objectName: "importRun"
                    Layout.alignment: Qt.AlignHCenter
                    enabled: !ImportUtil.busy && path.text.length > 0 && pass.text.length > 0
                    text: ImportUtil.busy ? i18nc("@action:button", "Importing") : i18nc("@action:button", "Import")
                    onClicked: {
                        ImportUtil.start(path.text, pass.text);
                        pass.clear();
                    }
                }

                BusyIndicator {
                    Layout.alignment: Qt.AlignHCenter
                    visible: ImportUtil.busy
                    running: visible
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: ImportUtil.error.length > 0
                    type: Kirigami.MessageType.Error
                    text: ImportUtil.error
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: ImportUtil.summary.length > 0
                    type: Kirigami.MessageType.Positive
                    text: ImportUtil.summary
                }
            }
        }
    }

    FileDialog {
        id: chooser
        fileMode: FileDialog.OpenFile
        nameFilters: [i18nc("@item:inlistbox", "nisse Export (*.nisse)")]
        currentFolder: "file://" + ImportUtil.suggestedFolder()
        onAccepted: path.text = decodeURIComponent(String(selectedFile).replace("file://", ""))
    }
}
