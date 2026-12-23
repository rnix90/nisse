// SPDX-License-Identifier: GPL-2.0-or-later
// The welcome tour's content (N-515): one page at a time, Back and Next, a button on the Claude page that opens the setup window.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "tour.js" as Tour

Rectangle {
    id: root
    property int index: 0
    // the "nisse loves KDE" sticker (nisse-avatars), shown on the first page
    property url stickerSource: "file:///usr/share/nisse/art-replacements/fedora-loves-kde.svg"
    signal finished
    signal openClaudeSetupRequested

    readonly property var page: Tour.pages[Tour.clamp(index)]
    // the page's paragraph is open; every page starts short
    property bool more: false
    onIndexChanged: more = false

    color: "#1b2330"
    implicitWidth: 620
    // what the content needs (the paragraph scrolls, so it adds nothing): the window never goes below it, so nothing is squeezed onto its neighbour
    implicitHeight: layout.implicitHeight + 56

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: 28
        spacing: 16

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 150
            Image {
                objectName: "sticker"
                anchors.centerIn: parent
                height: 140
                fillMode: Image.PreserveAspectFit
                visible: root.page.sticker === true
                source: root.stickerSource
                sourceSize.height: 280
            }
            Text {
                objectName: "pageNumber"
                anchors.centerIn: parent
                visible: root.page.sticker !== true
                text: (root.index + 1) + " of " + Tour.count()
                color: "#f28463"
                font.pixelSize: 20
                font.bold: true
            }
        }

        Text {
            objectName: "title"
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: root.page.title
            color: "#f6f2e9"
            font.pixelSize: 28
            font.bold: true
        }
        // one short line on screen; the rest behind More Info (N-518a, Bert 2026-12-06)
        Text {
            objectName: "line"
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: root.page.line
            color: "#f6f2e9"
            font.pixelSize: 18
        }
        // the paragraph behind More Info scrolls when it does not fit, so it never runs into the buttons under it
        Flickable {
            id: bodyScroll
            objectName: "bodyScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: root.more ? 60 : 0
            visible: root.more
            clip: true
            contentWidth: width
            contentHeight: bodyText.implicitHeight
            boundsBehavior: Flickable.StopAtBounds

            Text {
                id: bodyText
                objectName: "body"
                width: bodyScroll.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: root.page.body
                color: "#aab1bd"
                font.pixelSize: 16
                lineHeight: 1.15
            }
        }
        Item {
            // keeps the buttons where they are while the paragraph is closed
            Layout.fillHeight: true
            visible: !root.more
        }
        EmberButton {
            objectName: "moreButton"
            Layout.alignment: Qt.AlignHCenter
            text: root.more ? "Less Info" : "More Info"
            onClicked: root.more = !root.more
        }
        EmberButton {
            objectName: "actionButton"
            Layout.alignment: Qt.AlignHCenter
            visible: root.page.action !== undefined
            text: root.page.action !== undefined ? root.page.action : ""
            onClicked: root.openClaudeSetupRequested()
        }

        // where the person is: one dot per page
        Row {
            Layout.alignment: Qt.AlignHCenter
            spacing: 8
            Repeater {
                model: Tour.count()
                delegate: Rectangle {
                    objectName: "dot"
                    readonly property bool current: index === root.index
                    width: 10
                    height: 10
                    radius: 5
                    color: current ? "#e0623f" : "#354156"
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            EmberButton {
                objectName: "backButton"
                text: "Back"
                enabled: !Tour.isFirst(root.index)
                onClicked: root.index = Tour.back(root.index)
            }
            Item {
                Layout.fillWidth: true
            }
            EmberButton {
                objectName: "skipButton"
                text: "Skip Tour"
                visible: !Tour.isLast(root.index)
                onClicked: root.finished()
            }
            EmberButton {
                objectName: "nextButton"
                primary: true
                text: Tour.nextLabel(root.index)
                onClicked: Tour.isLast(root.index) ? root.finished() : root.index = Tour.next(root.index)
            }
        }
    }
}
