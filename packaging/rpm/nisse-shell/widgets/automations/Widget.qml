// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts
import Nisse.Shell

// Automations (N-940): the quiet jobs the AI runs on a schedule, and how the last run of each went. Stopping one is in the panel's Settings.
ColumnLayout {
    id: root
    property var apps
    property JobsModel jobs: JobsModel {}

    spacing: Theme.gap / 2

    SectionHeading {
        Layout.fillWidth: true
        title: "Automations"
        changeable: false
        pixelSize: 15
    }
    EmptyState {
        Layout.fillWidth: true
        visible: root.jobs.count === 0
        text: "No automations yet. Ask the AI to set one up, such as a weekly cleanup."
    }
    Repeater {
        model: root.jobs
        delegate: ColumnLayout {
            id: row
            required property string name
            required property string purpose
            required property string schedule
            required property string status
            required property bool failed
            Layout.fillWidth: true
            spacing: 2
            Text {
                text: row.name
                color: Theme.text
                font.pixelSize: Theme.bodySize
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                text: row.purpose
                color: Theme.text
                font.pixelSize: Theme.bodySize
                wrapMode: Text.WordWrap
            }
            Text {
                text: row.schedule + "  " + row.status
                color: row.failed ? Theme.alertText : Theme.muted
                font.pixelSize: Theme.smallSize
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.divider
            }
        }
    }
}
