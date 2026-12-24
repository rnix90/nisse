// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts
import Nisse.Shell

// New Messages (N-940): what arrived as a notification, or was read from a window the person put on the watch list; sender and one line, never the full text.
// Each row has the same four buttons: To-Do moves it to the To-Do widget, Archive hides it (with an undo), View and Respond open the app it came from.
ColumnLayout {
    id: root
    property var apps // the AppsModel of the Applications column, to open the app a message came from
    property InboxModel inbox: InboxModel { states: ["new"] }
    // true while the Undo bar is offered (kept apart from the bar's own visibility, which also depends on whether the widget is on screen)
    property bool undoShown: false
    // true when a watched app is waiting for the one question: may a cloud AI read its windows (a computer too small for a good local model)
    readonly property bool askingCloud: inbox.watchMode === "ask" && inbox.watched.length > 0
    // true while the list of apps to watch is open
    property bool choosing: false

    function time(atMs) {
        var d = new Date(atMs)
        var today = new Date()
        return d.toDateString() === today.toDateString() ? Qt.formatTime(d, "h:mm AP") : Qt.formatDate(d, "MMM d")
    }
    function open(source) {
        if (apps)
            apps.launchByName(source)
    }

    spacing: Theme.gap / 2

    SectionHeading {
        Layout.fillWidth: true
        title: "New Messages"
        changeable: false
        pixelSize: 15
    }
    EmptyState {
        Layout.fillWidth: true
        visible: root.inbox.count === 0
        text: "Nothing new. Messages from your apps appear here as they arrive."
    }
    Repeater {
        model: root.inbox
        delegate: ColumnLayout {
            id: row
            required property int index
            required property string sender
            required property string summary
            required property string source
            required property double atMs
            required property bool here // false for a message a paired phone saw: its app is there, so there is nothing to open on this computer
            Layout.fillWidth: true
            spacing: 2
            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: row.sender
                    color: Theme.text
                    font.pixelSize: Theme.bodySize
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.maximumWidth: row.width * 0.5
                }
                Text {
                    Layout.fillWidth: true
                    text: row.here ? row.source : row.source + " on Another Device"
                    color: Theme.muted
                    font.pixelSize: Theme.smallSize
                    elide: Text.ElideRight
                }
                Text {
                    text: root.time(row.atMs)
                    color: Theme.muted
                    font.pixelSize: Theme.smallSize
                }
            }
            Text {
                Layout.fillWidth: true
                text: row.summary
                color: Theme.text
                font.pixelSize: Theme.bodySize
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Flow {
                Layout.fillWidth: true
                spacing: 0
                NisseButton { text: "To-Do"; onClicked: root.inbox.toTodo(row.index) }
                NisseButton {
                    text: "Archive"
                    onClicked: {
                        // the list is rebuilt by the move, which ends this row: say Undo first
                        undoBar.show()
                        root.inbox.archive(row.index)
                    }
                }
                NisseButton { text: "View"; visible: row.here; onClicked: root.open(row.source) }
                NisseButton {
                    text: "Respond"
                    primary: true
                    visible: row.here
                    onClicked: {
                        const app = row.source // read before the move ends this row
                        root.inbox.answer(row.index)
                        root.open(app)
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.divider
            }
        }
    }
    // The watch list: the AI reads the windows of the apps listed here, and only those (route 1; the title-bar icon and asking the AI are the other two)
    NisseButton {
        text: "Watch an App"
        onClicked: root.choosing = !root.choosing
    }
    Repeater {
        model: root.inbox.watched
        delegate: RowLayout {
            required property string modelData
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: "Watching " + modelData
                color: Theme.muted
                font.pixelSize: Theme.smallSize
                elide: Text.ElideRight
            }
            NisseButton {
                text: "Stop Watching"
                onClicked: root.inbox.unwatchApp(modelData)
            }
        }
    }
    ColumnLayout {
        visible: root.askingCloud
        Layout.fillWidth: true
        spacing: 0
        EmptyState {
            Layout.fillWidth: true
            text: "This computer is too small to read your windows itself. A cloud AI can do it, and would see the text of the apps you watch. Allow that?"
        }
        RowLayout {
            spacing: 0
            NisseButton { text: "Allow Cloud Reading"; primary: true; onClicked: root.inbox.allowCloudWatching(true) }
            NisseButton { text: "No Thanks"; onClicked: root.inbox.allowCloudWatching(false) }
        }
    }
    EmptyState {
        Layout.fillWidth: true
        visible: root.inbox.watchMode === "off" && root.inbox.watched.length > 0
        text: "This computer cannot read your watched apps without a cloud AI, so only notifications arrive here."
    }
    ColumnLayout {
        id: picker
        visible: root.choosing
        Layout.fillWidth: true
        spacing: 0
        EmptyState {
            Layout.fillWidth: true
            text: "Choose an app. The AI will read its windows and add what it finds here."
        }
        Repeater {
            model: root.apps
            delegate: NisseButton {
                required property string name
                required property string desktopId
                Layout.fillWidth: true
                text: name
                onClicked: {
                    root.inbox.watchApp(desktopId)
                    root.choosing = false
                }
            }
        }
    }
    RowLayout {
        id: undoBar
        visible: root.undoShown
        Layout.fillWidth: true
        function show() {
            root.undoShown = true
            hideTimer.restart()
        }
        Timer {
            id: hideTimer
            interval: 6000
            onTriggered: root.undoShown = false
        }
        Text {
            text: "Archived."
            color: Theme.muted
            font.pixelSize: Theme.bodySize
        }
        NisseButton {
            text: "Undo"
            onClicked: {
                root.inbox.undo()
                root.undoShown = false
            }
        }
    }
}
