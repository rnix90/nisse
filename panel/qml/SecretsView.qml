// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Every secret this computer keeps, by area, without a value (N-706; Bert, 2026-12-09: one ledger of every secret). nisse's own
// can be added (the value goes straight to the wallet through `store`) and removed (through the daemon, audited); the rest is
// listed where it lives. The ledger comes from the daemon (ListSecrets).
ColumnLayout {
    id: root
    // shown behind the help button beside "Passwords and Keys" in Settings
    readonly property string explanation: "Every password, key and login this computer keeps, without the values. Claude can use "
        + "the ones under For Claude by name, without seeing them. The rest belong to other programs. Export takes them all."
    property var client
    property var store
    property var ledger: ({})
    property string errorText: ""

    spacing: 4

    readonly property var areaNames: ({ wallet: "the wallet", wifi: "the Wi-Fi networks", gpg: "the GPG keys",
                                        browser: "the browser logins" })

    function list(v) { return Array.isArray(v) ? v : [] }

    function refresh() {
        var text = client && client.secretLedger ? client.secretLedger() : ""
        var parsed = null
        try {
            parsed = JSON.parse(text)
        } catch (e) {
            parsed = null
        }
        if (parsed === null || typeof parsed !== "object") {
            ledger = ({})
            errorText = "Could not read the secrets from the nisse daemon."
            return
        }
        if (parsed.error) {
            ledger = ({})
            errorText = parsed.error
            return
        }
        ledger = parsed
        var errors = parsed.errors || {}
        var said = []
        for (var area in errors)
            said.push("Could not read " + (areaNames[area] || area) + ": " + errors[area])
        errorText = said.join(" ")
    }

    function remove(name) {
        var error = client.removeSecret(name)
        refresh()
        if (error !== "")
            errorText = "Could not remove " + name + ": " + error
    }

    function save() {
        var error = store.store(nameField.text, valueField.text)
        if (error !== "") {
            errorText = error
            return
        }
        nameField.clear()
        valueField.clear()
        refresh()
    }

    function kept(where) {
        if (where === "wallet")
            return "in your wallet"
        if (where === "computer")
            return "on this computer"
        if (where === "not saved")
            return "asked each time"
        return "kept elsewhere"
    }

    Component.onCompleted: refresh()
    onVisibleChanged: if (visible) refresh()

    Connections {
        target: root.client ? root.client : null
        ignoreUnknownSignals: true
        function onReconnected() { root.refresh() }
    }

    Label {
        objectName: "errorNote"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: "#c0392b"
        visible: text !== ""
        text: root.errorText
    }

    // ---- nisse's own: what Claude may use by name
    Label { text: "For Claude"; font.bold: true }
    Repeater {
        model: root.list(root.ledger.nisse)
        RowLayout {
            required property string modelData
            Layout.fillWidth: true
            Label {
                objectName: "own_" + modelData
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: modelData
            }
            Button {
                objectName: "remove_" + modelData
                text: "Remove"
                onClicked: root.remove(modelData)
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: nameField
            objectName: "secretName"
            Layout.fillWidth: true
            placeholderText: "Name"
        }
        TextField {
            id: valueField
            objectName: "secretValue"
            Layout.fillWidth: true
            placeholderText: "Secret"
            echoMode: TextInput.Password
        }
        Button {
            objectName: "secretSave"
            text: "Save"
            enabled: nameField.text !== "" && valueField.text !== ""
            onClicked: root.save()
        }
    }
    Label {
        objectName: "secretWarning"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        opacity: 0.8
        text: "Claude could read one it types on the screen."
    }
    // N-812d (Bert, 2026-12-10: allowed, said plainly): a saved login password lets Claude get past the password box of N-812a
    Label {
        objectName: "loginWarning"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        opacity: 0.8
        text: "Your login password saved here lets Claude unlock the screen, and also answer the password boxes that guard your "
            + "approvals and settings."
    }

    // ---- the rest, where it lives
    Label { text: "Wallet"; font.bold: true; visible: walletList.count > 0 }
    Repeater {
        id: walletList
        model: root.list(root.ledger.wallet)
        Label {
            required property var modelData
            required property int index
            objectName: "wallet_" + index
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: modelData.application ? modelData.label + " (" + modelData.application + ")" : modelData.label
        }
    }
    Label { text: "Wi-Fi"; font.bold: true; visible: wifiList.count > 0 }
    Repeater {
        id: wifiList
        model: root.list(root.ledger.wifi)
        Label {
            required property var modelData
            objectName: "wifi_" + modelData.name
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: modelData.name + " (" + root.kept(modelData.kept) + ")"
        }
    }
    Label {
        text: "Keys"
        font.bold: true
        visible: sshList.count + gpgList.count > 0
    }
    Repeater {
        id: sshList
        model: root.ledger.keys ? root.list(root.ledger.keys.ssh) : []
        Label {
            required property string modelData
            objectName: "ssh_" + modelData
            text: modelData
        }
    }
    Repeater {
        id: gpgList
        model: root.ledger.keys ? root.list(root.ledger.keys.gpg) : []
        Label {
            required property string modelData
            required property int index
            objectName: "gpg_" + index
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: modelData
        }
    }
    Label {
        objectName: "browserCount"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        visible: root.ledger.browser !== undefined && root.ledger.browser.chromium_logins > 0
        text: root.ledger.browser ? "Chromium keeps " + root.ledger.browser.chromium_logins + " saved logins." : ""
    }
}
