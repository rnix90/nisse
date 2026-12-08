// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

// The help button beside a name in Settings (N-518a): the explanation on hover, and on click, tap or the keyboard, so it works on a
// touch screen and for the screen agent; read by a screen reader. nisse's own (N-518b): Kirigami's ContextualHelpButton asks for
// help-contextual-symbolic and leaves the icon size to the style, and in the panel under Plasma's style most of them drew no icon at
// all, a faint dot; this one names the plain icon and sets its size outright.
ToolButton {
    id: root
    // for tests and the screen agent: this is nisse's button, not Kirigami's
    readonly property bool isNisseHelpButton: true
    property string toolTipText

    display: AbstractButton.IconOnly
    icon.name: "help-contextual"
    icon.width: 16
    icon.height: 16
    implicitWidth: 16 + leftPadding + rightPadding
    implicitHeight: 16 + topPadding + bottomPadding
    padding: 3
    checkable: true
    text: qsTr("Help")
    Accessible.name: qsTr("Help")
    Accessible.description: root.toolTipText

    ToolTip.text: root.toolTipText
    ToolTip.visible: root.toolTipText !== "" && (root.hovered || root.checked || root.visualFocus)
    ToolTip.delay: root.checked ? 0 : 300
}
