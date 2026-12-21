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

    function refresh(): void {
        // ticked: what the answer says (a menu's default counts until an answer is given: ESP32 is ticked from the start); attempted: what the machine has
        // and what an earlier pick needs (the Web Browser's Google Chrome needs the chrome item, N-901k)
        root.ticked = Extras.initial(root.choice ? root.choice.effective : [], root.items, Extras.needed(ChoicesUtil.choices));
        root.attempted = Extras.installedIds(root.items);
        root.progress = ({finished: false, reboot: false, items: []});
        root.failed = false;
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
            poll.stop();
            root.progress = ChoicesUtil.extrasProgress();
            root.installing = false;
            root.failed = !ok;
        }
    }

    Timer {
        id: poll
        interval: 1000
        repeat: true
        onTriggered: root.progress = ChoicesUtil.extrasProgress()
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
                    visible: root.progress.finished && !root.failed && root.progress.items.length > 0
                    type: Kirigami.MessageType.Positive
                    text: root.progress.reboot ? i18nc("@info", "Done. A restart is needed before the NVIDIA driver is used.") : i18nc("@info", "Done.")
                }

                ColumnLayout {
                    id: progressList
                    objectName: "progressList"
                    Layout.fillWidth: true
                    visible: root.progress.items.length > 0
                    spacing: Kirigami.Units.smallSpacing

                    Repeater {
                        model: root.progress.items

                        delegate: RowLayout {
                            id: step

                            required property var modelData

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
        padding: Kirigami.Units.gridUnit // the terms keep clear of the dialog's edges (N-901i)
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
