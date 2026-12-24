// SPDX-License-Identifier: GPL-2.0-or-later
// N-901q part 2: the Map Network Drive form: Finish only when it can work, the login fields only when asked for, a mapped drive listed with Disconnect, the form cleared after.
import QtQuick
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "netdrive"
    when: windowShown
    width: 540
    height: 700
    visible: true

    QtObject {
        id: store
        signal done()
        property var drives: [
            { name: "photos", kind: "smb", server: "files.lan", share: "Photos/2026", letter: "Z", read_only: false, connected: true },
            { name: "media", kind: "nfs", server: "nas.lan", share: "/srv/media", letter: "Y", read_only: true, connected: false }
        ]
        property var freeLetters: ["X", "W", "D"]
        property bool failed: false
        property bool busy: false
        property string error: ""
        property var mapped: []
        property var disconnected: []
        function map(letter, folder, user, password, ro) { mapped.push([letter, folder, user, password, ro]) }
        function disconnectDrive(name) { disconnected.push(name) }
    }

    MapDriveView {
        id: view
        anchors.fill: parent
        store: store
    }

    function find(name) { return findChild(view, name) }

    function init() {
        store.mapped = []
        store.disconnected = []
        store.error = ""
        store.busy = false
        store.failed = false
        find("folder").text = ""
        find("login").checked = false
        find("readOnly").checked = false
    }

    function test_finish_waits_for_a_folder() {
        verify(!find("finish").enabled)
        find("folder").text = "\\\\files.lan\\Docs"
        verify(find("finish").enabled)
    }

    function test_the_login_fields_show_only_when_asked_and_then_both_are_needed() {
        find("folder").text = "\\\\files.lan\\Docs"
        verify(!find("user").visible)
        find("login").checked = true
        verify(find("user").visible && find("password").visible)
        verify(!find("finish").enabled, "a login needs a user name and a password")
        find("user").text = "bert"
        verify(!find("finish").enabled)
        find("password").text = "pw"
        verify(find("finish").enabled)
        find("user").text = ""
        find("password").text = ""
    }

    function test_finish_maps_with_the_first_free_letter_and_the_options() {
        find("folder").text = "\\\\files.lan\\Docs"
        find("readOnly").checked = true
        find("finish").clicked()
        compare(store.mapped.length, 1)
        compare(store.mapped[0][0], "X")
        compare(store.mapped[0][1], "\\\\files.lan\\Docs")
        compare(store.mapped[0][2], "")
        compare(store.mapped[0][4], true)
    }

    function test_a_mapped_drive_clears_the_form_so_no_password_is_left() {
        find("folder").text = "\\\\a\\b"
        find("login").checked = true
        find("user").text = "bert"
        find("password").text = "secret"
        store.done()
        compare(find("folder").text, "")
        compare(find("password").text, "")
        verify(!find("login").checked)
    }

    function test_the_drives_are_listed_the_way_windows_says_them_with_a_disconnect_each() {
        compare(find("letter-photos").text, "Z:")
        compare(find("where-photos").text, "\\\\files.lan\\Photos\\2026")
        compare(find("state-photos").text, "Connected")
        compare(find("where-media").text, "nas.lan:/srv/media")
        compare(find("state-media").text, "Connects when used, read only")
        find("disconnect-media").clicked()
        compare(store.disconnected, ["media"])
    }

    function test_an_error_is_shown_and_an_empty_list_says_so() {
        verify(!find("error").visible)
        store.error = "Z: is already a network drive."
        verify(find("error").visible)
        compare(find("error").text, "Z: is already a network drive.")
        verify(!find("none").visible)
        var saved = store.drives
        store.drives = []
        verify(find("none").visible)
        store.drives = saved
    }

    function test_nothing_runs_while_a_job_is_busy() {
        find("folder").text = "\\\\files.lan\\Docs"
        store.busy = true
        verify(!find("finish").enabled)
        verify(!find("disconnect-photos").enabled)
        store.busy = false
    }
}
