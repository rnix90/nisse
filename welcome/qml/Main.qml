// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: win
    title: "Claude Code Setup"
    width: 560
    height: 480
    minimumWidth: 480
    minimumHeight: 420
    visible: showOnStart
    color: "#1b2330"

    ClaudeSetupView {
        anchors.fill: parent
        setup: claudeSetup
        live: liveSession
        onCloseRequested: win.close()
        onOpenLinkRequested: url => Qt.openUrlExternally(url)
        onCopyLinkRequested: url => helper.copy(url)
    }
}
