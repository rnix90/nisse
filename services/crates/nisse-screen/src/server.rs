// SPDX-License-Identifier: GPL-2.0-or-later
//! The socket: who is calling, one thread per connection, one thread that does the work. A stop is recorded by the
//! connection that brings it, so that it takes effect while the worker is in the middle of an action.

use std::collections::{HashMap, VecDeque};
use std::io::{self, BufRead, BufReader, Read, Write};
use std::net::Shutdown;
use std::os::fd::{AsRawFd, FromRawFd, RawFd};
use std::os::unix::net::{UnixListener, UnixStream};
use std::path::Path;
use std::process::Command;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{self, RecvTimeoutError, Sender};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use crate::handler::{apply_approvals, apply_stop, audit_line, audit_what, Dirs, Service};
use crate::policy::Caller;
use crate::proto::*;

pub const SOCKET: &str = "/run/nisse-screen/sock";
/// A request is small: 500 characters of typing at the most.
const MAX_LINE: u64 = 64 * 1024;
/// So that one account cannot take every connection and keep the others' kill switch out.
const MAX_PER_USER: u32 = 8;
/// Past that, this many of its connections at a time may still bring a kill switch or a waiting approval.
const MAX_OVER: usize = 4;
const OVER_WAIT: Duration = Duration::from_secs(2);
/// How often a connection that waits for its answer looks whether its caller is still there.
const LOOK_EVERY: Duration = Duration::from_millis(100);
const IDLE: Duration = Duration::from_secs(30);
const TICK: Duration = Duration::from_secs(5);
/// The longest an action can take: several screenshots, each with its own time limit.
const REPLY_WAIT: Duration = Duration::from_secs(300);
const DAEMON: &str = "/usr/bin/nisse-daemon";

/// The last part is set once the caller has gone, so that what has not started is not done.
type Job = (Caller, Request, Sender<Response>, Arc<AtomicBool>);

/// The listening socket systemd hands over.
pub fn systemd_listener() -> io::Result<UnixListener> {
    let ours = std::env::var("LISTEN_PID").is_ok_and(|p| p == std::process::id().to_string());
    let count: u32 = std::env::var("LISTEN_FDS")
        .ok()
        .and_then(|n| n.parse().ok())
        .unwrap_or(0);
    if !ours || count == 0 {
        return Err(io::Error::other("nisse-screen serve is started by its systemd socket"));
    }
    // systemd passes the first socket as descriptor 3, and nothing else here uses it.
    adopt(3)
}

/// Takes over a listening socket that was handed over by number.
pub fn adopt(fd: RawFd) -> io::Result<UnixListener> {
    // Not for the programs this service starts: they run as other accounts, and whoever holds it can answer as it.
    // SAFETY: only sets a flag; a number that is not open is an error.
    if unsafe { libc::fcntl(fd, libc::F_SETFD, libc::FD_CLOEXEC) } < 0 {
        return Err(io::Error::last_os_error());
    }
    // SAFETY: the descriptor is the caller's to give away.
    Ok(unsafe { UnixListener::from_raw_fd(fd) })
}

/// A session's id when the process is in a login session: `/user.slice/user-N.slice/session-ID.scope` exactly. Units a
/// person makes live further down, under their user manager, whatever they call them.
fn session_scope(cgroup: &str) -> Option<&str> {
    let path = cgroup.lines().find_map(|l| l.strip_prefix("0::/"))?;
    let mut parts = path.split('/');
    let (top, user, scope) = (parts.next()?, parts.next()?, parts.next()?);
    if top != "user.slice" || !user.starts_with("user-") || !user.ends_with(".slice") {
        return None;
    }
    scope.strip_prefix("session-")?.strip_suffix(".scope")
}

/// Whether a caller counts as remote (design section 8). In a login session: as that session is. Outside one (a user
/// service, which a remote login can start): remote while its person has any remote login. Not knowing counts as
/// remote.
pub fn remote_from(
    cgroup: &str,
    remote: impl Fn(&str) -> Option<bool>,
    user_sessions: impl Fn() -> Option<Vec<String>>,
) -> bool {
    match session_scope(cgroup) {
        Some(id) => remote(id).unwrap_or(true),
        None => user_sessions().is_none_or(|ids| ids.iter().any(|id| remote(id).unwrap_or(true))),
    }
}

