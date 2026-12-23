// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// What a list says when it has nothing: what it is for and what will make it fill, never a mood.
Text {
    width: parent ? parent.width : implicitWidth
    wrapMode: Text.WordWrap
    color: Theme.muted
    font.pixelSize: Theme.bodySize
    lineHeight: 1.25
}
