// SPDX-License-Identifier: GPL-2.0-or-later
// The three columns of the AI Native shell (N-940): Applications on the left, the person's Actions widgets in the middle, and on the right the area the nisse panel is
// pinned over (the panel reserves its own width, so Activations is exactly where it sits). Colors are the Ember palette.
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.taskmanager as TaskManager
import org.kde.notificationmanager as NotificationManager
import Nisse.Shell

ContainmentItem {
    id: root

    AppsModel { id: apps }
    WidgetLoader { id: widgets }

    // The windows on this screen and desktop that are not minimized: when there is one, it covers the columns (private Plasma API, checked by
    // tests/rpm/test_shell_private_api.sh)
    TaskManager.VirtualDesktopInfo { id: desktops }
    TaskManager.ActivityInfo { id: activities }
    TaskManager.TasksModel {
        id: windows
        virtualDesktop: desktops.currentDesktop
        activity: activities.currentActivity
        filterByVirtualDesktop: true
        filterByActivity: true
        filterNotMinimized: true // filterMinimized would show ONLY the minimized windows: the count was always 0 and the toast rule never let a toast through
        groupMode: TaskManager.TasksModel.GroupDisabled
    }
    // Plasma's pop-up notices stay away while the columns show (New Messages shows them), and come back when a window covers the columns
    ToastRule {
        covered: windows.count > 0
        settings: NotificationManager.Settings {}
    }

    Rectangle {
        // the bar along the bottom is a panel above this desktop: the columns stop where it starts
        readonly property rect usable: Plasmoid.availableScreenRect
        anchors.fill: parent
        anchors.bottomMargin: usable.height > 0 ? Math.max(0, root.height - (usable.y + usable.height)) : 0
        color: Theme.base
        focus: true

        // typing on the desktop goes to the filter of the Applications column, so a launch needs no click first
        Keys.onPressed: event => {
            if (event.text.length > 0 && event.text.charCodeAt(0) >= 32 && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
                columnApps.focusFilter()
                columnApps.typeInto(event.text)
                event.accepted = true
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.margins: Theme.margin
            spacing: Theme.margin

            ApplicationsColumn {
                id: columnApps
                Layout.fillWidth: true
                Layout.preferredWidth: 1 // equal shares: the three columns are the same width
                Layout.fillHeight: true
                apps: apps
            }
            Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: Theme.divider }
            ActionsColumn {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                loader: widgets
                apps: apps
                chosen: Plasmoid.configuration.widgetsChosen
                enabledIds: Plasmoid.configuration.enabledWidgets
                onWidgetsChosen: ids => {
                    Plasmoid.configuration.enabledWidgets = ids
                    Plasmoid.configuration.widgetsChosen = true
                }
            }
            Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: Theme.divider }
            ActivationsColumn {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.fillHeight: true
            }
        }
    }
}
