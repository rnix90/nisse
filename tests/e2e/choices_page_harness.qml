// SPDX-License-Identifier: GPL-2.0-or-later
// A window the size of the wizard's page area that loads one of its pages, reports how far it can scroll and what is on it,
// scrolls to the end and saves a picture (tests/e2e/test_nisse_setup_choices_page.sh fills in the three placeholders).
import QtQuick
import QtQuick.Window
import QtQuick.Controls

Window {
    id: win
    width: 480
    height: @HEIGHT@
    visible: true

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
    // every item under ITEM that shows text (headings, radio buttons, switches, labels)
    function texts(item, out) {
        if (!item) {
            return out;
        }
        if (typeof item.text === "string" && item.text.length > 0 && item.visible) {
            out.push(item);
        }
        for (var i = 0; i < item.children.length; ++i) {
            texts(item.children[i], out);
        }
        return out;
    }
    // the explanations behind help buttons (N-518a: Kirigami.ContextualHelpButton's toolTipText), visible buttons only
    function helps(item, out) {
        if (!item) {
            return out;
        }
        if (typeof item.toolTipText === "string" && item.toolTipText.length > 0 && item.visible) {
            out.push(item.toolTipText);
        }
        for (var i = 0; i < item.children.length; ++i) {
            helps(item.children[i], out);
        }
        return out;
    }
    function report(tag) {
        var f = flickable();
        // the words and the help texts of the whole page (the taskbar page keeps its heading and search above its list); the scroll
        // measures are the scroller's own content
        var all = texts(loader.item.contentItem, []);
        var bottom = 0;
        var names = [];
        for (var i = 0; i < all.length; ++i) {
            if (inside(all[i], f.contentItem)) {
                bottom = Math.max(bottom, all[i].mapToItem(f.contentItem, 0, all[i].height).y);
            }
            names.push(all[i].text);
        }
        console.warn(tag + " view=" + Math.round(f.height) + " content=" + Math.round(f.contentHeight) + " bottom=" + Math.round(bottom)
                    + " y=" + Math.round(f.contentY) + " texts=" + names.join("|") + " helps=" + helps(loader.item.contentItem, []).join("|"));
    }

    Timer {
        interval: 4000
        running: true
        onTriggered: {
            win.report("TOP");
            var f = win.flickable();
            f.contentY = Math.max(0, f.contentHeight - f.height);
            f.returnToBounds();
            end.start();
        }
    }
    Timer {
        id: end
        interval: 1500
        onTriggered: {
            win.report("END");
            bg.grabToImage(function (r) {
                r.saveToFile("@OUT@");
                Qt.quit();
            });
        }
    }
}
