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
