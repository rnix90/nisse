# SPDX-License-Identifier: GPL-2.0-or-later
import copy
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import screen_check as sc  # noqa: E402

# One reply as the guest printed it, with the console's noise around it.
CLICKED = '{"id":1,"ok":true,"result":{"frame_change":0.3006,"no_effect":false,"resolved_x":640,"resolved_y":396,"settled":true}}'
GOOD = {
    "steps": [(name, {"ok": True, "result": {"no_effect": False}}) for name, _ in sc.SETUP_STEPS],
    "setup_done": True,
    "after_setup": "greeter",
    "login": {"Class": "user", "Type": "wayland", "Name": "someone"},
    "user": "someone",
    "locked_before": "yes",
    "locked_after": "no",
    "sent": sc.TYPED,
    "typed": sc.TYPED,
    "layouts": 'a(sss) 1 "us" "" "English (Dvorak)"',
    "socket_cloexec": True,
    "own_eye": {"squatter": "The eye did not answer (another program is answering for nisse's local model).",
                "service": "The eye says: A stand-in screen."},
    "second": {"group": "u 1", "typed": "yz@"},
    "midway": "approval_waiting",
    "full": {"held": True, "stopped": True},
    "ctrl_held_at_kill": True,
    "after_kill": "a",
    "denials": "<no matches>",
    "saved": {"names": ["unlock"], "act": "ok", "cli": "refused", "store": "wallet", "leak": "no", "audit": "yes"},
    "tools_listed": ["observe", "look", "act"],
    "tools_picture": [1280, 800],
    "stopped_said": "stopped: All AI activity is stopped.",
    "person_release": "not_allowed",
    "remote_open": True,
    "after_release": [1280, 800],
    "eye": {"tools": ["observe", "look", "locate", "act"], "said": "The eye says: A stand-in screen.", "picture": None,
            "looked": "not_allowed: Pictures are not sent to Claude."},
    "person": {"before": "ok", "during": "person_active", "looking": "ok", "after": "ok"},
    "approval": {"acting": "approval_waiting", "looking": "ok", "after": "ok", "daemon_gone": "ok"},
    "remote": {"off": "not_allowed", "forward_off": "not_allowed", "on": "ok", "forward_on": "ok", "status": "true"},
    "indicator": {"use": True, "tooltip": '(sa(iiay)ss) "" 0 "nisse" "AI Is Using the Screen"', "idle": False},
}


def problems(**changes):
    facts = copy.deepcopy(GOOD)
    facts.update(changes)
    return sc.judge(facts)


def only(found, word):
    assert len(found) == 1 and word in found[0], found


def test_a_run_with_everything_passes():
    assert sc.judge(copy.deepcopy(GOOD)) == []


def test_each_stage_is_named_when_it_fails():
    steps = copy.deepcopy(GOOD["steps"])
    steps[3] = (steps[3][0], {"ok": True, "result": {"no_effect": True}})
    only(problems(steps=steps), steps[3][0])
    steps[3] = (steps[3][0], {"ok": False, "error": {"kind": "stale", "message": "x"}})
    only(problems(steps=steps), "stale")
    steps[3] = (steps[3][0], None)
    only(problems(steps=steps), steps[3][0])
    only(problems(steps=GOOD["steps"][:4]), "setup stopped")
    only(problems(setup_done=False), "not marked done")
    only(problems(after_setup="user"), "login screen")
    only(problems(login=None), "login")
    only(problems(login={"Class": "greeter", "Type": "wayland", "Name": "plasmalogin"}), "login")
    only(problems(locked_before="no"), "did not lock")
    only(problems(locked_after="yes"), "unlock")
    only(problems(typed="Hello"), "typed")
    only(problems(ctrl_held_at_kill=False), "Ctrl")
    only(problems(after_kill=""), "after the kill")
    only(problems(denials="type=AVC msg=audit(1): avc:  denied  { read }"), "SELinux")


def test_a_run_that_stopped_early_names_what_is_missing():
    found = sc.judge({"steps": [], "user": "someone"})
    for word in ("setup stopped", "not marked done", "login", "did not lock", "typed", "Ctrl", "SELinux"):
        assert any(word in p for p in found), (word, found)


