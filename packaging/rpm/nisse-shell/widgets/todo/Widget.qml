// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts
import Nisse.Shell

// To-Do (N-940): what the person moved here from New Messages. Done takes an item off the list; View opens the app it came from.
ColumnLayout {
    id: root
    property var apps
    property InboxModel inbox: InboxModel { states: ["todo"] }

    spacing: Theme.gap / 2

    SectionHeading {
        Layout.fillWidth: true
        title: "To-Do"
        changeable: false
        pixelSize: 15
    }
    EmptyState {
        Layout.fillWidth: true
        visible: root.inbox.count === 0
        text: "Nothing to do. Use To-Do on a message to keep it here."
    }
    Repeater {
        model: root.inbox
        delegate: ColumnLayout {
            id: row
            required property int index
            required property string sender
            required property string summary
            required property string source
            Layout.fillWidth: true
            spacing: 2
            Text {
                text: row.sender + "  " + row.source
                color: Theme.muted
                font.pixelSize: Theme.smallSize
            }
            Text {
                Layout.fillWidth: true
                text: row.summary
                color: Theme.text
                font.pixelSize: Theme.bodySize
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Flow {
                Layout.fillWidth: true
                spacing: 0
                NisseButton { text: "Done"; primary: true; onClicked: root.inbox.archive(row.index) }
                NisseButton { text: "View"; onClicked: if (root.apps) root.apps.launchByName(row.source) }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.divider
            }
        }
    }
}
