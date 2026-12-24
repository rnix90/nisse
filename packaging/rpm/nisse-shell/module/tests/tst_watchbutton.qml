// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../../kwin/nisse-watch-button/contents/code/main.js" as Script

// N-940b: the title-bar watch button's logic (the KWin script), run with stand-ins for KWin's window list and for the daemon's D-Bus calls.
TestCase {
    id: tc
    name: "watchbutton"

    property var calls: []
    property var watchedList: []
    property var answer: true
    property var windows: []
    property var addedHandlers: []

    // KWin 6's window: the pin is `onAllDesktops`, and what tells of it is `desktopsChanged`, which also comes when a window goes to another desktop. A stand-in with a
    // signal KWin does not have (`onAllDesktopsChanged`) hid that the real button did nothing until 2026-12-24.
    function makeWindow(name, normal) {
        var w = {desktopFileName: name, normalWindow: normal, _all: false, handlers: []}
        w.desktopsChanged = {connect: function (f) { w.handlers.push(f) }}
        Object.defineProperty(w, "onAllDesktops", {
            get: function () { return w._all },
            set: function (v) {
                if (v !== w._all) {
                    w._all = v
                    w.handlers.forEach(function (h) { h() })
                }
            }
        })
        return w
    }

    function callDBus() {
        var args = Array.prototype.slice.call(arguments)
        var done = args.pop()
        var method = args[3]
        tc.calls.push(method + (args.length > 4 ? ":" + args[4] : ""))
        if (method === "ListWatched")
            done(JSON.stringify(tc.watchedList))
        else if (method === "WatchApp") {
            if (tc.answer) tc.watchedList = tc.watchedList.concat([args[4]])
            done(tc.answer)
        } else if (method === "UnwatchApp") {
            if (tc.answer) tc.watchedList = tc.watchedList.filter(function (a) { return a !== args[4] })
            done(tc.answer)
        }
    }

    function workspaceStub() {
        return {
            windowList: function () { return tc.windows },
            windowAdded: {connect: function (f) { tc.addedHandlers.push(f) }}
        }
    }

    function begin(watched, wins) {
        calls = []
        watchedList = watched
        answer = true
        windows = wins
        addedHandlers = []
        var watcher = Script.makeWatcher(workspaceStub(), callDBus)
        watcher.start()
        return watcher
    }

    function test_the_buttons_follow_the_watch_list_at_the_start() {
        var konsole = makeWindow("org.kde.konsole", true)
        var kate = makeWindow("org.kde.kate", true)
        begin(["org.kde.konsole"], [konsole, kate])
        verify(konsole.onAllDesktops, "a watched app's window is lit")
        verify(!kate.onAllDesktops)
        compare(calls.indexOf("WatchApp:org.kde.konsole"), -1, "showing the state is not a press")
        compare(calls.filter(function (c) { return c.indexOf("WatchApp") === 0 || c.indexOf("UnwatchApp") === 0 }).length, 0)
    }

    function test_a_press_watches_the_app_and_lights_the_button() {
        var kate = makeWindow("org.kde.kate", true)
        begin([], [kate])
        kate.onAllDesktops = true
        verify(calls.indexOf("WatchApp:org.kde.kate") >= 0, calls.join())
        verify(kate.onAllDesktops, "it stays lit")
        compare(watchedList.length, 1)
    }

    function test_a_press_on_a_lit_button_stops_watching() {
        var konsole = makeWindow("org.kde.konsole", true)
        begin(["org.kde.konsole"], [konsole])
        konsole.onAllDesktops = false
        verify(calls.indexOf("UnwatchApp:org.kde.konsole") >= 0, calls.join())
        verify(!konsole.onAllDesktops)
        compare(watchedList.length, 0)
    }

    function test_a_window_the_list_cannot_name_gets_its_press_undone() {
        var odd = makeWindow("", true)
        var dialog = makeWindow("org.kde.kate", false)
        begin([], [odd, dialog])
        odd.onAllDesktops = true
        dialog.onAllDesktops = true
        verify(!odd.onAllDesktops && !dialog.onAllDesktops)
        compare(calls.filter(function (c) { return c.indexOf("WatchApp") === 0 }).length, 0, "nothing is watched")
        var bad = makeWindow("../etc/passwd", true)
        windows = [bad]
        addedHandlers[0](bad)
        bad.onAllDesktops = true
        verify(!bad.onAllDesktops)
        compare(calls.filter(function (c) { return c.indexOf("WatchApp") === 0 }).length, 0, "an odd file name is never sent")
    }

    function test_when_the_daemon_says_no_the_button_goes_back() {
        var kate = makeWindow("org.kde.kate", true)
        begin([], [kate])
        answer = false
        kate.onAllDesktops = true
        verify(!kate.onAllDesktops, "the list did not change, so the button does not stay lit")
    }

    function test_a_window_opened_later_is_lit_when_its_app_is_watched() {
        begin(["org.kde.dolphin"], [])
        var dolphin = makeWindow("org.kde.dolphin", true)
        windows = [dolphin]
        addedHandlers[0](dolphin)
        verify(dolphin.onAllDesktops)
    }

    function test_a_refresh_follows_a_change_made_somewhere_else() {
        var konsole = makeWindow("org.kde.konsole", true)
        var watcher = begin(["org.kde.konsole"], [konsole])
        verify(konsole.onAllDesktops)
        watchedList = []
        watcher.refresh()
        verify(!konsole.onAllDesktops, "taken off the list by the widget: the button goes out")
        compare(calls.filter(function (c) { return c.indexOf("UnwatchApp") === 0 }).length, 0, "and that is not sent back as a press")
        watchedList = ["org.kde.konsole"]
        watcher.refresh()
        verify(konsole.onAllDesktops)
    }

    function test_a_window_sent_to_another_desktop_is_no_press() {
        var kate = makeWindow("org.kde.kate", true)
        begin([], [kate])
        kate.handlers.forEach(function (h) { h() })
        compare(calls.filter(function (c) { return c !== "ListWatched" }).length, 0, calls.join())
    }

    function test_a_daemon_that_does_not_answer_lights_nothing() {
        // KWin calls nobody back when a call fails, so a button lit by the press alone would claim an app is watched (seen 2026-12-24)
        var kate = makeWindow("org.kde.kate", true)
        windows = [kate]
        addedHandlers = []
        var sent = []
        Script.makeWatcher(workspaceStub(), function () { sent.push(arguments[3]) }).start()
        kate.onAllDesktops = true
        verify(sent.indexOf("WatchApp") >= 0)
        verify(!kate.onAllDesktops)
        kate.onAllDesktops = true
        compare(sent.filter(function (m) { return m === "WatchApp" }).length, 2, "and it can be pressed again")
    }

    function test_an_unreadable_list_lights_nothing() {
        var konsole = makeWindow("org.kde.konsole", true)
        calls = []
        windows = [konsole]
        addedHandlers = []
        var broken = function () {
            var args = Array.prototype.slice.call(arguments)
            args.pop()("not json")
        }
        Script.makeWatcher(workspaceStub(), broken).start()
        verify(!konsole.onAllDesktops)
    }
}
