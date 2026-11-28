// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: win
    title: "Welcome to nisse"
    width: 620
    height: 500
    minimumWidth: 520
    minimumHeight: 440
    visible: showOnStart
    color: "#1b2330"

    TourView {
        anchors.fill: parent
        onFinished: win.close()
        onOpenClaudeSetupRequested: helper.openClaudeSetup()
    }
}
