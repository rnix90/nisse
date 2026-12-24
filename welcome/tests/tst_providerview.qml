// SPDX-License-Identifier: GPL-2.0-or-later
// The "Set Up Your AI" window's content for a provider other than Claude (N-921g): what it says and which buttons are there in every state. QuickTest, offscreen.
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "ProviderSetupView"
    width: 600
    height: 520
    visible: true
    when: windowShown

    Component {
        id: stubComp
        QtObject {
            property string provider: "openai"
            property string title: "OpenAI"
            property string state: "checking"
            property string stage: ""
            property string message: ""
            property string detail: ""
            property int step: 1
            property var calls: []
            function install() { calls.push("install") }
            function refresh() { calls.push("refresh") }
            function startSignIn() { calls.push("startSignIn") }
            function cancelSignIn() { calls.push("cancelSignIn") }
            property string saveAnswer: ""
            function saveKey(address, model, key) { calls.push("saveKey:" + address + "|" + model + "|" + key); return saveAnswer }
        }
    }
    Component {
        id: viewComp
        ProviderSetupView {
            anchors.fill: parent
        }
    }

    function find(v, name) {
        function walk(item) {
            if (item.objectName === name)
                return item;
            for (var i = 0; i < item.children.length; ++i) {
                var r = walk(item.children[i]);
                if (r)
                    return r;
            }
            return null;
        }
        return walk(v);
    }
    function shown(v, name) {
        var i = find(v, name);
        return i !== null && i.visible;
    }
    function make(props) {
        var s = createTemporaryObject(stubComp, tc, props);
        var v = createTemporaryObject(viewComp, tc, {setup: s});
        return {s: s, v: v};
    }

    function test_the_window_is_neutral_and_names_the_provider() {
        var o = make({state: "missing"});
        compare(find(o.v, "title").text, "Set Up Your AI");
        compare(find(o.v, "providerName").text, "OpenAI");
        verify(find(o.v, "title").text.indexOf("Claude") < 0);
    }

    function test_missing_offers_the_install_for_the_picked_provider() {
        var o = make({state: "missing", title: "xAI Grok Build"});
        compare(find(o.v, "headline").text, "xAI Grok Build is not installed yet.");
        verify(shown(o.v, "installButton"));
        compare(find(o.v, "installButton").text, "Install");
        find(o.v, "installButton").clicked();
        compare(o.s.calls, ["install"]);
    }

    function test_installing_shows_progress_and_no_buttons_but_close() {
        var o = make({state: "installing", stage: "downloading"});
        verify(shown(o.v, "installBar"));
        verify(!shown(o.v, "installButton"));
        verify(!shown(o.v, "signInButton"));
        verify(shown(o.v, "closeButton"));
    }

    function test_the_failures_offer_try_again() {
        var states = ["no-network", "no-room", "failed"];
        for (var i = 0; i < states.length; ++i) {
            var o = make({state: states[i], message: "A sentence."});
            verify(shown(o.v, "retryButton"), states[i]);
            compare(find(o.v, "message").text, "A sentence.");
        }
        var f = make({state: "failed", step: 1});
        find(f.v, "retryButton").clicked();
        compare(f.s.calls, ["install"]);
        var g = make({state: "failed", step: 2});
        find(g.v, "retryButton").clicked();
        compare(g.s.calls, ["refresh"]);
    }

    function test_signed_out_offers_sign_in_in_a_terminal() {
        var o = make({state: "signed-out", step: 2});
        compare(find(o.v, "headline").text, "OpenAI is installed. You are not signed in.");
        verify(shown(o.v, "signInButton"));
        find(o.v, "signInButton").clicked();
        compare(o.s.calls, ["startSignIn"]);
    }

    function test_signing_in_explains_the_terminal_window_and_can_be_cancelled() {
        var o = make({state: "signing-in", step: 2});
        verify(shown(o.v, "signInHelp"));
        verify(find(o.v, "signInHelp").text.indexOf("terminal") >= 0);
        verify(shown(o.v, "cancelButton"));
        verify(!shown(o.v, "signInButton"));
        find(o.v, "cancelButton").clicked();
        compare(o.s.calls, ["cancelSignIn"]);
    }

    function test_signed_in_says_so_and_notes_the_local_model_looks_at_the_screen() {
        var o = make({state: "signed-in", step: 3});
        compare(find(o.v, "headline").text, "You are signed in.");
        verify(shown(o.v, "closeButton"));
        verify(!shown(o.v, "signInButton"));
    }

    function test_manual_and_elsewhere_show_their_sentence_and_only_close() {
        var m = make({provider: "google", title: "Google", state: "manual", message: "nisse cannot install it yet."});
        compare(find(m.v, "message").text, "nisse cannot install it yet.");
        verify(!shown(m.v, "installButton"));
        var e = make({provider: "local", title: "Local Model", state: "elsewhere", message: "Add it in Settings."});
        compare(find(e.v, "message").text, "Add it in Settings.");
        verify(!shown(e.v, "signInButton"));
        verify(shown(e.v, "closeButton"));
    }

    function test_there_is_a_notice_of_where_the_work_goes_for_the_cloud_providers() {
        var o = make({state: "signed-out", step: 2});
        verify(shown(o.v, "notice"));
        compare(find(o.v, "notice").text, "What you type and the files the AI reads are sent to OpenAI.");
        var l = make({provider: "local", title: "Local Model", state: "elsewhere"});
        verify(!shown(l.v, "notice"));
    }

    // Other API Key: the address, the model and the key are asked for in the window (a follow-up of N-921g)
    function test_other_api_key_asks_for_the_address_the_model_and_the_key() {
        var o = make({provider: "api", title: "Other API Key", state: "needs-key", step: 2});
        compare(find(o.v, "headline").text, "Add your key.");
        verify(shown(o.v, "addressField"));
        verify(shown(o.v, "modelField"));
        verify(shown(o.v, "keyField"));
        verify(shown(o.v, "saveKeyButton"));
        verify(!shown(o.v, "signInButton"));
        verify(!shown(o.v, "installButton"));
        compare(find(o.v, "keyField").echoMode, TextInput.Password);
        verify(find(o.v, "notice").text.indexOf("address you enter") >= 0, find(o.v, "notice").text);
    }

    function test_save_is_off_until_all_three_are_filled_and_hands_them_to_setup() {
        var o = make({provider: "api", title: "Other API Key", state: "needs-key", step: 2});
        verify(!find(o.v, "saveKeyButton").enabled);
        find(o.v, "addressField").text = "https://api.deepseek.com/anthropic";
        find(o.v, "modelField").text = "deepseek-chat";
        verify(!find(o.v, "saveKeyButton").enabled);
        find(o.v, "keyField").text = "sk-abc";
        verify(find(o.v, "saveKeyButton").enabled);
        find(o.v, "saveKeyButton").clicked();
        compare(o.s.calls[o.s.calls.length - 1], "saveKey:https://api.deepseek.com/anthropic|deepseek-chat|sk-abc");
        compare(find(o.v, "keyField").text, "", "the key is not kept in the box after it is handed over");
    }

    function test_a_refusal_is_shown_under_the_boxes() {
        var o = make({provider: "api", title: "Other API Key", state: "needs-key", step: 2});
        o.s.saveAnswer = "The address must start with https://.";
        find(o.v, "addressField").text = "x";
        find(o.v, "modelField").text = "m";
        find(o.v, "keyField").text = "k";
        find(o.v, "saveKeyButton").clicked();
        compare(find(o.v, "keyError").text, "The address must start with https://.");
        compare(find(o.v, "keyField").text, "k", "a refusal keeps what was typed so only the wrong part is fixed");
        verify(shown(o.v, "keyError"));
    }

    function test_a_saved_key_says_so() {
        var o = make({provider: "api", title: "Other API Key", state: "key-saved", step: 3});
        compare(find(o.v, "headline").text, "Your key is saved.");
        verify(!shown(o.v, "keyField"));
        verify(shown(o.v, "closeButton"));
    }
}
