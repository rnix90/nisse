// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import Nisse.Shell

TestCase {
    id: tc
    name: "widgets"
    when: windowShown
    width: 600
    height: 800

    function all(item, pred, out, seen) {
        out = out || []
        seen = seen || []
        if (seen.indexOf(item) >= 0)
            return out
        seen.push(item)
        if (pred(item))
            out.push(item)
        var kids = item.children
        for (var i = 0; i < kids.length; ++i)
            all(kids[i], pred, out, seen)
        // a control's contentItem (and a Flickable's) is not always reached through `children`
        if (item.contentItem)
            all(item.contentItem, pred, out, seen)
        return out
    }
    function buttons(root, label) {
        return all(root, function (it) { return it.hasOwnProperty("primary") && it.text === label })
    }
    function widgetFile(name) {
        return widgetsDir + "/" + name + "/Widget.qml"
    }
    function make(name, props) {
        var c = Qt.createComponent("file://" + widgetFile(name))
        compare(c.status, Component.Ready, c.errorString())
        var w = c.createObject(tc, props)
        verify(w, "the widget was made")
        return w
    }
    function rows() {
        fakeSource.clearRows()
        fakeSource.addRow("a", "Dana", "Standup in 10 minutes", "Teams", "new", 2000)
        fakeSource.addRow("b", "Ann", "Invoice 4411", "Mail", "new", 1000)
        fakeSource.addRow("c", "Bo", "Order the cake", "Mail", "todo", 500)
    }

    Component {
        id: inboxNew
        InboxModel { source: fakeSource; states: ["new"] }
    }
    Component {
        id: inboxTodo
        InboxModel { source: fakeSource; states: ["todo"] }
    }

    function test_new_messages_shows_four_buttons_per_row() {
        rows()
        var w = make("new-messages", {inbox: inboxNew.createObject(tc)})
        compare(w.inbox.count, 2)
        var labels = ["To-Do", "Archive", "View", "Respond"]
        for (var i = 0; i < labels.length; ++i)
            compare(buttons(w, labels[i]).length, 2, labels[i] + " on both rows")
        compare(all(w, function (it) { return it.hasOwnProperty("primary") && it.primary && it.text === "Respond" }).length, 2, "one filled action per row: Respond")
        w.destroy()
    }

    function test_archive_shows_undo_and_undo_restores() {
        rows()
        var w = make("new-messages", {inbox: inboxNew.createObject(tc)})
        verify(!w.undoShown)
        buttons(w, "Archive")[0].clicked()
        compare(fakeSource.lastSetId(), "a")
        compare(fakeSource.lastSetState(), "archived")
        compare(w.inbox.count, 1)
        verify(w.undoShown, "an Undo bar appears")
        fakeSource.willUndo("a")
        buttons(w, "Undo")[0].clicked()
        compare(fakeSource.undoCallCount(), 1)
        compare(w.inbox.count, 2, "the message is back")
        verify(!w.undoShown)
        w.destroy()
    }

    function test_to_do_button_moves_the_item() {
        rows()
        var w = make("new-messages", {inbox: inboxNew.createObject(tc)})
        buttons(w, "To-Do")[1].clicked()
        compare(fakeSource.lastSetId(), "b")
        compare(fakeSource.lastSetState(), "todo")
        w.destroy()
    }

    function test_empty_new_messages_says_what_fills_it() {
        fakeSource.clearRows()
        var w = make("new-messages", {inbox: inboxNew.createObject(tc)})
        compare(w.inbox.count, 0)
        verify(all(w, function (it) { return it.hasOwnProperty("text") && String(it.text).indexOf("Nothing new.") === 0 }).length === 1)
        w.destroy()
    }

    function test_todo_lists_only_todo_items() {
        rows()
        var w = make("todo", {inbox: inboxTodo.createObject(tc)})
        compare(w.inbox.count, 1)
        compare(buttons(w, "Done").length, 1)
        buttons(w, "Done")[0].clicked()
        compare(fakeSource.lastSetId(), "c")
        compare(fakeSource.lastSetState(), "archived")
        w.destroy()
    }

    Component {
        id: appsComp
        AppsModel { directories: [fixtureApps] }
    }
    Component {
        id: appsColumnComp
        ApplicationsColumn { width: 300; height: 500 }
    }

    function test_applications_filter_narrows_the_list() {
        var apps = appsComp.createObject(tc)
        compare(apps.count, 3)
        var col = appsColumnComp.createObject(tc, {apps: apps})
        var field = all(col, function (it) { return it.hasOwnProperty("placeholderText") && it.placeholderText === "Type to Filter" })[0]
        verify(field)
        field.text = "mail"
        compare(apps.count, 1)
        field.text = "term"
        compare(apps.count, 1)
        field.text = ""
        compare(apps.count, 3)
        col.destroy()
    }

    function test_watch_an_app_lists_apps_and_watches_the_chosen_one() {
        rows()
        fakeSource.clearWatched()
        var apps = appsComp.createObject(tc)
        var w = make("new-messages", {inbox: inboxNew.createObject(tc), apps: apps})
        verify(!w.choosing, "the app list is not open yet")
        buttons(w, "Watch an App")[0].clicked()
        verify(w.choosing)
        var choose = buttons(w, "Mail")
        compare(choose.length, 1, "the picker lists the apps")
        choose[0].clicked()
        verify(!w.choosing, "the list closes after a choice")
        compare(fakeSource.watchedApps(), ["mail"], "watched under its id, without .desktop")
        compare(buttons(w, "Stop Watching").length, 1, "and now it can be stopped")
        buttons(w, "Stop Watching")[0].clicked()
        compare(fakeSource.watchedApps(), [])
        w.destroy()
    }

    function test_nothing_is_watched_unless_the_person_chooses() {
        rows()
        fakeSource.clearWatched()
        var w = make("new-messages", {inbox: inboxNew.createObject(tc), apps: appsComp.createObject(tc)})
        compare(fakeSource.watchedApps(), [])
        compare(buttons(w, "Stop Watching").length, 0)
        w.destroy()
    }

    function test_a_small_computer_asks_once_before_a_cloud_ai_reads_a_watched_app() {
        rows()
        fakeSource.clearWatched()
        fakeSource.setMode("ask")
        var w = make("new-messages", {inbox: inboxNew.createObject(tc), apps: appsComp.createObject(tc)})
        verify(!w.askingCloud, "nothing is asked while no app is watched")
        w.inbox.watchApp("mail")
        verify(w.askingCloud, "with an app on the list the question appears")
        buttons(w, "Allow Cloud Reading")[0].clicked()
        compare(fakeSource.cloudAnswerCount(), 1)
        verify(fakeSource.lastCloudAnswer())
        verify(!w.askingCloud, "and is not asked again")
        w.destroy()
    }

    function test_no_thanks_is_an_answer_too() {
        rows()
        fakeSource.clearWatched()
        fakeSource.setMode("ask")
        var w = make("new-messages", {inbox: inboxNew.createObject(tc), apps: appsComp.createObject(tc)})
        w.inbox.watchApp("mail")
        buttons(w, "No Thanks")[0].clicked()
        verify(!fakeSource.lastCloudAnswer())
        verify(!w.askingCloud)
        w.destroy()
    }

    function test_a_computer_that_can_read_locally_is_never_asked() {
        rows()
        fakeSource.clearWatched()
        var w = make("new-messages", {inbox: inboxNew.createObject(tc), apps: appsComp.createObject(tc)})
        w.inbox.watchApp("mail")
        verify(!w.askingCloud)
        w.destroy()
    }

    Component {
        id: loaderComp
        WidgetLoader {}
    }
    Component {
        id: actionsComp
        ActionsColumn { width: 500; height: 600 }
    }

    function test_widgets_not_chosen_are_not_shown() {
        rows()
        var loader = loaderComp.createObject(tc, {directories: [widgetsDir]})
        compare(loader.widgets().length, 4)
        var col = actionsComp.createObject(tc, {loader: loader, chosen: true, enabledIds: ["todo"]})
        var active = all(col, function (it) { return it.objectName && it.objectName.indexOf("widget-") === 0 && it.active })
        compare(active.length, 1)
        compare(active[0].objectName, "widget-todo")
        col.destroy()
    }

    function test_default_widgets_follow_their_manifest_until_the_person_chooses() {
        var loader = loaderComp.createObject(tc, {directories: [widgetsDir]})
        var col = actionsComp.createObject(tc, {loader: loader})
        var active = all(col, function (it) { return it.objectName && it.objectName.indexOf("widget-") === 0 && it.active }).map(function (it) { return it.objectName }).sort()
        compare(active, ["widget-automations", "widget-new-messages", "widget-todo"], "Schedule is off by default (it has no data yet)")
        var got = []
        col.widgetsChosen.connect(function (ids) { got = ids })
        col.choose("schedule", true)
        compare(got.sort(), ["automations", "new-messages", "schedule", "todo"])
        col.destroy()
    }

    Component {
        id: changeComp
        ChangeController { source: fakeChange }
    }
    Component {
        id: actionsWithChangeComp
        ActionsColumn { width: 500; height: 600 }
    }

    function actionsWith(dir, change) {
        var loader = loaderComp.createObject(tc, {directories: [dir]})
        return actionsWithChangeComp.createObject(tc, {loader: loader, change: change})
    }

    function test_change_this_sends_the_words_to_the_daemon_for_the_widgets() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var col = actionsWith(widgetsDir, change)
        var send = buttons(col, "Send")[0]
        var field = all(col, function (it) { return it.hasOwnProperty("placeholderText") && it.placeholderText === "What to Change Here" })[0]
        verify(field)
        field.text = "Make the clock bigger"
        send.clicked()
        compare(fakeChange.requestedSection(), "widgets")
        compare(fakeChange.requestedText(), "Make the clock bigger")
        compare(change.state, "working")
        col.destroy()
    }

    function test_the_keep_bar_shows_the_countdown_and_yes_keeps() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var col = actionsWith(widgetsDir, change)
        compare(buttons(col, "Yes").length, 1, "the bar exists")
        verify(!col.keepBarShown)
        fakeChange.emitReady("widgets", 15)
        verify(col.keepBarShown, "Keep? is up while the new version is live")
        compare(change.secondsLeft, 15)
        buttons(col, "Yes")[0].clicked()
        compare(fakeChange.answerCount(), 1)
        verify(fakeChange.lastAnswer())
        verify(!col.keepBarShown)
        col.destroy()
    }

    function test_no_answers_no() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var col = actionsWith(widgetsDir, change)
        fakeChange.emitReady("widgets", 15)
        buttons(col, "No")[0].clicked()
        compare(fakeChange.answerCount(), 1)
        verify(!fakeChange.lastAnswer())
        col.destroy()
    }

    function test_a_widget_the_loader_cannot_use_reverts_the_change() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var col = actionsWith(badWidgetsDir, change)
        fakeChange.emitReady("widgets", 15)
        compare(fakeChange.loadFailedCount(), 1, "the broken widget was reported at once")
        col.destroy()
    }

    function test_a_clean_change_is_not_reported_as_a_failure() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var col = actionsWith(widgetsDir, change)
        fakeChange.emitReady("widgets", 15)
        compare(fakeChange.loadFailedCount(), 0)
        col.destroy()
    }

    // N-940d: a phone that shares this setup turned a widget on, and off
    Component {
        id: choicesComp
        WidgetChoices { source: fakeSource }
    }
    function shownWidgets(col) {
        return all(col, function (it) { return it.objectName && it.objectName.indexOf("widget-") === 0 && it.active }).map(function (it) { return it.objectName.slice(7) }).sort()
    }

    function test_a_widget_chosen_on_the_phone_shows_here_and_a_choice_here_is_kept() {
        fakeSource.clearWidgets()
        var loader = loaderComp.createObject(tc, {directories: [widgetsDir]})
        var col = actionsWithChangeComp.createObject(tc, {loader: loader, change: changeComp.createObject(tc), shared: choicesComp.createObject(tc)})
        compare(shownWidgets(col), ["automations", "new-messages", "todo"])
        fakeSource.phoneShowsWidget("schedule", true)
        compare(shownWidgets(col), ["automations", "new-messages", "schedule", "todo"])
        col.choose("todo", false)
        compare(col.shared.choices["todo"], false, "the daemon keeps it")
        compare(shownWidgets(col), ["automations", "new-messages", "schedule"])
        fakeSource.clearWidgets()
        col.destroy()
    }

    // N-940g: Change This above level 1. The Applications heading changes the look and layout of the columns (section "layout", one look file); each column shows the
    // Keep? bar only for its own section, so one controller can serve both.
    Component {
        id: appsWithChangeComp
        ApplicationsColumn { width: 400; height: 600 }
    }

    function test_the_applications_change_this_asks_for_the_layout_section() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var apps = appsComp.createObject(tc)
        var col = appsWithChangeComp.createObject(tc, {apps: apps, change: change})
        var field = all(col, function (it) { return it.hasOwnProperty("placeholderText") && it.placeholderText === "What to Change About the Look" })[0]
        verify(field, "the box exists")
        field.text = "Put Actions first and make the text bigger"
        buttons(col, "Send")[0].clicked()
        compare(fakeChange.requestedSection(), "layout")
        compare(fakeChange.requestedText(), "Put Actions first and make the text bigger")
        col.destroy()
    }

    function test_each_column_shows_the_keep_bar_only_for_its_own_section() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var apps = appsComp.createObject(tc)
        var appsCol = appsWithChangeComp.createObject(tc, {apps: apps, change: change})
        var actionsCol = actionsWith(widgetsDir, change)
        fakeChange.emitReady("layout", 15)
        verify(appsCol.keepBarShown, "a look change asks Keep? under Applications")
        verify(!actionsCol.keepBarShown, "and not under Actions")
        buttons(appsCol, "No")[0].clicked()
        verify(!appsCol.keepBarShown)
        fakeChange.emitReady("widgets", 15)
        verify(actionsCol.keepBarShown)
        verify(!appsCol.keepBarShown)
        actionsCol.destroy()
        appsCol.destroy()
    }

    function test_a_look_file_that_cannot_be_used_reverts_the_change() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var apps = appsComp.createObject(tc)
        var col = appsWithChangeComp.createObject(tc, {apps: apps, change: change})
        Look.path = lookDir + "/bad.json"
        fakeChange.emitReady("layout", 15)
        compare(fakeChange.loadFailedCount(), 1, "the unusable look was reported at once")
        Look.path = lookDir + "/good.json"
        fakeChange.reset()
        fakeChange.emitReady("layout", 15)
        compare(fakeChange.loadFailedCount(), 0, "a usable look is not reported")
        Look.path = lookDir + "/none.json"
        col.destroy()
    }

    function test_a_widget_change_does_not_depend_on_the_look_file() {
        fakeChange.reset()
        var change = changeComp.createObject(tc)
        var col = actionsWith(widgetsDir, change)
        Look.path = lookDir + "/bad.json"
        fakeChange.emitReady("widgets", 15)
        compare(fakeChange.loadFailedCount(), 0)
        Look.path = lookDir + "/none.json"
        col.destroy()
    }

    function test_the_theme_follows_the_look_file() {
        compare(Theme.bodySize, 14)
        compare(Theme.gap, 12)
        compare(String(Theme.accent), "#e0623f")
        Look.path = lookDir + "/good.json"
        compare(Theme.bodySize, Math.round(14 * 1.2))
        compare(Theme.headingSize, Math.round(18 * 1.2))
        compare(Theme.gap, Math.round(12 * 1.4))
        compare(String(Theme.accent), "#4fa3d9")
        Look.path = lookDir + "/none.json"
        compare(Theme.bodySize, 14)
        compare(String(Theme.accent), "#e0623f")
    }

    // N-940 task 12: Plasma's toasts are held back (Do Not Disturb, for two minutes at a time) while the three columns show, and back when a window covers them
    Component {
        id: fakeSettingsComp
        QtObject {
            property var notificationsInhibitedUntil: null
            property int saves: 0
            property int resets: 0
            // like the real Settings: the property has a RESET function that QML cannot call by name; assigning undefined is how QML resets it
            onNotificationsInhibitedUntilChanged: {
                if (notificationsInhibitedUntil === undefined) {
                    notificationsInhibitedUntil = null
                    resets++
                }
            }
            function save() { saves++ }
        }
    }
    Component {
        id: toastRuleComp
        ToastRule {}
    }

    function test_toasts_are_held_back_while_the_columns_show() {
        var fake = fakeSettingsComp.createObject(tc)
        var rule = toastRuleComp.createObject(tc, {settings: fake, covered: false})
        verify(fake.notificationsInhibitedUntil !== null, "Do Not Disturb is on")
        var left = fake.notificationsInhibitedUntil.getTime() - Date.now()
        verify(left > 60000 && left <= 125000, "for about two minutes, so a crash cannot leave it on: " + left)
        verify(fake.saves >= 1)
        rule.destroy()
    }

    function test_a_window_over_the_columns_lets_the_toasts_through() {
        var fake = fakeSettingsComp.createObject(tc)
        var rule = toastRuleComp.createObject(tc, {settings: fake, covered: false})
        verify(fake.notificationsInhibitedUntil !== null)
        rule.covered = true
        compare(fake.notificationsInhibitedUntil, null, "back to normal")
        rule.covered = false
        verify(fake.notificationsInhibitedUntil !== null, "and held again when the columns show")
        rule.destroy()
    }

    function test_leaving_the_shell_gives_the_toasts_back() {
        var fake = fakeSettingsComp.createObject(tc)
        var rule = toastRuleComp.createObject(tc, {settings: fake, covered: false})
        verify(fake.notificationsInhibitedUntil !== null)
        rule.release()
        compare(fake.notificationsInhibitedUntil, null)
        rule.destroy()
    }

    function test_the_persons_own_do_not_disturb_is_never_touched() {
        var fake = fakeSettingsComp.createObject(tc)
        var theirs = new Date(Date.now() + 3600 * 1000)
        fake.notificationsInhibitedUntil = theirs
        var rule = toastRuleComp.createObject(tc, {settings: fake, covered: false})
        compare(fake.notificationsInhibitedUntil.getTime(), theirs.getTime(), "their hour is theirs")
        rule.covered = true
        compare(fake.notificationsInhibitedUntil.getTime(), theirs.getTime(), "and is not reset when a window covers the columns")
        rule.destroy()
        compare(fake.resets, 0)
    }

    function test_it_holds_nothing_when_the_columns_are_already_covered() {
        var fake = fakeSettingsComp.createObject(tc)
        var rule = toastRuleComp.createObject(tc, {settings: fake, covered: true})
        compare(fake.notificationsInhibitedUntil, null)
        rule.destroy()
    }
}
