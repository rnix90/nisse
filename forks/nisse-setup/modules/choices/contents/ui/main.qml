// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import org.kde.kirigami as Kirigami

import org.kde.plasmasetup.components as PlasmaSetupComponents

import org.nisse.setup.choicesutil

/**
 * The install choices (N-306e): one block per choice that an installed package declares for the first boot (nisse-choices
 * list), with its title and, behind a help button, its description (N-518a). An answer is recorded and applied at once, except for an option that carries terms
 * (the local eye model, N-621): those are shown first, and the answer is sent only on Accept. With no choices the page is
 * not shown.
 * A `multi` choice (a list of apps: the taskbar pins, N-508c) is not here: it has a page of its own after this one, so what the
 * choices above install is in its list.
 */
PlasmaSetupComponents.SetupModule {
    id: root

    /** Every choice but the `multi` ones, which the taskbar page shows. */
    readonly property var shown: ChoicesUtil.choices.filter(c => c.kind !== "multi")

    available: shown.length > 0 || ChoicesUtil.listingFailed
    // an answer that is being applied may install software: Next and Back wait until it is done (Bert's install notes, N-901o)
    readonly property bool applyingAnswers: ChoicesUtil.pending.length > 0
    nextEnabled: !root.applyingAnswers
    backEnabled: !root.applyingAnswers
    /** The option whose terms are being asked about, with the id of its choice; null while nothing is asked. */
    property var asking: null
    /** Counted up when a click is not an answer yet, so that the radio buttons show the answer again. */
    property int redraw: 0

    /** Whether a choice counts now: true unless it depends on another choice (`depends_on`) that is off (Sunshine's options while Sunshine is off, N-901o). */
    function dependencyMet(choice) {
        if (!choice.depends_on) {
            return true;
        }
        const other = ChoicesUtil.choices.find(c => c.id === choice.depends_on);
        return other === undefined || other.effective === true;
    }

    function pick(choice, option) {
        if (option.terms.length > 0 && option.value !== choice.effective) {
            root.asking = {id: choice.id, value: option.value, title: option.title, terms: option.terms};
            root.redraw++;
            termsDialog.open();
            return;
        }
        ChoicesUtil.applyChoice(choice.id, option.value);
    }
    /** What to say when the answer needs a wider screen than this one (AI Native, 2026-12-26); empty when it fits. */
    function narrowNotice(choice, screenWidth) {
        const picked = (choice.options ?? []).find(o => o.value === choice.effective);
        if (!picked || !picked.min_width || screenWidth <= 0 || screenWidth >= picked.min_width) {
            return "";
        }
        return picked.narrow.replace("{width}", screenWidth);
    }
    // `redraw` is read only so that the binding runs again when it changes
    function isAnswer(choice, option, redraw) {
        return choice.effective === option.value;
    }

    contentItem: ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        // said outright: a plain Item has no implicit size, and without these the page cannot be scrolled at all (N-306f)
        contentWidth: availableWidth
        contentHeight: column.implicitHeight + Kirigami.Units.gridUnit * 2

        Item {
            id: body
            width: Math.min(scroll.availableWidth, Kirigami.Units.gridUnit * 36)
            height: Math.max(scroll.availableHeight, column.implicitHeight + Kirigami.Units.gridUnit * 2)
            anchors.horizontalCenter: parent.horizontalCenter

            ColumnLayout {
                id: column
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                spacing: Kirigami.Units.gridUnit
                // an answer is applied in the background (it may install software), one at a time (review N-812d); the page stays usable:
                // only the row being applied is marked and held, the rest takes more answers, which wait their turn (N-901j)

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    text: i18nc("@info:usagetip", "A few choices about how nisse works for you. You can change them later.")
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    visible: ChoicesUtil.listingFailed
                    text: i18nc("@info", "Choices couldn't load.")
                }

                Button {
                    Layout.alignment: Qt.AlignHCenter
                    visible: ChoicesUtil.listingFailed
                    text: i18nc("@action:button", "Try Again")
                    onClicked: ChoicesUtil.reload()
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: ChoicesUtil.error.length > 0
                    type: Kirigami.MessageType.Error
                    text: ChoicesUtil.error
                    // the choice that failed is usually further down (the browser is last), so the page shows the message (N-306i)
                    onVisibleChanged: if (visible) scroll.ScrollBar.vertical.position = 0
                }

                Repeater {
                    model: root.shown

                    delegate: ColumnLayout {
                        id: choice

                        required property var modelData
                        // this row's answer is being applied or waits to be: a small busy mark beside the name, and its controls held
                        readonly property bool applying: ChoicesUtil.pending.indexOf(modelData.id) >= 0
                        // what this choice depends on is off: its controls are greyed out (N-901o)
                        readonly property bool blocked: !root.dependencyMet(modelData)

                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing

                        // the name on screen; the explanation behind the help button beside it (N-518a, Bert 2026-12-06: shown on
                        // hover, and on click, tap or the keyboard)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            Kirigami.Heading {
                                // as wide as its words, so the help button sits right after them; a long title wraps
                                Layout.maximumWidth: choice.width - Kirigami.Units.gridUnit * 3
                                level: 3
                                wrapMode: Text.Wrap
                                text: choice.modelData.title
                            }

                            Kirigami.ContextualHelpButton {
                                visible: (choice.modelData.description ?? "").length > 0
                                toolTipText: choice.modelData.description ?? ""
                            }

                            BusyIndicator {
                                objectName: "rowBusy"
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 1.5
                                Layout.preferredHeight: Kirigami.Units.gridUnit * 1.5
                                running: choice.applying
                                visible: choice.applying
                            }

                            Item {
                                Layout.fillWidth: true
                            }
                        }

                        // an enum: one radio button per option, each with its own help button
                        ColumnLayout {
                            enabled: !choice.applying && !choice.blocked
                            visible: choice.modelData.kind === "enum"
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            ButtonGroup {
                                id: optionGroup
                            }

                            Repeater {
                                model: choice.modelData.kind === "enum" ? choice.modelData.options : []

                                delegate: RowLayout {
                                    id: option

                                    required property var modelData

                                    Layout.fillWidth: true
                                    spacing: Kirigami.Units.smallSpacing

                                    RadioButton {
                                        ButtonGroup.group: optionGroup
                                        text: option.modelData.title
                                        checked: root.isAnswer(choice.modelData, option.modelData, root.redraw)
                                        onClicked: root.pick(choice.modelData, option.modelData)
                                    }

                                    Kirigami.ContextualHelpButton {
                                        visible: (option.modelData.description ?? "").length > 0
                                        toolTipText: option.modelData.description ?? ""
                                    }

                                    Item {
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                        }

                        // the answer needs a wider screen than this one: said where it is picked, not behind a help button
                        Kirigami.InlineMessage {
                            objectName: "narrowNotice"
                            Layout.fillWidth: true
                            type: Kirigami.MessageType.Warning
                            text: root.narrowNotice(choice.modelData, choice.Screen.width)
                            visible: text.length > 0
                        }

                        // a bool: a switch
                        Switch {
                            enabled: !choice.applying && !choice.blocked
                            visible: choice.modelData.kind === "bool"
                            checked: choice.modelData.effective === true
                            text: checked ? i18nc("@option:check", "On") : i18nc("@option:check", "Off")
                            onToggled: ChoicesUtil.applyChoice(choice.modelData.id, checked)
                        }

                        // a text: a field, applied when the person is done typing
                        TextField {
                            enabled: !choice.applying && !choice.blocked
                            visible: choice.modelData.kind === "text"
                            Layout.fillWidth: true
                            text: choice.modelData.kind === "text" ? choice.modelData.effective : ""
                            onEditingFinished: ChoicesUtil.applyChoice(choice.modelData.id, text)
                        }
                    }
                }
            }
        }
    }

    FocusFollower {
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
        padding: Kirigami.Units.largeSpacing // in line with the title and the buttons; the style indents only those
        title: root.asking?.title ?? ""

        footer: DialogButtonBox {
            Button {
                text: i18nc("@action:button", "Accept")
                highlighted: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            Button {
                text: i18nc("@action:button", "Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }

        contentItem: ScrollView {
            id: termsScroll
            clip: true
            contentWidth: availableWidth

            Label {
                width: termsScroll.availableWidth - Kirigami.Units.gridUnit // clear of the scroll bar
                wrapMode: Text.Wrap
                text: root.asking?.terms ?? ""
            }
        }

        onAccepted: {
            if (root.asking !== null) {
                ChoicesUtil.applyChoice(root.asking.id, root.asking.value);
            }
            root.asking = null;
        }
        onClosed: root.asking = null
    }
}
