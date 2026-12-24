// SPDX-License-Identifier: GPL-2.0-or-later
// The title-bar watch button (ledger N-940b). nisse's Breeze (plasma-breeze-nisse) draws the title bar's "on all desktops" pin as a magnifying glass with a sparkle: grey
// until the window's app is watched, the Ember accent after. Pressing it asks KWin to put the window on all desktops; this script turns that into WatchApp (or UnwatchApp
// for a press on a lit button) on the nisse daemon, and keeps every window's button in step with the watch list (a window of a watched app is "on all desktops"; one of an
// app taken off the list is back on its own desktop). Only windows with a desktop file name, which is how the watch list names an app, take part: for any other window
// the press is undone and nothing is watched.
// The logic is in makeWatcher(workspace, callDBus) so a test can run it with stand-ins; the last lines start it inside KWin.
function makeWatcher(workspace, callDBus) {
    var SERVICE = "org.nisse.Daemon1";
    var PATH = "/org/nisse/Daemon1";
    var watched = [];
    var guarded = false;
    var known = [];

    function appId(w) {
        var name = String(w.desktopFileName || "");
        if (name === "" || !/^[A-Za-z0-9._+-]{1,120}$/.test(name)) {
            return "";
        }
        return name.replace(/\.desktop$/, ""); // the watch list names an app without the ending
    }

    function takesPart(w) {
        return w && w.normalWindow && appId(w) !== "";
    }

    // sets the button to what the watch list says, without it being taken for a press
    function show(w) {
        var want = watched.indexOf(appId(w)) >= 0;
        if (w.onAllDesktops !== want) {
            guarded = true;
            w.onAllDesktops = want;
            guarded = false;
        }
    }

    function showAll() {
        var all = workspace.windowList();
        for (var i = 0; i < all.length; i++) {
            if (takesPart(all[i])) {
                show(all[i]);
            }
        }
    }

    function refresh() {
        callDBus(SERVICE, PATH, SERVICE, "ListWatched", function (reply) {
            var list = [];
            try {
                list = JSON.parse(String(reply));
            } catch (e) {
                list = [];
            }
            watched = list;
            showAll();
        });
    }

    function pressed(w) {
        if (guarded) {
            return;
        }
        if (!takesPart(w)) {
            // a window the watch list cannot name: undo the press
            guarded = true;
            w.onAllDesktops = false;
            guarded = false;
            return;
        }
        var id = appId(w);
        if (w.onAllDesktops === (watched.indexOf(id) >= 0)) {
            return; // the window went to another desktop: the button is as it was
        }
        var method = w.onAllDesktops ? "WatchApp" : "UnwatchApp";
        // back to what the list says until the daemon has changed it: KWin calls nobody back when a call fails, and a button must not claim what is not so
        show(w);
        callDBus(SERVICE, PATH, SERVICE, method, id, refresh);
    }

    function hook(w) {
        if (known.indexOf(w) >= 0 || !w.desktopsChanged) {
            return;
        }
        known.push(w);
        w.desktopsChanged.connect(function () {
            pressed(w);
        });
        if (takesPart(w)) {
            show(w);
        }
    }

    function start() {
        workspace.windowAdded.connect(hook);
        var all = workspace.windowList();
        for (var i = 0; i < all.length; i++) {
            hook(all[i]);
        }
        refresh();
        return refresh;
    }

    return { start: start, refresh: refresh };
}

if (typeof workspace !== "undefined" && typeof callDBus !== "undefined") {
    var nisseWatcher = makeWatcher(workspace, callDBus);
    nisseWatcher.start();
    // another way to change the list (the New Messages widget, asking the AI) shows on the buttons within a few seconds
    var nisseTimer = new QTimer();
    nisseTimer.interval = 5000;
    nisseTimer.timeout.connect(nisseWatcher.refresh);
    nisseTimer.start();
}
