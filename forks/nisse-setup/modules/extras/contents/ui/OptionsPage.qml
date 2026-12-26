// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import org.kde.kirigami as Kirigami

import org.kde.plasmasetup.components as PlasmaSetupComponents

import org.nisse.setup.choicesutil

import "extras.js" as Extras
import "../../../org.nisse.setup.choices/contents/ui" as Choices

/**
 * The options page (N-507d, N-514a, docs/proprietary-options.md): one checkbox per option of one menu of the catalog that nisse-extras lists
 * (`group`: the proprietary options, or the development board families), for the install choice `choiceId`; the pages `extras` and `boards` are
 * this component with other names. Each option shows where it comes from, its license and a Read Terms button. Ticking one that carries a
 * license (Chrome, Steam, the NVIDIA driver) opens an Accept dialog with the terms first. Nothing is installed by ticking: the Install Selected
 * button applies the answer, in the background (the window stays alive), with a list of what is being done. The pages sit AFTER the choices page
 * and BEFORE the taskbar page, so the taskbar page lists what was just installed. With no options (the package is absent) a page is not shown.
 */
PlasmaSetupComponents.SetupModule {
    id: root

    /** The install choice this page answers, and the menu of the catalog it shows. */
    property string choiceId: "extras"
    property string group: "extras"

    readonly property var choice: ChoicesUtil.choices.find(c => c.id === root.choiceId)
    readonly property var items: Extras.inGroup(ChoicesUtil.extras, root.group)

    /** The ids ticked now, and the ticks as they were when the person last pressed Install Selected (or as the machine has them at first). */
    property var ticked: []
    property var attempted: []
    property var progress: ({finished: false, reboot: false, items: []})
    property bool installing: false
    /** Unix seconds, kept up to date while installing: how long an item has worked, and whether nothing has moved for a minute (N-901l). */
    property double now: Date.now() / 1000
    /** The items the person stopped, by id, and whether their answer is being taken out of the choice now. */
    property var stopped: []
    property bool unticking: false
    /** One of the items, while its Accept dialog is open. */
    property var asking: null
    /** One of the items, while its Read Terms dialog is open. */
    property var reading: null
    property bool failed: false

    readonly property bool pending: !Extras.same(root.ticked, root.attempted)

    available: (root.choice !== undefined && root.items.length > 0) || ChoicesUtil.extrasFailed
    // a change has to be installed (or undone) before moving on; after an attempt, even a failed one, the person may go on (it is tried again at the next start)
    // with no list there is nothing to decide
    nextEnabled: !root.installing && (!root.pending || ChoicesUtil.extrasFailed)
    // Back waits too while the installs run (N-901o)
    backEnabled: !root.installing

    function refresh(): void {
        // ticked: what the answer says (a menu's default counts until an answer is given: ESP32 is ticked from the start); attempted: what the machine has
        // and what an earlier pick needs (the Web Browser's Google Chrome needs the chrome item, N-901k)
        root.ticked = Extras.initial(root.choice ? root.choice.effective : [], root.items, Extras.needed(ChoicesUtil.choices));
        root.attempted = Extras.installedIds(root.items);
        root.progress = ({finished: false, reboot: false, items: []});
        root.failed = false;
        root.stopped = [];
    }

    function retry(): void {
        ChoicesUtil.reload();
        ChoicesUtil.reloadExtras();
        root.refresh();
    }

    function onPageActivated(): void {
        root.retry();
    }

    function showTerms(item: var, ask: bool): void {
        root.asking = ask ? item : null;
        root.reading = ask ? null : item;
        termsDialog.open();
    }

    function install(): void {
        root.failed = false;
        root.stopped = [];
        root.installing = true;
        root.attempted = root.ticked.slice();
        root.progress = ({finished: false, reboot: false, items: root.progress.items});
        ChoicesUtil.applyChoice(root.choice.id, Extras.answer(root.items, root.ticked));
        poll.start();
    }

    Connections {
        target: ChoicesUtil

        function onChoiceApplied(id: string, ok: bool): void {
            if (id !== root.choice.id) {
                return;
            }
            if (root.unticking) {
                // the second answer, the one without what was stopped: nothing to show for it
                root.unticking = false;
                root.installing = false;
                root.failed = !ok;
                return;
            }
            poll.stop();
            root.progress = ChoicesUtil.extrasProgress();
            root.installing = false;
            root.failed = !ok;
            const gone = Extras.cancelled(root.progress);
            if (gone.length > 0) {
                // what was stopped is not installed, and is taken out of the answer so it is not tried again at the next start
                root.stopped = gone;
                root.ticked = Extras.without(root.ticked, gone);
                root.attempted = root.ticked.slice();
                root.unticking = true;
                root.installing = true;
                ChoicesUtil.applyChoice(root.choice.id, Extras.answer(root.items, root.ticked));
            }
        }
    }

    Timer {
        id: poll
        interval: 1000
        repeat: true
        onTriggered: {
            root.now = Date.now() / 1000;
            root.progress = ChoicesUtil.extrasProgress();
        }
    }

    Component.onCompleted: root.refresh()

    contentItem: ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        // said outright: a plain Item has no implicit size, and without these the page cannot be scrolled at all (N-306f)
        contentWidth: availableWidth
        contentHeight: column.implicitHeight + Kirigami.Units.gridUnit * 2

        Item {
            id: body
            width: Math.min(scroll.availableWidth, Kirigami.Units.gridUnit * 38)
            height: Math.max(scroll.availableHeight, column.implicitHeight + Kirigami.Units.gridUnit * 2)
            anchors.horizontalCenter: parent.horizontalCenter

            ColumnLayout {
                id: column
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                spacing: Kirigami.Units.largeSpacing

                // the name on screen, the explanation behind the help button (N-518a)
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    Kirigami.Heading {
                        Layout.maximumWidth: column.width - Kirigami.Units.gridUnit * 3
                        level: 2
                        wrapMode: Text.Wrap
                        text: root.choice ? root.choice.title : ""
                    }

                    Kirigami.ContextualHelpButton {
                        visible: toolTipText.length > 0
                        toolTipText: root.choice ? (root.choice.description ?? "") : ""
                    }

                    Item {
                        Layout.fillWidth: true
                    }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    visible: ChoicesUtil.extrasFailed
                    text: i18nc("@info", "Choices couldn't load.")
                }

                Button {
                    Layout.alignment: Qt.AlignHCenter
                    visible: ChoicesUtil.extrasFailed
                    text: i18nc("@action:button", "Try Again")
                    onClicked: root.retry()
                }

                Repeater {
                    id: options
                    objectName: "optionList"
                    model: root.items

                    delegate: Frame {
                        id: card

                        required property var modelData

                        Layout.fillWidth: true
                        enabled: !root.installing

                        contentItem: ColumnLayout {
                            spacing: Kirigami.Units.smallSpacing

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing

                                CheckBox {
                                    id: box
                                    objectName: "optionBox"
                                    text: card.modelData.title
                                    font.bold: true
                                    checked: root.ticked.indexOf(card.modelData.id) >= 0
                                    onToggled: {
                                        if (box.checked && card.modelData.accept) {
                                            // not ticked until the terms are accepted: the new array makes the binding on `checked` give it back
                                            root.ticked = root.ticked.slice();
                                            root.showTerms(card.modelData, true);
                                        } else {
                                            root.ticked = Extras.toggled(root.ticked, card.modelData.id, box.checked);
                                        }
                                    }
                                }

                                // what it is and where it comes from, behind the help button (N-518a); the warning and Read Terms
                                // stay on screen
                                Kirigami.ContextualHelpButton {
                                    toolTipText: card.modelData.summary + "\n\n"
                                                 + i18nc("@info", "From: %1. License: %2.", card.modelData.source, card.modelData.license)
                                }

                                Item {
                                    Layout.fillWidth: true
                                }
                            }

                            Kirigami.InlineMessage {
                                Layout.fillWidth: true
                                Layout.leftMargin: Kirigami.Units.gridUnit * 2
                                visible: card.modelData.warning.length > 0
                                type: Kirigami.MessageType.Warning
                                text: card.modelData.warning
                            }

                            Button {
                                Layout.leftMargin: Kirigami.Units.gridUnit * 2
                                flat: true
                                text: i18nc("@action:button", "Read Terms")
                                onClicked: root.showTerms(card.modelData, false)
                            }
                        }
                    }
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: root.failed
                    type: Kirigami.MessageType.Error
                    text: i18nc("@info", "Not everything could be installed. Setup can go on, and it will try the rest again at the next start.")
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: root.progress.finished && !root.failed && root.progress.items.length > 0 && root.stopped.length === 0
                    type: Kirigami.MessageType.Positive
                    text: root.progress.reboot ? i18nc("@info", "Done. A restart is needed before the NVIDIA driver is used.") : i18nc("@info", "Done.")
                }

                Kirigami.InlineMessage {
                    objectName: "stoppedMessage"
                    Layout.fillWidth: true
                    visible: root.stopped.length > 0
                    type: Kirigami.MessageType.Warning
                    text: i18nc("@info", "Stopped: %1. It was not installed, and it will not be tried again.", root.stopped.map(id => Extras.titleOf(root.items, id)).join(", "))
                }

                ColumnLayout {
                    id: progressList
                    objectName: "progressList"
                    Layout.fillWidth: true
                    visible: root.progress.items.length > 0
                    spacing: Kirigami.Units.smallSpacing

                    Repeater {
                        model: root.progress.items

                        delegate: ColumnLayout {
                            id: step

                            required property var modelData
                            readonly property var shown: Extras.describe(step.modelData, root.now)
                            property bool logShown: false

                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            RowLayout {
                                Layout.fillWidth: true

                                Label {
                                    text: Extras.stateLabel(step.modelData.state)
                                    font.bold: step.modelData.state === "working"
                                    color: step.modelData.state === "failed" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                                    Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    text: Extras.titleOf(root.items, step.modelData.id) + (step.modelData.message.length > 0 ? ": " + step.modelData.message : "")
                                }

                                Button {
                                    objectName: "cancelButton"
                                    visible: step.shown.canCancel
                                    text: i18nc("@action:button", "Cancel")
                                    onClicked: ChoicesUtil.cancelInstall()
                                }
                            }

                            ProgressBar {
                                objectName: "itemBar"
                                Layout.fillWidth: true
                                visible: step.modelData.state === "working"
                                indeterminate: step.shown.fraction < 0
                                value: Math.max(0, step.shown.fraction)
                            }

                            Label {
                                objectName: "itemDetail"
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                opacity: 0.7
                                visible: step.modelData.state === "working"
                                text: step.shown.detail + (step.shown.elapsed.length > 0 ? "  -  " + step.shown.elapsed : "")
                            }

                            RowLayout {
                                objectName: "stallRow"
                                Layout.fillWidth: true
                                visible: step.shown.stalled
                                spacing: Kirigami.Units.smallSpacing

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    color: Kirigami.Theme.neutralTextColor
                                    text: i18nc("@info", "No progress for a minute. Still working, or stuck?")
                                }

                                Button {
                                    objectName: "logButton"
                                    text: step.logShown ? i18nc("@action:button", "Hide Log") : i18nc("@action:button", "Show Log")
                                    onClicked: step.logShown = !step.logShown
                                }
                            }

                            Label {
                                objectName: "logText"
                                Layout.fillWidth: true
                                wrapMode: Text.WrapAnywhere
                                font.family: "monospace"
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                                visible: step.logShown && step.modelData.state === "working"
                                text: step.modelData.log.length > 0 ? step.modelData.log.join("\n") : i18nc("@info", "Nothing has been printed yet.")
                            }
                        }
                    }
                }

                Button {
                    id: installButton
                    objectName: "installButton"
                    Layout.alignment: Qt.AlignHCenter
                    highlighted: true
                    visible: !ChoicesUtil.extrasFailed
                    enabled: root.pending && !root.installing
                    text: root.installing ? i18nc("@action:button", "Installing...") : i18nc("@action:button", "Install Selected")
                    onClicked: root.install()
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    opacity: 0.7
                    visible: root.pending && !root.installing && !ChoicesUtil.extrasFailed
                    text: i18nc("@info", "Press Install Selected to apply your choices before going on. Installing needs an internet connection.")
                }
            }
        }
    }

    Choices.FocusFollower {
        parent: root.contentItem // the page object is in no window
        view: scroll
    }

    Dialog {
        id: termsDialog
        objectName: "termsDialog"
        parent: root.contentItem.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min((parent?.width ?? 0) - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 34)
        height: Math.min((parent?.height ?? 0) - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 28)
        modal: true
        padding: Kirigami.Units.largeSpacing // in line with the title and the buttons; the style indents only those (N-901i)
        title: (root.asking ?? root.reading)?.title ?? ""

        // the one that asks has an extra Accept button below
        footer: DialogButtonBox {
            Button {
                visible: root.asking !== null
                text: i18nc("@action:button", "Accept")
                highlighted: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            Button {
                text: root.asking !== null ? i18nc("@action:button", "Cancel") : i18nc("@action:button", "Close")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }

        contentItem: ScrollView {
            id: termsScroll
            clip: true
            contentWidth: availableWidth

            Label {
                // clear of the scroll bar on the right, and wrapped inside what is left (N-901i)
                width: termsScroll.availableWidth - Kirigami.Units.gridUnit
                rightPadding: Kirigami.Units.smallSpacing
                wrapMode: Text.Wrap
                text: (root.asking ?? root.reading)?.terms ?? ""
            }
        }

        onAccepted: {
            if (root.asking !== null) {
                root.ticked = Extras.toggled(root.ticked, root.asking.id, true);
            }
            root.asking = null;
            root.reading = null;
        }
        onRejected: {
            root.asking = null;
            root.reading = null;
        }
        onClosed: {
            root.asking = null;
            root.reading = null;
        }
    }
}
