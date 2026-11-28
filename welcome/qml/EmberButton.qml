// SPDX-License-Identifier: GPL-2.0-or-later
// A button in the Ember palette (assets/palette/ember.json, dark set): the main action is an Ember fill with Ink text, the others a raised surface.
import QtQuick
import QtQuick.Controls

Button {
    id: control
    // true for the one action the person is most likely to want
    property bool primary: false
    implicitHeight: 36
    leftPadding: 16
    rightPadding: 16
    contentItem: Text {
        text: control.text
        font.pixelSize: 14
        font.bold: control.primary
        color: !control.enabled ? "#aab1bd" : (control.primary ? "#1b2330" : "#f6f2e9")
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 8
        color: !control.enabled ? "#2b3749" : control.primary ? (control.down ? "#bd573c" : control.hovered ? "#e37353" : "#e0623f") : (control.down ? "#222c3b" : control.hovered ? "#354156" : "#2b3749")
        border.width: control.visualFocus ? 2 : 0
        border.color: "#f6f2e9"
        opacity: control.enabled ? 1 : 0.6
    }
}
