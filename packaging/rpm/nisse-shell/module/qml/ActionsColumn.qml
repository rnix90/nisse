// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Layouts
import Nisse.Shell

// The Actions column (N-940): the person's widgets stacked, each a folder found by the widget loader. `chosen` false means every widget's own default; once the person
// picks widgets, `enabledIds` is the list and `widgetsChosen` tells the containment to remember it.
ColumnLayout {
    id: root
    property var loader
    property var apps
    // The person's "Change This" requests and their Keep? prompt; the daemon's unless a test gives one
    property ChangeController change: ChangeController {}
    readonly property bool keepBarShown: keepBar.shown
    // What the daemon keeps and a paired phone shares (N-940d); it stands before the shell's own setting
    property WidgetChoices shared: WidgetChoices {}
    property bool chosen: false
    property var enabledIds: []
    property var widgetList: loader ? loader.widgets() : []
    property string section: "actions"
    signal widgetsChosen(var ids)

    function isOn(w) {
        var kept = shared.choices[w.id]
        return kept !== undefined ? kept : chosen ? enabledIds.indexOf(w.id) >= 0 : w.enabledByDefault
    }
    function choose(id, on) {
        var ids = []
        for (var i = 0; i < widgetList.length; ++i) {
            var w = widgetList[i]
            var shown = w.id === id ? on : isOn(w)
            if (shown)
                ids.push(w.id)
        }
        widgetsChosen(ids)
        shared.choose(id, on)
    }

    Connections {
        target: root.loader
        function onChanged() { root.widgetList = root.loader.widgets() }
    }
    Connections {
        target: root.change
        // the new version is live: read the folder again, and if something in it cannot be used the old version comes back at once
        function onShown() {
            if (root.change.section !== "widgets")
                return // a change to the look is the Applications column's to check
            root.loader.reload()
            if (root.loader.problems().length > 0)
                root.change.reportLoadProblem()
        }
        function onSettled() { root.loader.reload() }
    }

    spacing: Theme.gap

    SectionHeading {
        Layout.fillWidth: true
        title: "Actions"
        onChangeRequested: box.visible ? box.closed() : box.open()
    }
    ChangeThisBox {
        id: box
        Layout.fillWidth: true
        section: "actions"
        onSubmitted: text => root.change.request("widgets", text)
    }
    KeepBar {
        id: keepBar
        Layout.fillWidth: true
        change: root.change
        sections: ["widgets"]
    }
    NisseButton {
        id: pick
        text: picker.visible ? "Hide Widget List" : "Choose Widgets"
        onClicked: picker.visible = !picker.visible
    }
    Flow {
        id: picker
        visible: false
        Layout.fillWidth: true
        spacing: Theme.gap
        Repeater {
            model: root.widgetList
            delegate: QQC.CheckBox {
                required property var modelData
                text: modelData.title
                checked: root.isOn(modelData)
                onToggled: root.choose(modelData.id, checked)
                contentItem: Text {
                    leftPadding: parent.indicator.width + 8
                    text: parent.text
                    color: Theme.text
                    font.pixelSize: Theme.bodySize
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
    Flickable {
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: width
        contentHeight: stack.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        QQC.ScrollBar.vertical: QQC.ScrollBar { id: bar }
        ColumnLayout {
            id: stack
            objectName: "stack"
            // the bar has its own place at the edge: over the widgets it covered the times and the buttons at the right
            width: parent.width - bar.width - Theme.gap / 2
            spacing: Theme.margin
            Repeater {
                model: root.widgetList
                delegate: Loader {
                    id: slot
                    required property var modelData
                    objectName: "widget-" + modelData.id
                    Layout.fillWidth: true
                    active: root.isOn(modelData)
                    visible: active
                    source: modelData.main
                    onLoaded: if (item && root.apps !== undefined) item.apps = root.apps
                    // a widget whose QML has an error is a failed change too
                    onStatusChanged: if (status === Loader.Error) root.change.reportLoadProblem()
                }
            }
        }
    }
}
