// SPDX-License-Identifier: GPL-2.0-or-later
//! The socket: who is calling, one thread per connection, one thread that does the work. A stop is recorded by the
//! connection that brings it, so that it takes effect while the worker is in the middle of an action.

use std::collections::HashMap;
use std::io::{self, BufRead, BufReader, Read, Write};
use std::os::fd::{AsRawFd, FromRawFd};
use std::os::unix::net::{UnixListener, UnixStream};
use std::path::Path;
use std::process::Command;
use std::sync::mpsc::{self, RecvTimeoutError, Sender};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use crate::handler::{apply_stop, audit_line, audit_what, Dirs, Service};
use crate::policy::Caller;
use crate::proto::*;

pub const SOCKET: &str = "/run/nisse-screen/sock";
/// A request is small: 500 characters of typing at the most.
const MAX_LINE: u64 = 64 * 1024;
/// So that one account cannot take every connection and keep the others' kill switch out.
const MAX_PER_USER: u32 = 8;
const IDLE: Duration = Duration::from_secs(30);
const TICK: Duration = Duration::from_secs(5);
/// The longest an action can take: several screenshots, each with its own time limit.
const REPLY_WAIT: Duration = Duration::from_secs(300);
const DAEMON: &str = "/usr/bin/nisse-daemon";

type Job = (Caller, Request, Sender<Response>);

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
    // SAFETY: systemd passes the first socket as descriptor 3, and nothing else here uses it.
    Ok(unsafe { UnixListener::from_raw_fd(3) })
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
    user_sessions: impl Fn() -> Vec<String>,
) -> bool {
    match session_scope(cgroup) {
        Some(id) => remote(id).unwrap_or(true),
        None => user_sessions().iter().any(|id| remote(id).unwrap_or(true)),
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
                    .map_or_else(Vec::new, |ids| ids.split_whitespace().map(str::to_string).collect())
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

/// Serves connections until the listener fails. `make` builds the service on the thread that runs it.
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
                Ok((caller, request, reply)) => {
                    // The caller may have gone away; the action is still done and recorded.
                    let _ = reply.send(service.handle(&caller, request));
                }
                Err(RecvTimeoutError::Timeout) => {}
                Err(RecvTimeoutError::Disconnected) => return,
            }
            service.tick(Instant::now());
        }
    });
    let shared = Arc::new((dirs, identify, log, Mutex::new(HashMap::<u32, u32>::new())));
    for stream in listener.incoming() {
        let stream = stream?;
        let (shared, jobs) = (shared.clone(), jobs.clone());
        std::thread::spawn(move || {
            let (dirs, identify, log, open) = &*shared;
            let Ok(caller) = identify(&stream) else {
                return;
            };
            {
                let Ok(mut open) = open.lock() else { return };
                let count = open.entry(caller.uid).or_insert(0);
                if caller.uid != 0 && *count >= MAX_PER_USER {
                    return;
                }
                *count += 1;
            }
            // A dropped connection is the caller's business.
            let _ = connection(&stream, &caller, &jobs, dirs, log);
            if let Ok(mut open) = open.lock() {
                if let Some(count) = open.get_mut(&caller.uid) {
                    *count = count.saturating_sub(1);
                }
            }
        });
    }
    Ok(())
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
    loop {
        let mut line = Vec::new();
        reader.by_ref().take(MAX_LINE + 1).read_until(b'\n', &mut line)?;
        if line.is_empty() {
            return Ok(());
        }
        if line.len() as u64 > MAX_LINE {
            let response = Response::err(0, ErrorKind::Invalid, "That request is too long.");
            return writer.write_all(encode_line(&response).as_bytes());
        }
        let request = std::str::from_utf8(&line)
            .map_err(|_| "bad line: not text".to_string())
            .and_then(decode_line::<Request>);
        let response = match request {
            Err(error) => Response::err(0, ErrorKind::Invalid, &error),
            Ok(Request {
                id,
                op: op @ Op::Stop { engaged },
            }) => {
                let result = apply_stop(dirs, caller, engaged);
                if let Some(what) = audit_what(&op) {
                    log(audit_line(caller, &what, result.as_ref().err()));
                }
                match result {
                    Ok(()) => Response::ok_with(id, serde_json::json!({})),
                    Err(error) => Response::err(id, error.kind, &error.message),
                }
            }
            Ok(request) => {
                let id = request.id;
                let (reply, answer) = mpsc::channel();
                jobs.send((*caller, request, reply)).ok();
                answer
                    .recv_timeout(REPLY_WAIT)
                    .unwrap_or_else(|_| Response::err(id, ErrorKind::Timeout, "The screen service did not answer."))
            }
        };
        writer.write_all(encode_line(&response).as_bytes())?;
    }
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
