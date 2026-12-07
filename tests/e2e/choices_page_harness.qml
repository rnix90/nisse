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

    // the ScrollView's own Flickable
    function flickable() {
        return loader.item.contentItem.contentItem;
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
        var all = texts(f.contentItem, []);
        var bottom = 0;
        var names = [];
        for (var i = 0; i < all.length; ++i) {
            bottom = Math.max(bottom, all[i].mapToItem(f.contentItem, 0, all[i].height).y);
            names.push(all[i].text);
        }
        console.warn(tag + " view=" + Math.round(f.height) + " content=" + Math.round(f.contentHeight) + " bottom=" + Math.round(bottom)
                    + " y=" + Math.round(f.contentY) + " texts=" + names.join("|") + " helps=" + helps(f.contentItem, []).join("|"));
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
