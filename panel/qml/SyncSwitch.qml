// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Sync with paired phones and tablets (N-940d). The daemon opens its port only while this is on and Tailscale or Cloudflare WARP is up; this shows which, and sends the switch.
ColumnLayout {
    id: root
    property var client
    property bool enabled: false
    property string state_: "off"
    property var networks: []
    property string reason: ""
    property string errorText: ""
    readonly property string explanation: "Sync keeps New Messages, To-Do, the apps you watch and your widgets the same on this computer and on the phones and tablets you pair below. "
        + "It works over your private network only, Tailscale or Cloudflare WARP, so both devices need it. Nothing goes through a server, and only the sender and one line of a "
        + "message are shared."

    spacing: 4

    function refresh() {
        var s = null
        try {
            s = JSON.parse(client.sync())
        } catch (e) {
        }
        s = s || {}
        enabled = s.enabled === true
        state_ = s.state || "off"
        networks = s.networks || []
        reason = s.error || ""
        sw.checked = enabled
    }

    function toggle(on) {
        errorText = client.setSync(on)
        refresh()
    }

    function networkName(n) {
        return n === "tailscale0" ? "Tailscale" : n === "CloudflareWARP" ? "Cloudflare WARP" : n
    }

    function statusText() {
        if (!enabled)
            return "Sync is off."
        if (state_ === "on")
            return "Sync is on over " + networks.map(networkName).join(" and ") + "."
        if (state_ === "failed")
            return "Sync could not start. " + reason
        return "Sync is on and waits for Tailscale or Cloudflare WARP to connect."
    }

    Component.onCompleted: refresh()

    Connections {
        target: root.client
        function onReconnected() { root.refresh() }
        function onSyncChanged() { root.refresh() }
    }

    RowLayout {
        Layout.fillWidth: true
        Switch {
            id: sw
            objectName: "syncSwitch"
            text: "Sync"
            onClicked: root.toggle(checked)
        }
        Label {
            objectName: "syncStatus"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.statusText()
        }
    }

    Label {
        objectName: "syncError"
        Layout.fillWidth: true
        visible: root.errorText !== ""
        wrapMode: Text.Wrap
        color: "#e0623f"
        text: root.errorText
    }
}