fn loginctl(args: &[&str]) -> Option<String> {
    let output = Command::new("loginctl").args(args).output().ok()?;
    output
        .status
        .success()
        .then(|| String::from_utf8_lossy(&output.stdout).trim().to_string())
}

fn peer(stream: &UnixStream) -> io::Result<libc::ucred> {
    let mut credentials = libc::ucred { pid: 0, uid: 0, gid: 0 };
    let mut size = std::mem::size_of::<libc::ucred>() as libc::socklen_t;
    // SAFETY: the buffer is a ucred and `size` says so.
    let rc = unsafe {
        libc::getsockopt(
            stream.as_raw_fd(),
            libc::SOL_SOCKET,
            libc::SO_PEERCRED,
            (&mut credentials as *mut libc::ucred).cast(),
            &mut size,
        )
    };
    if rc == 0 {
        Ok(credentials)
    } else {
        Err(io::Error::last_os_error())
    }
}

/// Whether the account is an administrator (a member of `wheel`, by its primary or any other group).
fn in_wheel(uid: u32) -> bool {
    let mut buffer = vec![0 as libc::c_char; 16 * 1024];
    let mut entry: libc::passwd = unsafe { std::mem::zeroed() };
    let mut found: *mut libc::passwd = std::ptr::null_mut();
    // SAFETY: every pointer is valid for the call; `buffer` outlives the use of `entry.pw_name` below.
    let rc = unsafe { libc::getpwuid_r(uid, &mut entry, buffer.as_mut_ptr(), buffer.len(), &mut found) };
    if rc != 0 || found.is_null() {
        return false;
    }
    let mut group: libc::group = unsafe { std::mem::zeroed() };
    let mut group_buffer = vec![0 as libc::c_char; 64 * 1024];
    let mut found_group: *mut libc::group = std::ptr::null_mut();
    // SAFETY: as above, with the group's own buffer.
    let rc = unsafe {
        libc::getgrnam_r(
            c"wheel".as_ptr(),
            &mut group,
            group_buffer.as_mut_ptr(),
            group_buffer.len(),
            &mut found_group,
        )
    };
    if rc != 0 || found_group.is_null() {
        return false;
    }
    let mut groups = vec![0 as libc::gid_t; 256];
    let mut count = groups.len() as libc::c_int;
    // SAFETY: `groups` holds `count` entries and the name is the NUL-terminated one from the lookup.
    let rc = unsafe { libc::getgrouplist(entry.pw_name, entry.pw_gid, groups.as_mut_ptr(), &mut count) };
    rc >= 0 && groups[..usize::try_from(count).unwrap_or(0)].contains(&group.gr_gid)
}

/// Who is on the other end of a connection, from the kernel and logind, never from what they send.
pub fn identify(stream: &UnixStream) -> io::Result<Caller> {
    let credentials = peer(stream)?;
    let uid = credentials.uid;
    let process = format!("/proc/{}", credentials.pid);
    let daemon = std::fs::read_link(format!("{process}/exe")).is_ok_and(|exe| {
        exe.to_str()
            .is_some_and(|e| e.strip_suffix(" (deleted)").unwrap_or(e) == DAEMON)
    });
    let remote = match std::fs::read_to_string(format!("{process}/cgroup")) {
        Ok(cgroup) => remote_from(
            &cgroup,
            |id| loginctl(&["show-session", id, "-p", "Remote", "--value"]).map(|v| v != "no"),
            || {
                loginctl(&["show-user", &uid.to_string(), "-p", "Sessions", "--value"])
                    .map(|ids| ids.split_whitespace().map(str::to_string).collect())
            },
        ),
        Err(_) => true,
    };
    Ok(Caller {
        uid,
        wheel: in_wheel(uid),
        remote,
        daemon,
    })
}

/// Ends the process if the worker panics, so that systemd starts a fresh one instead of leaving a service that answers
/// nothing.
struct AbortOnPanic;

impl Drop for AbortOnPanic {
    fn drop(&mut self) {
        if std::thread::panicking() {
            std::process::abort();
        }
    }
}

