// SPDX-License-Identifier: GPL-2.0-or-later
// The welcome tour (N-515): its pages and how the window moves through them. Run by QuickTest, offscreen.
import QtQuick
import QtQuick.Controls
import QtTest
import "../qml"
import "../qml/tour.js" as Tour

TestCase {
    id: tc
    name: "Tour"
    width: 700
    height: 540
    visible: true
    when: windowShown

    Component {
        id: viewComp
        TourView {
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

    function test_the_pages_cover_what_the_ledger_asks_for() {
        var ids = Tour.pages.map(p => p.id);
        compare(ids, ["welcome", "panel", "ai", "backend", "setup", "remote", "about", "done"]);
    }

    // N-902a: the notice Fedora's trademark rules ask for (docs/fedora-trademark-rules.md), where a person sees it, and nowhere is nisse called a Fedora product
    function test_the_about_page_carries_the_fedora_notice_the_link_and_the_attribution() {
        var about = Tour.pages.filter(p => p.id === "about")[0];
        verify(about.body.indexOf("modified Fedora Materials") >= 0, about.body);
        verify(about.body.indexOf("not provided or supported by the Fedora Project") >= 0, about.body);
        verify(about.body.indexOf("https://fedoraproject.org/") >= 0, about.body);
        verify(about.body.indexOf("Red Hat, Inc.") >= 0, about.body);
        verify(about.line.indexOf("not provided or supported by the Fedora Project") >= 0, about.line);
    }

    function test_no_page_calls_nisse_a_fedora_product() {
        for (var i = 0; i < Tour.pages.length; ++i) {
            var t = Tour.pages[i].title + " " + Tour.pages[i].line + " " + Tour.pages[i].body;
            verify(!/Fedora Linux|Fedora-based|Fedora based|based on Fedora/i.test(t), Tour.pages[i].id + ": " + t);
        }
    }

    // N-901n item 2: the tour does not assume one company's AI; Claude Code is named nowhere in it (Claude is one provider in the list)
    function test_the_tour_does_not_assume_claude() {
        for (var i = 0; i < Tour.pages.length; ++i) {
            var t = Tour.pages[i].title + " " + Tour.pages[i].line + " " + Tour.pages[i].body + " " + (Tour.pages[i].action || "");
            verify(!/Claude Code/.test(t), Tour.pages[i].id + ": " + t);
        }
    }

    // N-708: the first-boot way to the setup from a description; it never promises to take a password
    function test_the_setup_page_points_to_settings_and_keeps_passwords_out() {
        var setup = Tour.pages.filter(p => p.id === "setup")[0];
        verify(setup.body.indexOf("Settings") >= 0, setup.body);
        verify(setup.body.indexOf("password box") >= 0, setup.body);
    }

    function test_every_title_is_headline_case_and_every_body_is_sentences() {
        for (var i = 0; i < Tour.pages.length; ++i) {
            var p = Tour.pages[i];
            verify(p.title.length > 0 && p.title.length <= 40, p.id);
            var words = p.title.split(" ");
            for (var w = 0; w < words.length; ++w) {
                var word = words[w];
                var small = ["to", "of", "in", "the", "a", "and"].indexOf(word) >= 0 && w > 0;
                verify(small || word === "nisse" || word[0] === word[0].toUpperCase(), p.id + ": " + word);
            }
            verify(/[.?!:]$/.test(p.body), p.id + " body ends with punctuation");
            verify(!/[^\x20-\x7e]/.test(p.title + p.body), p.id + " is ASCII");
        }
    }

    // N-518a (Bert, 2026-12-06): on screen one short line; the rest behind More Info
    function test_every_page_has_one_short_line_ending_with_punctuation() {
        for (var i = 0; i < Tour.pages.length; ++i) {
            var p = Tour.pages[i];
            verify(p.line && p.line.length <= 70, p.id + " line: " + p.line);
            verify(/[.?!:]$/.test(p.line), p.id + " line ends with punctuation");
            verify(!/[^\x20-\x7e]/.test(p.line), p.id + " line is ASCII");
            verify(p.body.length > p.line.length, p.id + ": More Info adds something");
        }
    }

    function test_the_paragraph_is_behind_more_info_and_closes_again_on_the_next_page() {
        var v = createTemporaryObject(viewComp, tc);
        compare(find(v, "line").text, Tour.pages[0].line);
        verify(!find(v, "body").visible, "the paragraph is not shown at first");
        var more = find(v, "moreButton");
        verify(more.visible);
        compare(more.text, "More Info");
        mouseClick(more);
        verify(find(v, "body").visible);
        compare(find(v, "body").text, Tour.pages[0].body);
        compare(more.text, "Less Info");
        mouseClick(find(v, "nextButton"));
        compare(find(v, "line").text, Tour.pages[1].line);
        verify(!find(v, "body").visible, "a new page starts short again");
    }

    function test_the_panels_tabs_are_named_as_the_panel_names_them() {
        var panel = Tour.pages[1].body;
        verify(panel.indexOf("Approvals") >= 0 && panel.indexOf("Settings") >= 0 && panel.indexOf("Audit Log") >= 0);
    }

    function test_next_and_back_stay_inside_the_pages() {
        compare(Tour.next(0), 1);
        compare(Tour.back(0), 0);
        compare(Tour.next(Tour.count() - 1), Tour.count() - 1);
        compare(Tour.nextLabel(0), "Next");
        compare(Tour.nextLabel(Tour.count() - 1), "Finish");
    }

    function test_the_window_starts_on_the_welcome_page_with_the_sticker() {
        var v = createTemporaryObject(viewComp, tc);
        compare(find(v, "title").text, "Welcome to nisse");
        verify(find(v, "sticker").visible);
        verify(!find(v, "backButton").enabled);
        verify(find(v, "skipButton").visible);
        verify(!find(v, "actionButton").visible);
    }

    function test_next_goes_through_every_page_and_finish_closes() {
        var v = createTemporaryObject(viewComp, tc);
        var done = 0;
        v.finished.connect(function () { done++ });
        for (var i = 1; i < Tour.count(); ++i) {
            find(v, "nextButton").clicked();
            compare(find(v, "title").text, Tour.pages[i].title);
            verify(find(v, "backButton").enabled);
        }
        compare(find(v, "nextButton").text, "Finish");
        verify(!find(v, "skipButton").visible, "nothing to skip on the last page");
        compare(done, 0);
        find(v, "nextButton").clicked();
        compare(done, 1);
    }

    function test_back_returns() {
        var v = createTemporaryObject(viewComp, tc);
        find(v, "nextButton").clicked();
        find(v, "backButton").clicked();
        compare(find(v, "title").text, "Welcome to nisse");
    }

    function test_skip_finishes_at_once() {
        var v = createTemporaryObject(viewComp, tc);
        var done = 0;
        v.finished.connect(function () { done++ });
        find(v, "skipButton").clicked();
        compare(done, 1);
    }

    function test_only_the_ai_page_has_the_setup_button_and_it_asks_for_the_window() {
        var v = createTemporaryObject(viewComp, tc, {index: 2});
        var asked = 0;
        v.openClaudeSetupRequested.connect(function () { asked++ });
        verify(find(v, "actionButton").visible);
        compare(find(v, "actionButton").text, "Set Up Your AI");
        find(v, "actionButton").clicked();
        compare(asked, 1);
        v.index = 3;
        verify(!find(v, "actionButton").visible);
    }

    function test_the_dots_show_the_current_page() {
        var v = createTemporaryObject(viewComp, tc, {index: 3});
        var dots = [];
        function walk(item) {
            if (item.objectName === "dot")
                dots.push(item);
            for (var i = 0; i < item.children.length; ++i)
                walk(item.children[i]);
        }
        walk(v);
        compare(dots.length, Tour.count());
        var cur = dots.filter(d => d.current).length;
        compare(cur, 1);
        verify(dots[3].current);
    }

    // N-901o: at the window's real size (620 x 500) nothing in the view runs into its neighbour or off the bottom, on any page, with the paragraph shut or open
    // (Bert's install notes: the More Info button overlapped the text of the button below it)
    function boxOf(v, name) {
        var item = find(v, name);
        if (!item || !item.visible)
            return null;
        var p = item.mapToItem(v, 0, 0);
        return {name: name, top: p.y, bottom: p.y + item.height, left: p.x, right: p.x + item.width};
    }

    function test_nothing_overlaps_at_the_windows_sizes_data() {
        // the size it opens at, and the smallest the window lets it be
        return [{tag: "opening size", w: 620, h: 500}, {tag: "smallest", w: 520, h: 0}];
    }

    function test_nothing_overlaps_at_the_windows_sizes(data) {
        var v = createTemporaryObject(viewComp, tc, {width: data.w, height: data.h > 0 ? data.h : 400});
        // the window never goes below what the view needs (Tour.qml: minimumHeight), and that stays a compact window
        verify(v.implicitHeight <= 500, "the view needs " + v.implicitHeight)
        v.height = Math.max(v.height, v.implicitHeight)
        // the paragraph scrolls inside its box: the box is what must not meet its neighbours, not the whole text inside it
        var order = ["title", "line", "bodyScroll", "moreButton", "actionButton", "backButton"];
        for (var page = 0; page < Tour.count(); ++page) {
            for (var more = 0; more < 2; ++more) {
                v.index = page;
                v.more = more === 1;
                wait(30);
                var boxes = order.map(n => boxOf(v, n)).filter(b => b !== null);
                for (var i = 0; i < boxes.length; ++i) {
                    verify(boxes[i].bottom <= v.height, "page " + page + " more=" + v.more + ": " + boxes[i].name + " runs off the bottom (" + boxes[i].bottom + ")");
                    for (var j = i + 1; j < boxes.length; ++j)
                        verify(boxes[i].bottom <= boxes[j].top + 0.5 || boxes[j].bottom <= boxes[i].top + 0.5 || boxes[i].right <= boxes[j].left || boxes[j].right <= boxes[i].left,
                               "page " + page + " more=" + v.more + ": " + boxes[i].name + " overlaps " + boxes[j].name);
                }
            }
        }
    }
}
