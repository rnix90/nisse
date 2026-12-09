// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

// N-708: Setup in Settings: the person's own description of what to set up, kept on this computer, run as a session titled
// Setup. The daemon (GetSetupPrompt, RunSetup) is a stub.
TestCase {
    id: tc
    name: "setup"
    when: windowShown
    width: 520
    height: 600
    visible: true

    QtObject {
        id: client
        property string saved: ""
        property var runs: []
        property string answer: "session-9"
        signal reconnected()
        function setupPrompt() { return saved }
        function runSetup(text) { runs.push(text); return answer }
    }

    Component { id: view; SetupView { width: 500 } }

    function make() {
        client.runs = []
        client.answer = "session-9"
        var v = createTemporaryObject(view, tc, { client: client })
        verify(v)
        return v
    }

    function test_the_saved_description_is_shown_again() {
        client.saved = "Install htop.\nTurn on the SSH server."
        var v = make()
        compare(findChild(v, "setupPrompt").text, "Install htop.\nTurn on the SSH server.")
    }

    function test_run_sends_the_description_and_says_where_it_runs() {
        client.saved = ""
        var v = make()
        var started = signalSpy.createObject(tc, { target: v, signalName: "setupStarted" })
        var run = findChild(v, "setupRun")
        verify(!run.enabled)
        findChild(v, "setupPrompt").text = "Install htop."
        verify(run.enabled)
        mouseClick(run)
        compare(client.runs, ["Install htop."])
        compare(started.count, 1)
        compare(started.signalArguments[0][0], "session-9")
        verify(findChild(v, "setupNote").text.indexOf("Setup") >= 0)
    }

    function test_a_refusal_is_shown_and_nothing_starts() {
        var v = make()
        var started = signalSpy.createObject(tc, { target: v, signalName: "setupStarted" })
        client.answer = "error: The setup preamble could not be read."
        findChild(v, "setupPrompt").text = "Install htop."
        mouseClick(findChild(v, "setupRun"))
        compare(started.count, 0)
        verify(findChild(v, "setupError").text.indexOf("preamble") >= 0)
    }

    Component { id: signalSpy; SignalSpy {} }
}
