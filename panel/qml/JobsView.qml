// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The AI's quiet jobs (N-701): what each one is for, when it runs and how its last run went, and a Stop button that deletes
// it. The jobs live in the daemon (ListJobs, RemoveJob); this view shows them.
ColumnLayout {
    id: root
    // shown behind the help button beside "Automatic Jobs" in Settings
    readonly property string intro: "Jobs Claude set up to run on a schedule, such as a weekly cleanup. They work quietly; "
        + "a failed run shows here. Stop deletes a job."
    property var client
    property var jobs: []
    property string errorText: ""

    spacing: 6

    function refresh() {
        var text = client && client.jobList ? client.jobList() : ""
        var parsed = null
        try {
            parsed = JSON.parse(text)
        } catch (e) {
            parsed = null
        }
        if (parsed === null || typeof parsed !== "object" || !Array.isArray(parsed.jobs)) {
            jobs = []
            errorText = "Could not read the jobs from the nisse daemon."
            return
        }
        jobs = parsed.jobs
        errorText = parsed.error ? parsed.error : ""
    }

    function resultText(last) {
        if (!last)
            return "Not run yet."
        if (last.result === "ok")
            return "Last run worked."
        var words = "Last run failed (exit " + last.exit + ")."
        var tail = last.tail ? String(last.tail).trim() : ""
        if (tail !== "") {
            var lines = tail.split("\n")
            words += " " + lines[lines.length - 1]
        }
        return words
    }

    function stop(name) {
        var error = client.removeJob(name)
        refresh()
        if (error !== "")
            errorText = "Could not stop " + name + ": " + error
    }

    Component.onCompleted: refresh()
    onVisibleChanged: if (visible) refresh()

    Connections {
        target: root.client
        function onReconnected() { root.refresh() }
    }

    Label {
        objectName: "errorNote"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: "#c0392b"
        text: root.errorText
        visible: root.errorText !== ""
    }

    Label {
        objectName: "emptyNote"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        opacity: 0.7
        text: "No jobs yet."
        visible: root.jobs.length === 0 && root.errorText === ""
    }

    Repeater {
        model: root.jobs
        delegate: RowLayout {
            required property var modelData
            objectName: "job_" + modelData.name
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label {
                    text: modelData.name
                    font.bold: true
                }
                Label {
                    objectName: "purpose_" + modelData.name
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: modelData.purpose
                }
                Label {
                    objectName: "schedule_" + modelData.name
                    opacity: 0.7
                    text: "Runs " + modelData.schedule + "."
                }
                Label {
                    objectName: "result_" + modelData.name
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: modelData.last && modelData.last.result !== "ok" ? "#c0392b" : palette.text
                    text: root.resultText(modelData.last)
                }
            }
            Button {
                objectName: "stop_" + modelData.name
                text: "Stop"
                onClicked: root.stop(modelData.name)
            }
        }
    }
}
