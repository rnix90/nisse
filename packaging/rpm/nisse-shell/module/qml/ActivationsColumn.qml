// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts

// The Activations column (N-940): the nisse panel, which the mode manager pins over this area (the panel reserves its width, so this column is exactly where it sits).
// This only says what belongs here when the panel is not out yet.
ColumnLayout {
    spacing: Theme.gap
    SectionHeading {
        Layout.fillWidth: true
        title: "Activations"
        changeable: false
    }
    EmptyState {
        Layout.fillWidth: true
        text: "The AI panel opens here. If it does not appear, press Meta+N."
    }
    Item { Layout.fillHeight: true }
}
