// SPDX-License-Identifier: GPL-2.0-or-later
// The AI picker of the live session (N-901n item 2, N-921g): one neutral list, and what it says when a choice could not be saved. QuickTest, offscreen.
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "ProviderPickerView"
    width: 600
    height: 560
    visible: true
    when: windowShown

    Component {
        id: viewComp
        ProviderPickerView {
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

    function test_the_list_is_neutral_and_has_the_six_picks_in_order() {
        var v = createTemporaryObject(viewComp, tc);
        compare(find(v, "title").text, "Set Up Your AI");
        var want = [["claude", "Claude"], ["openai", "OpenAI"], ["google", "Google"], ["xai", "xAI Grok Build"], ["api", "Other API Key"], ["local", "Local Model"]];
        for (var i = 0; i < want.length; ++i) {
            var b = find(v, "pick_" + want[i][0]);
            verify(b !== null, want[i][0]);
            compare(b.text, want[i][1]);
        }
        verify(find(v, "title").text.indexOf("Claude Code") < 0);
    }

    function test_a_pick_is_reported_by_its_value() {
        var v = createTemporaryObject(viewComp, tc);
        var got = [];
        v.picked.connect(function (name) { got.push(name); });
        find(v, "pick_xai").clicked();
        find(v, "pick_local").clicked();
        compare(got, ["xai", "local"]);
    }

    function test_a_problem_is_shown_as_a_sentence() {
        var v = createTemporaryObject(viewComp, tc, {problem: "You have your own backends file, so change the AI in Settings instead."});
        compare(find(v, "problem").text, "You have your own backends file, so change the AI in Settings instead.");
        verify(find(v, "problem").visible);
        var w = createTemporaryObject(viewComp, tc);
        verify(!find(w, "problem").visible);
    }

    function test_the_notice_of_where_work_goes_is_there() {
        var v = createTemporaryObject(viewComp, tc);
        verify(find(v, "notice").text.indexOf("sent to the company") >= 0);
    }
}
