// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "passwords"
    when: windowShown
    width: 520
    height: 600
    visible: true

    QtObject {
        id: stub
        property var names: ["login"]
        property string error: ""
        property var calls: []
        signal saved()
        function refresh() { calls.push(["refresh"]) }
        function save(name, value) { calls.push(["save", name, value]) }
        function remove(name) { calls.push(["remove", name]) }
    }

    Component { id: view; SavedPasswords { width: 500 } }

    function make() {
        stub.calls = []
        stub.error = ""
        var v = createTemporaryObject(view, tc, { store: stub })
        verify(v)
        return v
    }

    function child(v, name) {
        var c = findChild(v, name)
        verify(c, name)
        return c
    }

    function test_the_names_are_asked_for_listed_and_removable() {
        var v = make()
        compare(stub.calls[0][0], "refresh")
        compare(child(v, "name_login").text, "login")
        mouseClick(child(v, "remove_login"))
        compare(stub.calls[stub.calls.length - 1], ["remove", "login"])
    }

    function test_saving_sends_both_and_clears_only_once_saved() {
        var v = make()
        var name = child(v, "passwordName")
        var value = child(v, "passwordValue")
        var button = child(v, "passwordSave")
        compare(button.enabled, false)
        name.text = "wifi"
        compare(button.enabled, false)
        value.text = "Secretive1"
        compare(button.enabled, true)
        mouseClick(button)
        compare(stub.calls[stub.calls.length - 1], ["save", "wifi", "Secretive1"])
        compare(value.text, "Secretive1")
        stub.saved()
        compare(name.text, "")
        compare(value.text, "")
    }

    function test_the_value_is_hidden_and_the_warning_is_shown() {
        var v = make()
        compare(child(v, "passwordValue").echoMode, TextInput.Password)
        var warning = child(v, "passwordWarning")
        compare(warning.text, "The AI could read it and approve administrator actions.")
        verify(warning.visible)
    }

    function test_an_error_is_shown() {
        var v = make()
        compare(child(v, "passwordError").visible, false)
        stub.error = "The screen service did not answer."
        compare(child(v, "passwordError").visible, true)
        compare(child(v, "passwordError").text, "The screen service did not answer.")
    }
}
