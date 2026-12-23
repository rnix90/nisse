// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: win
    title: "Welcome to nisse"
    width: 620
    height: Math.max(500, view.implicitHeight)
    minimumWidth: 520
    minimumHeight: Math.max(440, view.implicitHeight)
    visible: showOnStart
    color: "#1b2330"

    TourView {
        id: view
        anchors.fill: parent
        onFinished: win.close()
        onOpenClaudeSetupRequested: helper.openClaudeSetup()
    }
}
