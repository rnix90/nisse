// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC

// A flat text button of the shell: muted until hovered or focused; `primary` is the one Ember-filled action of a row.
QQC.AbstractButton {
    id: control
    property bool primary: false
    implicitHeight: Theme.target
    implicitWidth: label.implicitWidth + 2 * Theme.gap
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.Button
    Accessible.name: text

    contentItem: Text {
        id: label
        text: control.text
        color: control.primary ? Theme.textOnAccent : (control.hovered || control.visualFocus ? Theme.text : Theme.muted)
        font.pixelSize: Theme.bodySize
        font.weight: control.primary ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 6
        color: control.primary ? (control.down ? Theme.accentPressed : control.hovered ? Theme.accentHover : Theme.accent) : (control.hovered ? Theme.surface2 : "transparent")
        border.width: control.visualFocus ? 2 : 0
        border.color: Theme.outline
    }
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
}
