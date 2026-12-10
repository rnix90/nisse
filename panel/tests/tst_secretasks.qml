// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

// N-706: when Claude asks for a secret, the Approvals page shows a password box. Save stores the value in the wallet first and
// only then answers stored; Decline answers declined and stores nothing. The daemon and the store are stubs.
TestCase {
    id: tc
    name: "secretasks"
    when: windowShown
    width: 520
    height: 600
    visible: true

    QtObject {
        id: client
        property var asks: []
        property var answered: []
        property var ledger: ({})
        property string confirmFail: ""
        property int confirms: 0
        function confirm() { confirms += 1; return confirmFail }
        signal reconnected()
        function secretLedger() { return JSON.stringify(ledger) }
        signal secretRequested(string id, string name, string why, string session)
        function pendingSecrets() { return asks.map(function (a) { return JSON.stringify(a) }) }
        function answerSecret(id, answer) {
            answered.push([id, answer])
            asks = asks.filter(function (a) { return a.id !== id })
            return ""
        }
    }

    QtObject {
        id: store
        property var stored: []
        property string fail: ""
        function store(name, value) { stored.push([name, value]); return fail }
    }

    Component { id: view; SecretAsks { width: 500 } }

    function ask() {
        return { id: "a1", name: "github-token", why: "To push to your repository.", session: "s1", asked_at: 1796800000 }
    }

    function make() {
        client.answered = []
        client.ledger = ({})
        client.confirmFail = ""
        client.confirms = 0
        store.stored = []
        store.fail = ""
        var v = createTemporaryObject(view, tc, { client: client, store: store })
        verify(v)
        return v
    }

    function test_an_ask_shows_what_and_why() {
        client.asks = [ask()]
        var v = make()
        verify(v.visible)
        var text = findChild(v, "ask_a1").text
        verify(text.indexOf("github-token") >= 0, text)
        verify(text.indexOf("To push to your repository.") >= 0, text)
        compare(findChild(v, "askValue_a1").echoMode, TextInput.Password)
    }

    function test_save_stores_first_then_answers_stored() {
        client.asks = [ask()]
        var v = make()
        findChild(v, "askValue_a1").text = "ghp_s3cret"
        mouseClick(findChild(v, "askSave_a1"))
        compare(store.stored, [["github-token", "ghp_s3cret"]])
        compare(client.answered, [["a1", "stored"]])
        compare(findChild(v, "ask_a1"), null)
    }

    // N-812d (review of N-812a): the password box comes before the wallet: a cancelled box saves nothing and answers nothing.
    function test_the_password_box_comes_before_the_wallet() {
        client.asks = [ask()]
        var v = make()
        client.confirmFail = "The confirmation was cancelled, so nothing was done."
        findChild(v, "askValue_a1").text = "ghp_s3cret"
        mouseClick(findChild(v, "askSave_a1"))
        compare(client.confirms, 1)
        compare(store.stored, [])
        compare(client.answered, [])
        compare(v.errorText, "The confirmation was cancelled, so nothing was done.")
        verify(findChild(v, "ask_a1") !== null, "the ask stays")
        client.confirmFail = ""
        mouseClick(findChild(v, "askSave_a1"))
        compare(store.stored, [["github-token", "ghp_s3cret"]])
        compare(client.answered, [["a1", "stored"]])
    }

    // N-812c: saving over a secret of the same name asks first; the AI can name any secret, and a replaced value is gone.
    function test_saving_over_a_secret_of_the_same_name_asks_first() {
        client.asks = [ask()]
        var v = make()
        client.ledger = { nisse: ["github-token"] }
        findChild(v, "askValue_a1").text = "ghp_new"
        mouseClick(findChild(v, "askSave_a1"))
        compare(store.stored, [])
        compare(client.answered, [])
        var warning = findChild(v, "askReplace_a1")
        verify(warning !== null && warning.visible, "the warning shows")
        verify(warning.text.indexOf("github-token") >= 0 && warning.text.indexOf("already") >= 0, warning.text)
        compare(findChild(v, "askSave_a1").text, "Replace")
        mouseClick(findChild(v, "askSave_a1"))
        compare(store.stored, [["github-token", "ghp_new"]])
        compare(client.answered, [["a1", "stored"]])
    }

    function test_declining_after_the_warning_stores_nothing() {
        client.asks = [ask()]
        var v = make()
        client.ledger = { nisse: ["github-token"] }
        findChild(v, "askValue_a1").text = "ghp_new"
        mouseClick(findChild(v, "askSave_a1"))
        mouseClick(findChild(v, "askDecline_a1"))
        compare(store.stored, [])
        compare(client.answered, [["a1", "declined"]])
    }

    function test_a_new_name_is_saved_at_once() {
        client.asks = [ask()]
        var v = make()
        client.ledger = { nisse: ["another-secret"] }
        findChild(v, "askValue_a1").text = "ghp_s3cret"
        mouseClick(findChild(v, "askSave_a1"))
        compare(store.stored, [["github-token", "ghp_s3cret"]])
        compare(client.answered, [["a1", "stored"]])
    }

    function test_a_value_the_wallet_refused_is_not_answered() {
        client.asks = [ask()]
        var v = make()
        store.fail = "The wallet is closed."
        findChild(v, "askValue_a1").text = "ghp_s3cret"
        mouseClick(findChild(v, "askSave_a1"))
        compare(client.answered, [])
        verify(findChild(v, "askError").text.indexOf("wallet is closed") >= 0)
    }

    function test_decline_answers_without_storing() {
        client.asks = [ask()]
        var v = make()
        mouseClick(findChild(v, "askDecline_a1"))
        compare(client.answered, [["a1", "declined"]])
        compare(store.stored, [])
    }

    function test_nothing_asked_shows_nothing_and_a_new_ask_appears() {
        client.asks = []
        var v = make()
        verify(!v.visible)
        client.asks = [ask()]
        client.secretRequested("a1", "github-token", "To push to your repository.", "s1")
        verify(v.visible)
        verify(findChild(v, "ask_a1") !== null)
    }
}
