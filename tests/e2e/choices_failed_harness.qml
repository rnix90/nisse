// SPDX-License-Identifier: GPL-2.0-or-later
// N-306h: one of the wizard's pages whose list fails to load the first time it is asked for. Reports what it says, presses
// Try Again and reports again (tests/e2e/test_nisse_setup_choices_page.sh fills in the two placeholders).
import QtQuick
import QtQuick.Window
import QtQuick.Controls

Window {
    id: win
    width: 640
    height: 560
    visible: true

    property int step: 0

    Rectangle {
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

    function shownTexts(item, out) {
        if (!item || !item.visible) {
            return out;
        }
        if (typeof item.text === "string" && item.text.length > 0) {
            out.push(item.text);
        }
        for (var i = 0; i < item.children.length; ++i) {
            shownTexts(item.children[i], out);
        }
        return out;
    }
    function button(item, text) {
        if (!item || !item.visible) {
            return null;
        }
        if (item.text === text && typeof item.click === "function") {
            return item;
        }
        for (var i = 0; i < item.children.length; ++i) {
            var found = button(item.children[i], text);
            if (found) {
                return found;
            }
        }
        return null;
    }
    function state(tag) {
        var page = loader.item;
        var texts = page.contentItem ? shownTexts(page.contentItem, []) : [];
        console.warn(tag + " available=" + page.available + " next=" + page.nextEnabled + " again=" + (button(page.contentItem, "Try Again") !== null)
                     + " texts=" + texts.join("|"));
    }

    Timer {
        interval: 2000
        running: true
        repeat: true
        onTriggered: {
            switch (win.step++) {
            case 0:
                win.state("F1");
                if (win.button(loader.item.contentItem, "Try Again")) {
                    win.contentItem.grabToImage(function (r) {
                        r.saveToFile("@OUT@");
                    });
                }
                break;
            case 1:
                var again = win.button(loader.item.contentItem, "Try Again");
                if (again) {
                    again.click();
                }
                break;
            case 2:
                win.state("F2");
                Qt.quit();
                break;
            }
        }
    }
}
