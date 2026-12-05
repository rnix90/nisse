// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../qml"

// Scrolling a page must not change what it passes over (N-306h). The desktop's style turns wheel changes on, so this
// file is also run under that style (CMakeLists.txt).
TestCase {
    id: tc
    name: "wheel"
    when: windowShown
    width: 520
    height: 400
    visible: true

    QtObject {
        id: stub
        property string choices: JSON.stringify([{id: "start", title: "Start", kind: "enum", effective: "a", current: "a",
                                                  options: [{value: "a", title: "A"}, {value: "b", title: "B"}]}])
        property string extras: ""
        property bool failed: false
        property string busy: ""
        property string errorId: ""
        property string error: ""
        property var changes: []
        signal extrasListed()
        function refresh() {}
        function change(id, value) { changes.push([id, value]) }
    }

    Flickable {
        id: page
        anchors.fill: parent
        contentWidth: width
        contentHeight: view.height + 800
        clip: true

        ChoicesView {
            id: view
            width: page.width
            store: stub
        }
    }

    // The arrow keys are the wheel's twin: on a closed drop-down they open it rather than change the choice.
    function test_arrow_keys_on_a_closed_choice_open_it_and_ask_for_nothing() {
        var combo = findChild(view, "combo_start")
        verify(combo)
        stub.changes = []
        combo.forceActiveFocus()
        for (var key of [Qt.Key_Down, Qt.Key_Up, Qt.Key_End, Qt.Key_Home]) {
            keyClick(key)
            tryCompare(combo.popup, "visible", true)
            compare(JSON.stringify(stub.changes), "[]")
            compare(combo.currentIndex, 0)
            combo.popup.close()
            tryCompare(combo.popup, "visible", false)
        }
        // typing picks as the arrows do
        keyClick(Qt.Key_B)
        tryCompare(combo.popup, "visible", true)
        compare(JSON.stringify(stub.changes), "[]")
        compare(combo.currentIndex, 0)
        combo.popup.close()
        tryCompare(combo.popup, "visible", false)
    }

    function test_the_wheel_over_a_choice_asks_for_nothing() {
        var combo = findChild(view, "combo_start")
        verify(combo)
        wait(50)
        mouseWheel(combo, combo.width / 2, combo.height / 2, 0, -120)
        mouseWheel(combo, combo.width / 2, combo.height / 2, 0, -120)
        wait(50)
        compare(JSON.stringify(stub.changes), "[]")
        compare(combo.currentIndex, 0)
        // and the page still scrolls with the pointer over it
        tryVerify(function () { return page.contentY > 0 })
    }
}