/// Serves connections for good (an accept error is waited out). `make` builds the service on the thread that runs it.
pub fn serve(
    listener: UnixListener,
    dirs: Dirs,
    make: impl FnOnce() -> Service + Send + 'static,
    identify: impl Fn(&UnixStream) -> io::Result<Caller> + Send + Sync + 'static,
    log: impl Fn(String) + Send + Sync + 'static,
) -> io::Result<()> {
    let (jobs, queue) = mpsc::channel::<Job>();
    std::thread::spawn(move || {
        let _guard = AbortOnPanic;
        let mut service = make();
        loop {
            match queue.recv_timeout(TICK) {
                Ok((caller, request, reply, gone)) => {
                    if !gone.load(Ordering::Relaxed) {
                        // The caller may go away meanwhile; the action is still done and recorded.
                        let _ = reply.send(service.handle(&caller, request));
                    }
                }
                Err(RecvTimeoutError::Timeout) => {}
                Err(RecvTimeoutError::Disconnected) => return,
            }
            service.tick(Instant::now());
        }
    });
    let shared = Arc::new((dirs, identify, log, Mutex::new(HashMap::<u32, Held>::new())));
    // How many of each account's connections are being identified (which starts loginctl), counted before it starts.
    let identifying = Arc::new(Mutex::new(HashMap::<u32, u32>::new()));
    for (number, stream) in listener.incoming().enumerate() {
        // review N-812d: running out of descriptors (any account can open connections) is waited out; it ended the service
        let stream = match stream {
            Ok(stream) => stream,
            Err(error) => {
                eprintln!("nisse-screen: a connection could not be taken ({error}); trying again");
                std::thread::sleep(LOOK_EVERY);
                continue;
            }
        };
        let uid = peer(&stream).map(|c| c.uid).ok().filter(|uid| *uid != 0);
        if let Some(uid) = uid {
            let Ok(mut busy) = identifying.lock() else { continue };
            let count = busy.entry(uid).or_default();
            if *count >= MAX_PER_USER + MAX_OVER as u32 {
                // closed unanswered: that account already has as many on their way in as it may have open
                continue;
            }
            *count += 1;
        }
        let (shared, jobs, identifying) = (shared.clone(), jobs.clone(), identifying.clone());
        std::thread::spawn(move || {
            let (dirs, identify, log, held) = &*shared;
            let who = identify(&stream);
            if let (Some(uid), Ok(mut busy)) = (uid, identifying.lock()) {
                if let Some(count) = busy.get_mut(&uid) {
                    *count = count.saturating_sub(1);
                }
            }
            let Ok(caller) = who else {
                return;
            };
            let over = {
                let Ok(mut held) = held.lock() else { return };
                let account = held.entry(caller.uid).or_default();
                let over = caller.uid != 0 && account.open >= MAX_PER_USER;
                if over {
                    let Ok(handle) = stream.try_clone() else { return };
                    // The newest gets in. The oldest can still answer what it has already received.
                    if account.over.len() >= MAX_OVER {
                        if let Some((_, oldest)) = account.over.pop_front() {
                            let _ = oldest.shutdown(Shutdown::Read);
                        }
                    }
                    account.over.push_back((number, handle));
                } else {
                    account.open += 1;
                }
                over
            };
            // A dropped connection is the caller's business.
            let _ = if over {
                urgent(&stream, &caller, dirs, log)
            } else {
                connection(&stream, &caller, &jobs, dirs, log)
            };
            if let Ok(mut held) = held.lock() {
                if let Some(account) = held.get_mut(&caller.uid) {
                    if over {
                        account.over.retain(|(n, _)| *n != number);
                    } else {
                        account.open = account.open.saturating_sub(1);
                    }
                }
            }
        });
    }
    Ok(())
}

/// One account's connections.
#[derive(Default)]
struct Held {
    open: u32,
    over: VecDeque<(usize, UnixStream)>,
}

/// One line from the caller: None at the end, or when it is longer than any request.
fn read_line(reader: &mut BufReader<&UnixStream>) -> io::Result<Option<Vec<u8>>> {
    let mut line = Vec::new();
    reader.by_ref().take(MAX_LINE + 1).read_until(b'\n', &mut line)?;
    Ok((!line.is_empty()).then_some(line))
}

fn parse_line(line: &[u8]) -> Result<Request, String> {
    std::str::from_utf8(line)
        .map_err(|_| "bad line: not text".to_string())
        .and_then(decode_line::<Request>)
}

