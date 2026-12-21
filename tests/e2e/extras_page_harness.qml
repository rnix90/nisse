// SPDX-License-Identifier: GPL-2.0-or-later
// A window that loads the nisse-setup options page (N-507d), plays a person ticking, reading terms, accepting, cancelling and pressing Install
// Selected, reports what the page did and saves pictures (tests/e2e/test_nisse_setup_extras_page.sh fills in the placeholders).
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: win
    width: @W@
    height: @H@
    visible: true
    color: "#ece8df"

    // the attached Overlay property can only be read from inside an item
    Item {
        id: probe
        function overlay() {
            return Overlay.overlay;
        }
    }

    // inside the grabbed item, so that the picture has the background (the window's own color is not part of a grab)
    Rectangle {
        id: bg
        anchors.fill: parent
        color: "#ece8df"

        Item {
            id: loader
            anchors.fill: parent
            property var item: null
            // as the wizard does it: the page object is made with no parent, and only its contentItem goes on screen
            Component.onCompleted: {
                item = Qt.createComponent("file://@PAGE@").createObject(null);
                item.contentItem.parent = loader;
            }
        }
    }

    function find(item, name, out) {
        if (!item) {
            return out;
        }
        if (item.objectName === name) {
            out.push(item);
        }
        for (var i = 0; i < item.children.length; ++i) {
            find(item.children[i], name, out);
        }
        return out;
    }
    function boxes() {
        return find(loader.item.contentItem, "optionBox", []);
    }
    function one(name) {
        var r = find(loader.item.contentItem, name, []);
        return r.length > 0 ? r[0] : null;
    }
    function dialog() {
        // the dialog is a child of the module, not of an item
        for (var i = 0; i < loader.item.beside.length; ++i) {
            if (loader.item.beside[i].objectName === "termsDialog") {
                return loader.item.beside[i];
            }
        }
        return null;
    }
    // a grab needs an item made in QML: the page (loader) for the page, the overlay for the dialog that is open over it
    function snap(path, item) {
        var started = item.grabToImage(function (result) {
            console.info("GRAB " + path + " saved=" + result.saveToFile(path) + " size=" + result.image.width + "x" + result.image.height);
        });
        console.info("GRAB started=" + started + " item=" + item + " size=" + item.width + "x" + item.height);
    }

    property int step: 0
    Timer {
        interval: 900
        running: true
        repeat: true
        onTriggered: {
            var p = loader.item;
            var b = win.boxes();
            switch (win.step++) {
            case 0:
                console.info("STATE1 available=" + p.available + " options=" + b.length + " ticked=" + p.ticked.length + " next=" + p.nextEnabled
                             + " pending=" + p.pending + " title=" + b[0].text + " tickedIds=" + p.ticked.join("|"));
                break;
            case 1: // an option with an open license: ticking is enough
                b[0].click();
                break;
            case 2:
                console.info("STATE2 ticked=" + p.ticked.join("|") + " pending=" + p.pending + " next=" + p.nextEnabled + " installEnabled=" + win.one("installButton").enabled);
                break;
            case 3: // one that carries a license: the terms come first and it is not ticked yet
                b[3].click();
                break;
            case 4:
                console.info("STATE3 asking=" + (p.asking ? p.asking.id : "none") + " tickedHasChrome=" + (p.ticked.indexOf("chrome") >= 0)
                             + " dialogVisible=" + win.dialog().visible + " title=" + win.dialog().title + " boxChecked=" + b[3].checked);
                // the terms wrap to the box: nothing to scroll sideways
                console.info("FIT3 over=" + Math.ceil(win.dialog().contentItem.contentWidth - win.dialog().contentItem.availableWidth));
                win.snap("@TERMS@", win.dialog().contentItem);
                break;
            case 5:
                win.dialog().accept();
                break;
            case 6:
                console.info("STATE4 tickedHasChrome=" + (p.ticked.indexOf("chrome") >= 0) + " boxChecked=" + b[3].checked + " dialogVisible=" + win.dialog().visible);
                b[6].click(); // the NVIDIA driver: ask, then say no
                break;
            case 7:
                console.info("STATE5 asking=" + (p.asking ? p.asking.id : "none") + " warning=" + p.items[6].warning.length);
                win.dialog().reject();
                break;
            case 8:
                console.info("STATE6 tickedHasNvidia=" + (p.ticked.indexOf("nvidia") >= 0) + " boxChecked=" + b[6].checked + " dialogVisible=" + win.dialog().visible
                             + " ticked=" + p.ticked.join("|"));
                b[1].click(); // read the terms of one with an open license: Read Terms, then close
                p.showTerms(p.items[1], false);
                break;
            case 9:
                console.info("STATE7 reading=" + (p.reading ? p.reading.id : "none") + " dialogVisible=" + win.dialog().visible + " tickedHasCodecs=" + (p.ticked.indexOf("codecs") >= 0));
                win.dialog().close();
                break;
            case 10: // Install Selected: there is no root helper in this test, so the answer fails, which shows the failure path
                console.info("STATE8 installing-before=" + p.installing);
                win.one("installButton").clicked();
                break;
            case 11:
                console.info("STATE9 installing=" + p.installing + " failed=" + p.failed + " pending=" + p.pending + " next=" + p.nextEnabled
                             + " progressItems=" + p.progress.items.length + " finished=" + p.progress.finished);
                win.snap("@OUT@", bg);
                break;
            case 12: // N-901l: an item downloading, nothing moved for 80 seconds, one waiting
                p.now = 5000;
                p.progress = ({finished: false, reboot: false, items: [
                    {id: p.items[0].id, state: "working", message: "Installing", phase: "downloading", started: 4900, moved: 4920, totalBytes: 55574528, doneBytes: 27787264,
                     stepN: 2, stepTotal: 46, log: ["[ 2/46] mlt-0:7.36.1 100% | 1.0 MiB/s | 3.1 MiB | 00m03s", "Running transaction"]},
                    {id: p.items[1].id, state: "waiting", message: "", phase: "waiting", started: 0, moved: 0, totalBytes: -1, doneBytes: -1, stepN: 0, stepTotal: 0, log: []}]});
                break;
            case 13:
                var bar = win.one("itemBar");
                console.info("LIVE1 bar=" + (bar && bar.visible) + " value=" + (bar ? bar.value : -1) + " indeterminate=" + (bar ? bar.indeterminate : "none")
                             + " detail=" + win.one("itemDetail").text + " stall=" + win.one("stallRow").visible + " cancel=" + win.one("cancelButton").visible
                             + " log=" + win.one("logText").visible);
                win.one("logButton").clicked();
                win.one("cancelButton").clicked();
                break;
            case 14:
                console.info("LIVE2 log=" + win.one("logText").visible + " logText=" + win.one("logText").text.replace(/\n/g, " / ") + " buttonText=" + win.one("logButton").text);
                win.snap("@LIVE@", bg);
                break;
            case 15: // not stuck: it moved 10 seconds ago, and it is installing, which cannot be cancelled
                p.progress = ({finished: false, reboot: false, items: [
                    {id: p.items[0].id, state: "working", message: "Installing", phase: "installing", started: 4900, moved: 4990, totalBytes: 100, doneBytes: 100,
                     stepN: 3, stepTotal: 6, log: []}]});
                break;
            case 16:
                console.info("LIVE3 detail=" + win.one("itemDetail").text + " stall=" + win.one("stallRow").visible + " cancel=" + win.one("cancelButton").visible);
                Qt.quit();
                break;
            }
        }
    }
}
