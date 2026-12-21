// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

.pragma library

// The options page's logic (N-507d, docs/proprietary-options.md), kept out of the QML so that qmltestrunner can test it.

// What the root helper takes: the ticked ids joined by commas, in the catalog's order. nisse-extras reports what is installed in that order
// and the engine compares the report with the answer as text, so the answer has to be in it too.
function answer(items, ticked) {
    return items.filter(i => ticked.indexOf(i.id) >= 0).map(i => i.id).join(",");
}

// The ticks after one change. The list given is never changed.
function toggled(ticked, id, on) {
    const has = ticked.indexOf(id) >= 0;
    if (on && !has) {
        return ticked.concat([id]);
    }
    if (!on && has) {
        return ticked.filter(x => x !== id);
    }
    return ticked.slice();
}

function same(a, b) {
    return a.slice().sort().join(",") === b.slice().sort().join(",");
}

function counts(progress) {
    const n = {done: 0, working: 0, waiting: 0, failed: 0};
    for (const i of progress.items) {
        n[i.state] = (n[i.state] || 0) + 1;
    }
    return n;
}

function failures(progress) {
    return progress.items.filter(i => i.state === "failed");
}

// Nothing moving for this long: the page asks whether it is still working or stuck (N-901l).
var STALL_SECONDS = 60;

function formatBytes(n) {
    const mb = n / (1024 * 1024);
    if (mb >= 1024) {
        return (mb / 1024).toFixed(1) + " GB";
    }
    return (n === 0 ? "0" : mb.toFixed(1)) + " MB";
}

function formatElapsed(seconds) {
    const s = Math.max(0, Math.floor(seconds));
    if (s >= 3600) {
        return Math.floor(s / 3600) + " h " + Math.floor((s % 3600) / 60) + " min";
    }
    if (s >= 60) {
        return Math.floor(s / 60) + " min " + (s % 60) + " s";
    }
    return s + " s";
}

// What the page shows for one item of the progress file at time `now` (unix seconds).
function describe(item, now) {
    const working = item.state === "working";
    let fraction = -1;
    let detail = working ? "Working" : stateLabel(item.state);
    if (working && item.phase === "downloading" && item.totalBytes > 0) {
        const done = Math.min(item.doneBytes, item.totalBytes);
        fraction = done / item.totalBytes;
        detail = "Downloading " + formatBytes(done) + " of " + formatBytes(item.totalBytes) + (item.stepTotal > 0 ? " (package " + item.stepN + " of " + item.stepTotal + ")" : "");
    } else if (working && item.phase === "downloading") {
        detail = "Downloading";
    } else if (working && item.phase === "installing") {
        detail = "Installing" + (item.stepTotal > 0 ? " (step " + item.stepN + " of " + item.stepTotal + ")" : "");
        fraction = item.stepTotal > 0 ? item.stepN / item.stepTotal : -1;
    }
    return {
        detail: detail,
        fraction: fraction,
        elapsed: working && item.started > 0 ? formatElapsed(now - item.started) : "",
        stalled: working && item.started > 0 && now - item.moved >= STALL_SECONDS,
        // stopping rpm in the middle of a transaction is not safe: the install ignores a cancel then, so the page does not offer one
        canCancel: working && item.phase !== "installing"
    };
}

function cancelled(progress) {
    return progress.items.filter(i => i.state === "cancelled").map(i => i.id);
}

function without(ids, remove) {
    return ids.filter(i => remove.indexOf(i) < 0);
}

function stateLabel(state) {
    switch (state) {
    case "cancelled":
        return "Stopped";
    case "working":
        return "Working";
    case "done":
        return "Done";
    case "failed":
        return "Failed";
    default:
        return "Waiting";
    }
}

function titleOf(items, id) {
    const found = items.find(i => i.id === id);
    return found ? found.title : id;
}

// The ticks a page starts from: what the answer says (the choice's default is the answer until one is given), and what the machine already
// has (N-306j: the Web Browser choice installs Firefox or Chrome through nisse-extras too, and an unticked installed option would be a
// pending removal), among the options it shows, in their order.
// and what an earlier pick needs (N-901k): the page ticks it even when it is not installed yet.
function initial(effective, items, needed) {
    const wanted = effective || [];
    const required = needed || [];
    return items.filter(i => wanted.indexOf(i.id) >= 0 || i.installed || required.indexOf(i.id) >= 0).map(i => i.id);
}

// The catalog items the answers already given need (N-901k, Bert 2026-12-21: anything a previous selection requires is ticked by default on the
// following screens): for each choice with options, the picked option's `needs`. The manifests say it (choice-browser.toml: Google Chrome needs chrome).
function needed(choices) {
    const found = [];
    for (const c of (choices || [])) {
        if (c.kind !== "enum" || !c.options) {
            continue;
        }
        const picked = c.options.find(o => o.value === c.effective);
        if (picked && picked.needs && found.indexOf(picked.needs) < 0) {
            found.push(picked.needs);
        }
    }
    return found;
}

function installedIds(items) {
    return items.filter(i => i.installed).map(i => i.id);
}

function inGroup(items, group) {
    return items.filter(i => i.group === group);
}
