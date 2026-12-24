// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Nisse.Shell

// The Applications column (N-940): every application, icon on the left and the name left-aligned, like a start menu that never closes. Type to narrow the list; Enter
// starts the first match, Down walks the list, Enter starts the one you are on.
ColumnLayout {
    id: root
    property var apps
    // The person's "Change This" requests and their Keep? prompt; the daemon's unless one is given (the containment gives one to both columns)
    property ChangeController change: ChangeController {}
    readonly property bool keepBarShown: keepBar.shown

    function focusFilter() {
        filter.forceActiveFocus()
        filter.selectAll()
    }

    // Puts a typed character in the filter (the desktop forwards the first key a person types)
    function typeInto(text) {
        filter.text += text
        filter.cursorPosition = filter.text.length
    }

    spacing: Theme.gap

    SectionHeading {
        Layout.fillWidth: true
        title: "Applications"
        onChangeRequested: box.visible ? box.closed() : box.open()
    }
    // Level 2 of Change This (N-940g): the look and layout of the columns, one look file in the "layout" section
    ChangeThisBox {
        id: box
        Layout.fillWidth: true
        section: "the look"
        hint: "What to Change About the Look"
        onSubmitted: text => root.change.request("layout", text)
    }
    KeepBar {
        id: keepBar
        Layout.fillWidth: true
        change: root.change
        sections: ["layout"]
    }
    Connections {
        target: root.change
        // the new look is live: read the file again, and if it cannot be used the old version comes back at once
        function onShown() {
            if (root.change.section !== "layout")
                return
            Look.reload()
            if (Look.problem !== "")
                root.change.reportLoadProblem()
        }
        function onSettled() { Look.reload() }
    }
    QQC.TextField {
        id: filter
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.target
        placeholderText: "Type to Filter"
        color: Theme.text
        placeholderTextColor: Theme.muted
        font.pixelSize: Theme.bodySize
        selectByMouse: true
        Accessible.name: "Filter Applications"
        background: Rectangle {
            radius: 6
            color: Theme.surface
            border.width: filter.activeFocus ? 2 : 1
            border.color: filter.activeFocus ? Theme.outline : Theme.divider
        }
        onTextChanged: if (root.apps) root.apps.filter = text
        onAccepted: if (root.apps && list.count > 0) root.apps.launch(0)
        Keys.onDownPressed: {
            list.forceActiveFocus()
            list.currentIndex = 0
        }
        Keys.onEscapePressed: clear()
    }
    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.apps
        currentIndex: -1
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        Accessible.role: Accessible.List
        Accessible.name: "Applications"
        Keys.onReturnPressed: if (currentIndex >= 0) root.apps.launch(currentIndex)
        Keys.onEnterPressed: if (currentIndex >= 0) root.apps.launch(currentIndex)
        Keys.onUpPressed: event => {
            if (currentIndex <= 0)
                filter.forceActiveFocus()
            else
                event.accepted = false
        }
        delegate: Rectangle {
            id: row
            required property int index
            required property string name
            required property string icon
            width: ListView.view.width
            height: Theme.target
            radius: 6
            color: ListView.isCurrentItem && list.activeFocus ? Theme.surface2 : (hover.hovered ? Theme.surface : "transparent")
            border.width: ListView.isCurrentItem && list.activeFocus ? 2 : 0
            border.color: Theme.outline
            Accessible.role: Accessible.ListItem
            Accessible.name: name
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.gap
                anchors.rightMargin: Theme.gap
                spacing: Theme.gap
                Kirigami.Icon {
                    source: row.icon
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                }
                Text {
                    Layout.fillWidth: true
                    text: row.name
                    color: Theme.text
                    font.pixelSize: Theme.bodySize
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignLeft
                }
            }
            HoverHandler { id: hover }
            TapHandler { onTapped: root.apps.launch(row.index) }
        }
        QQC.ScrollBar.vertical: QQC.ScrollBar {}
    }
}
