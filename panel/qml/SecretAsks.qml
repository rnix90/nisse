// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Claude asks for a secret (N-706): a password box on the Approvals page. Save asks for the person's password (N-812a), then
// puts the value in the wallet (through `store`, never through the daemon) and only then answers stored; Decline answers
// declined. Claude never sees the value.
ColumnLayout {
    id: root
    property var client
    property var store
    property var asks: []
    property string errorText: ""

    visible: asks.length > 0
    spacing: 6

    function refresh() {
        var lines = client && client.pendingSecrets ? client.pendingSecrets() : []
        var out = []
        for (var i = 0; i < lines.length; ++i) {
            try {
                out.push(JSON.parse(lines[i]))
            } catch (e) {
                // a damaged entry is skipped
            }
        }
        asks = out
    }

    // Claude can name any secret, so saving over one that is already kept asks first (N-812c): the first press shows the
    // warning, the second ("Replace") stores. `confirming` holds the ids that have been warned.
    property var confirming: ({})

    function exists(name) {
        var text = client && client.secretLedger ? client.secretLedger() : ""
        try {
            var ledger = JSON.parse(text)
            return Array.isArray(ledger.nisse) && ledger.nisse.indexOf(name) >= 0
        } catch (e) {
            return false
        }
    }

    function save(ask, value) {
        errorText = ""
        if (!confirming[ask.id] && exists(ask.name)) {
            var warned = Object.assign({}, confirming)
            warned[ask.id] = true
            confirming = warned
            return
        }
        // the password box first (N-812a), so a cancelled box leaves nothing in the wallet (N-812d)
        var error = client.confirm ? client.confirm() : ""
        if (error !== "") {
            errorText = error
            return
        }
        error = store.store(ask.name, value)
        if (error !== "") {
            errorText = error
            return
        }
        error = client.answerSecret(ask.id, "stored")
        if (error !== "")
            errorText = error
        refresh()
    }

    function decline(ask) {
        errorText = ""
        var error = client.answerSecret(ask.id, "declined")
        if (error !== "")
            errorText = error
        refresh()
    }

    Component.onCompleted: refresh()

    Connections {
        target: root.client ? root.client : null
        ignoreUnknownSignals: true
        function onSecretRequested(id, name, why, session) { root.refresh() }
        function onReconnected() { root.refresh() }
    }

    Repeater {
        model: root.asks
        delegate: ColumnLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 4
            Label {
                objectName: "ask_" + modelData.id
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "Claude asks for the secret " + modelData.name + ". " + modelData.why
            }
            Label {
                objectName: "askReplace_" + modelData.id
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: "#c0392b"
                visible: root.confirming[modelData.id] === true
                text: "A secret called " + modelData.name + " is already saved. Replace it with this one?"
            }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    id: value
                    objectName: "askValue_" + modelData.id
                    Layout.fillWidth: true
                    placeholderText: "Secret"
                    echoMode: TextInput.Password
                }
                Button {
                    objectName: "askSave_" + modelData.id
                    text: root.confirming[modelData.id] === true ? "Replace" : "Save"
                    enabled: value.text !== ""
                    onClicked: root.save(modelData, value.text)
                }
                Button {
                    objectName: "askDecline_" + modelData.id
                    text: "Decline"
                    onClicked: root.decline(modelData)
                }
            }
        }
    }

    Label {
        objectName: "askError"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: "#c0392b"
        visible: text !== ""
        text: root.errorText
    }
}