/// A stop or word of an approval is recorded by the connection that brings it, so that it takes effect while the worker
/// is in the middle of an action. None for everything else, which waits its turn.
fn at_once(dirs: &Dirs, caller: &Caller, request: &Request, log: &impl Fn(String)) -> Option<Response> {
    let result = match request.op {
        Op::Stop { engaged } => apply_stop(dirs, caller, engaged),
        Op::Approvals { waiting } => apply_approvals(dirs, caller, waiting),
        _ => return None,
    };
    if let Some(what) = audit_what(&request.op) {
        log(audit_line(caller, &what, result.as_ref().err()));
    }
    Some(match result {
        Ok(()) => Response::ok_with(request.id, serde_json::json!({})),
        Err(error) => Response::err(request.id, error.kind, &error.message),
    })
}

/// A connection past its account's share: only what holds the AI back is taken.
fn urgent(stream: &UnixStream, caller: &Caller, dirs: &Dirs, log: &impl Fn(String)) -> io::Result<()> {
    stream.set_read_timeout(Some(OVER_WAIT))?;
    stream.set_write_timeout(Some(OVER_WAIT))?;
    let Some(line) = read_line(&mut BufReader::new(stream))? else {
        return Ok(());
    };
    let holds_back = |op: &Op| matches!(op, Op::Stop { engaged: true } | Op::Approvals { waiting: true });
    let response = parse_line(&line)
        .ok()
        .filter(|request| holds_back(&request.op))
        .and_then(|request| at_once(dirs, caller, &request, log));
    match response {
        Some(response) => {
            let mut writer = stream;
            writer.write_all(encode_line(&response).as_bytes())
        }
        None => Ok(()),
    }
}

/// Whether the caller has closed its end (not merely finished sending).
fn hung_up(stream: &UnixStream) -> bool {
    let mut look = libc::pollfd {
        fd: stream.as_raw_fd(),
        events: 0,
        revents: 0,
    };
    // SAFETY: one entry, and the call returns at once.
    let ready = unsafe { libc::poll(&mut look, 1, 0) };
    ready > 0 && look.revents & (libc::POLLHUP | libc::POLLERR) != 0
}

fn connection(
    stream: &UnixStream,
    caller: &Caller,
    jobs: &Sender<Job>,
    dirs: &Dirs,
    log: &impl Fn(String),
) -> io::Result<()> {
    stream.set_read_timeout(Some(IDLE))?;
    stream.set_write_timeout(Some(IDLE))?;
    let mut reader = BufReader::new(stream);
    let mut writer = stream;
    while let Some(line) = read_line(&mut reader)? {
        if line.len() as u64 > MAX_LINE {
            let response = Response::err(0, ErrorKind::Invalid, "That request is too long.");
            return writer.write_all(encode_line(&response).as_bytes());
        }
        let response = match parse_line(&line) {
            Err(error) => Response::err(0, ErrorKind::Invalid, &error),
            Ok(request) => match at_once(dirs, caller, &request, log) {
                Some(response) => response,
                None => {
                    let id = request.id;
                    let (reply, answer) = mpsc::channel();
                    let gone = Arc::new(AtomicBool::new(false));
                    jobs.send((*caller, request, reply, gone.clone())).ok();
                    let asked = Instant::now();
                    loop {
                        match answer.recv_timeout(LOOK_EVERY) {
                            Ok(response) => break response,
                            Err(RecvTimeoutError::Timeout) if hung_up(stream) => {
                                gone.store(true, Ordering::Relaxed);
                                return Ok(());
                            }
                            Err(RecvTimeoutError::Timeout) if asked.elapsed() < REPLY_WAIT => {}
                            Err(_) => {
                                break Response::err(id, ErrorKind::Timeout, "The screen service did not answer.")
                            }
                        }
                    }
                }
            },
        };
        writer.write_all(encode_line(&response).as_bytes())?;
    }
    Ok(())
}

/// One request to the service and its answer.
pub fn call(socket: &Path, op: Op) -> io::Result<Response> {
    let mut stream = UnixStream::connect(socket)?;
    stream.set_read_timeout(Some(REPLY_WAIT))?;
    stream.write_all(encode_line(&Request { id: 1, op }).as_bytes())?;
    let mut reply = String::new();
    BufReader::new(stream).read_line(&mut reply)?;
    decode_line(&reply).map_err(io::Error::other)
}
