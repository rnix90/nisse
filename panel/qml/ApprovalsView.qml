// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Words.js" as Words

// The approvals queue (N-205): what is waiting for a person, the detail of one, approve and deny, and a short history.
// All state lives in the daemon; this view lists it and sends the decision as the "desktop" device.
Item {
    id: root
    property var client
    // Saves a secret Claude asked for in the wallet (N-706).
    property var secretStore
    // The clock in unix seconds; a property so tests can set it. Updated while the view is open.
    property real nowSecs: Math.floor(Date.now() / 1000)

    property var pendingItems: []
    property var historyItems: []
    property var historyIds: []
    property int pendingTotal: 0
    property string selectedId: ""
    property var selected: null
    property string errorText: ""

    readonly property int historyLimit: 20

    function reset() {
        selectedId = ""
        selected = null
        pendingItems = []
        historyItems = []
        historyIds = []
        pendingTotal = 0
        errorText = ""
    }

    function parseAll() {
        var lines = client ? client.approvals("") : []
        var out = []
        for (var i = 0; i < lines.length; ++i) {
            try {
                out.push(JSON.parse(lines[i]))
            } catch (e) {
                // a damaged entry is skipped
            }
        }
        return out
    }

    function refresh() {
        errorText = ""
        var all = parseAll()
        var pend = []
        var hist = []
        var found = null
        for (var i = 0; i < all.length; ++i) {
            var a = all[i]
            if (a.state === "pending")
                pend.push(a)
            else
                hist.push(a)
            if (a.id === selectedId)
                found = a
        }
        hist.sort(function (x, y) { return (y.decided_at || y.asked_at || 0) - (x.decided_at || x.asked_at || 0) })
        hist = hist.slice(0, historyLimit)
        // the same requests again: their cards stay, or a click that is just being made is lost
        if (JSON.stringify(pend) !== JSON.stringify(pendingItems))
            pendingItems = pend
        historyItems = hist
        var ids = []
        for (var j = 0; j < hist.length; ++j)
            ids.push(hist[j].id)
        historyIds = ids
        pendingTotal = pend.length
        if (found === null)
            selectedId = ""
        selected = found
    }

    function select(id) {
        selectedId = id
        errorText = ""
        refresh()
    }

    // "expires in 12 min", for the time left at `now`.
    function expiresIn(now, expiresAt) {
        var left = Math.floor(expiresAt - now)
        if (left <= 0)
            return "expired"
        if (left < 60)
            return "expires in " + left + " s"
        var minutes = Math.floor(left / 60)
        if (minutes < 60)
            return "expires in " + minutes + " min"
        var h = Math.floor(minutes / 60)
        var m = minutes % 60
        return "expires in " + h + " h" + (m > 0 ? " " + m + " min" : "")
    }

    function describe(a) {
        if (!a)
            return ""
        var lines = []
        lines.push("Asked by: " + a.asked_by)
        lines.push("Tool: " + a.tool)
        if (a.session)
            lines.push("Chat: " + a.session)
        var d = a.detail || {}
        if (d.category)
            lines.push("Category: " + d.category)
        if (d.reason)
            lines.push("Why: " + d.reason)
        if (d.command) {
            lines.push("Command: " + d.command)
        } else if (Object.keys(d).length > 0) {
            var text = JSON.stringify(d)
            lines.push("Details: " + (text.length > 600 ? text.substring(0, 597) + "..." : text))
        }
        if (a.state === "pending")
            lines.push("Waiting: " + expiresIn(nowSecs, a.expires_at))
        else if (a.state === "approved")
            lines.push("Allowed by " + (a.decided_by || "someone"))
        else if (a.state === "denied")
            lines.push("Not allowed by " + (a.decided_by || "someone") + (a.reason ? ": " + a.reason : ""))
        else
            lines.push("Nobody answered in time, so it was not allowed.")
        return lines.join("\n")
    }

    Component.onCompleted: refresh()

    Connections {
        target: root.client
        function onApprovalChanged() { root.refresh() }
        function onReconnected() { root.refresh() }
    }

    Timer {
        interval: 15000
        running: root.visible
        repeat: true
        onTriggered: root.nowSecs = Math.floor(Date.now() / 1000)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8

        Label {
            text: "Waiting for You"
            font.bold: true
        }

        // Claude asks for a secret (N-706): a password box, answered here
        SecretAsks {
            objectName: "secretAsks"
            Layout.fillWidth: true
            client: root.client
            store: root.secretStore
        }

        Label {
            objectName: "empty"
            visible: root.pendingTotal === 0
            text: "Nothing waiting for you."
            opacity: 0.7
        }

        ListView {
            objectName: "pendingList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, root.height * 0.7)
            clip: true
            visible: root.pendingTotal > 0
            model: root.pendingItems
            spacing: 8
            delegate: AnswerCard {
                required property var modelData
                objectName: "card-" + modelData.id
                width: ListView.view.width
                client: root.client
                approval: modelData
                nowSecs: root.nowSecs
                settleMs: 0 // each request keeps its own place here
                onAnswered: {
                    var said = errorText
                    var view = root // the card is gone once the list is read again
                    view.refresh()
                    view.errorText = said
                }
            }
        }

        Frame {
            Layout.fillWidth: true
            visible: root.selected !== null
            ColumnLayout {
                anchors.fill: parent
                spacing: 6
                Label {
                    objectName: "detail"
                    Layout.fillWidth: true
                    visible: root.selected !== null
                    wrapMode: Text.Wrap
                    text: root.describe(root.selected)
                }
            }
        }

        Label {
            objectName: "error"
            Layout.fillWidth: true
            visible: root.errorText !== ""
            wrapMode: Text.Wrap
            color: "#e0623f"
            text: root.errorText
        }

        Label {
            text: "Recent"
            font.bold: true
            visible: root.historyItems.length > 0
        }

        ListView {
            objectName: "historyList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.historyItems
            delegate: ItemDelegate {
                required property var modelData
                width: ListView.view.width
                highlighted: modelData.id === root.selectedId
                text: Words.recordKind("approval-" + modelData.state) + ": " + modelData.summary
                onClicked: root.select(modelData.id)
            }
        }
    }
}
