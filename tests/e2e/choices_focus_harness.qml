// SPDX-License-Identifier: GPL-2.0-or-later
// N-306h: one of the wizard's pages in a low window. Gives the keyboard focus, as Tab does, to the lowest control and then
// to the highest, and reports where each ends up in the page area (tests/e2e/test_nisse_setup_choices_page.sh fills in the
// placeholders).
import QtQuick
import QtQuick.Window
import QtQuick.Controls

Window {
    id: win
    width: 480
    height: @HEIGHT@
    visible: true

    property int step: 0
    property var controls: []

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

    function find(item, name) {
        if (!item) {
            return null;
        }
        if (item.objectName === name) {
            return item;
        }
        for (var i = 0; i < item.children.length; ++i) {
            var r = find(item.children[i], name);
            if (r) {
                return r;
            }
        }
        return null;
    }
    // the page's scroller: the ScrollView's own Flickable, or (N-901i) the taskbar page's one list, which fills the page under a fixed header
    function flickable() {
        var c = loader.item.contentItem;
        if (c.contentItem && c.contentItem.contentHeight !== undefined) {
            return c.contentItem;
        }
        return find(c, "appList");
    }
    function inside(item, ancestor) {
        while (item && item !== ancestor) {
            item = item.parent;
        }
        return item === ancestor;
    }
    function place(item) {
        return item.mapToItem(flickable().contentItem, 0, 0).y;
    }
    // everything Tab stops at inside the page, highest first
    function stops() {
        var found = [];
        var first = win.contentItem.nextItemInFocusChain(true);
        var item = first;
        for (var i = 0; item && i < 500; ++i) {
            // (the taskbar page's list is itself the one Tab stop, and it scrolls to its focused row)
            if (item === flickable() || inside(item, flickable().contentItem)) {
                found.push(item);
            }
            item = item.nextItemInFocusChain(true);
            if (item === first) {
                break;
            }
        }
        found.sort(function (a, b) {
            return place(a) - place(b);
        });
        return found;
    }
    function report(tag, item) {
        var f = flickable();
        var top = item.mapToItem(f, 0, 0).y;
        console.warn(tag + " stops=" + controls.length + " view=" + Math.round(f.height) + " at=" + Math.round(place(item) + item.height) + " top=" + Math.round(top)
                    + " bottom=" + Math.round(top + item.height) + " focused=" + item.activeFocus);
    }

    Timer {
        interval: 2500
        running: true
        repeat: true
        onTriggered: {
            switch (win.step++) {
            case 0:
                win.requestActivate();
                win.controls = win.stops();
                if (win.controls.length === 0) {
                    console.warn("NONE");
                    Qt.quit();
                    break;
                }
                win.controls[win.controls.length - 1].forceActiveFocus(Qt.TabFocusReason);
                break;
            case 1:
                win.report("LAST", win.controls[win.controls.length - 1]);
                win.controls[0].forceActiveFocus(Qt.BacktabFocusReason);
                break;
            case 2:
                win.report("FIRST", win.controls[0]);
                Qt.quit();
                break;
            }
        }
    }
}
