// SPDX-License-Identifier: GPL-2.0-or-later
use nisse_screen::policy::*;
use nisse_screen::proto::*;

const FREE: State = State {
    stopped: false,
    approval_waiting: false,
    remote_allowed: false,
};

fn root() -> Caller {
    Caller {
        uid: 0,
        wheel: false,
        remote: false,
        daemon: false,
    }
}

fn person(uid: u32) -> Caller {
    Caller {
        uid,
        wheel: true,
        remote: false,
        daemon: false,
    }
}

fn screen(uid: u32, kind: ScreenKind) -> Screen {
    Screen {
        uid,
        kind,
        session: "2".into(),
        user: "someone".into(),
    }
}

fn observe() -> Op {
    Op::Observe { region: None }
}

fn click() -> Op {
    Op::Act(ActArgs {
        x: Some(1),
        y: Some(1),
        ..ActArgs::new(ActKind::Click)
    })
}

fn kind_of(result: Result<(), Refusal>) -> ErrorKind {
    result.expect_err("should be refused").kind
}

#[test]
fn local_callers_see_their_own_screen_and_the_login_and_setup_screens() {
    for screen in [
        screen(1000, ScreenKind::Person),
        screen(990, ScreenKind::Login),
        screen(978, ScreenKind::Setup),
    ] {
        for caller in [root(), person(1000)] {
            for op in [observe(), click()] {
                assert_eq!(decide(&op, &caller, &screen, &FREE), Ok(()), "{caller:?} {screen:?}");
            }
        }
    }
}

#[test]
fn another_persons_screen_is_for_root_only() {
    let theirs = screen(1001, ScreenKind::Person);
    assert_eq!(
        kind_of(decide(&observe(), &person(1000), &theirs, &FREE)),
        ErrorKind::NotAllowed
    );
    assert_eq!(decide(&observe(), &root(), &theirs, &FREE), Ok(()));
}

#[test]
fn someone_without_administrator_rights_may_only_ping_and_stop() {
    let caller = Caller {
        wheel: false,
        ..person(1000)
    };
    let own = screen(1000, ScreenKind::Person);
    assert_eq!(decide(&Op::Ping, &caller, &own, &FREE), Ok(()));
    assert_eq!(decide(&Op::Stop { engaged: true }, &caller, &own, &FREE), Ok(()));
    for op in [
        observe(),
        click(),
        Op::Read {
            path: "snap-1.png".into(),
        },
    ] {
        assert_eq!(
            kind_of(decide(&op, &caller, &own, &FREE)),
            ErrorKind::NotAllowed,
            "{op:?}"
        );
    }
}

#[test]
fn a_system_account_cannot_stop_the_screen() {
    let nobody = Caller {
        uid: 99,
        wheel: false,
        remote: false,
        daemon: false,
    };
    let own = screen(1000, ScreenKind::Person);
    assert_eq!(
        kind_of(decide(&Op::Stop { engaged: true }, &nobody, &own, &FREE)),
        ErrorKind::NotAllowed
    );
}

#[test]
fn a_remote_login_needs_the_switch_even_for_root() {
    let own = screen(1000, ScreenKind::Person);
    for caller in [
        Caller {
            remote: true,
            ..person(1000)
        },
        Caller { remote: true, ..root() },
    ] {
        for op in [
            observe(),
            click(),
            Op::Read {
                path: "snap-1.png".into(),
            },
        ] {
            assert_eq!(
                kind_of(decide(&op, &caller, &own, &FREE)),
                ErrorKind::NotAllowed,
                "{op:?}"
            );
        }
        let allowed = State {
            remote_allowed: true,
            ..FREE
        };
        assert_eq!(decide(&observe(), &caller, &own, &allowed), Ok(()));
    }
}

#[test]
fn a_stop_refuses_every_look_and_act() {
    let stopped = State { stopped: true, ..FREE };
    let own = screen(1000, ScreenKind::Person);
    for op in [
        observe(),
        click(),
        Op::Read {
            path: "snap-1.png".into(),
        },
    ] {
        assert_eq!(
            kind_of(decide(&op, &root(), &own, &stopped)),
            ErrorKind::Stopped,
            "{op:?}"
        );
    }
    assert_eq!(decide(&Op::Ping, &root(), &own, &stopped), Ok(()));
    assert_eq!(decide(&Op::Stop { engaged: false }, &root(), &own, &stopped), Ok(()));
}

#[test]
fn only_root_and_the_daemon_release_a_stop_or_report_approvals() {
    let own = screen(1000, ScreenKind::Person);
    let daemon = Caller {
        daemon: true,
        ..person(1000)
    };
    for op in [
        Op::Stop { engaged: false },
        Op::Approvals { waiting: false },
        Op::Approvals { waiting: true },
    ] {
        assert_eq!(
            kind_of(decide(&op, &person(1000), &own, &FREE)),
            ErrorKind::NotAllowed,
            "{op:?}"
        );
        assert_eq!(decide(&op, &daemon, &own, &FREE), Ok(()), "{op:?}");
        assert_eq!(decide(&op, &root(), &own, &FREE), Ok(()), "{op:?}");
    }
}

#[test]
fn a_waiting_approval_refuses_input_and_still_lets_it_look() {
    let waiting = State {
        approval_waiting: true,
        ..FREE
    };
    let own = screen(1000, ScreenKind::Person);
    assert_eq!(
        kind_of(decide(&click(), &person(1000), &own, &waiting)),
        ErrorKind::ApprovalWaiting
    );
    assert_eq!(decide(&observe(), &person(1000), &own, &waiting), Ok(()));
    let settle = Op::Act(ActArgs::new(ActKind::WaitSettled));
    assert_eq!(
        decide(&settle, &person(1000), &own, &waiting),
        Ok(()),
        "waiting for the screen presses nothing"
    );
}

#[test]
fn the_daemon_releases_a_stop_while_its_person_also_has_a_remote_login() {
    // The daemon is a user service: with an SSH login open anywhere for that person it counts as remote.
    let caller = Caller {
        daemon: true,
        remote: true,
        ..person(1000)
    };
    let own = screen(1000, ScreenKind::Person);
    assert_eq!(decide(&Op::Stop { engaged: false }, &caller, &own, &FREE), Ok(()));
}

#[test]
fn saved_passwords_are_for_administrators_and_remote_ones_only_when_that_is_on() {
    let mine = screen(1000, ScreenKind::Person);
    let busy = State {
        stopped: true,
        approval_waiting: true,
        remote_allowed: false,
    };
    let plain = Caller {
        wheel: false,
        ..person(1000)
    };
    let remote = Caller {
        remote: true,
        ..person(1000)
    };
    let remote_on = State {
        remote_allowed: true,
        ..FREE
    };
    for op in [
        Op::PasswordSet {
            name: "a".into(),
            value: Secret::new("b"),
        },
        Op::PasswordList,
        Op::PasswordRemove { name: "a".into() },
    ] {
        // Managing the list is not acting on the screen: a stop or a waiting approval does not hold it.
        assert_eq!(decide(&op, &person(1000), &mine, &busy), Ok(()), "{op:?}");
        assert_eq!(decide(&op, &root(), &mine, &FREE), Ok(()), "{op:?}");
        assert_eq!(
            kind_of(decide(&op, &plain, &mine, &FREE)),
            ErrorKind::NotAllowed,
            "{op:?}"
        );
        assert_eq!(
            kind_of(decide(&op, &remote, &mine, &FREE)),
            ErrorKind::NotAllowed,
            "{op:?}"
        );
        assert_eq!(decide(&op, &remote, &mine, &remote_on), Ok(()), "{op:?}");
    }
}
