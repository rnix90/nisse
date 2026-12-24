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

    // The Meta key (N-940h): Plasma's Activate Application Launcher shortcut reaches a desktop containment that provides the launcher menu (metadata.json), and this
    // one answers by putting the cursor in the Applications filter. A window covering the columns is minimized first, so the filter can be seen.
    Plasmoid.onActivated: {
        // from the last: a minimized window leaves this model (it hides them), so the count shrinks as they go
        for (let i = windows.count - 1; i >= 0; --i)
            windows.requestToggleMinimized(windows.index(i, 0))
        if (root.Window.window)
            root.Window.window.requestActivate()
        columnApps.focusFilter()
    }

    AppsModel { id: apps }
    WidgetLoader { id: widgets }

    // The windows that are not minimized: when there is one, it covers the columns (private Plasma API, checked by
    // tests/rpm/test_shell_private_api.sh)
    // every window that is not minimized counts, on any desktop: with the desktop and activity filters set the count stayed 0 in the live check (a toast that shows
    // for a window on another desktop is the safe mistake; a toast that never shows is not)
    TaskManager.TasksModel {
        id: windows
        filterMinimized: true // hides the minimized windows (filterNotMinimized does the opposite and keeps ONLY the minimized ones: the live count was 0 with it)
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
