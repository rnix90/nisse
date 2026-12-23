// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../qml"

// The Choices section of Settings (N-306h) over a stand-in store.
TestCase {
    id: tc
    name: "choices"
    when: windowShown
    width: 520
    height: 1600
    visible: true

    function listing() {
        return [
            {id: "sudo-mode", title: "Administrator Rights for the AI", kind: "enum", effective: "full", current: "full",
             options: [{value: "full", title: "All Passwordless"}, {value: "limited", title: "Limited, Ask Me"}]},
            {id: "ssh", title: "Enable SSH Login", kind: "bool", options: [], effective: false, current: "false"},
            {id: "web-ui", title: "Settings Page", kind: "enum", effective: "lan", current: null,
             options: [{value: "this-pc", title: "This Computer Only"}, {value: "lan", title: "Local Network"}]},
            {id: "eye", title: "Eye", kind: "enum", effective: "claude", current: "claude",
             options: [{value: "claude", title: "Claude"}, {value: "local", title: "Local Model", terms: "What it is: Ollama."}]},
            {id: "boards", title: "Development Boards", kind: "multi", effective: ["esp32"], current: ""},
            {id: "extras", title: "Proprietary and Third-Party Options", kind: "multi", effective: [], current: ""},
            {id: "taskbar-pins", title: "Taskbar Apps", kind: "multi", effective: [], current: ""}
        ]
    }

    function catalog(reboot) {
        function item(id, group, installed, accept) {
            return {id: id, title: "T " + id, summary: "S " + id, source: "src", license: "lic", group: group,
                    installed: installed, accept: accept, terms: accept ? "Terms of " + id : "", warning: ""}
        }
        return {items: [item("esp32", "boards", false, false), item("arduino", "boards", true, false),
                        item("codecs", "extras", false, false), item("chrome", "extras", false, true)], reboot: reboot === true}
    }

    QtObject {
        id: stub
        property string choices: ""
        property string extras: ""
        property bool failed: false
        property string busy: ""
        property string errorId: ""
        property string error: ""
        property var changes: []
        property int refreshed: 0
        // what the next listing will find, and whether it will fail
        property string next: ""
        property bool nextFails: false
        property bool eyeKept: false
        property int removed: 0
        function removeEye() { removed += 1 }
        signal extrasListed()
        function refresh() {
            refreshed += 1
            if (nextFails) {
                nextFails = false
                extras = ""
                failed = true
            } else if (next) {
                extras = next
                next = ""
            }
            extrasListed()
        }
        function change(id, value) { changes.push([id, value]) }
    }

    // the sidebar's own Escape, as Main.qml has it: a question must take the key before it
    property int escapes: 0
    Shortcut {
        sequence: "Escape"
        onActivated: tc.escapes += 1
    }

    ChoicesView {
        id: view
        width: parent.width
        store: stub
    }

    function part(name) { return findChild(view, name) }
    function sent() { return JSON.stringify(stub.changes) }

    // Under Plasma's styles a dialog fades out: until it is gone its overlay takes the clicks (N-518c). Answer, then wait.
    function answer(dialog, yes) {
        if (yes)
            dialog.accept()
        else
            dialog.reject()
        tryCompare(dialog, "visible", false)
    }

    function init() {
        for (var d of ["termsDialog", "removeDialog"]) {
            if (part(d) !== null && part(d).visible) {
                part(d).close()
                tryCompare(part(d), "visible", false)
            }
        }
        view.visible = true
        view.viewing = true
        stub.next = ""
        stub.nextFails = false
        view.ticks = ({})
        stub.eyeKept = false
        stub.removed = 0
        stub.failed = false
        stub.busy = ""
        stub.errorId = ""
        stub.error = ""
        stub.choices = ""
        stub.extras = ""
        stub.choices = JSON.stringify(listing())
        stub.extras = JSON.stringify(catalog(false))
        stub.changes = []
        part("termsDialog").close()
        part("removeDialog").close()
        tryVerify(function () { return part("switch_ssh") !== null })
        wait(20)
    }

    // ---- N-518a (Bert, 2026-12-06): on screen the name; the explanation behind a help button beside it
    function shownTexts(item, out) {
        if (!item)
            return out
        if (item.visible && typeof item.text === "string" && item.text.length > 0)
            out.push(item.text)
        for (var i = 0; i < item.children.length; ++i)
            shownTexts(item.children[i], out)
        return out
    }

    function test_an_explanation_is_behind_a_help_button_not_a_line() {
        var now = listing()
        now[1].description = "SSH lets you open a terminal here from another computer."
        now[0].options[0].description = "The AI runs administrator commands without asking."
        stub.choices = JSON.stringify(now)
        tryVerify(function () { return part("help_ssh") !== null && part("help_ssh").toolTipText !== "" })
        compare(part("help_ssh").toolTipText, now[1].description)
        verify(part("help_ssh").visible)
        compare(part("help_sudo-mode").toolTipText, now[0].options[0].description, "a pick-one choice explains the option in place")
        var help = part("help_item_esp32")
        verify(help !== null && help.visible)
        verify(help.toolTipText.indexOf("S esp32") >= 0 && help.toolTipText.indexOf("From: src. License: lic.") >= 0, help.toolTipText)
        var shown = shownTexts(view, []).join("|")
        verify(shown.indexOf(now[1].description) < 0, "the explanation is not a line")
        verify(shown.indexOf(now[0].options[0].description) < 0)
        verify(shown.indexOf("S esp32") < 0 && shown.indexOf("From: src") < 0, shown)
        compare(part("help_eye").visible, false, "a choice with nothing to explain has no help button")
    }

    function test_every_help_button_shows_its_icon_at_a_real_size() {
        // N-518b (seen 2026-12-08 under Plasma's style): Kirigami's help button beside Eye, the boards and the options drew no icon,
        // a faint dot, while the one beside Web Browser drew its (i); each one is nisse's own HelpButton now, sized and named outright
        var now = listing()
        now[1].description = "SSH lets you open a terminal here from another computer."
        now[3].options[0].description = "The AI you chose looks at the screen itself."
        stub.choices = JSON.stringify(now)
        tryVerify(function () { return part("help_eye") !== null && part("help_eye").visible })
        for (var name of ["help_ssh", "help_eye", "help_item_esp32"]) {
            var b = part(name)
            verify(b !== null && b.visible, name)
            compare(b.icon.name, "help-contextual", name)
            verify(b.width >= 16 && b.height >= 16, name + " is " + b.width + "x" + b.height)
            verify(b.isNisseHelpButton === true, name + " is not nisse's HelpButton")
        }
    }

    function test_a_warning_stays_on_screen() {
        var c = catalog(false)
        c.items[0].warning = "Large download."
        stub.extras = JSON.stringify(c)
        tryVerify(function () { return shownTexts(view, []).join("|").indexOf("Large download.") >= 0 })
    }

    function test_a_switch_asks_for_the_change_and_keeps_showing_what_is_in_place() {
        var s = part("switch_ssh")
        compare(s.checked, false)
        mouseClick(s)
        compare(sent(), '[["ssh","true"]]')
        compare(part("switch_ssh").checked, false)
        var now = listing()
        now[1].current = "true"
        stub.choices = JSON.stringify(now)
        tryCompare(part("switch_ssh"), "checked", true)
    }

    function test_a_pick_one_choice_asks_and_keeps_showing_what_is_in_place() {
        var c = part("combo_sudo-mode")
        compare(c.currentText, "All Passwordless")
        c.currentIndex = 1
        c.activated(1)
        compare(sent(), '[["sudo-mode","limited"]]')
        compare(c.currentText, "All Passwordless")
        // with nothing to ask what is in place, the answer is shown
        compare(part("combo_web-ui").currentText, "Local Network")
    }

    function test_an_option_with_terms_is_asked_about_first() {
        var c = part("combo_eye")
        c.currentIndex = 1
        c.activated(1)
        tryCompare(part("termsDialog"), "opened", true)
        compare(sent(), "[]")
        compare(part("termsText").text, "What it is: Ollama.")
        answer(part("termsDialog"), false)
        tryCompare(part("termsDialog"), "visible", false)
        compare(sent(), "[]")
        compare(c.currentText, "Claude")
        c.currentIndex = 1
        c.activated(1)
        tryCompare(part("termsDialog"), "opened", true)
        answer(part("termsDialog"), true)
        compare(sent(), '[["eye","local"]]')
    }

    function test_a_checklist_shows_what_is_installed_and_changes_nothing_until_apply() {
        compare(part("box_arduino").checked, true)
        compare(part("box_esp32").checked, false)
        compare(part("apply_boards").enabled, false)
        mouseClick(part("box_esp32"))
        compare(part("box_esp32").checked, true)
        compare(sent(), "[]")
        compare(part("apply_boards").enabled, true)
        mouseClick(part("apply_boards"))
        compare(sent(), '[["boards","esp32,arduino"]]')
    }

    function test_an_item_with_a_license_is_ticked_only_after_accept() {
        mouseClick(part("box_chrome"))
        tryCompare(part("termsDialog"), "opened", true)
        compare(part("box_chrome").checked, false)
        answer(part("termsDialog"), false)
        tryCompare(part("termsDialog"), "visible", false)
        compare(part("box_chrome").checked, false)
        compare(part("apply_extras").enabled, false)
        mouseClick(part("box_chrome"))
        tryCompare(part("termsDialog"), "opened", true)
        answer(part("termsDialog"), true)
        compare(part("box_chrome").checked, true)
        mouseClick(part("apply_extras"))
        compare(sent(), '[["extras","chrome"]]')
    }

    function test_an_apply_that_removes_something_asks_first() {
        mouseClick(part("box_arduino"))
        mouseClick(part("apply_boards"))
        tryCompare(part("removeDialog"), "opened", true)
        compare(sent(), "[]")
        compare(part("removeText").text, "Remove T arduino?")
        answer(part("removeDialog"), false)
        tryCompare(part("removeDialog"), "visible", false)
        compare(sent(), "[]")
        mouseClick(part("apply_boards"))
        tryCompare(part("removeDialog"), "opened", true)
        answer(part("removeDialog"), true)
        compare(sent(), '[["boards",""]]')
    }

    function test_while_a_change_runs_nothing_else_can_be_touched() {
        compare(part("choicesBusy").visible, false)
        mouseClick(part("box_esp32"))
        stub.busy = "ssh"
        compare(part("choicesBusy").visible, true)
        compare(part("choicesBusy").text, "Working...")
        for (var name of ["switch_ssh", "combo_sudo-mode", "box_esp32", "apply_boards"])
            compare(part(name).enabled, false, name)
        mouseClick(part("switch_ssh"))
        compare(sent(), "[]")
    }

    function test_a_listing_that_failed_says_so_and_can_be_tried_again() {
        compare(part("choicesFailed").visible, false)
        stub.choices = ""
        stub.extras = ""
        stub.failed = true
        compare(part("choicesFailed").visible, true)
        compare(part("choicesFailed").text, "Choices couldn't load.")
        var before = stub.refreshed
        compare(part("choicesRetry").text, "Try Again")
        mouseClick(part("choicesRetry"))
        compare(stub.refreshed, before + 1)
    }

    function test_a_failed_change_says_why_under_its_choice() {
        stub.errorId = "ssh"
        stub.error = "it went wrong"
        compare(part("choiceError_ssh").visible, true)
        compare(part("choiceError_ssh").text, "it went wrong")
        compare(part("choiceError_sudo-mode").visible, false)
    }

    function test_taskbar_apps_are_not_here_and_a_restart_is_said() {
        compare(part("choice_taskbar-pins"), null)
        compare(part("choicesReboot").visible, false)
        stub.extras = JSON.stringify(catalog(true))
        compare(part("choicesReboot").visible, true)
        compare(part("choicesReboot").text, "Restart to finish.")
    }

    // Something may have been installed since the list was shown: Apply looks again before it says what goes.
    function test_apply_goes_by_what_is_installed_now() {
        mouseClick(part("box_codecs"))
        var now = catalog(false)
        now.items[3].installed = true
        stub.next = JSON.stringify(now)
        mouseClick(part("apply_extras"))
        compare(part("removeDialog").opened, false)
        compare(sent(), '[["extras","codecs,chrome"]]')
    }

    function test_with_no_fresh_list_nothing_is_applied() {
        mouseClick(part("box_esp32"))
        stub.nextFails = true
        mouseClick(part("apply_boards"))
        wait(20)
        compare(sent(), "[]")
        compare(part("removeDialog").opened, false)
        compare(part("choicesFailed").visible, true)
    }

    function test_a_new_listing_keeps_the_ticks_not_yet_applied() {
        mouseClick(part("box_esp32"))
        stub.extras = JSON.stringify(catalog(true))
        tryVerify(function () { return part("box_esp32") !== null })
        wait(20)
        compare(part("box_esp32").checked, true)
        compare(part("apply_boards").enabled, true)
    }

    function test_a_tick_that_has_come_true_is_forgotten() {
        mouseClick(part("box_esp32"))
        var now = catalog(false)
        now.items[0].installed = true
        stub.extras = JSON.stringify(now)
        tryCompare(part("apply_boards"), "enabled", false)
        // removed again from elsewhere: the old tick does not come back
        stub.extras = JSON.stringify(catalog(false))
        tryVerify(function () { return part("box_esp32") !== null && part("box_esp32").checked === false })
        compare(part("apply_boards").enabled, false)
    }

    // The sidebar can be closed and opened again with Settings still its page: nothing becomes invisible then.
    function test_it_asks_again_when_looked_at_again() {
        view.viewing = false
        var before = stub.refreshed
        view.viewing = true
        compare(stub.refreshed, before + 1)
    }

    function test_a_box_left_unanswered_is_not_drawn_as_an_error() {
        stub.errorId = "ssh"
        stub.error = "Not changed."
        verify(!Qt.colorEqual(part("choiceError_ssh").color, "#e0623f"))
        stub.error = "it went wrong"
        verify(Qt.colorEqual(part("choiceError_ssh").color, "#e0623f"))
    }

    function test_a_question_has_the_keyboard_and_escape_says_no() {
        tc.escapes = 0
        mouseClick(part("box_arduino"))
        mouseClick(part("apply_boards"))
        tryCompare(part("removeDialog"), "opened", true)
        compare(part("removeDialog").activeFocus, true)
        keyClick(Qt.Key_Escape)
        tryCompare(part("removeDialog"), "visible", false)
        compare(sent(), "[]")
        var c = part("combo_eye")
        c.currentIndex = 1
        c.activated(1)
        tryCompare(part("termsDialog"), "opened", true)
        compare(part("termsDialog").activeFocus, true)
        keyClick(Qt.Key_Escape)
        tryCompare(part("termsDialog"), "visible", false)
        compare(sent(), "[]")
        compare(tc.escapes, 0, "the sidebar did not get the key")
        // and the shortcut is a live one: with no question up it does get it
        keyClick(Qt.Key_Escape)
        compare(tc.escapes, 1)
    }

    // Choosing Claude keeps the download; it goes only from here, and only after a yes.
    function test_a_kept_local_model_can_be_removed() {
        compare(part("removeEye").visible, false)
        stub.eyeKept = true
        var button = part("removeEye")
        compare(button.visible, true)
        compare(button.text, "Remove Local Model")
        mouseClick(button)
        tryCompare(part("removeDialog"), "opened", true)
        compare(part("removeText").text, "Remove the local model?")
        answer(part("removeDialog"), false)
        tryCompare(part("removeDialog"), "visible", false)
        compare(stub.removed, 0)
        mouseClick(button)
        tryCompare(part("removeDialog"), "opened", true)
        answer(part("removeDialog"), true)
        compare(stub.removed, 1)
        stub.busy = "eye"
        compare(button.enabled, false)
        stub.busy = ""
        // while it is the eye it cannot be removed
        var now = listing()
        now[3].current = "local"
        stub.choices = JSON.stringify(now)
        tryVerify(function () { return part("removeEye") !== null && part("removeEye").visible === false })
    }

    function test_it_asks_again_when_shown_and_says_whether_there_is_anything() {
        compare(view.hasContent, true)
        view.visible = false
        var before = stub.refreshed
        view.visible = true
        compare(stub.refreshed, before + 1)
        stub.choices = ""
        stub.extras = ""
        compare(view.hasContent, false)
        stub.failed = true
        compare(view.hasContent, true)
    }
}
