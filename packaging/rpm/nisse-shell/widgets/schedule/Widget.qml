// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts
import Nisse.Shell

// Schedule (N-940): events found in the apps the person watches, and ones they add. Nothing feeds it yet (the data side is its own follow-up in the ledger), so it says so
// and is off until it has something to show.
ColumnLayout {
    id: root
    property var apps
    spacing: Theme.gap / 2

    SectionHeading {
        Layout.fillWidth: true
        title: "Schedule"
        changeable: false
        pixelSize: 15
    }
    EmptyState {
        Layout.fillWidth: true
        text: "No events yet. Events the AI finds in the apps you watch will appear here."
    }
}
