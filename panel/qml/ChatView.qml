// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    // The object that talks to the daemon (DaemonClient in the app, a stub in tests).
    property var client
    // the card that says what to do while the AI is not set up (N-515h); null where there is none
    property var setup: null
    property string session: ""
    property bool busy: false
    property int replyIndex: -1
    // True from a click on Stop until the daemon's done signal arrives.
    property bool stopRequested: false
    // text typed in the Ask box and not sent: an edge-opened sidebar stays open while there is any (N-415c)
    readonly property bool hasDraft: field.text.length > 0
    // Set when the daemon reported an unknown session: the id is dropped when that turn's Done arrives.
    property bool forgetSessionOnDone: false
    // What the AI is doing right now in plain words (the daemon's Activity signal), shown while a turn runs (N-901p)
    property string activityText: ""
    readonly property string workingText: activityText !== "" ? activityText : "Thinking..."
    // the view follows the newest line unless the person has scrolled up to read (N-901p)
    property bool following: true
    // how many actions wait for the person's OK, in every chat (the daemon's pending approvals, N-901p)
    readonly property int waitingForOk: client && client.pendingCount !== undefined ? client.pendingCount : 0
    onWaitingForOkChanged: refreshRequests()
    onSessionChanged: refreshRequests()
    // the requests of this chat, oldest first: the first one is answered right here (N-901r)
    property var requests: []
    readonly property int waitingElsewhere: Math.max(0, waitingForOk - requests.length)
    signal reviewRequested()
    property alias messages: model
    // Windows-style paths in the AI's replies for the Windows-like Experience (N-925e): the object is the app's `windowsPaths`; tests give their own
    property var paths: typeof windowsPaths !== "undefined" ? windowsPaths : null

    ListModel { id: model }

    function reset() {
        model.clear()
        session = ""
        busy = false
        replyIndex = -1
        stopRequested = false
        forgetSessionOnDone = false
        activityText = ""
        following = true
        requests = []
    }

    function refreshRequests() {
        var mine = []
        var lines = session !== "" && waitingForOk > 0 && client && client.approvals ? client.approvals("pending") : []
        for (var i = 0; i < lines.length; ++i) {
            try {
                var a = JSON.parse(lines[i])
                if (a.session === session)
                    mine.push(a)
            } catch (e) {
                // a damaged entry is skipped
            }
        }
        requests = mine
    }

    // The person moved the view: follow the newest line again only when they are back at its end.
    function noteUserScroll() {
        following = list.atYEnd
    }

    // ---- events (N-220): the daemon numbers what happens in a session, so a transcript can be rebuilt and a gap closed

    function applyEvent(ev) {
        if (ev.type === "user_message") {
            model.append({ role: "user", text: ev.text })
            replyIndex = -1
        } else if (ev.type === "chunk") {
            if (replyIndex < 0) {
                model.append({ role: "assistant", text: ev.text })
                replyIndex = model.count - 1
            } else {
                model.setProperty(replyIndex, "text", model.get(replyIndex).text + ev.text)
            }
        } else if (ev.type === "error") {
            model.append({ role: "error", text: ev.message })
            replyIndex = -1
        } else if (ev.type === "done") {
            replyIndex = -1
        }
    }

    function readPage(after) {
        try {
            var page = JSON.parse(client.eventsSince(session, after))
            return page && page.events ? page : null
        } catch (e) {
            return null
        }
    }

    // Shows what the daemon kept of a session. `expected`: Claude has a session of this name, so nothing kept is worth a word; a new chat, or one with the local model
    // that was never used, stays empty without one.
    function replay(expected) {
        if (session === "" || !client || !client.eventsSince)
            return
        var page = readPage(0)
        if (page === null) {
            model.append({ role: "note", text: "Earlier messages could not be loaded." })
            return
        }
        if (page.events.length === 0) {
            if (expected)
                model.append({ role: "note", text: "Earlier messages are not available." })
            return
        }
        if (page.gap)
            model.append({ role: "note", text: "Older messages are no longer kept." })
        for (var i = 0; i < page.events.length; ++i)
            applyEvent(page.events[i])
        replyIndex = -1
        client.markSeen(session, page.last_seq)
    }

    // The daemon was away and is back: add what happened meanwhile (each event once), and stop waiting for a reply that was
    // cut off by a restart (`running` is what the daemon says about the session now).
    function catchUp(running) {
        if (session === "" || !client || !client.eventsSince)
            return
        var page = readPage(client.lastSeq(session))
        if (page !== null) {
            for (var i = 0; i < page.events.length; ++i)
                applyEvent(page.events[i])
            client.markSeen(session, page.last_seq)
        }
        if (busy && !running) {
            busy = false
            replyIndex = -1
            stopRequested = false
            model.append({ role: "note", text: "The daemon restarted while this was running, so the reply was cut off." })
        }
    }

    function submit(text) {
        if (text === "" || busy)
            return
        if (session === "") {
            session = client.newSession()
            if (session === "") {
                model.append({ role: "user", text: text })
                model.append({ role: "error", text: "The nisse daemon is not reachable. Try again in a moment." })
                return
            }
        }
        model.append({ role: "user", text: text })
        replyIndex = -1
        stopRequested = false
        activityText = ""
        following = true
        busy = true
        client.send(session, text)
    }

    Connections {
        target: root.client
        ignoreUnknownSignals: true // stand-ins in tests and older daemons have no Activity signal

        function onApprovalChanged() { root.refreshRequests() }
        function onReconnected() { root.refreshRequests() }

        function onActivity(sid, text) {
            if (sid === root.session)
                root.activityText = text
        }

        function onChunk(sid, text) {
            if (sid !== root.session)
                return
            root.activityText = "Writing the reply..."
            if (root.replyIndex < 0) {
                model.append({ role: "assistant", text: text })
                root.replyIndex = model.count - 1
            } else {
                model.setProperty(root.replyIndex, "text", model.get(root.replyIndex).text + text)
            }
        }

        function onUserMessage(sid, text) {
            if (sid !== root.session)
                return
            model.append({ role: "user", text: text })
            root.replyIndex = -1
        }

        function onFailed(sid, message) {
            if (sid !== root.session)
                return
            model.append({ role: "error", text: message })
            root.replyIndex = -1
            // The daemon no longer knows this session (restarted with a lost or unreadable state file): forget it once
            // its Done has arrived, so the next message starts a new one instead of failing the same way again.
            if (message.indexOf("unknown session") === 0)
                root.forgetSessionOnDone = true
        }

        function onDone(sid) {
            if (sid !== root.session)
                return
            root.busy = false
            root.activityText = ""
            root.replyIndex = -1
            if (root.forgetSessionOnDone) {
                root.session = ""
                root.forgetSessionOnDone = false
            }
            if (root.stopRequested) {
                model.append({ role: "note", text: "Stopped." })
                root.stopRequested = false
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8

        ListView {
            id: list
            objectName: "messageList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: model
            onCountChanged: if (root.following) positionViewAtEnd()
            // a growing reply changes the height, not the count
            onContentHeightChanged: if (root.following) positionViewAtEnd()
            onMovementEnded: root.noteUserScroll()
            onFlickEnded: root.noteUserScroll()

            // while nothing has been said and the AI is not set up, the empty area is the way in (N-515h)
            SetupCard {
                parent: list
                anchors.centerIn: parent
                setup: root.setup
                visible: root.setup !== null && root.setup !== undefined && root.setup.cardVisible === true && model.count === 0
            }

            delegate: Rectangle {
                id: bubble
                required property string role
                required property string text
                width: list.width
                implicitHeight: label.implicitHeight + 16
                radius: 8
                color: role === "user" ? "#2b3a52" : (role === "error" ? "#5c2a2a" : (role === "note" ? "#2a2f3a" : "#1f2937"))

                Label {
                    id: label
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: bubble.role === "assistant" && root.paths ? root.paths.annotate(bubble.text) : bubble.text
                    wrapMode: Text.Wrap
                    color: "#f6f2e9"
                }
            }
        }

        // an action needs the person's OK: asked and answered in the chat, where they are looking (N-901p, N-901r)
        AnswerCard {
            objectName: "answerCard"
            Layout.fillWidth: true
            client: root.client
            approval: root.requests.length > 0 ? root.requests[0] : null
            onAnswered: root.refreshRequests()
        }
        Label {
            objectName: "moreRequests"
            Layout.fillWidth: true
            visible: root.requests.length > 1
            wrapMode: Text.Wrap
            color: "#aab1bd"
            text: root.requests.length === 2 ? "One more question comes after this one." : (root.requests.length - 1) + " more questions come after this one."
        }
        // one that belongs to another chat, or to none, is answered on the Approvals page
        Rectangle {
            objectName: "approvalBanner"
            Layout.fillWidth: true
            visible: root.waitingElsewhere > 0
            implicitHeight: bannerRow.implicitHeight + 16
            radius: 8
            color: "#222c3b"

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 8

                Label {
                    objectName: "approvalBannerText"
                    Layout.fillWidth: true
                    text: root.waitingElsewhere === 1 ? "The AI waits for your answer in another chat."
                        : "The AI waits for " + root.waitingElsewhere + " answers in other chats."
                    wrapMode: Text.Wrap
                    color: "#f6f2e9"
                }
                Button {
                    objectName: "approvalReview"
                    text: "Show"
                    onClicked: root.reviewRequested()
                }
            }
        }

        // while a turn runs: that the AI is at work, and on what (N-901p)
        RowLayout {
            objectName: "working"
            Layout.fillWidth: true
            spacing: 8
            visible: root.busy

            BusyIndicator {
                implicitWidth: 20
                implicitHeight: 20
                running: root.busy
            }
            Label {
                objectName: "workingText"
                Layout.fillWidth: true
                text: root.workingText
                color: "#c9c4b8"
                elide: Text.ElideRight
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            TextField {
                id: field
                objectName: "input"
                Layout.fillWidth: true
                enabled: !root.busy
                placeholderText: "Ask nisse..."
                onAccepted: {
                    root.submit(text)
                    text = ""
                }
            }

            Button {
                objectName: "stop"
                text: "Stop"
                visible: root.busy
                onClicked: {
                    root.stopRequested = true
                    root.client.cancel(root.session)
                }
            }
        }
    }
}
