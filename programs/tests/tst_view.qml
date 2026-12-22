// SPDX-License-Identifier: GPL-2.0-or-later
// N-925h: the Installed Programs window: a search field, the list, an Uninstall button only where a program can go, the reason under the others, one plain question before a removal.
import QtQuick
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "programs"
    when: windowShown
    width: 520
    height: 600
    visible: true

    QtObject {
        id: store
        property var programs: [
            { id: "later.desktop", name: "Later Program", comment: "Something I added", icon: "", source: "rpm", package: "later-pkg", removable: true, why_not: null },
            { id: "kate.desktop", name: "Kate", comment: "Text editor", icon: "", source: "rpm", package: "kate", removable: false, why_not: "This came with nisse, so it stays." },
            { id: "org.gimp.GIMP.desktop", name: "GIMP", comment: "", icon: "", source: "flatpak", package: "org.gimp.GIMP", removable: true, why_not: null }
        ]
        property bool loading: false
        property bool failed: false
        property string busy: ""
        property string error: ""
        property string errorId: ""
        property var removed: []
        function refresh() {}
        function remove(id) { removed.push(id) }
    }

    ProgramsView {
        id: view
        anchors.fill: parent
        store: store
    }

    function init() {
        store.removed = []
        store.loading = false
        store.failed = false
        store.busy = ""
        store.error = ""
        store.errorId = ""
        view.query = ""
    }

    function find(name) { return findChild(view, name) }
    function rowCount() { return find("list").count }

    function test_every_program_is_listed_with_its_name_and_where_it_came_from() {
        compare(rowCount(), 3)
        compare(find("name-later.desktop").text, "Later Program")
        compare(find("source-later.desktop").text, "Package: later-pkg")
        compare(find("source-org.gimp.GIMP.desktop").text, "Flatpak")
    }

    function test_only_a_program_that_can_go_has_an_uninstall_button_and_the_others_say_why() {
        verify(find("uninstall-later.desktop").visible)
        verify(find("uninstall-org.gimp.GIMP.desktop").visible)
        verify(!find("uninstall-kate.desktop").visible)
        compare(find("why-kate.desktop").text, "This came with nisse, so it stays.")
        verify(!find("why-later.desktop").visible)
    }

    function test_the_search_field_narrows_the_list_by_name_and_package_ignoring_case() {
        view.query = "gimp"
        compare(rowCount(), 1)
        view.query = "KATE"
        compare(rowCount(), 1)
        view.query = "later-pkg"
        compare(rowCount(), 1)
        view.query = "zzz"
        compare(rowCount(), 0)
        verify(find("none").visible, "nothing found says so")
        view.query = ""
        compare(rowCount(), 3)
    }

    function test_uninstall_asks_once_in_plain_words_and_removes_only_after_yes() {
        find("uninstall-later.desktop").clicked()
        verify(find("confirm").visible)
        compare(find("confirmText").text, "Remove Later Program from this computer?")
        compare(store.removed.length, 0, "nothing is removed by the first click")
        find("confirm").reject()
        compare(store.removed.length, 0, "No leaves it alone")
        find("uninstall-later.desktop").clicked()
        find("confirm").accept()
        compare(store.removed, ["later.desktop"])
    }

    function test_while_one_is_being_removed_its_button_says_so_and_no_other_can_start() {
        store.busy = "later.desktop"
        compare(find("uninstall-later.desktop").text, "Removing...")
        verify(!find("uninstall-later.desktop").enabled)
        verify(!find("uninstall-org.gimp.GIMP.desktop").enabled)
    }

    function test_a_failed_removal_says_why_under_that_program() {
        store.errorId = "later.desktop"
        store.error = "Not removed."
        verify(find("error-later.desktop").visible)
        compare(find("error-later.desktop").text, "Not removed.")
        verify(!find("error-org.gimp.GIMP.desktop").visible)
    }

    function test_a_list_that_could_not_be_read_says_so_in_one_sentence() {
        store.failed = true
        verify(find("failed").visible)
        compare(find("failed").text, "The list of programs could not be read.")
    }

    function test_the_window_says_when_it_is_still_reading() {
        store.loading = true
        verify(find("loading").visible)
        store.loading = false
        verify(!find("loading").visible)
    }
}
