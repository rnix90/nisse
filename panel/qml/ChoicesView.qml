// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The choices setup asked, to be changed later (N-306h): every switch and pick-one choice, and the two checklists. A
// control shows what is in place; asking for something else goes to the store, which gets an administrator's password.
// Nothing with terms is asked for before Accept, and a checklist asks for nothing until Apply.
ColumnLayout {
    id: root
    property var store

    readonly property var listing: parsed(store ? store.choices : "", [])
    readonly property var catalog: parsed(store ? store.extras : "", ({ items: [], reboot: false }))
    // The checklists shown; taskbar apps are pinned on the taskbar itself.
    readonly property var checklists: ["boards", "extras"]
    readonly property var shown: listing.filter(function (c) {
        return c.kind === "bool" || c.kind === "enum"
            || (c.kind === "multi" && checklists.indexOf(c.id) >= 0 && itemsOf(c.id).length > 0)
    })
    readonly property bool failed: store ? store.failed : false
    readonly property bool working: store ? store.busy !== "" : false
    readonly property bool hasContent: shown.length > 0 || failed

    /** False while nobody can see the page, though it may still count as visible: the sidebar is away. */
    property bool viewing: true
    /** The ticks that differ from what is installed: {choice: {option: wanted}}. */
    property var ticks: ({})
    /** The checklist whose Apply waits for a fresh list. */
    property string pending: ""
    /** What the open dialog is about. */
    property var asking: null

    spacing: 8

    // A tick that has come true is forgotten; the others wait for Apply. A list that failed says nothing about them.
    onCatalogChanged: {
        if (!catalog.items.length)
            return
        var left = {}
        for (var id in ticks) {
            var now = installed(id)
            for (var item in ticks[id]) {
                if (ticks[id][item] !== (now.indexOf(item) >= 0)) {
                    left[id] = left[id] || {}
                    left[id][item] = ticks[id][item]
                }
            }
        }
        ticks = left
    }
    Component.onCompleted: if (visible) refresh()
    // It may have been changed from the command line since it was last shown.
    onVisibleChanged: if (visible) refresh()
    onViewingChanged: if (viewing && visible) refresh()

    Connections {
        target: root.store
        function onExtrasListed() {
            var id = root.pending
            root.pending = ""
            if (id)
                root.send(id)
        }
    }

    function refresh() {
        if (store)
            store.refresh()
    }

    function parsed(text, otherwise) {
        try {
            return text ? JSON.parse(text) : otherwise
        } catch (e) {
            return otherwise
        }
    }

    // What is in place; the answer, where there is nothing to ask.
    function inPlace(c) {
        return c.current ? c.current : String(c.effective)
    }

    function optionIndex(c) {
        var now = inPlace(c)
        return c.options.findIndex(function (o) { return o.value === now })
    }

    function itemsOf(id) {
        return catalog.items.filter(function (i) { return i.group === id })
    }

    function installed(id) {
        return itemsOf(id).filter(function (i) { return i.installed }).map(function (i) { return i.id })
    }

    // what is installed, with what the person has ticked and unticked on top, in the list's order
    function ticked(id) {
        var mine = ticks[id] || {}
        return itemsOf(id).filter(function (i) { return mine[i.id] !== undefined ? mine[i.id] : i.installed })
            .map(function (i) { return i.id })
    }

    function changed(id) {
        return ticked(id).slice().sort().join() !== installed(id).sort().join()
    }

    function tick(id, item, on) {
        var all = Object.assign({}, ticks)
        all[id] = Object.assign({}, all[id])
        if (on === (installed(id).indexOf(item) >= 0))
            delete all[id][item]
        else
            all[id][item] = on
        ticks = all
    }

    function askTerms(title, terms, accepted) {
        asking = { title: title, text: terms, accepted: accepted }
        termsDialog.open()
    }

    // Something may have been installed since the list was read: what goes is said from a fresh one.
    function apply(id) {
        pending = id
        refresh()
    }

    function send(id) {
        var wanted = ticked(id)
        if (!itemsOf(id).length || !changed(id))
            return
        var value = wanted.join(",")
        var gone = itemsOf(id).filter(function (i) { return i.installed && wanted.indexOf(i.id) < 0 })
        if (gone.length === 0) {
            store.change(id, value)
            return
        }
        asking = { title: "", text: "Remove " + gone.map(function (i) { return i.title }).join(", ") + "?",
                   accepted: function () { root.store.change(id, value) } }
        removeDialog.open()
    }

    Label {
        objectName: "choicesFailed"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        visible: root.failed
        text: "Choices couldn't load."
    }
    Button {
        objectName: "choicesRetry"
        visible: root.failed
        text: "Try Again"
        onClicked: root.refresh()
    }
    Label {
        objectName: "choicesBusy"
        visible: root.working
        text: "Working..."
    }
    Label {
        objectName: "choicesReboot"
        visible: root.catalog.reboot === true
        text: "Restart to finish."
    }

    Repeater {
        model: root.shown

        delegate: ColumnLayout {
            id: choice
            required property var modelData
            objectName: "choice_" + modelData.id
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.maximumWidth: choice.width - 120
                    wrapMode: Text.Wrap
                    text: choice.modelData.title
                }
                // the explanation of the choice, or of the option in place, behind a help button (N-518a)
                HelpButton {
                    objectName: "help_" + choice.modelData.id
                    visible: toolTipText !== ""
                    toolTipText: {
                        if (choice.modelData.kind === "enum") {
                            var option = choice.modelData.options[root.optionIndex(choice.modelData)]
                            return option && option.description ? option.description : ""
                        }
                        return choice.modelData.description ? choice.modelData.description : ""
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                Switch {
                    objectName: "switch_" + choice.modelData.id
                    visible: choice.modelData.kind === "bool"
                    enabled: !root.working
                    checked: root.inPlace(choice.modelData) === "true"
                    onClicked: {
                        var want = checked
                        checked = Qt.binding(function () { return root.inPlace(choice.modelData) === "true" })
                        root.store.change(choice.modelData.id, want ? "true" : "false")
                    }
                }
            }

            PageComboBox {
                id: combo
                objectName: "combo_" + choice.modelData.id
                Layout.fillWidth: true
                visible: choice.modelData.kind === "enum"
                enabled: !root.working
                model: choice.modelData.kind === "enum" ? choice.modelData.options : []
                textRole: "title"
                currentIndex: choice.modelData.kind === "enum" ? root.optionIndex(choice.modelData) : -1
                onActivated: function (index) {
                    var option = choice.modelData.options[index]
                    var id = choice.modelData.id
                    var now = root.inPlace(choice.modelData)
                    currentIndex = Qt.binding(function () { return root.optionIndex(choice.modelData) })
                    if (option.value === now)
                        return
                    if (option.terms)
                        root.askTerms(option.title, option.terms, function () { root.store.change(id, option.value) })
                    else
                        root.store.change(id, option.value)
                }
            }

            // choosing Claude keeps the download: this is where it goes
            Button {
                objectName: choice.modelData.id === "eye" ? "removeEye" : ""
                visible: choice.modelData.id === "eye" && root.inPlace(choice.modelData) === "claude"
                         && root.store !== null && root.store.eyeKept === true
                enabled: !root.working
                text: "Remove Local Model"
                onClicked: {
                    root.asking = { title: "", text: "Remove the local model?", accepted: function () { root.store.removeEye() } }
                    removeDialog.open()
                }
            }

            Repeater {
                model: choice.modelData.kind === "multi" ? root.itemsOf(choice.modelData.id) : []

                delegate: ColumnLayout {
                    id: entry
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        CheckBox {
                            objectName: "box_" + entry.modelData.id
                            enabled: !root.working
                            text: entry.modelData.title
                            checked: root.ticked(choice.modelData.id).indexOf(entry.modelData.id) >= 0
                            onClicked: {
                                var id = choice.modelData.id
                                var item = entry.modelData
                                var want = checked
                                checked = Qt.binding(function () { return root.ticked(id).indexOf(item.id) >= 0 })
                                if (want && item.accept && !item.installed)
                                    root.askTerms(item.title, item.terms, function () { root.tick(id, item.id, true) })
                                else
                                    root.tick(id, item.id, want)
                            }
                        }
                        // what it is and where it comes from, behind the help button (N-518a)
                        HelpButton {
                            objectName: "help_item_" + entry.modelData.id
                            toolTipText: entry.modelData.summary + "\n\nFrom: " + entry.modelData.source + ". License: "
                                         + entry.modelData.license + "."
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                    }
                    // a warning stays on screen
                    Label {
                        Layout.fillWidth: true
                        Layout.leftMargin: 28
                        wrapMode: Text.Wrap
                        visible: text !== ""
                        text: entry.modelData.warning ? entry.modelData.warning : ""
                    }
                }
            }

            Button {
                objectName: "apply_" + choice.modelData.id
                visible: choice.modelData.kind === "multi"
                enabled: !root.working && root.pending === "" && choice.modelData.kind === "multi" && root.changed(choice.modelData.id)
                text: "Apply"
                onClicked: root.apply(choice.modelData.id)
            }

            Label {
                objectName: "choiceError_" + choice.modelData.id
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                // a box left unanswered is not a fault
                color: text === "Not changed." ? palette.windowText : "#e0623f"
                visible: root.store ? root.store.errorId === choice.modelData.id : false
                text: visible ? root.store.error : ""
            }
        }
    }

    Dialog {
        id: termsDialog
        objectName: "termsDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        padding: 8 // in line with the title and the buttons; the style indents only those
        width: parent ? parent.width - 24 : 400
        height: parent ? Math.min(parent.height - 24, 420) : 400
        title: root.asking ? root.asking.title : ""

        contentItem: ScrollView {
            id: termsScroll
            clip: true
            contentWidth: availableWidth
            Label {
                objectName: "termsText"
                width: termsScroll.availableWidth - 12 // clear of the scroll bar
                wrapMode: Text.Wrap
                text: root.asking ? root.asking.text : ""
            }
        }
        footer: DialogButtonBox {
            Button {
                text: "Accept"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            Button {
                text: "Cancel"
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onAccepted: root.asking.accepted()
    }

    Dialog {
        id: removeDialog
        objectName: "removeDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        padding: 8 // in line with the title and the buttons; the style indents only those
        width: parent ? parent.width - 24 : 400

        contentItem: Label {
            objectName: "removeText"
            wrapMode: Text.Wrap
            text: root.asking ? root.asking.text : ""
        }
        footer: DialogButtonBox {
            Button {
                text: "Remove"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            Button {
                text: "Cancel"
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onAccepted: root.asking.accepted()
    }
}
