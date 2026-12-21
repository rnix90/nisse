// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import org.kde.kirigami as Kirigami

import org.kde.plasmasetup.components as PlasmaSetupComponents

import org.nisse.setup.choicesutil

import "pins.js" as Pins

/**
 * The taskbar apps (N-508c, docs/taskbar-pins-spike.md): one checkbox per app installed on this computer, for each `multi` choice an
 * installed package declares (the taskbar pins). It is a page of its own, AFTER the choices page, and builds its list of apps each time
 * it opens, so an app an earlier choice installed (a different browser) is in it. A tick is recorded and applied at once, like every
 * answer; what is chosen keeps its order, a newly ticked app goes to the end. With no such choice the page is not shown.
 */
PlasmaSetupComponents.SetupModule {
    id: root

    /** The apps offered (maps with id, name, icon, pseudo), read again whenever the page opens. */
    property var apps: []

    readonly property var lists: ChoicesUtil.choices.filter(c => c.kind === "multi" && c.id === "taskbar-pins")

    available: lists.length > 0

    function refresh(): void {
        root.apps = ChoicesUtil.launchers();
    }

    function onPageActivated(): void {
        ChoicesUtil.reload();
        root.refresh();
    }

    Component.onCompleted: refresh()

    // One scroller only (N-901i): the list of apps. The page is a plain column that fills the panel, so a small panel shows the
    // heading, the search box and the count with the list taking what is left, and no second scroll bar wraps it.
    contentItem: Item {
        id: body
        anchors.fill: parent

        ColumnLayout {
            anchors {
                top: parent.top
                bottom: parent.bottom
                horizontalCenter: parent.horizontalCenter
                topMargin: Kirigami.Units.gridUnit
                bottomMargin: Kirigami.Units.gridUnit
            }
            width: Math.min(parent.width - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 36)
            spacing: Kirigami.Units.smallSpacing

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: ChoicesUtil.error.length > 0
                type: Kirigami.MessageType.Error
                text: ChoicesUtil.error
            }

            Repeater {
                model: root.lists

                delegate: ColumnLayout {
                    id: choice

                    required property var modelData

                    readonly property var chosen: choice.modelData.effective
                    readonly property var shown: root.apps.filter(a => a.name.toLowerCase().indexOf(search.text.trim().toLowerCase()) >= 0)

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Kirigami.Units.smallSpacing

                    // the name on screen, the explanation behind the help button (N-518a)
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing

                        Kirigami.Heading {
                            Layout.maximumWidth: choice.width - Kirigami.Units.gridUnit * 3
                            level: 3
                            wrapMode: Text.Wrap
                            text: choice.modelData.title
                        }

                        Kirigami.ContextualHelpButton {
                            visible: (choice.modelData.description ?? "").length > 0
                            toolTipText: choice.modelData.description ?? ""
                        }

                        Item {
                            Layout.fillWidth: true
                        }
                    }

                    TextField {
                        id: search
                        Layout.fillWidth: true
                        placeholderText: i18nc("@info:placeholder", "Search apps")
                    }

                    ListView {
                        id: list
                        objectName: "appList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: Kirigami.Units.gridUnit * 6
                        clip: true
                        model: choice.shown
                        // the list is the one Tab stop (the rows themselves take no focus): Up and Down move along it, Space or Enter ticks the row,
                        // and the view follows the current row, so there is no outer scroller to do it (N-901i)
                        activeFocusOnTab: true
                        keyNavigationEnabled: true
                        highlightMoveDuration: 0
                        Keys.onSpacePressed: if (list.currentItem) list.currentItem.toggle()
                        Keys.onReturnPressed: if (list.currentItem) list.currentItem.toggle()
                        ScrollBar.vertical: ScrollBar {}

                        delegate: CheckDelegate {
                            id: row

                            required property var modelData
                            required property int index

                            width: ListView.view.width
                            highlighted: ListView.isCurrentItem && list.activeFocus
                            focusPolicy: Qt.NoFocus
                            text: row.modelData.name
                            icon.name: row.modelData.icon
                            checked: choice.chosen.indexOf(row.modelData.id) >= 0
                            // applied in the background, one at a time (review N-812d)
                            // this answer builds on the last applied one, so only this page's own answer holds the rows (N-901j)
                            enabled: ChoicesUtil.pending.indexOf(choice.modelData.id) < 0
                            onToggled: ChoicesUtil.applyChoice(choice.modelData.id, Pins.answer(Pins.toggled(choice.chosen, row.modelData.id, checked)))
                            // a click makes this the current row, so the keys carry on from it
                            onPressed: list.currentIndex = row.index
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        opacity: 0.7
                        text: i18ncp("@info", "%1 app is pinned.", "%1 apps are pinned.", choice.chosen.length)
                    }
                }
            }
        }
    }
}
