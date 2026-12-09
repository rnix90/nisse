// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

// N-517b: Export This Machine in Settings: where to save (a USB stick suggested first), the passphrase twice, then what was
// exported and what was not. The exporter (nisse-machine export) is a stub.
TestCase {
    id: tc
    name: "export"
    when: windowShown
    width: 520
    height: 600
    visible: true

    QtObject {
        id: exporter
        property var calls: []
        property string refuse: ""
        signal finished(bool ok, string summary)
        function start(file, pass, again) {
            calls.push([file, pass, again])
            return refuse
        }
    }

    Component { id: view; ExportView { width: 500 } }

    function make() {
        exporter.calls = []
        exporter.refuse = ""
        var v = createTemporaryObject(view, tc, { exporter: exporter, suggested: "/run/media/me/STICK/nisse-machine.nisse" })
        verify(v)
        return v
    }

    function test_the_suggested_place_is_filled_in_and_the_passphrases_are_hidden() {
        var v = make()
        compare(findChild(v, "exportPath").text, "/run/media/me/STICK/nisse-machine.nisse")
        compare(findChild(v, "exportPass").echoMode, TextInput.Password)
        compare(findChild(v, "exportAgain").echoMode, TextInput.Password)
        verify(!findChild(v, "exportRun").enabled)
    }

    function test_export_hands_over_both_passphrases_and_shows_the_result() {
        var v = make()
        findChild(v, "exportPass").text = "correct horse"
        findChild(v, "exportAgain").text = "correct horse"
        mouseClick(findChild(v, "exportRun"))
        compare(exporter.calls, [["/run/media/me/STICK/nisse-machine.nisse", "correct horse", "correct horse"]])
        verify(!findChild(v, "exportRun").enabled, "one export at a time")
        exporter.finished(true, "Exported: wallet, ssh. Not exported: gpg (no secret keys).")
        verify(findChild(v, "exportNote").text.indexOf("Exported") >= 0)
        compare(findChild(v, "exportPass").text, "", "the passphrase does not stay on screen")
    }

    function test_a_refusal_or_a_failure_is_shown() {
        var v = make()
        exporter.refuse = "The two passphrases are not the same."
        findChild(v, "exportPass").text = "abcdefgh"
        findChild(v, "exportAgain").text = "abcdefgX"
        mouseClick(findChild(v, "exportRun"))
        verify(findChild(v, "exportError").text.indexOf("not the same") >= 0)
        exporter.refuse = ""
        findChild(v, "exportAgain").text = "abcdefgh"
        mouseClick(findChild(v, "exportRun"))
        exporter.finished(false, "Use a passphrase of at least 8 characters.")
        verify(findChild(v, "exportError").text.indexOf("8 characters") >= 0)
    }
}
