// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Passwords the AI may type by name (N-621). Values go in and never come back out; the AI could still read one it
// types, and the person is told so before saving.
ColumnLayout {
    id: root
    property var store

    spacing: 4

    function refresh() {
        if (store)
            store.refresh()
    }

    Component.onCompleted: refresh()
    // The list may have changed from the command line since it was last shown.
    onVisibleChanged: if (visible) refresh()

    Connections {
        target: root.store ? root.store : null
        function onSaved() {
            name.clear()
            value.clear()
        }
    }

    Repeater {
        model: root.store ? root.store.names : []
        RowLayout {
            required property string modelData
            Layout.fillWidth: true
            Label {
                objectName: "name_" + modelData
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: modelData
            }
            Button {
                objectName: "remove_" + modelData
                text: "Remove"
                onClicked: root.store.remove(modelData)
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: name
            objectName: "passwordName"
            Layout.fillWidth: true
            placeholderText: "Name"
        }
        TextField {
            id: value
            objectName: "passwordValue"
            Layout.fillWidth: true
            placeholderText: "Password"
            echoMode: TextInput.Password
        }
        Button {
            objectName: "passwordSave"
            text: "Save"
            enabled: name.text !== "" && value.text !== ""
            onClicked: root.store.save(name.text, value.text)
        }
    }

    Label {
        objectName: "passwordWarning"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        opacity: 0.8
        text: "The AI could read it and approve administrator actions."
    }

    Label {
        objectName: "passwordError"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        visible: text !== ""
        text: root.store ? root.store.error : ""
    }
}
