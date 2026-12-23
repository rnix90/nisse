// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// The toast rule of the AI Native shell (N-940): while the three columns are showing, Plasma's pop-up notices stay away, because New Messages already shows them; when a
// window covers the columns they come back. It uses Plasma's own Do Not Disturb, in short stretches that it renews, so a crash can never leave the person without notices
// for more than two minutes; a Do Not Disturb the person set themselves is never touched. Notices still reach the history (and the inbox: it reads the bus, not the pop-ups),
// and urgent ones still show (Plasma's own setting).
Item {
    id: root
    // org.kde.notificationmanager Settings (or, in a test, a stand-in with the same three members)
    property var settings
    // true when a window covers the columns
    property bool covered: false

    readonly property int holdMs: 120000
    property double ownUntil: 0 // the end time this rule set; 0 when it has set none

    function untilMs() {
        var v = settings ? settings.notificationsInhibitedUntil : null
        if (v === null || v === undefined)
            return 0
        var t = (v instanceof Date) ? v.getTime() : Date.parse(String(v))
        return isNaN(t) ? 0 : t
    }
    function hold() {
        if (!settings)
            return
        var current = untilMs()
        if (current > Date.now() && current !== ownUntil)
            return // the person's own Do Not Disturb
        ownUntil = Date.now() + holdMs
        settings.notificationsInhibitedUntil = new Date(ownUntil)
        settings.save()
    }
    function release() {
        if (!settings || ownUntil === 0)
            return
        if (untilMs() === ownUntil) {
            // the property has a RESET function that QML cannot call by name (it is not a method): assigning undefined is how QML resets it (found live: the call threw and Do Not Disturb never lifted)
            settings.notificationsInhibitedUntil = undefined
            settings.save()
        }
        ownUntil = 0
    }
    function apply() {
        if (covered)
            release()
        else
            hold()
    }

    onCoveredChanged: apply()
    onSettingsChanged: apply()
    Component.onCompleted: apply()
    Component.onDestruction: release()

    Timer {
        interval: 30000
        repeat: true
        running: !root.covered
        onTriggered: root.hold()
    }
}
