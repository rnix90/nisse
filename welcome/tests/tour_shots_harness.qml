// SPDX-License-Identifier: GPL-2.0-or-later
// Pictures of the welcome tour's six pages (N-515). tests/e2e/test_welcome_window.sh fills in the placeholders and runs it with qml offscreen.
import QtQuick
import QtQuick.Controls
import "@QMLDIR@"

ApplicationWindow {
    width: 1300
    height: 1560
    visible: true
    color: "#10161f"

    Rectangle {
        id: sheet
        anchors.fill: parent
        color: "#10161f"
        Grid {
            anchors.fill: parent
            anchors.margins: 10
            columns: 2
            spacing: 10
            Repeater {
                model: 6
                delegate: TourView {
                    width: 620
                    height: 500
                    index: modelData
                    stickerSource: "@STICKER@"
                }
            }
        }
    }

    Timer {
        interval: 1500
        running: true
        onTriggered: sheet.grabToImage(function (r) {
            r.saveToFile("@OUT@");
            Qt.quit();
        })
    }
}
