// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../qml"

// N-929: the Network Drives part of Settings, for the Unix-like experience (the Windows-like one has the file manager's own). A stand-in store.
TestCase {
    id: tc
    name: "netdrives"
    when: windowShown
    width: 520
    height: 300
    visible: true

    QtObject {
        id: stub
        property string ownExperience: "unix-like"
        property int opened: 0
        function openNetworkDrives() { opened++ }
    }

    NetworkDrivesView {
        id: view
        width: 500
        store: stub
    }

    function init() {
        stub.ownExperience = "unix-like"
        stub.opened = 0
    }

    function test_it_is_offered_in_the_unix_like_experience_and_the_button_opens_the_window() {
        verify(view.offered)
        var button = findChild(view, "mapDriveButton")
        verify(button && button.visible)
        compare(button.text, "Map a Network Drive")
        button.clicked()
        compare(stub.opened, 1)
    }

    function test_it_says_where_a_drive_appears() {
        verify(view.explanation.indexOf("/mnt/nisse") >= 0)
    }

    function test_it_is_not_offered_in_the_windows_like_experience_or_when_the_experience_is_not_known() {
        stub.ownExperience = "windows-like"
        verify(!view.offered)
        stub.ownExperience = ""
        verify(!view.offered)
    }
}
