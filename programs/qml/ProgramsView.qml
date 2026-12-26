// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The Installed Programs list (N-925h): a search field, every program with where it came from, Uninstall only where a program can go, and the reason under the others.
// The words and the state come from `store` (ProgramStore in the app, a stub in tests).
Rectangle {
    id: root
    property var store
    property string query: ""
    color: "#1b2330"

    function matches(p, q) {
        if (q === "") return true
        var needle = q.toLowerCase()
        return String(p.name).toLowerCase().indexOf(needle) >= 0 || String(p.package).toLowerCase().indexOf(needle) >= 0
    }
    readonly property var shown: {
        var out = []
        var all = root.store ? root.store.programs : []
        for (var i = 0; i < all.length; ++i)
            if (matches(all[i], root.query)) out.push(all[i])
        return out
    }
    function sourceText(p) {
        return p.source === "flatpak" ? "Flatpak" : (p.source === "rpm" ? "Package: " + p.package : "Not a package")
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        Label {
            text: "Installed Programs"
            font.pixelSize: 24
            font.bold: true
            color: "#f6f2e9"
        }

        TextField {
            objectName: "search"
            Layout.fillWidth: true
            placeholderText: "Search programs"
            text: root.query
            onTextChanged: root.query = text
        }

        Label {
            objectName: "loading"
            visible: root.store && root.store.loading
            text: "Reading the list of programs..."
            color: "#f6f2e9"
        }

        Label {
            objectName: "failed"
            visible: root.store && root.store.failed
            text: "The list of programs could not be read."
            color: "#f28463"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Label {
            objectName: "none"
            visible: root.store && !root.store.loading && !root.store.failed && root.shown.length === 0
            text: root.query === "" ? "No programs are installed." : "No program matches your search."
            color: "#f6f2e9"
        }

        ListView {
            id: list
            objectName: "list"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: root.shown
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                id: row
                required property var modelData
                width: ListView.view.width - 12
                implicitHeight: body.implicitHeight + 16
                radius: 8
                color: "#1f2937"

                RowLayout {
                    id: body
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 10
                    spacing: 10

                    ToolButton {
                        enabled: false
                        icon.name: row.modelData.icon
                        icon.width: 32
                        icon.height: 32
                        display: AbstractButton.IconOnly
                        Layout.preferredWidth: 44
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            objectName: "name-" + row.modelData.id
                            text: row.modelData.name
                            font.bold: true
                            color: "#f6f2e9"
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            objectName: "source-" + row.modelData.id
                            text: root.sourceText(row.modelData)
                            color: "#aab4c4"
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            objectName: "why-" + row.modelData.id
                            visible: !row.modelData.removable && row.modelData.why_not
                            text: row.modelData.why_not ? row.modelData.why_not : ""
                            color: "#aab4c4"
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        Label {
                            objectName: "error-" + row.modelData.id
                            visible: root.store && root.store.errorId === row.modelData.id && root.store.error !== ""
                            text: root.store ? root.store.error : ""
                            color: "#f28463"
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                    }

                    Button {
                        objectName: "uninstall-" + row.modelData.id
                        visible: row.modelData.removable === true
                        enabled: root.store && root.store.busy === ""
                        text: root.store && root.store.busy === row.modelData.id ? "Removing..." : "Uninstall"
                        onClicked: {
                            confirm.pendingId = row.modelData.id
                            confirm.pendingName = row.modelData.name
                            confirm.open()
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: confirm
        objectName: "confirm"
        property string pendingId: ""
        property string pendingName: ""
        title: "Remove Program"
        modal: true
        padding: 8 // in line with the title and the buttons; the style indents only those
        anchors.centerIn: parent
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: if (root.store) root.store.remove(pendingId)
        Label {
            objectName: "confirmText"
            text: "Remove " + confirm.pendingName + " from this computer?"
            wrapMode: Text.Wrap
        }
    }
}
