// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Words.js" as Words

// One request for the person's OK, answered where it stands (N-901r): what the AI wants, on what, whether it can be taken back, Allow and Don't Allow.
// Used in the chat it belongs to and on the Approvals page.
Rectangle {
    id: root
    property var client
    // the daemon's approval object, or null
    property var approval: null
    property real nowSecs: Math.floor(Date.now() / 1000)
    property bool details: false
    property string errorText: ""
    // A new request must not catch the second half of a double click meant for the last one.
    property int settleMs: 600
    property bool settled: true
    readonly property string approvalId: approval ? approval.id : ""
    readonly property var facts: approval && approval.detail ? approval.detail : ({})
    signal answered()

    visible: approval !== null
    implicitHeight: column.implicitHeight + 24
    radius: 8
    color: "#222c3b"

    onApprovalIdChanged: {
        details = false
        errorText = ""
        reasonField.text = ""
        settled = settleMs <= 0
        if (!settled)
            settle.restart()
    }

    function answer(allow) {
        if (approval === null || !settled)
            return
        var err = allow ? client.approve(approval.id) : client.deny(approval.id, reasonField.text)
        errorText = err
        answered()
    }

    function minutesLeft() {
        var left = approval ? Math.max(0, Math.ceil((approval.expires_at - nowSecs) / 60)) : 0
        return left === 1 ? "1 minute" : left + " minutes"
    }

    function more() {
        if (!approval)
            return ""
        var lines = ["Asked by: " + approval.asked_by, "Tool: " + approval.tool]
        if (approval.session)
            lines.push("Chat: " + approval.session)
        lines.push("In full: " + JSON.stringify(facts))
        return lines.join("\n")
    }

    Timer {
        id: settle
        interval: root.settleMs
        onTriggered: root.settled = true
    }

    Rectangle {
        width: 4
        height: parent.height
        radius: 2
        color: "#e0623f"
    }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        anchors.leftMargin: 16
        spacing: 6

        Label {
            objectName: "cardWants"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.bold: true
            color: "#f6f2e9"
            text: Words.wants(root.facts.category, root.approval)
        }
        Label {
            objectName: "cardSubject"
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            maximumLineCount: root.details ? 12 : 3
            elide: Text.ElideRight
            color: "#f6f2e9"
            text: root.approval ? Words.subject(root.approval) : ""
        }
        Label {
            objectName: "cardWhy"
            Layout.fillWidth: true
            visible: text !== ""
            wrapMode: Text.Wrap
            color: "#aab1bd"
            text: [Words.sentence(root.facts.reason || root.facts.description), Words.takenBack(root.facts.category)].filter(function (t) { return t !== "" }).join(" ")
        }
        Label {
            objectName: "cardMore"
            Layout.fillWidth: true
            visible: root.details
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 14
            elide: Text.ElideRight
            color: "#aab1bd"
            text: root.more()
        }
        TextField {
            id: reasonField
            objectName: "reason"
            Layout.fillWidth: true
            visible: root.details
            placeholderText: "What to tell the AI if you do not allow it."
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Button {
                objectName: "approve"
                text: "Allow"
                highlighted: true
                enabled: root.settled
                onClicked: root.answer(true)
            }
            Button {
                objectName: "deny"
                text: "Don't Allow"
                enabled: root.settled
                onClicked: root.answer(false)
            }
            Item { Layout.fillWidth: true }
            Button {
                objectName: "cardDetails"
                flat: true
                checkable: true
                checked: root.details
                text: "Details"
                onToggled: root.details = checked
            }
        }
        Label {
            objectName: "cardWait"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: "#aab1bd"
            text: "nisse waits " + root.minutesLeft() + " for your answer. After that it counts as no."
        }
        Label {
            objectName: "cardError"
            Layout.fillWidth: true
            visible: root.errorText !== ""
            wrapMode: Text.Wrap
            color: "#ff7a88"
            text: root.errorText
        }
    }
}
