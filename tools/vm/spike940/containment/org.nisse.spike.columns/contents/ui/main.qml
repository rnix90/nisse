// THROWAWAY spike: three columns, the middle one fed by Plasma's own notification list (org.kde.notificationmanager, in process).
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.notificationmanager as NotificationManager

ContainmentItem {
    id: root

    NotificationManager.Notifications {
        id: notes
        showExpired: true
        showDismissed: true
        sortMode: NotificationManager.Notifications.SortByDate
        groupMode: NotificationManager.Notifications.GroupDisabled
    }

    Rectangle {
        anchors.fill: parent
        color: "#1b2330"

        RowLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                color: "#222c3b"
                Text { x: 12; y: 10; text: "Applications"; color: "#f6f2e9"; font.pixelSize: 18 }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#222c3b"
                Text { id: head; x: 12; y: 10; text: "Actions: " + notes.count + " notifications"; color: "#f6f2e9"; font.pixelSize: 18 }
                ListView {
                    anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom; margins: 12 }
                    clip: true
                    model: notes
                    delegate: Text {
                        required property string applicationName
                        required property string summary
                        required property string body
                        width: ListView.view.width
                        wrapMode: Text.Wrap
                        color: "#aab1bd"
                        text: applicationName + ": " + summary + " - " + body
                    }
                }
            }
            Rectangle {
                Layout.preferredWidth: 420
                Layout.fillHeight: true
                color: "#222c3b"
                Text { x: 12; y: 10; text: "Activations"; color: "#f6f2e9"; font.pixelSize: 18 }
            }
        }
    }
}
