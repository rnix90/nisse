// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Words.js" as Words

// The top line: which AI answers, how free it is, and how much of the account's limits is used (N-214), in one sentence
// (N-901r). In Settings it is the whole account of the usage.
Item {
    id: root
    property var client
    // The clock in unix seconds; a property so tests can set it.
    property real nowSecs: Math.floor(Date.now() / 1000)

    // the words of the usage in full, in Settings
    property bool full: false

    implicitHeight: full ? fullText.implicitHeight : line.implicitHeight

    // ---- usage, from the daemon's JSON (docs/panel-notes.md)
    readonly property var usageData: parseUsage(client ? client.usageJson : "")
    readonly property string usageSummary: summary(usageData)
    readonly property string usageLevel: levelOf(usageData)
    readonly property string usageDetail: detail(usageData, nowSecs)

    function parseUsage(text) {
        if (!text)
            return null
        try {
            var v = JSON.parse(text)
            return (v && typeof v === "object" && !Array.isArray(v) && v.max) ? v : null
        } catch (e) {
            return null
        }
    }

    function percent(w) {
        return Math.round(w.utilization * 100)
    }

    // The fuller of the two windows, in words; nothing where nothing is known.
    function summary(u) {
        if (!u)
            return ""
        var five = u.max.five_hour && !u.max.five_hour.expired ? u.max.five_hour : null
        var seven = u.max.seven_day && !u.max.seven_day.expired ? u.max.seven_day : null
        if (!five && !seven)
            return ""
        if (seven && (!five || seven.utilization > five.utilization))
            return percent(seven) + "% of the week used"
        return percent(five) + "% of 5 hours used"
    }

    // "Claude acts by itself"
    function who(label, authority) {
        var name = Words.aiLabel(label)
        if (name === "")
            return "Not connected."
        var free = Words.freedom(authority)
        return free === "" ? name : name + " " + free
    }

    function levelOf(u) {
        if (!u)
            return "ok"
        var worst = 0
        var ws = [u.max.five_hour, u.max.seven_day]
        for (var i = 0; i < ws.length; ++i)
            if (ws[i] && !ws[i].expired)
                worst = Math.max(worst, ws[i].utilization)
        return worst >= 0.95 ? "high" : (worst >= 0.8 ? "warn" : "ok")
    }

    function inWords(seconds) {
        if (seconds >= 86400) {
            var days = Math.floor(seconds / 86400)
            return days + (days === 1 ? " day" : " days")
        }
        if (seconds >= 3600) {
            var h = Math.floor(seconds / 3600)
            var m = Math.floor((seconds % 3600) / 60)
            return h + " h" + (m > 0 ? " " + m + " min" : "")
        }
        if (seconds >= 60)
            return Math.floor(seconds / 60) + " min"
        return "under a minute"
    }

    function tokensText(n) {
        if (n >= 1000000)
            return (Math.round(n / 100000) / 10) + "M"
        if (n >= 1000)
            return (Math.round(n / 100) / 10) + "k"
        return "" + n
    }

    function windowDetail(label, w, now) {
        if (!w)
            return ""
        if (w.expired)
            return label + ": its window has reset since this was read"
        var when = ""
        if (w.resets_at)
            when = ", resets in " + inWords(Math.max(0, w.resets_at - now))
        else if (w.resets_text)
            when = ", resets " + w.resets_text
        return label + ": " + percent(w) + "% used" + when
    }

    function detail(u, now) {
        if (!u)
            return "The use of your Claude account is not known yet. It is read at the start of each message."
        var lines = ["Your Claude Account"]
        var five = windowDetail("5-Hour Window", u.max.five_hour, now)
        var seven = windowDetail("7-Day Window", u.max.seven_day, now)
        if (five !== "")
            lines.push(five)
        if (seven !== "")
            lines.push(seven)
        if (u.max.observed_at && now - u.max.observed_at > 1800)
            lines.push("(as of " + inWords(now - u.max.observed_at) + " ago)")
        var today = u.tokens && u.tokens.today ? u.tokens.today : {}
        var names = Object.keys(today)
        if (names.length > 0) {
            var parts = []
            for (var i = 0; i < names.length; ++i) {
                var t = today[names[i]]
                parts.push(names[i] + ": " + tokensText(t.input + t.output + t.cache_read + t.cache_creation))
            }
            lines.push("Tokens today (cached ones included) - " + parts.join(", "))
        }
        return lines.join("\n")
    }

    // Asks the daemon to read the limits now (Claude Code's own /usage report: no model call, no cost).
    function askForUsage() {
        if (client && client.refreshUsage)
            client.refreshUsage()
    }

    Component.onCompleted: askForUsage()

    Timer {
        interval: 600000
        running: root.visible
        repeat: true
        onTriggered: root.askForUsage()
    }

    Timer {
        interval: 30000
        running: root.visible
        repeat: true
        onTriggered: root.nowSecs = Math.floor(Date.now() / 1000)
    }

    RowLayout {
        id: line
        anchors.left: parent.left
        anchors.right: parent.right
        visible: !root.full
        spacing: 0

        Label {
            objectName: "who"
            Layout.fillWidth: usageLabel.text === ""
            Layout.maximumWidth: line.width - (usageLabel.text === "" ? 0 : usageLabel.implicitWidth)
            elide: Text.ElideRight
            color: "#aab1bd"
            text: root.who(root.client ? root.client.backendLabel : "", root.client ? root.client.authorityLabel : "")
        }
        Label {
            id: usageLabel
            objectName: "usage"
            Layout.fillWidth: true
            readonly property string level: root.usageLevel
            color: level === "high" ? "#ff7a88" : (level === "warn" ? "#e5a93d" : "#aab1bd")
            text: root.usageSummary === "" ? "" : ", " + root.usageSummary

            HoverHandler { id: hover }
            TapHandler { onTapped: root.askForUsage() }
            ToolTip.visible: hover.hovered && root.usageSummary !== ""
            ToolTip.delay: 400
            ToolTip.text: root.usageDetail
        }
    }

    Label {
        id: fullText
        objectName: "usageFull"
        width: parent.width
        visible: root.full
        wrapMode: Text.Wrap
        text: root.usageDetail
    }
}
