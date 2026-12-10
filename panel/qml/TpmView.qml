// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Unlock with This Computer's Chip (N-518d; Bert, 2026-12-09: a setup page of its own and this Settings section). Shown only
// when the disk is encrypted with LUKS2 and the computer has a TPM 2.0 chip. Off: the disk passphrase and Turn On; on: Turn Off.
// The passphrase goes to the root helper on its standard input (through pkexec, which asks for an administrator's password)
// and is never kept.
ColumnLayout {
    id: root
    // shown behind the help button beside the heading in Settings
    readonly property string explanation: "This computer's security chip opens the encrypted disk at start, so you type the "
        + "disk passphrase only when something changes, such as a firmware update. The passphrase keeps working. Turning it on also "
        + "locks the boot menu: changing how the computer starts then asks for the boot menu password."
    property var tpm
    // the section shows only where the chip can unlock the disk, or already does
    readonly property bool offered: tpm ? (tpm.available || tpm.on) : false
    property bool busy: tpm ? tpm.busy : false
    property string errorText: ""
    property string noteText: ""

    spacing: 6

    function turnOn() {
        errorText = ""
        noteText = ""
        var refused = tpm.turnOn(pass.text, boot.text, bootAgain.text)
        pass.clear()
        boot.clear()
        bootAgain.clear()
        if (refused !== "")
            errorText = refused
    }

    Connections {
        target: root.tpm ? root.tpm : null
        ignoreUnknownSignals: true
        function onFinished(ok, message) {
            if (ok)
                root.noteText = message
            else
                root.errorText = message
        }
    }

    Label {
        objectName: "tpmState"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: root.tpm && root.tpm.on ? "On: the chip opens the disk at start." : "Off: the disk asks for its passphrase at start."
    }

    TextField {
        id: pass
        objectName: "tpmPass"
        Layout.fillWidth: true
        visible: !(root.tpm && root.tpm.on)
        enabled: !root.busy
        echoMode: TextInput.Password
        placeholderText: "Disk Passphrase"
    }

    // the boot menu password locks GRUB's editor: without it the chip would open the disk for anyone who can edit the boot line
    TextField {
        id: boot
        objectName: "tpmBoot"
        Layout.fillWidth: true
        visible: !(root.tpm && root.tpm.on)
        enabled: !root.busy
        echoMode: TextInput.Password
        placeholderText: "Boot Menu Password"
    }

    TextField {
        id: bootAgain
        objectName: "tpmBootAgain"
        Layout.fillWidth: true
        visible: !(root.tpm && root.tpm.on)
        enabled: !root.busy
        echoMode: TextInput.Password
        placeholderText: "Boot Menu Password Again"
    }

    RowLayout {
        Button {
            objectName: "tpmOn"
            visible: !(root.tpm && root.tpm.on)
            enabled: !root.busy && pass.text.length > 0 && boot.text.length >= 8 && boot.text === bootAgain.text
            text: root.busy ? "Turning On" : "Turn On"
            onClicked: root.turnOn()
        }
        Button {
            objectName: "tpmOff"
            visible: root.tpm ? root.tpm.on : false
            enabled: !root.busy
            text: "Turn Off"
            onClicked: {
                root.errorText = ""
                root.noteText = ""
                root.tpm.turnOff()
            }
        }
        BusyIndicator {
            visible: root.busy
            running: visible
            implicitWidth: 24
            implicitHeight: 24
        }
    }

    Label {
        objectName: "tpmError"
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
        color: "#c0392b"
        text: root.errorText
    }

    Label {
        objectName: "tpmNote"
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
        text: root.noteText
    }
}
