// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

// N-518d: Unlock With This Computer's Chip in Settings: off shows the passphrase field and Turn On, on shows Turn Off; the
// passphrase is handed over once and cleared, a refusal and the helper's answer are shown. The backend is a stub.
TestCase {
    id: tc
    name: "tpm"
    when: windowShown
    width: 520
    height: 400
    visible: true

    QtObject {
        id: backend
        property bool available: true
        property bool on: false
        property bool busy: false
        property var calls: []
        property string refuse: ""
        signal finished(bool ok, string message)
        function turnOn(pass, boot, again) { calls.push(["on", pass, boot, again]); return refuse }
        function turnOff() { calls.push(["off"]) }
    }

    Component { id: view; TpmView { width: 500 } }

    function make(on) {
        backend.calls = []
        backend.refuse = ""
        backend.on = on
        var v = createTemporaryObject(view, tc, { tpm: backend })
        verify(v)
        return v
    }

    function test_off_asks_for_the_passphrase_hidden() {
        var v = make(false)
        compare(findChild(v, "tpmPass").echoMode, TextInput.Password)
        compare(findChild(v, "tpmBoot").echoMode, TextInput.Password)
        compare(findChild(v, "tpmBootAgain").echoMode, TextInput.Password)
        verify(findChild(v, "tpmOn").visible)
        verify(!findChild(v, "tpmOn").enabled)
        verify(!findChild(v, "tpmOff").visible)
        verify(findChild(v, "tpmState").text.indexOf("Off") === 0)
    }

    function test_turn_on_hands_over_the_passphrase_once_and_clears_it() {
        var v = make(false)
        findChild(v, "tpmPass").text = "disk pass"
        findChild(v, "tpmBoot").text = "boot menu pw 1"
        findChild(v, "tpmBootAgain").text = "boot menu pw 1"
        mouseClick(findChild(v, "tpmOn"))
        compare(backend.calls.length, 1)
        compare(backend.calls[0][1], "disk pass")
        compare(backend.calls[0][2], "boot menu pw 1")
        compare(backend.calls[0][3], "boot menu pw 1")
        compare(findChild(v, "tpmPass").text, "")
        compare(findChild(v, "tpmBoot").text, "")
        compare(findChild(v, "tpmBootAgain").text, "")
        backend.finished(true, "The chip now unlocks the disk. The passphrase still works too.")
        compare(findChild(v, "tpmNote").text, "The chip now unlocks the disk. The passphrase still works too.")
    }

    function test_a_refusal_and_a_wrong_passphrase_are_shown() {
        var v = make(false)
        backend.refuse = "Type the disk passphrase."
        findChild(v, "tpmPass").text = "x"
        findChild(v, "tpmBoot").text = "boot menu pw 1"
        findChild(v, "tpmBootAgain").text = "boot menu pw 1"
        mouseClick(findChild(v, "tpmOn"))
        compare(findChild(v, "tpmError").text, "Type the disk passphrase.")
        backend.finished(false, "The passphrase is wrong, so nothing was changed.")
        compare(findChild(v, "tpmError").text, "The passphrase is wrong, so nothing was changed.")
    }

    function test_on_shows_turn_off_only() {
        var v = make(true)
        verify(!findChild(v, "tpmPass").visible)
        verify(!findChild(v, "tpmBoot").visible)
        verify(!findChild(v, "tpmBootAgain").visible)
        verify(!findChild(v, "tpmOn").visible)
        verify(findChild(v, "tpmOff").visible)
        mouseClick(findChild(v, "tpmOff"))
        compare(backend.calls[0][0], "off")
    }
}
