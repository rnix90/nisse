// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

// N-706: Secrets in Settings: every secret by area without a value, nisse's own removable, a new one saved straight to the
// wallet. The daemon (ListSecrets, RemoveSecret) and the store (nisse-secrets store) are stubs.
TestCase {
    id: tc
    name: "secrets"
    when: windowShown
    width: 520
    height: 800
    visible: true

    QtObject {
        id: client
        property var ledger: ({})
        property var removed: []
        property string removeFail: ""
        signal reconnected()
        function secretLedger() { return JSON.stringify(ledger) }
        function removeSecret(name) { removed.push(name); return removeFail }
    }

    QtObject {
        id: store
        property var stored: []
        property string fail: ""
        function store(name, value) { stored.push([name, value]); return fail }
    }

    Component { id: view; SecretsView { width: 500 } }

    function full() {
        return { nisse: ["github-token"],
                 wallet: [{ label: "Chromium Safe Storage", application: "chromium" }],
                 wifi: [{ name: "Home", kept: "wallet" }, { name: "Cafe", kept: "computer" }],
                 keys: { ssh: ["id_ed25519"], gpg: ["Ana <ana@example.org>"] },
                 browser: { chromium_logins: 12 },
                 errors: {} }
    }

    function make() {
        client.removed = []
        client.removeFail = ""
        store.stored = []
        store.fail = ""
        var v = createTemporaryObject(view, tc, { client: client, store: store })
        verify(v)
        return v
    }

    function textOf(v, name) {
        var c = findChild(v, name)
        verify(c !== null, "no " + name)
        return c.text
    }

    function test_every_area_is_listed_without_a_value() {
        client.ledger = full()
        var v = make()
        compare(textOf(v, "own_github-token"), "github-token")
        verify(textOf(v, "wallet_0").indexOf("Chromium Safe Storage") >= 0)
        verify(textOf(v, "wifi_Home").indexOf("wallet") >= 0)
        verify(textOf(v, "wifi_Cafe").indexOf("computer") >= 0)
        compare(textOf(v, "ssh_id_ed25519"), "id_ed25519")
        verify(textOf(v, "gpg_0").indexOf("Ana") >= 0)
        verify(textOf(v, "browserCount").indexOf("12") >= 0)
    }

    function test_remove_asks_the_daemon_and_the_list_follows() {
        client.ledger = full()
        var v = make()
        client.ledger = { nisse: [], wallet: [], wifi: [], keys: { ssh: [], gpg: [] }, browser: { chromium_logins: 0 }, errors: {} }
        mouseClick(findChild(v, "remove_github-token"))
        compare(client.removed, ["github-token"])
        compare(findChild(v, "own_github-token"), null)
    }

    function test_a_new_secret_goes_to_the_store_and_the_fields_clear() {
        client.ledger = full()
        var v = make()
        var name = findChild(v, "secretName")
        var value = findChild(v, "secretValue")
        name.text = "wifi-home"
        value.text = "hunter22"
        mouseClick(findChild(v, "secretSave"))
        compare(store.stored, [["wifi-home", "hunter22"]])
        compare(name.text, "")
        compare(value.text, "")
        compare(value.echoMode, TextInput.Password)
    }

    // N-812d (Bert, 2026-12-10): saving the login password stays allowed, and Settings says what it lets Claude do
    function test_saving_the_login_password_is_explained() {
        var v = make()
        var warning = findChild(v, "loginWarning")
        verify(warning !== null && warning.visible)
        verify(warning.text.indexOf("login password") >= 0 && warning.text.indexOf("password boxes") >= 0, warning.text)
    }

    function test_what_failed_is_said() {
        client.ledger = full()
        client.ledger.errors = { wallet: "The wallet is closed." }
        var v = make()
        verify(textOf(v, "errorNote").indexOf("The wallet is closed.") >= 0)
        store.fail = "That secret is too long."
        findChild(v, "secretName").text = "x"
        findChild(v, "secretValue").text = "y"
        mouseClick(findChild(v, "secretSave"))
        verify(textOf(v, "errorNote").indexOf("too long") >= 0)
        compare(findChild(v, "secretValue").text, "y")
    }
}
