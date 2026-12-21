// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// N-507d: the options page's logic (modules/extras/contents/ui/extras.js), run by qmltestrunner (tests/e2e/test_nisse_setup_extras_page.sh).
import QtQuick
import QtTest

import "../modules/extras/contents/ui/extras.js" as Extras

TestCase {
    name: "Extras"

    readonly property var items: [{id: "openh264"}, {id: "codecs"}, {id: "chrome"}, {id: "steam"}]

    function test_the_answer_is_in_catalog_order_whatever_order_they_were_ticked() {
        // nisse-extras reports what is installed in catalog order and the engine compares that text with the answer, so the answer must match it
        compare(Extras.answer(items, ["steam", "openh264", "chrome"]), "openh264,chrome,steam");
        compare(Extras.answer(items, []), "");
    }

    function test_an_id_the_catalog_does_not_have_is_left_out_of_the_answer() {
        compare(Extras.answer(items, ["chrome", "ghost"]), "chrome");
    }

    function test_ticking_adds_and_unticking_removes_without_changing_the_list_given() {
        const given = ["chrome"];
        compare(Extras.toggled(given, "steam", true), ["chrome", "steam"]);
        compare(Extras.toggled(given, "chrome", false), []);
        compare(Extras.toggled(given, "chrome", true), ["chrome"], "ticking what is ticked changes nothing");
        compare(given, ["chrome"]);
    }

    function test_the_same_ticks_in_another_order_are_not_a_change() {
        verify(Extras.same(["a", "b"], ["b", "a"]));
        verify(!Extras.same(["a"], ["a", "b"]));
        verify(Extras.same([], []));
    }

    function test_progress_is_summed_up_for_the_person() {
        const p = {finished: false, items: [{id: "a", state: "done", message: "Installed"}, {id: "b", state: "working", message: "Installing"},
                                            {id: "c", state: "waiting", message: ""}, {id: "d", state: "failed", message: "no network"}]};
        compare(Extras.counts(p), {done: 1, working: 1, waiting: 1, failed: 1});
        compare(Extras.failures(p).map(f => f.id), ["d"]);
    }

    function test_sizes_and_times_are_said_plainly() {
        compare(Extras.formatBytes(0), "0 MB");
        compare(Extras.formatBytes(900 * 1024), "0.9 MB");
        compare(Extras.formatBytes(55574528), "53.0 MB");
        compare(Extras.formatBytes(3 * 1024 * 1024 * 1024), "3.0 GB");
        compare(Extras.formatElapsed(0), "0 s");
        compare(Extras.formatElapsed(45), "45 s");
        compare(Extras.formatElapsed(125), "2 min 5 s");
        compare(Extras.formatElapsed(3720), "1 h 2 min");
        compare(Extras.formatElapsed(-5), "0 s");
    }

    function test_a_downloading_item_shows_how_much_and_how_long() {
        const item = {id: "a", state: "working", phase: "downloading", started: 1000, moved: 1050, totalBytes: 55574528, doneBytes: 27787264, stepN: 2, stepTotal: 46, log: []};
        const d = Extras.describe(item, 1070);
        compare(d.detail, "Downloading 26.5 MB of 53.0 MB (package 2 of 46)");
        compare(d.fraction, 0.5);
        compare(d.elapsed, "1 min 10 s");
        compare(d.stalled, false);
        verify(d.canCancel);
    }

    function test_nothing_moving_for_a_minute_is_a_stall_and_less_is_not() {
        const item = {id: "a", state: "working", phase: "downloading", started: 1000, moved: 1050, totalBytes: -1, doneBytes: -1, stepN: 0, stepTotal: 0, log: []};
        compare(Extras.describe(item, 1109).stalled, false);
        compare(Extras.describe(item, 1110).stalled, true);
        // a finished or waiting item is never stalled, whatever the clock says
        compare(Extras.describe({id: "a", state: "done", phase: "done", started: 1000, moved: 1050, totalBytes: -1, doneBytes: -1, stepN: 0, stepTotal: 0, log: []}, 9999).stalled, false);
        compare(Extras.describe({id: "a", state: "waiting", phase: "waiting", started: 0, moved: 0, totalBytes: -1, doneBytes: -1, stepN: 0, stepTotal: 0, log: []}, 9999).stalled, false);
    }

    function test_no_total_gives_a_moving_bar_and_installing_cannot_be_cancelled() {
        const noTotal = Extras.describe({id: "a", state: "working", phase: "working", started: 10, moved: 10, totalBytes: -1, doneBytes: -1, stepN: 0, stepTotal: 0, log: []}, 12);
        compare(noTotal.fraction, -1);
        compare(noTotal.detail, "Working");
        const installing = Extras.describe({id: "a", state: "working", phase: "installing", started: 10, moved: 11, totalBytes: 100, doneBytes: 100, stepN: 3, stepTotal: 6, log: []}, 12);
        compare(installing.detail, "Installing (step 3 of 6)");
        compare(installing.fraction, 0.5);
        compare(installing.canCancel, false);
        compare(Extras.describe({id: "a", state: "waiting", phase: "waiting", started: 0, moved: 0, totalBytes: -1, doneBytes: -1, stepN: 0, stepTotal: 0, log: []}, 12).canCancel, false);
    }

    function test_what_the_person_stopped_is_listed_and_unticked() {
        const p = {finished: true, items: [{id: "a", state: "cancelled"}, {id: "b", state: "done"}, {id: "c", state: "failed"}]};
        compare(Extras.cancelled(p), ["a"]);
        compare(Extras.without(["a", "b"], ["a"]), ["b"]);
        compare(Extras.stateLabel("cancelled"), "Stopped");
    }

    function test_the_state_words_are_plain() {
        compare(Extras.stateLabel("waiting"), "Waiting");
        compare(Extras.stateLabel("working"), "Working");
        compare(Extras.stateLabel("done"), "Done");
        compare(Extras.stateLabel("failed"), "Failed");
        compare(Extras.stateLabel("whatever"), "Waiting");
    }

    function test_the_title_of_an_item_is_found_by_its_id() {
        const full = [{id: "chrome", title: "Google Chrome"}];
        compare(Extras.titleOf(full, "chrome"), "Google Chrome");
        compare(Extras.titleOf(full, "ghost"), "ghost");
    }

    function test_the_page_starts_from_what_the_answer_says_among_the_options_it_shows() {
        // the board families are ticked by default (the choice's default is the answer), the proprietary options start empty
        const shown = [{id: "esp32"}, {id: "pico"}];
        compare(Extras.initial(["esp32", "ghost", "chrome"], shown), ["esp32"]);
        compare(Extras.initial([], shown), []);
        compare(Extras.initial(undefined, shown), []);
    }

    function test_what_the_machine_already_has_starts_ticked() {
        // N-306j (seen 2026-12-08): the Web Browser choice installs Firefox through nisse-extras, so the options page found it
        // installed but not in its answer; Next stayed off, and Install Selected would have removed the browser just chosen
        const shown = [{id: "chrome", installed: false}, {id: "firefox", installed: true}, {id: "steam", installed: false}];
        compare(Extras.initial([], shown), ["firefox"]);
        compare(Extras.initial(["steam"], shown), ["firefox", "steam"]);
        compare(Extras.initial(undefined, shown), ["firefox"]);
    }

    function test_a_pick_that_needs_an_item_ticks_it() {
        // N-901k (Bert, 2026-12-21): he picked Google Chrome as the Web Browser and the Options page listed Chrome with its box NOT ticked,
        // though the page says unticking removes it. What an earlier pick needs is ticked: the option's `needs` names the catalog item.
        const browser = {id: "browser", kind: "enum", effective: "chrome", options: [
            {value: "chromium", needs: ""}, {value: "firefox", needs: "firefox"}, {value: "chrome", needs: "chrome"}]};
        compare(Extras.needed([browser]), ["chrome"]);
        compare(Extras.needed([{id: "browser", kind: "enum", effective: "chromium", options: browser.options}]), [], "an option that needs nothing");
        compare(Extras.needed([{id: "browser", kind: "enum", effective: "firefox", options: browser.options}]), ["firefox"]);
        const shown = [{id: "chrome", installed: false}, {id: "firefox", installed: false}, {id: "steam", installed: false}];
        compare(Extras.initial([], shown, ["chrome"]), ["chrome"], "ticked although it is not installed (yet)");
        compare(Extras.initial(["steam"], shown, ["chrome"]), ["chrome", "steam"], "in the catalog's order, beside what the answer says");
        compare(Extras.initial([], shown, ["ghost"]), [], "an item this page does not show is left out");
        compare(Extras.initial([], shown), [], "no pick, nothing needed");
    }

    function test_only_the_picked_option_of_a_choice_counts_and_other_kinds_need_nothing() {
        const browser = {id: "browser", kind: "enum", effective: "chrome", options: [{value: "chrome", needs: "chrome"}, {value: "firefox", needs: "firefox"}]};
        compare(Extras.needed([browser, {id: "ssh", kind: "bool", effective: true}, {id: "extras", kind: "multi", effective: ["steam"]}]), ["chrome"]);
        compare(Extras.needed([{id: "browser", kind: "enum", effective: "ghost", options: browser.options}]), [], "a value no option has");
        compare(Extras.needed([]), []);
        compare(Extras.needed(undefined), []);
    }

    function test_what_is_installed_is_what_the_machine_has() {
        compare(Extras.installedIds([{id: "a", installed: true}, {id: "b", installed: false}, {id: "c", installed: true}]), ["a", "c"]);
    }

    function test_the_options_of_one_menu() {
        const all = [{id: "chrome", group: "extras"}, {id: "esp32", group: "boards"}, {id: "steam", group: "extras"}];
        compare(Extras.inGroup(all, "boards").map(i => i.id), ["esp32"]);
        compare(Extras.inGroup(all, "extras").map(i => i.id), ["chrome", "steam"]);
    }
}
