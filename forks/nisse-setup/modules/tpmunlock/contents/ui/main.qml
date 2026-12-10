// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import org.kde.kirigami as Kirigami

import org.kde.plasmasetup.components as PlasmaSetupComponents

import org.nisse.setup.tpmutil

/**
 * Unlock with This Computer's Chip (N-518d; Bert, 2026-12-09: a page of its own, plus a Settings section). Shown only when
 * the disk is encrypted with LUKS2 and the computer has a TPM 2.0 chip. The disk passphrase goes straight to the root helper
 * (nisse-tpm-unlock), never through the choices engine, and is never stored. Skipping it is just going on.
 */
PlasmaSetupComponents.SetupModule {
    id: root

    available: TpmUtil.offered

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
                    text: i18nc("@info:usagetip", "This computer's security chip can open the encrypted disk, so you type its passphrase only when something changes. Type the disk passphrase once and choose a password for the boot menu (it stops anyone changing how the computer starts), or press Next.")
                }

                TextField {
                    id: pass
                    objectName: "tpmPass"
                    Layout.fillWidth: true
                    enabled: !TpmUtil.busy && TpmUtil.message.length === 0
                    echoMode: TextInput.Password
                    placeholderText: i18nc("@info:placeholder", "Disk Passphrase")
                }

                TextField {
                    id: boot
                    objectName: "tpmBoot"
                    Layout.fillWidth: true
                    enabled: !TpmUtil.busy && TpmUtil.message.length === 0
                    echoMode: TextInput.Password
                    placeholderText: i18nc("@info:placeholder", "Boot Menu Password")
                }

                TextField {
                    id: bootAgain
                    objectName: "tpmBootAgain"
                    Layout.fillWidth: true
                    enabled: !TpmUtil.busy && TpmUtil.message.length === 0
                    echoMode: TextInput.Password
                    placeholderText: i18nc("@info:placeholder", "Boot Menu Password Again")
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: boot.text.length > 0 && (boot.text.length < 8 || boot.text !== bootAgain.text)
                    type: Kirigami.MessageType.Information
                    text: boot.text.length < 8 ? i18nc("@info", "Use at least 8 characters for the boot menu password.") : i18nc("@info", "The two boot menu passwords are not the same.")
                }

                Button {
                    objectName: "tpmRun"
                    Layout.alignment: Qt.AlignHCenter
                    enabled: !TpmUtil.busy && pass.text.length > 0 && boot.text.length >= 8 && boot.text === bootAgain.text && TpmUtil.message.length === 0
                    text: TpmUtil.busy ? i18nc("@action:button", "Turning On") : i18nc("@action:button", "Turn On")
                    onClicked: {
                        TpmUtil.start(pass.text, boot.text);
                        pass.clear();
                        boot.clear();
                        bootAgain.clear();
                    }
                }

                BusyIndicator {
                    Layout.alignment: Qt.AlignHCenter
                    visible: TpmUtil.busy
                    running: visible
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: TpmUtil.error.length > 0
                    type: Kirigami.MessageType.Error
                    text: TpmUtil.error
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: TpmUtil.message.length > 0
                    type: Kirigami.MessageType.Positive
                    text: TpmUtil.message
                }
            }
        }
    }
}
