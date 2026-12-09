// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../qml"

// N-701: the AI's quiet jobs in Settings: each job's purpose, schedule and last result, the Stop button and what it calls, and
// the note when there are none. The jobs live in the daemon (ListJobs, RemoveJob); the stub stands in for it.
TestCase {
    id: tc
    name: "jobs"
    when: windowShown
    width: 420
    height: 600
    visible: true

    QtObject {
        id: stub
        property var jobs: []
        property string listError: ""
        property var removed: []
        property string removeFail: ""
        signal reconnected()

        function jobList() {
            return JSON.stringify({ jobs: listError === "" ? jobs : [], error: listError })
        }
        function removeJob(name) {
            removed.push(name)
            if (removeFail === "")
                jobs = jobs.filter(function (j) { return j.name !== name })
            return removeFail
        }
    }

    JobsView {
        id: view
        width: 420
        client: stub
    }

    function job(name, last) {
        return { name: name, purpose: "Back up the notes folder.", schedule: "daily", command: "rsync -a ~/Notes /mnt/b",
                 session: "s1", created: "2026-12-09T10:00:00Z", last: last }
    }

    function init() {
        stub.jobs = []
        stub.listError = ""
        stub.removed = []
        stub.removeFail = ""
        view.refresh()
    }

    function textOf(name) {
        var item = findChild(view, name)
        verify(item !== null, "no " + name)
        return item.text
    }

    function test_each_job_shows_its_purpose_schedule_and_last_result() {
        stub.jobs = [job("notes-backup", null),
                     job("tidy", { result: "ok", exit: 0, finished: "2026-12-09T11:00:00Z", tail: "" }),
                     job("broken", { result: "failed", exit: 3, finished: "2026-12-09T11:00:00Z", tail: "disk full" })]
        view.refresh()
        compare(textOf("purpose_notes-backup"), "Back up the notes folder.")
        verify(textOf("schedule_notes-backup").indexOf("daily") >= 0)
        compare(textOf("result_notes-backup"), "Not run yet.")
        compare(textOf("result_tidy"), "Last run worked.")
        verify(textOf("result_broken").indexOf("failed") >= 0)
        verify(textOf("result_broken").indexOf("disk full") >= 0)
        verify(!findChild(view, "emptyNote").visible)
    }

    function test_no_jobs_says_so() {
        verify(findChild(view, "emptyNote").visible)
    }

    function test_stop_removes_the_job_and_the_list_follows() {
        stub.jobs = [job("notes-backup", null), job("tidy", null)]
        view.refresh()
        mouseClick(findChild(view, "stop_tidy"))
        compare(stub.removed, ["tidy"])
        compare(findChild(view, "stop_tidy"), null)
        verify(findChild(view, "stop_notes-backup") !== null)
    }

    function test_a_refused_stop_and_a_daemon_error_are_shown() {
        stub.jobs = [job("tidy", null)]
        view.refresh()
        stub.removeFail = "systemctl failed"
        mouseClick(findChild(view, "stop_tidy"))
        verify(textOf("errorNote").indexOf("systemctl failed") >= 0)
        stub.listError = "The daemon is away."
        view.refresh()
        compare(textOf("errorNote"), "The daemon is away.")
    }
}
