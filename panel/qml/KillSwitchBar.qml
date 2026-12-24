// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The kill switch (N-215): one red button that stops all AI activity, and a banner while it is on. The state lives in the
// daemon (any paired device can use it); this only shows it and sends the click as the desktop.
ColumnLayout {
    id: root
    property var client
    property string errorText: ""

    readonly property var status: parseStatus(client ? client.killSwitchJson : "")
    readonly property bool engaged: status.engaged === true

    spacing: 0

    function parseStatus(text) {
        if (!text)
            return {}
        try {
            var v = JSON.parse(text)
            return (v && typeof v === "object") ? v : {}
        } catch (e) {
            return {}
        }
    }

    function bannerText(s) {
        var by = s.by ? s.by : "someone"
        var why = s.reason ? " (" + s.reason + ")" : ""
        return "AI activity is paused: stopped by " + by + why + ". Nothing was rolled back. Resume when you are ready."
    }

    function stop() {
        errorText = client.engageKillSwitch("")
    }

    function resume() {
        errorText = client.releaseKillSwitch()
    }

    // One row on every page (N-901r): which AI and how free it is, that it is using the screen, and the button, always in the
    // same corner.
    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 8
        Layout.leftMargin: 12
        visible: !root.engaged
        spacing: 8
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            StatusBar {
                Layout.fillWidth: true
                client: root.client
            }
            Label {
                objectName: "screenUse"
                text: "AI Is Using the Screen"
                color: "#f28463"
                visible: root.client ? root.client.screenInUse === true : false
            }
        }
        Button {
            id: stopButton
            objectName: "killButton"
            text: "Stop All AI"
            visible: !root.engaged
            // drawn here: the desktop's button style takes no color from the panel, so the button that was meant to stand out
            // was as gray as any other (N-901r)
            leftPadding: 12
            rightPadding: 12
            topPadding: 6
            bottomPadding: 6
            contentItem: Label {
                text: stopButton.text
                color: stopButton.down || stopButton.hovered ? "#1b2330" : "#f28463"
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: 6
                color: stopButton.down ? "#bd573c" : (stopButton.hovered ? "#e37353" : "transparent")
                border.color: stopButton.visualFocus ? "#f6f2e9" : "#e0623f"
                border.width: stopButton.visualFocus ? 2 : 1
            }
            onClicked: root.stop()
        }
    }

    Rectangle {
        objectName: "killBanner"
        Layout.fillWidth: true
        visible: root.engaged
        implicitHeight: bannerRow.implicitHeight + 16
        color: "#8c2f1b"

        RowLayout {
            id: bannerRow
            anchors.fill: parent
            anchors.margins: 8
            Label {
                objectName: "killText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: "#f6f2e9"
                text: root.bannerText(root.status)
            }
            Button {
                objectName: "killResume"
                text: "Resume"
                onClicked: root.resume()
            }
        }
    }

    Label {
        objectName: "killError"
        Layout.fillWidth: true
        Layout.margins: 4
        visible: root.errorText !== ""
        wrapMode: Text.Wrap
        color: "#e0623f"
        text: root.errorText
    }
}
