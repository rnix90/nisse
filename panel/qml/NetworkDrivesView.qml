// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Network Drives in Settings (N-929), for the Unix-like experience: the Windows-like one has Map Network Drive in the file manager and its menu. The button opens the
// same window, which maps a drive and lists the mapped ones with Disconnect.
ColumnLayout {
    id: root
    property var store
    readonly property bool offered: store !== null && store !== undefined && store.ownExperience === "unix-like"
    readonly property string explanation: "Connects a shared folder on another computer (a Windows or Samba share, or an NFS export). "
        + "It shows up as a folder under /mnt/nisse and in the file manager's network places, and it is connected the first time you open it, "
        + "so a server that is away never holds up the start of this computer."

    spacing: 6

    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Shared folders on other computers appear under /mnt/nisse."
    }
    Button {
        objectName: "mapDriveButton"
        text: "Map a Network Drive"
        onClicked: root.store.openNetworkDrives()
    }
}
