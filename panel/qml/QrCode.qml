// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// A QR code from its rows of 0 and 1 (the daemon makes them, N-940d), dark on light with the quiet border a camera needs, whatever the theme.
Rectangle {
    id: root
    property var rows: []
    readonly property int cells: rows.length + 8
    // whole pixels for each cell, or a camera sees gray edges
    readonly property int cell: 5

    color: "#ffffff"
    implicitWidth: cells * cell
    implicitHeight: cells * cell
    Accessible.role: Accessible.Graphic
    Accessible.name: "Pairing QR Code"

    onRowsChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            ctx.fillStyle = "#000000"
            for (var y = 0; y < root.rows.length; ++y)
                for (var x = 0; x < root.rows[y].length; ++x)
                    if (root.rows[y].charAt(x) === "1")
                        ctx.fillRect((x + 4) * root.cell, (y + 4) * root.cell, root.cell, root.cell)
        }
    }
}
