// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "chat"
    when: windowShown
    width: 400
    height: 600
    visible: true

    QtObject {
        id: stub
        property string backendLabel: "max"
        property string authorityLabel: "autonomous"
        property var cancelled: []
        property var sent: []
        property string nextSession: "s1"
        signal chunk(string session, string text)
        signal done(string session)
        signal failed(string session, string message)
        signal activity(string session, string text)
        property int pendingCount: 0
        function newSession() { return nextSession }
        function send(session, text) { sent.push([session, text]) }
        function auditTail(n) { return [] }
        function cancel(session) { cancelled.push(session) }
    }

    StatusBar {
        id: bar
        width: parent.width
        client: stub
    }

    ChatView {
        id: chat
        anchors.fill: parent
        client: stub
    }

    function init() {
        chat.reset()
        stub.sent = []
        stub.cancelled = []
        stub.nextSession = "s1"
        stub.authorityLabel = "autonomous"
        stub.pendingCount = 0
    }

    function test_text_typed_and_not_sent_is_a_draft() {
        // an edge-opened sidebar stays open while there is one (N-415c)
        var input = findChild(chat, "input")
        compare(chat.hasDraft, false)
        input.text = "what is"
        compare(chat.hasDraft, true)
        input.text = ""
        compare(chat.hasDraft, false)
    }

    function test_sending_appends_a_user_bubble() {
        chat.submit("hi")
        compare(chat.messages.count, 1)
        compare(chat.messages.get(0).role, "user")
        compare(chat.messages.get(0).text, "hi")
        compare(stub.sent.length, 1)
        compare(stub.sent[0][0], "s1")
        compare(stub.sent[0][1], "hi")
    }

    function test_chunks_build_one_assistant_bubble() {
        chat.submit("hi")
        stub.chunk("s1", "Hel")
        stub.chunk("s1", "lo")
        compare(chat.messages.count, 2)
        compare(chat.messages.get(1).role, "assistant")
        compare(chat.messages.get(1).text, "Hello")
    }

    function test_failure_shows_an_error_bubble() {
        chat.submit("hi")
        stub.failed("s1", "Claude Code is not installed yet")
        compare(chat.messages.count, 2)
        compare(chat.messages.get(1).role, "error")
        verify(chat.messages.get(1).text.indexOf("not installed yet") >= 0)
    }

    function test_input_is_disabled_between_send_and_done() {
        var input = findChild(chat, "input")
        verify(input.enabled)
        chat.submit("hi")
        verify(!input.enabled)
        stub.done("s1")
        verify(input.enabled)
    }

    function test_chunks_for_another_session_are_ignored() {
        chat.submit("hi")
        stub.chunk("other", "nope")
        compare(chat.messages.count, 1)
    }

    function test_empty_text_is_not_sent() {
        chat.submit("")
        compare(chat.messages.count, 0)
        compare(stub.sent.length, 0)
    }

    function test_a_second_message_after_done_starts_a_new_reply_bubble() {
        chat.submit("one")
        stub.chunk("s1", "a")
        stub.done("s1")
        chat.submit("two")
        stub.chunk("s1", "b")
        compare(chat.messages.count, 4)
        compare(chat.messages.get(3).text, "b")
    }

    function test_an_unreachable_daemon_shows_an_error_and_keeps_input_enabled() {
        stub.nextSession = ""
        chat.submit("hi")
        compare(chat.messages.count, 2)
        compare(chat.messages.get(1).role, "error")
        verify(chat.messages.get(1).text.indexOf("daemon") >= 0)
        verify(findChild(chat, "input").enabled)
        compare(stub.sent.length, 0)
    }

    function test_stop_button_is_visible_only_while_busy() {
        var stop = findChild(chat, "stop")
        verify(!stop.visible)
        chat.submit("hi")
        verify(stop.visible)
        stub.done("s1")
        verify(!stop.visible)
    }

    function test_stop_calls_cancel_for_the_current_session() {
        chat.submit("hi")
        mouseClick(findChild(chat, "stop"))
        compare(stub.cancelled.length, 1)
        compare(stub.cancelled[0], "s1")
    }

    function test_done_after_stop_unlocks_the_input_and_notes_it() {
        chat.submit("hi")
        mouseClick(findChild(chat, "stop"))
        stub.done("s1")
        verify(!chat.busy)
        verify(findChild(chat, "input").enabled)
        compare(chat.messages.count, 2)
        compare(chat.messages.get(1).role, "note")
        compare(chat.messages.get(1).text, "Stopped.")
    }

    function test_done_without_a_stop_adds_no_note() {
        chat.submit("hi")
        stub.done("s1")
        compare(chat.messages.count, 1)
    }

    function test_status_bar_shows_the_authority() {
        var label = findChild(bar, "authority")
        compare(label.text, "Authority: autonomous")
        stub.authorityLabel = "supervised"
        compare(label.text, "Authority: supervised")
    }

    function test_an_unknown_session_error_drops_the_dead_session_id() {
        chat.submit("hi")
        stub.failed("s1", "unknown session: s1")
        stub.done("s1")
        stub.nextSession = "s2"
        chat.submit("again")
        compare(stub.sent.length, 2)
        compare(stub.sent[1][0], "s2")
    }

    // N-925e: for the Windows-like Experience the assistant's words are drawn with Windows-style paths; the person's own words and errors are never changed
    QtObject {
        id: windowsStub
        function annotate(t) { return t.replace("/home/you", "C:\\Users\\you") }
    }

    function test_assistant_text_goes_through_the_path_translator_and_nothing_else_does() {
        chat.reset()
        chat.paths = windowsStub
        chat.applyEvent({ type: "user_message", text: "where is /home/you/a.txt" })
        chat.applyEvent({ type: "chunk", text: "It is in /home/you/a.txt" })
        chat.applyEvent({ type: "error", message: "failed on /home/you/b.txt" })
        wait(50)
        var labels = []
        function walk(item) {
            if (item.text !== undefined && item.wrapMode !== undefined) labels.push(item.text)
            for (var k = 0; k < item.children.length; ++k) walk(item.children[k])
        }
        walk(chat)
        verify(labels.indexOf("It is in C:\\Users\\you/a.txt") >= 0, JSON.stringify(labels))
        verify(labels.indexOf("where is /home/you/a.txt") >= 0, "the person's own words stay: " + JSON.stringify(labels))
        verify(labels.indexOf("failed on /home/you/b.txt") >= 0, "an error stays: " + JSON.stringify(labels))
        chat.paths = null
        chat.reset()
    }

    // N-901p: a long wait shows that the AI is working and what it is doing, in plain words
    function test_sending_shows_a_working_row_that_says_thinking() {
        var row = findChild(chat, "working")
        compare(row.visible, false)
        chat.submit("hi")
        compare(row.visible, true)
        compare(findChild(chat, "workingText").text, "Thinking...")
    }

    function test_the_activity_signal_says_what_the_ai_is_doing() {
        chat.submit("hi")
        stub.activity("s1", "Reading a file...")
        compare(findChild(chat, "workingText").text, "Reading a file...")
        stub.activity("other", "Running a command...")
        compare(findChild(chat, "workingText").text, "Reading a file...", "another session's activity is not ours")
    }

    function test_when_the_reply_starts_the_row_says_so() {
        chat.submit("hi")
        stub.activity("s1", "Reading a file...")
        stub.chunk("s1", "Hel")
        compare(findChild(chat, "workingText").text, "Writing the reply...")
    }

    function test_the_working_row_goes_when_the_turn_is_done() {
        chat.submit("hi")
        stub.activity("s1", "Running a command...")
        stub.done("s1")
        compare(findChild(chat, "working").visible, false)
        chat.submit("again")
        compare(findChild(chat, "workingText").text, "Thinking...", "the old step is not carried into the next turn")
    }

    // N-901p: the chat keeps the newest line in view while the reply grows, unless the person has scrolled up to read
    function test_the_chat_follows_a_growing_reply() {
        var list = findChild(chat, "messageList")
        chat.submit("hi")
        stub.chunk("s1", "start")
        for (var i = 0; i < 40; ++i)
            stub.chunk("s1", " more words that make the reply taller and taller, line after line")
        tryVerify(function () { return list.contentHeight > list.height }, 2000, "the reply is taller than the view")
        tryVerify(function () { return list.atYEnd }, 2000, "and the view is at its end")
    }

    function test_scrolling_up_stops_the_following_and_scrolling_back_resumes_it() {
        var list = findChild(chat, "messageList")
        chat.submit("hi")
        stub.chunk("s1", "start")
        for (var i = 0; i < 40; ++i)
            stub.chunk("s1", " more words that make the reply taller and taller, line after line")
        tryVerify(function () { return list.contentHeight > list.height }, 2000, "the reply is taller than the view")
        list.contentY = list.originY
        chat.noteUserScroll()
        var y = list.contentY
        for (var j = 0; j < 10; ++j)
            stub.chunk("s1", " even more words to make it taller still, line after line")
        compare(list.contentY, y, "the person is reading above: the view stays")
        list.positionViewAtEnd()
        chat.noteUserScroll()
        stub.chunk("s1", " and one more line of words that makes it taller")
        tryVerify(function () { return list.atYEnd }, 2000, "back at the end it follows again")
    }

    // N-901p: an action that needs the person's OK is said so in the chat, with the way to answer it
    SignalSpy { id: reviewSpy; target: chat; signalName: "reviewRequested" }

    function test_no_banner_when_nothing_waits_for_an_ok() {
        compare(findChild(chat, "approvalBanner").visible, false)
    }

    function test_the_chat_says_when_an_action_waits_for_the_persons_ok() {
        chat.submit("hi")
        stub.pendingCount = 1
        var banner = findChild(chat, "approvalBanner")
        compare(banner.visible, true)
        compare(findChild(chat, "approvalBannerText").text, "The AI needs your OK before it goes on.")
        stub.pendingCount = 3
        compare(findChild(chat, "approvalBannerText").text, "The AI needs your OK on 3 actions before it goes on.")
        stub.pendingCount = 0
        compare(banner.visible, false)
    }

    function test_the_banner_has_a_button_that_opens_the_approvals() {
        reviewSpy.clear()
        stub.pendingCount = 1
        var button = findChild(chat, "approvalReview")
        compare(button.text, "Review")
        button.clicked()
        compare(reviewSpy.count, 1)
    }
}
