// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A section's name in Settings, and its explanation behind a help button beside it (N-518a, Bert 2026-12-06: on screen just a
// good name; the explanation shown on hover, and on click, tap or the keyboard).
RowLayout {
    id: root
    property string text
    property string help
    // the help button's objectName, for tests and the screen agent
    property string helpName

    spacing: 4

    Label {
        text: root.text
        font.bold: true
    }

    Kirigami.ContextualHelpButton {
        objectName: root.helpName
        visible: root.help !== ""
        toolTipText: root.help
    }

    Item {
        Layout.fillWidth: true
    }
}
