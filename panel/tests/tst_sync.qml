// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../qml"

// N-940d: the Sync switch says in words why a phone can or cannot reach this computer.
TestCase {
    id: tc
    name: "sync"
    when: windowShown
    width: 480
    height: 200
    visible: true

    QtObject {
        id: stub
        property var state: ({ enabled: false, state: "off", networks: [], error: "" })
        property var calls: []
        property string failWith: ""
        signal syncChanged()
        signal reconnected()
        function sync() { return JSON.stringify(state) }
        function setSync(on) {
            calls.push(on)
            if (failWith !== "")
                return failWith
            state = { enabled: on, state: on ? "waiting" : "off", networks: [], error: "" }
            return ""
        }
    }

    SyncSwitch {
        id: view
        anchors.fill: parent
        client: stub
    }

    function init() {
        stub.state = { enabled: false, state: "off", networks: [], error: "" }
        stub.calls = []
        stub.failWith = ""
        view.errorText = ""
        view.refresh()
    }
    function status() { return findChild(view, "syncStatus").text }

    function test_off_then_waiting_then_on() {
        compare(status(), "Sync is off.")
        mouseClick(findChild(view, "syncSwitch"))
        compare(stub.calls, [true])
        compare(status(), "Sync is on and waits for Tailscale or Cloudflare WARP to connect.")
        stub.state = { enabled: true, state: "on", networks: ["CloudflareWARP", "tailscale0"], error: "" }
        stub.syncChanged()
        compare(status(), "Sync is on over Cloudflare WARP and Tailscale.")
        verify(findChild(view, "syncSwitch").checked)
    }

    function test_a_failure_is_said() {
        stub.state = { enabled: true, state: "failed", networks: [], error: "The port could not be opened (in use)." }
        stub.syncChanged()
        compare(status(), "Sync could not start. The port could not be opened (in use).")
    }

    function test_a_refused_switch_goes_back() {
        stub.failWith = "The password was not given."
        mouseClick(findChild(view, "syncSwitch"))
        verify(!findChild(view, "syncSwitch").checked)
        verify(findChild(view, "syncError").visible)
    }

    function test_no_answer_from_the_daemon_is_off() {
        stub.state = null
        view.refresh()
        compare(status(), "Sync is off.")
    }
}
