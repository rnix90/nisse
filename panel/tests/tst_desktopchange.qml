// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../qml"

// N-940g level 3: the panel asks for a change of the desktop and holds the Keep? question, since the desktop itself starts again.
TestCase {
    id: tc
    name: "desktopchange"
    when: windowShown
    width: 480
    height: 300
    visible: true

    QtObject {
        id: stub
        property var asked: []
        property var answers: []
        property string failWith: ""
        signal changeReady(string section, int seconds)
        signal changeReverted(string section, string why)
        function changeDesktop(text) { asked.push(text); return failWith }
        function keepChange(keep) { answers.push(keep); return "" }
        function undoDesktop() { return failWith }
    }

    DesktopChange {
        id: view
        anchors.fill: parent
        client: stub
    }

    function init() {
        stub.asked = []
        stub.answers = []
        stub.failWith = ""
        view.state_ = "idle"
        view.note = ""
        findChild(view, "desktopRequest").text = ""
    }

    function test_ask_wait_and_keep() {
        var field = findChild(view, "desktopRequest")
        verify(!findChild(view, "desktopSend").enabled)
        field.text = "  Put a clock in the middle "
        mouseClick(findChild(view, "desktopSend"))
        compare(stub.asked, ["Put a clock in the middle"])
        verify(findChild(view, "desktopWorking").visible && !field.visible)
        stub.changeReady("layout", 15)
        verify(findChild(view, "desktopWorking").visible, "a change of the columns' look is the desktop's to ask about")
        stub.changeReady("shell", 30)
        verify(findChild(view, "desktopKeep").text.indexOf("30 seconds") > 0)
        tryVerify(function () { return view.secondsLeft < 30 }, 3000)
        mouseClick(findChild(view, "desktopYes"))
        compare(stub.answers, [true])
        verify(field.visible)
    }

    function test_no_answers_no() {
        stub.changeReady("shell", 30)
        mouseClick(findChild(view, "desktopNo"))
        compare(stub.answers, [false])
    }

    function test_a_change_that_did_not_load_says_why() {
        view.state_ = "working"
        stub.changeReverted("shell", "The change could not be shown, so it was undone (main.qml:3 Clok is not a type).")
        verify(findChild(view, "desktopNote").text.indexOf("Clok") > 0)
        verify(findChild(view, "desktopRequest").visible)
    }

    function test_a_refusal_is_said_and_the_words_stay() {
        stub.failWith = "Another change is waiting for your answer."
        var field = findChild(view, "desktopRequest")
        field.text = "x"
        mouseClick(findChild(view, "desktopSend"))
        compare(findChild(view, "desktopNote").text, stub.failWith)
        compare(field.text, "x")
    }
}
