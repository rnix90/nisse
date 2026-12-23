// SPDX-License-Identifier: GPL-2.0-or-later
// The AI Native switch (N-940): one icon in the panel that turns the AI Native desktop on or off. It only writes the person's preference (nisse-shell-mode set);
// the mode manager switches the desktop within a few seconds, and keeps it traditional on a screen that is too narrow for three columns.
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasma5support as P5Support
import org.kde.kirigami as Kirigami

PlasmoidItem {
    id: root

    property bool aiOn: false
    property string shellNow: "traditional"
    property bool narrow: false

    function parse(text) {
        var map = {}
        text.split("\n").forEach(function (line) {
            var i = line.indexOf(" ")
            if (i > 0)
                map[line.substring(0, i)] = line.substring(i + 1).trim()
        })
        aiOn = map["ai-native"] === "on"
        shellNow = map["shell"] || "traditional"
        narrow = aiOn && shellNow !== "ai-native"
    }

    P5Support.DataSource {
        id: runner
        engine: "executable"
        connectedSources: []
        onNewData: (source, data) => {
            disconnectSource(source)
            if (source.indexOf("status") >= 0)
                root.parse(data["stdout"] || "")
            else
                poll.restart()
        }
    }
    Timer {
        id: poll
        interval: 2500
        repeat: true
        running: true
        triggeredOnStart: true
        onTriggered: runner.connectSource("nisse-shell-mode status")
    }

    Plasmoid.icon: aiOn ? "view-split-left-right" : "view-restore"
    toolTipMainText: "AI Native Desktop"
    toolTipSubText: narrow ? "On, but this screen is too narrow for three columns." : (aiOn ? "On. Click to switch to the traditional desktop." : "Off. Click to switch to the AI Native desktop.")
    Plasmoid.status: PlasmaCore.Types.ActiveStatus
    preferredRepresentation: compactRepresentation

    compactRepresentation: MouseArea {
        Accessible.role: Accessible.Button
        Accessible.name: root.toolTipMainText
        Accessible.description: root.toolTipSubText
        hoverEnabled: true
        onClicked: {
            runner.connectSource("nisse-shell-mode set " + (root.aiOn ? "traditional" : "ai"))
        }
        Kirigami.Icon {
            anchors.fill: parent
            source: Plasmoid.icon
            active: parent.containsMouse
            opacity: root.narrow ? 0.5 : 1
        }
    }
}
