// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: win
    // which provider the window is for: empty while the picker is up (the live session, or a person who wants another AI)
    property string pick: pickerMode ? "" : providerSetup.provider
    property string problem: ""
    title: pick === "claude" ? "Claude Code Setup" : "Set Up Your AI"
    width: 560
    height: 480
    minimumWidth: 480
    minimumHeight: 420
    visible: showOnStart
    color: "#1b2330"

    // the provider picked at setup decides which window this is (N-921g): Claude's own, or the one for every other pick
    Loader {
        anchors.fill: parent
        sourceComponent: win.pick === "" ? pickerView : (win.pick === "claude" ? claudeView : providerView)
    }
    Component {
        id: pickerView
        ProviderPickerView {
            problem: win.problem
            onPicked: name => {
                win.problem = providerSetup.choose(name);
                if (win.problem === "") {
                    win.pick = name;
                    if (name === "claude")
                        claudeSetup.refresh();
                }
            }
        }
    }
    Component {
        id: claudeView
        ClaudeSetupView {
            setup: claudeSetup
            live: liveSession
            onCloseRequested: win.close()
            onOpenLinkRequested: url => Qt.openUrlExternally(url)
            onCopyLinkRequested: url => helper.copy(url)
        }
    }
    Component {
        id: providerView
        ProviderSetupView {
            setup: providerSetup
            onCloseRequested: win.close()
        }
    }
}
