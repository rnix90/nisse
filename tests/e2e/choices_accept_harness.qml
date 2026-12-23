// SPDX-License-Identifier: GPL-2.0-or-later
// N-621: on the wizard's choices page an option that carries terms (the Eye choice's Local Model) asks for Accept before
// it is applied (tests/e2e/test_nisse_setup_choices_page.sh fills in the two placeholders).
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

    // every radio button with this text, in page order
    function radios(item, text, out) {
        if (!item) {
            return out;
        }
        if (item.text === text && typeof item.checked === "boolean") {
            out.push(item);
        }
        for (var i = 0; i < item.children.length; ++i) {
            radios(item.children[i], text, out);
        }
        return out;
    }
    // the Eye is the last choice with a Local Model button: the AI provider choice (before it) has one too (N-921g)
    function radio(item, text) {
        var all = radios(item, text, []);
        return all.length > 0 ? all[all.length - 1] : null;
    }
    function dialog() {
        for (var i = 0; i < loader.item.beside.length; ++i) {
            if (loader.item.beside[i].objectName === "termsDialog") {
                return loader.item.beside[i];
            }
        }
        return null;
    }
    function state(tag) {
        var flick = loader.item.contentItem.contentItem.contentItem;
        var d = dialog();
        console.warn(tag + " local=" + radio(flick, "Local Model").checked + " claude=" + radio(flick, "Cloud Model").checked
                     + " dialog=" + (d ? d.visible : "none") + " title=" + (d ? d.title : "")
                     // the terms wrap to the box: nothing to scroll sideways
                     + " over=" + (d && d.visible ? Math.ceil(d.contentItem.contentWidth - d.contentItem.availableWidth) : 0));
    }
    function press(text) {
        radio(loader.item.contentItem.contentItem.contentItem, text).click();
    }

    Timer {
        interval: 1500
        running: true
        repeat: true
        onTriggered: {
            switch (win.step++) {
            case 1:
                win.state("A1");
                win.press("Local Model");
                break;
            case 2:
                win.state("A2");
                if (win.dialog()) {
                    // the whole window, so that the title, Accept and Cancel are in the picture
                    win.contentItem.grabToImage(function (r) {
                        r.saveToFile("@OUT@");
                    });
                }
                break;
            case 3:
                if (win.dialog()) {
                    win.dialog().reject();
                }
                break;
            case 4:
                win.state("A3");
                win.press("Local Model");
                break;
            case 5:
                console.warn("ACCEPTING");
                if (win.dialog()) {
                    win.dialog().accept();
                }
                break;
            case 6:
                win.state("A4");
                Qt.quit();
                break;
            }
        }
    }
}
