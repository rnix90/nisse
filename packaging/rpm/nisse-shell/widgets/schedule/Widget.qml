// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Layouts
import Nisse.Shell

// Schedule (N-940, N-940i): what is coming up, by day. The AI finds events in the windows of the apps the person watches (no calendar account is read), and the person adds their
// own; a paired phone or tablet shows the same. Hide takes an event away, with a repeating one all of them, and teaches the AI what to leave out.
ColumnLayout {
    id: root
    property var apps
    property ScheduleModel schedule: ScheduleModel {}
    // how many rows show until the person asks for all of them
    readonly property int first: 6
    property bool showAll: false
    property bool adding: false
    // what Undo brings back, and what the bar says happened
    property string undoId: ""
    property string undoText: ""

    function isoDay(date) { return Qt.formatDate(date, "yyyy-MM-dd") }
    function sayUndo(id, text) {
        undoId = id
        undoText = text
        undoTimer.restart()
    }

    spacing: Theme.gap / 2

    component Field: QQC.TextField {
        Layout.fillWidth: true
        Layout.preferredWidth: 1 // two in a row share it evenly
        implicitHeight: Theme.target
        leftPadding: Theme.gap
        rightPadding: Theme.gap
        color: Theme.text
        placeholderTextColor: Theme.muted
        font.pixelSize: Theme.bodySize
        selectByMouse: true
        Accessible.name: placeholderText
        background: Rectangle {
            radius: 6
            color: Theme.surface2
            border.width: parent.activeFocus ? 2 : 0
            border.color: Theme.outline
        }
        onAccepted: form.submit()
        Keys.onEscapePressed: root.adding = false
    }

    SectionHeading {
        Layout.fillWidth: true
        title: "Schedule"
        changeable: false
        pixelSize: 15
    }
    EmptyState {
        Layout.fillWidth: true
        visible: root.schedule.count === 0 && !root.adding
        text: "Nothing coming up. Events the AI finds in the apps you watch appear here, and you can add your own."
    }
    Repeater {
        model: root.schedule
        delegate: ColumnLayout {
            id: row
            required property int index
            required property string entryId
            required property string title
            required property string timeText
            required property string detail
            required property string dayText
            required property bool firstOfDay
            required property bool own
            required property bool recurring
            // the time stands on the line of the title, which is in the middle when it is alone
            readonly property real topGap: detail !== "" ? 4 : (Theme.target - timeWidth.height) / 2
            visible: root.showAll || index < root.first
            Layout.fillWidth: true
            spacing: 2
            Text {
                visible: row.firstOfDay
                Layout.topMargin: row.index > 0 ? Theme.gap / 2 : 0
                text: row.dayText
                color: Theme.muted
                font.pixelSize: Theme.smallSize
                font.weight: Font.DemiBold
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap
                Text {
                    Layout.preferredWidth: timeWidth.advanceWidth
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: row.topGap
                    text: row.timeText
                    color: Theme.text
                    font.pixelSize: Theme.bodySize
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: row.topGap
                    spacing: 0
                    Text {
                        Layout.fillWidth: true
                        text: row.title
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: Theme.bodySize
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: row.detail
                        textFormat: Text.PlainText
                        color: Theme.muted
                        font.pixelSize: Theme.smallSize
                        elide: Text.ElideRight
                    }
                }
                NisseButton {
                    Layout.alignment: Qt.AlignTop
                    text: row.own ? "Remove" : "Hide"
                    Accessible.name: text + ": " + row.title
                    onClicked: {
                        // the list is rebuilt by the call, which ends this row: say Undo first
                        root.sayUndo(row.entryId, row.own ? "Removed." : row.recurring ? "All of these are hidden." : "Hidden.")
                        root.schedule.hide(row.index)
                    }
                }
            }
        }
    }
    TextMetrics {
        id: timeWidth
        text: "12:00 PM"
        font.pixelSize: Theme.bodySize
    }
    NisseButton {
        visible: root.schedule.count > root.first
        text: root.showAll ? "Show Fewer" : "Show All " + root.schedule.count
        onClicked: root.showAll = !root.showAll
    }
    RowLayout {
        visible: root.undoId !== ""
        Layout.fillWidth: true
        Timer {
            id: undoTimer
            interval: 6000
            onTriggered: root.undoId = ""
        }
        Text {
            text: root.undoText
            color: Theme.muted
            font.pixelSize: Theme.bodySize
        }
        NisseButton {
            text: "Undo"
            onClicked: {
                root.schedule.bringBack(root.undoId)
                root.undoId = ""
            }
        }
    }
    NisseButton {
        visible: !root.adding
        text: "Add an Event"
        onClicked: form.open()
    }
    ColumnLayout {
        id: form
        property date day: new Date()
        property bool choosingDay: false
        property bool unreadable: false

        function open() {
            title.clear()
            start.clear()
            end.clear()
            day = new Date()
            choosingDay = false
            unreadable = false
            root.adding = true
            title.forceActiveFocus()
        }
        function submit() {
            if (title.text.trim() !== "")
                root.schedule.add(title.text.trim(), root.isoDay(day), start.text.trim(), end.text.trim())
        }

        Connections {
            target: root.schedule
            function onAdded() { root.adding = false }
            function onRefused() { form.unreadable = true }
        }

        visible: root.adding
        Layout.fillWidth: true
        spacing: Theme.gap / 2

        Field {
            id: title
            placeholderText: "What"
        }
        NisseButton {
            text: Qt.formatDate(form.day, "ddd, MMM d, yyyy")
            Accessible.name: "Day: " + text
            onClicked: {
                grid.year = form.day.getFullYear()
                grid.month = form.day.getMonth()
                form.choosingDay = !form.choosingDay
            }
        }
        ColumnLayout {
            visible: form.choosingDay
            Layout.fillWidth: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                NisseButton {
                    text: "Earlier"
                    onClicked: grid.step(-1)
                }
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: Qt.formatDate(new Date(grid.year, grid.month, 1), "MMMM yyyy")
                    color: Theme.text
                    font.pixelSize: Theme.bodySize
                }
                NisseButton {
                    text: "Later"
                    onClicked: grid.step(1)
                }
            }
            QQC.DayOfWeekRow {
                Layout.fillWidth: true
                spacing: 0
                delegate: Text {
                    required property string shortName
                    horizontalAlignment: Text.AlignHCenter
                    text: shortName
                    color: Theme.muted
                    font.pixelSize: Theme.smallSize
                }
            }
            QQC.MonthGrid {
                id: grid
                function step(by) {
                    var d = new Date(year, month + by, 1)
                    year = d.getFullYear()
                    month = d.getMonth()
                }
                Layout.fillWidth: true
                Layout.preferredHeight: 6 * (Theme.target - 8)
                spacing: 0
                // a button for each day, so the arrow-free keyboard (Tab, Return) and a finger can choose too
                delegate: NisseButton {
                    required property var model
                    text: model.day
                    opacity: model.month === grid.month ? 1 : 0.4
                    primary: model.day === form.day.getDate() && model.month === form.day.getMonth() && model.year === form.day.getFullYear()
                    Accessible.name: Qt.formatDate(new Date(model.year, model.month, model.day), "dddd, MMMM d")
                    onClicked: {
                        form.day = new Date(model.year, model.month, model.day)
                        form.choosingDay = false
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap / 2
            Field {
                id: start
                placeholderText: "Start"
            }
            Field {
                id: end
                placeholderText: "End"
            }
        }
        EmptyState {
            Layout.fillWidth: true
            color: form.unreadable ? Theme.alertText : Theme.muted
            text: form.unreadable ? "That time cannot be read. Try 3 PM or 15:00." : "Leave the start empty for all day."
        }
        RowLayout {
            spacing: 0
            NisseButton {
                text: "Add"
                primary: true
                enabled: title.text.trim() !== ""
                opacity: enabled ? 1 : 0.5
                onClicked: form.submit()
            }
            NisseButton {
                text: "Cancel"
                onClicked: root.adding = false
            }
        }
    }
}
