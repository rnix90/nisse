// SPDX-License-Identifier: GPL-2.0-or-later
// N-515h: the card in the empty Chat area: shown for each not-ready state and not once ready or once there is something to read, its words come from
// the setup object, its button calls the same window, and it fits a small panel.
import QtQuick
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "setupcard"
    when: windowShown
    width: 420
    height: 500
    visible: true

    QtObject {
        id: stub
        property string backendLabel: "max"
        property string authorityLabel: "autonomous"
        signal chunk(string session, string text)
        signal done(string session)
        signal failed(string session, string message)
        function newSession() { return "s1" }
        function send(session, text) {}
        function auditTail(n) { return [] }
        function cancel(session) {}
    }

    QtObject {
        id: setup
        property string state: "missing"
        property bool cardVisible: true
        property string headline: "Set Up Claude Code"
        property string sentence: "Claude Code is not installed yet. Set it up to start chatting."
        property string button: "Set Up Claude Code"
        property int opened: 0
        function open() { opened += 1 }
    }

    ChatView {
        id: chat
        anchors.fill: parent
        client: stub
        setup: setup
    }

    function init() {
        chat.reset()
        chat.width = 420
        setup.state = "missing"
        setup.cardVisible = true
        setup.headline = "Set Up Claude Code"
        setup.sentence = "Claude Code is not installed yet. Set it up to start chatting."
        setup.button = "Set Up Claude Code"
        setup.opened = 0
    }

    function card() { return findChild(chat, "setupCard") }

    function test_the_card_shows_for_a_missing_claude_code_with_its_words() {
        verify(card().visible)
        compare(findChild(chat, "setupHeadline").text, "Set Up Claude Code")
        compare(findChild(chat, "setupSentence").text, "Claude Code is not installed yet. Set it up to start chatting.")
        compare(findChild(chat, "setupButton").text, "Set Up Claude Code")
    }

    function test_the_card_shows_for_signed_out_with_its_own_words() {
        setup.state = "signed-out"
        setup.headline = "Sign In to Claude Code"
        setup.sentence = "Sign in with your Claude account to start chatting."
        setup.button = "Sign In"
        verify(card().visible)
        compare(findChild(chat, "setupHeadline").text, "Sign In to Claude Code")
        compare(findChild(chat, "setupButton").text, "Sign In")
    }

    function test_no_card_once_it_is_ready() {
        setup.cardVisible = false
        verify(!card().visible)
    }

    function test_no_card_once_there_is_something_to_read() {
        chat.messages.append({ role: "user", text: "hi" })
        verify(!card().visible)
        chat.reset()
        verify(card().visible)
    }

    function test_the_button_opens_the_setup_window() {
        mouseClick(findChild(chat, "setupButton"))
        compare(setup.opened, 1)
    }

    function test_a_chat_without_a_setup_object_has_no_card() {
        chat.setup = null
        verify(!card().visible)
        chat.setup = setup
    }

    function test_the_card_fits_inside_a_small_panel() {
        // a narrow panel: nothing clips at either side, and the whole card is inside the list area
        chat.width = 300
        wait(50)
        var c = card()
        var list = c.parent
        var left = c.mapToItem(list, 0, 0).x
        verify(left >= 0, "left edge " + left)
        verify(left + c.width <= list.width, "right edge " + (left + c.width) + " of " + list.width)
        var top = c.mapToItem(list, 0, 0).y
        verify(top >= 0 && top + c.height <= list.height, "inside vertically: " + top + " + " + c.height + " of " + list.height)
    }

    // Qt's save throws when the folder is not there; without it there is just no picture
    function savePicture(path) {
        try {
            grabImage(tc).save(path)
        } catch (e) {
            console.log("no picture: " + e.message)
        }
    }

    function test_the_picture_of_each_state() {
        // pictures for the docs: saved into /tmp/pics when that folder exists (the save simply fails when it does not)
        var dir = "/tmp/pics"
        wait(50)
        savePicture(dir + "/n515h-missing.png")
        setup.state = "signed-out"
        setup.headline = "Sign In to Claude Code"
        setup.sentence = "Sign in with your Claude account to start chatting."
        setup.button = "Sign In"
        wait(50)
        savePicture(dir + "/n515h-signed-out.png")
        setup.cardVisible = false
        wait(50)
        savePicture(dir + "/n515h-ready.png")
    }
}
