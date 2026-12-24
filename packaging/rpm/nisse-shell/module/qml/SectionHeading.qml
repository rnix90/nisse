// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A column or widget heading, with the small "Change This" icon at its right end (N-940): it opens a box where the person says what to change about this section.
RowLayout {
    id: root
    property string title
    property bool changeable: true
    property int pixelSize: Theme.headingSize
    signal changeRequested

    spacing: Theme.gap
    // the same height with and without the button, so the columns' headings stand on one line (N-901r)
    Layout.minimumHeight: Theme.target
    Text {
        Layout.fillWidth: true
        text: root.title
        color: Theme.text
        font.pixelSize: root.pixelSize
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        Accessible.role: Accessible.Heading
        Accessible.name: root.title
    }
    QQC.AbstractButton {
        id: change
        visible: root.changeable
        Layout.preferredWidth: Theme.target
        Layout.preferredHeight: Theme.target
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.Button
        Accessible.name: "Change This: " + root.title
        QQC.ToolTip.text: "Change This"
        QQC.ToolTip.visible: hovered
        QQC.ToolTip.delay: 500
        contentItem: Kirigami.Icon {
            source: "document-edit-symbolic"
            color: change.hovered || change.visualFocus ? Theme.accentText : Theme.muted
            implicitWidth: 18
            implicitHeight: 18
        }
        background: Rectangle {
            radius: 6
            color: "transparent"
            border.width: change.visualFocus ? 2 : 0
            border.color: Theme.outline
        }
        onClicked: root.changeRequested()
        Keys.onReturnPressed: clicked()
    }
}