def test_nothing_is_done_after_a_stage_that_did_not_pass():
    ran, said = [], []
    stages = [(name, lambda name=name: ran.append(name), lambda facts, ok=ok: ok)
              for name, ok in (("setup", True), ("login", False), ("lock", True))]
    sc.run_stages(stages, {}, said.append)
    assert ran == ["setup", "login"], "what follows a failed stage would act on the wrong screen"
    assert said == ["stage done: setup", "stage failed: login"]


def test_a_stage_that_times_out_is_a_named_failure_without_the_console():
    def times_out():
        raise TimeoutError("command timed out: 'x'; tail: 'what the console showed'")

    ran, said, facts = [], [], {"steps": [], "user": "someone"}
    sc.run_stages([("setup", times_out, lambda facts: True), ("login", lambda: ran.append(1), lambda facts: True)],
                  facts, said.append)
    assert not ran
    assert said == ["stage failed: setup (TimeoutError: command timed out: 'x')"]
    broke = [p for p in sc.judge(facts) if "setup" in p and "TimeoutError" in p]
    assert broke and "console" not in broke[0], "the console tail can hold what was typed at the login"


def test_each_stage_knows_when_it_passed():
    assert list(sc.PASSED) == ["setup", "login", "lock", "typing", "tools", "person", "remote"]
    for name, passed in sc.PASSED.items():
        assert passed(copy.deepcopy(GOOD)), name
        if name not in ("typing", "tools", "person", "remote"):
            assert not passed({"steps": [], "user": "someone"}), name


def test_the_reply_is_found_among_the_console_noise():
    assert sc.reply(f"echo __D1__$?__\n{CLICKED}\n[root@nisse ~]# ")["result"]["no_effect"] is False
    assert sc.reply("The screen service cannot be reached (x).") is None


def test_the_setup_walk_ends_with_finish_and_unticks_the_download():
    names = [name for name, _ in sc.SETUP_STEPS]
    assert names[0] == "welcome" and names[-1] == "finish"
    assert "boards-untick" in names


def test_the_ai_tools_and_the_kill_switch_are_judged():
    only(problems(tools_listed=None), "tools were not listed")
    only(problems(tools_picture=None), "got no picture")
    only(problems(stopped_said="Picture 1280x800."), "did not stop the tools")
    only(problems(person_release=None), "release the stop themselves")
    only(problems(remote_open=False), "remote login")
    only(problems(after_release=None), "after the release")


def test_the_local_eye_is_judged():
    only(problems(eye={**GOOD["eye"], "tools": ["observe", "look", "act"]}), "locate")
    only(problems(eye={**GOOD["eye"], "said": "Picture 1280x800."}), "description")
    only(problems(eye={**GOOD["eye"], "picture": [1280, 800]}), "description")
    only(problems(eye={**GOOD["eye"], "looked": "picture"}), "pictures off")
    assert any("local eye" in p for p in problems(eye=None))


def test_the_tools_client_line_is_found_among_the_consoles_noise():
    out = "\n".join(["prompt$ x", 'MCP {"tools": ["observe"], "picture": [2, 3]}', "more"])
    assert sc.mcp_answer(out) == {"tools": ["observe"], "picture": [2, 3]}
    assert sc.mcp_answer("Traceback ...") == {}


def changed(fact, key, value):
    return {fact: dict(GOOD[fact], **{key: value})}


def test_the_person_the_approvals_and_the_indicator_are_judged():
    only(problems(**changed("person", "before", "stopped")), "before the stand-in person")
    only(problems(**changed("person", "during", "ok")), "did not pause")
    only(problems(**changed("person", "looking", "person_active")), "could not look")
    only(problems(**changed("person", "after", "person_active")), "not let back")
    only(problems(**changed("approval", "acting", "ok")), "waiting approval did not stop")
    only(problems(**changed("approval", "looking", "approval_waiting")), "look while an approval")
    only(problems(**changed("approval", "after", "approval_waiting")), "after the answer")
    only(problems(**changed("approval", "daemon_gone", "approval_waiting")), "stopped with one waiting")
    only(problems(**changed("indicator", "use", False)), "daemon did not say")
    only(problems(**changed("indicator", "tooltip", '"Ready"')), "tray did not say")
    only(problems(**changed("indicator", "idle", True)), "still said")


