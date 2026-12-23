// SPDX-License-Identifier: GPL-2.0-or-later
// The Claude Code setup window's content for every state (N-515c): what it says and which buttons are there. Run by QuickTest, offscreen.
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "ClaudeSetupView"
    width: 600
    height: 520
    visible: true
    when: windowShown

    Component {
        id: stubComp
        QtObject {
            property string state: "checking"
            property string stage: ""
            property string message: ""
            property string detail: ""
            property string signInUrl: ""
            property string account: ""
            property int step: 1
            property var calls: []
            function install() { calls.push("install") }
            function refresh() { calls.push("refresh") }
            function startSignIn() { calls.push("startSignIn") }
            function submitCode(c) { calls.push("submitCode:" + c) }
            function cancelSignIn() { calls.push("cancelSignIn") }
            function signOut() { calls.push("signOut") }
        }
    }
    Component {
        id: viewComp
        ClaudeSetupView {
            anchors.fill: parent
        }
    }

    function make(props, live) {
        var s = createTemporaryObject(stubComp, tc, props);
        var v = createTemporaryObject(viewComp, tc, {setup: s, live: live === true});
        verify(v !== null);
        return {s: s, v: v};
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
        var it = find(v, name);
        return it !== null && it.visible;
    }

    function test_missing_offers_the_install_and_nothing_else() {
        var o = make({state: "missing", step: 1});
        compare(find(o.v, "headline").text, "Claude Code is not installed yet.");
        verify(shown(o.v, "installButton"));
        verify(!shown(o.v, "signInButton"));
        verify(!shown(o.v, "codeField"));
        verify(!shown(o.v, "liveNote"), "no memory note outside a live session");
        find(o.v, "installButton").clicked();
        compare(o.s.calls, ["install"]);
    }

    function test_a_live_session_says_the_install_is_gone_at_restart() {
        var o = make({state: "missing", step: 1}, true);
        verify(shown(o.v, "liveNote"));
        verify(find(o.v, "liveNote").text.indexOf("restarts.") > 0);
    }

    function test_installing_shows_the_stage_and_an_indeterminate_bar() {
        var o = make({state: "installing", stage: "downloading", step: 1});
        compare(find(o.v, "headline").text, "Downloading and installing Claude Code.");
        verify(shown(o.v, "installBar"));
        verify(find(o.v, "installBar").indeterminate, "the installer prints no numbers, so no percentage is shown");
        o.s.stage = "finishing";
        compare(find(o.v, "headline").text, "Setting up the launcher.");
    }

    function test_no_network_and_failure_offer_try_again() {
        var o = make({state: "no-network", step: 1, message: "There is no network connection yet. Connect, then try again."});
        verify(shown(o.v, "retryButton"));
        compare(find(o.v, "message").text, "There is no network connection yet. Connect, then try again.");
        find(o.v, "retryButton").clicked();
        compare(o.s.calls, ["install"], "before the install, trying again installs");
        var f = make({state: "failed", step: 2, message: "Could not run Claude Code.", detail: "boom"});
        find(f.v, "retryButton").clicked();
        compare(f.s.calls, ["refresh"], "after the install, trying again looks again");
        compare(find(f.v, "detail").text, "boom");
    }

    function test_too_little_room_says_so_and_offers_try_again() {
        var o = make({state: "no-room", step: 1, message: "Claude Code needs about 900 MB of free space, and only 310 MB is free."});
        compare(find(o.v, "headline").text, "Not enough free space.");
        compare(find(o.v, "message").text, "Claude Code needs about 900 MB of free space, and only 310 MB is free.");
        verify(shown(o.v, "retryButton"));
        find(o.v, "retryButton").clicked();
        compare(o.s.calls, ["install"]);
    }

    function test_signed_out_offers_sign_in() {
        var o = make({state: "signed-out", step: 2});
        compare(find(o.v, "headline").text, "Claude Code is installed. You are not signed in.");
        verify(shown(o.v, "signInButton"));
        find(o.v, "signInButton").clicked();
        compare(o.s.calls, ["startSignIn"]);
    }

    function test_signing_in_shows_the_link_and_takes_the_code() {
        var o = make({state: "signing-in", step: 2, signInUrl: "https://example.test/a?b=1"});
        verify(shown(o.v, "linkField"));
        compare(find(o.v, "linkField").text, "https://example.test/a?b=1");
        verify(shown(o.v, "codeField"));
        verify(!find(o.v, "continueButton").enabled, "nothing to send until a code is pasted");
        find(o.v, "codeField").text = "  abc123 ";
        verify(find(o.v, "continueButton").enabled);
        find(o.v, "continueButton").clicked();
        compare(o.s.calls, ["submitCode:  abc123 "], "the logic trims it, the view sends what was typed");
        compare(find(o.v, "codeField").text, "", "the box is emptied after sending");
        find(o.v, "cancelButton").clicked();
        compare(o.s.calls[1], "cancelSignIn");
    }

    function test_a_wrong_code_keeps_the_box_and_says_so() {
        var o = make({state: "wrong-code", step: 2, signInUrl: "https://example.test/a", message: "That code did not work. Copy the whole code from the sign-in page and paste it again."});
        verify(shown(o.v, "codeField"));
        compare(find(o.v, "message").text.indexOf("That code did not work."), 0);
    }

    function test_a_refused_code_says_so_and_offers_sign_in_again() {
        // N-515f: the CLI ended the login, so there is no box to keep; the sentence is an alert and Sign In starts over
        var o = make({state: "signed-out", step: 2, message: "That code was not accepted. Press Sign In to get a new code."});
        verify(shown(o.v, "message"));
        compare(find(o.v, "message").color, o.v.alertText);
        verify(shown(o.v, "signInButton"));
        verify(!shown(o.v, "codeField"));
    }

    function test_the_links_buttons_pass_the_link_on() {
        var o = make({state: "signing-in", step: 2, signInUrl: "https://example.test/a"});
        var got = [];
        o.v.openLinkRequested.connect(function (u) { got.push("open:" + u) });
        o.v.copyLinkRequested.connect(function (u) { got.push("copy:" + u) });
        find(o.v, "openLinkButton").clicked();
        find(o.v, "copyLinkButton").clicked();
        compare(got, ["open:https://example.test/a", "copy:https://example.test/a"]);
    }

    function test_signed_in_shows_the_account_and_a_sign_out_button() {
        var o = make({state: "signed-in", step: 3, account: "person@example.test"});
        compare(find(o.v, "headline").text, "You are signed in.");
        compare(find(o.v, "account").text, "Account: person@example.test");
        find(o.v, "signOutButton").clicked();
        compare(o.s.calls, ["signOut"]);
    }

    function test_the_step_chips_show_where_the_person_is() {
        var o = make({state: "signed-out", step: 2});
        var chips = [];
        function walk(item) {
            if (item.objectName === "stepChip")
                chips.push(item);
            for (var i = 0; i < item.children.length; ++i)
                walk(item.children[i]);
        }
        walk(o.v);
        compare(chips.length, 3);
        verify(chips[0].past && !chips[0].current);
        verify(chips[1].current);
        verify(!chips[2].past && !chips[2].current);
        compare(chips[0].label, "1  Install  (done)");
    }

    function test_close_is_always_there() {
        var o = make({state: "checking", step: 1});
        var closed = 0;
        o.v.closeRequested.connect(function () { closed++ });
        verify(shown(o.v, "closeButton"));
        find(o.v, "closeButton").clicked();
        compare(closed, 1);
    }

    // N-901o: a dedicated Paste button beside the code field (Bert's install notes: pasting the sign-in code was not easy)
    function test_the_code_box_has_a_paste_button() {
        var o = make({state: "signing-in", step: 2, signInUrl: "https://example.test/a"});
        var button = find(o.v, "pasteButton");
        verify(button !== null, "there is a Paste button");
        compare(button.text, "Paste");
        verify(button.visible, "shown while the code is wanted");
        var field = find(o.v, "codeField");
        field.text = "";
        field.forceActiveFocus();
        button.clicked();
        // the clipboard of an offscreen test run is empty or private: what matters is that the button asks the field to paste, and that the field keeps focus for it
        verify(field.activeFocus, "the code field has the focus after Paste");
    }

    function test_the_paste_button_is_not_shown_when_no_code_is_wanted() {
        var o = make({state: "signed-in", step: 3});
        var button = find(o.v, "pasteButton");
        verify(button === null || !button.visible);
    }
}