def test_remote_screen_control_is_judged():
    only(problems(**changed("remote", "off", "ok")), "with Remote Screen Control off")
    only(problems(**changed("remote", "forward_off", "ok")), "forwarded socket got in")
    only(problems(**changed("remote", "on", "not_allowed")), "refused with the choice on")
    only(problems(**changed("remote", "forward_on", None)), "forwarded socket did not work")
    only(problems(**changed("remote", "status", "unset")), "status")


def test_what_the_guest_printed_is_found_by_its_tag():
    assert sc.printed("\n".join(["x", 'PERSON {"before": "ok"}', "y"]), "PERSON") == {"before": "ok"}
    assert sc.printed("PERSON {broken", "PERSON") == {}
    assert sc.act_result(sc.reply(CLICKED)) == "ok"
    assert sc.act_result({"id": 1, "ok": False, "error": {"kind": "person_active"}}) == "person_active"
    assert sc.act_result(None) is None


# What the forwarded socket logs on Fedora 44: its sshd domain only logs, so nothing is blocked.
SSHD_SOCK = ('type=AVC msg=audit(1.4:447): avc:  denied  { write } for  pid=1 comm="sshd-session" name="sock" '
             'dev="tmpfs" ino=1803 scontext=system_u:system_r:sshd_session_t:s0 tcontext=system_u:object_r:var_run_t:s0 '
             'tclass=sock_file permissive=1')
SSHD_CONNECT = ('type=AVC msg=audit(1.4:448): avc:  denied  { connectto } for  pid=1 comm="sshd-session" '
                'path="/run/nisse-screen/sock" scontext=system_u:system_r:sshd_session_t:s0 '
                'tcontext=system_u:system_r:unconfined_service_t:s0 tclass=unix_stream_socket permissive=1')


def test_only_the_log_only_lines_of_the_forwarded_socket_are_expected():
    assert problems(denials=SSHD_SOCK + chr(10) + SSHD_CONNECT) == []
    other = 'type=AVC msg=audit(2.0:9): avc:  denied  { read } comm="nisse-screen" permissive=0'
    only(problems(denials=SSHD_SOCK + chr(10) + other), "SELinux")
    # the same access once it is enforced would break the forwarded socket
    only(problems(denials=SSHD_CONNECT.replace("permissive=1", "permissive=0")), "SELinux")
    only(problems(denials=SSHD_CONNECT.replace("nisse-screen/sock", "other/sock")), "SELinux")
    only(problems(denials=""), "SELinux")
    only(problems(denials="ausearch: command not found"), "SELinux")


def test_the_saved_password_is_judged():
    only(problems(**changed("saved", "names", [])), "not listed")
    only(problems(**changed("saved", "act", "person_active")), "was not typed")
    # review N-812d: the command line types no saved password (no check of the focus there); the AI's screen tools do
    only(problems(**changed("saved", "cli", "ok")), "command line")
    # N-706: the password is in the wallet; the old root-only store must be gone
    only(problems(**changed("saved", "store", "old")), "old root-only password store")
    only(problems(**changed("saved", "leak", "yes")), "in the service's log")
    only(problems(**changed("saved", "audit", "no")), "does not name")


def test_what_the_final_review_found_is_judged_on_the_machine():
    only(problems(layouts='a(sss) 1 "us" "" "English (US)"'), "variant layout")
    only(problems(layouts=None), "variant layout")
    only(problems(socket_cloexec=False), "socket")
    good = GOOD["own_eye"]
    only(problems(own_eye=dict(good, squatter="The eye says: A stand-in screen.")), "on its port")
    only(problems(own_eye=dict(good, service=good["squatter"])), "on its port")
    only(problems(own_eye=None), "on its port")
    only(problems(second={"group": "u 0", "typed": "yz@"}), "second layout")
    only(problems(second={"group": "u 1", "typed": "zy\""}), "second layout")
    only(problems(second=None), "second layout")
    only(problems(midway="ok"), "while the AI was typing")
    only(problems(midway=None), "while the AI was typing")
    only(problems(full={"held": True, "stopped": False}), "kill switch")
    only(problems(full={"held": False, "stopped": True}), "kill switch")
    only(problems(full=None), "kill switch")

