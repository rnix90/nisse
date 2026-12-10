// SPDX-License-Identifier: GPL-2.0-or-later
//! The virtual mouse and keyboard (design section 6). `perform` turns an action into events; everything is checked before
//! the first one, and whatever is pressed is released, whatever fails in between. `Uinput` is the real device: when this
//! process dies the kernel removes it, which releases anything still held.

use std::fs::{File, OpenOptions};
use std::io::{self, Write};
use std::os::fd::AsRawFd;
use std::os::unix::fs::OpenOptionsExt;
use std::time::Duration;

use crate::keymap::{plan_key, plan_named, plan_text, KeyTable, PlanError, Stroke};
use crate::proto::{ActArgs, ActKind, ErrorKind, Modifier, WireError};

pub const BUTTON_LEFT: u16 = 0x110;
pub const BUTTON_RIGHT: u16 = 0x111;
/// The range of the virtual pointer, on both axes.
const POINTER_MAX: i64 = 32767;
const MAX_TEXT: usize = 500;
const MAX_SCROLL: i32 = 50;
const DRAG_STEPS: i64 = 20;
/// The names the devices carry, so that input from them is not taken for the person's.
pub const POINTER_NAME: &str = "nisse Screen Pointer";
pub const KEYBOARD_NAME: &str = "nisse Screen Keyboard";

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Event {
    /// A position in device units, 0 to 32767.
    Move(i32, i32),
    Button(u16, bool),
    /// One notch; positive is away from the person (up).
    Wheel(i32),
    /// One notch sideways; positive is right.
    HWheel(i32),
    Key(u16, bool),
}

pub trait Device {
    fn emit(&mut self, event: Event) -> io::Result<()>;
    /// Time for the receiver to take in what was sent.
    fn pause(&mut self, _ms: u64) {}
}

fn invalid(message: impl Into<String>) -> WireError {
    WireError::new(ErrorKind::Invalid, message)
}

fn failed(error: io::Error) -> WireError {
    WireError::new(ErrorKind::Failed, format!("the virtual device failed: {error}"))
}

fn modifier_code(modifier: Modifier) -> u16 {
    match modifier {
        Modifier::Ctrl => 29,
        Modifier::Shift => 42,
        Modifier::Alt => 56,
    }
}

/// The device position of the middle of pixel `v` of `extent`, rounded down.
fn scale(v: i32, extent: u32) -> i32 {
    (((2 * i64::from(v) + 1) * POINTER_MAX) / (2 * i64::from(extent))) as i32
}

fn point(x: Option<i32>, y: Option<i32>, screen: (u32, u32)) -> Result<(i32, i32), WireError> {
    let (Some(x), Some(y)) = (x, y) else {
        return Err(invalid("This action needs a position."));
    };
    if x < 0 || y < 0 || i64::from(x) >= i64::from(screen.0) || i64::from(y) >= i64::from(screen.1) {
        return Err(invalid(format!(
            "That position is outside the {}x{} screen.",
            screen.0, screen.1
        )));
    }
    Ok((x, y))
}

fn move_to(dev: &mut dyn Device, (x, y): (i32, i32), screen: (u32, u32)) -> io::Result<()> {
    dev.emit(Event::Move(scale(x, screen.0), scale(y, screen.1)))
}

/// Presses `keys` in order, runs `body`, releases what was pressed in reverse order whatever happened.
fn holding(
    dev: &mut dyn Device,
    events: &[Event],
    body: impl FnOnce(&mut dyn Device) -> io::Result<()>,
) -> io::Result<()> {
    let mut down = Vec::new();
    let mut result = Ok(());
    for &event in events {
        result = dev.emit(event);
        if result.is_err() {
            break;
        }
        down.push(event);
    }
    if result.is_ok() {
        result = body(dev);
    }
    for event in down.into_iter().rev() {
        let release = match event {
            Event::Key(code, _) => Event::Key(code, false),
            Event::Button(code, _) => Event::Button(code, false),
            other => other,
        };
        let released = dev.emit(release);
        result = result.and(released);
    }
    result
}

/// Time around every change of a held modifier. An on-screen keyboard that takes the physical keys and passes them on can
/// put Shift on the wrong letters (measured on the login screen with Fedora's plasma-keyboard: every time without waits).
/// nisse's rebuild of it takes the keys only when keyboard navigation is on; these waits are for that case, where they
/// make the fault rarer, not impossible.
const MODIFIER_SETTLE_MS: u64 = 30;

fn press(dev: &mut dyn Device, stroke: &Stroke) -> io::Result<()> {
    let mods: Vec<Event> = stroke.mods.iter().map(|&code| Event::Key(code, true)).collect();
    let settle = |dev: &mut dyn Device| {
        if !mods.is_empty() {
            dev.pause(MODIFIER_SETTLE_MS);
        }
    };
    settle(dev);
    holding(dev, &mods, |dev| {
        settle(dev);
        let pressed = holding(dev, &[Event::Key(stroke.key, true)], |_| Ok(()));
        settle(dev);
        pressed
    })?;
    settle(dev);
    dev.pause(8);
    Ok(())
}

fn click(dev: &mut dyn Device, button: u16) -> io::Result<()> {
    holding(dev, &[Event::Button(button, true)], |dev| {
        dev.pause(60);
        Ok(())
    })?;
    dev.pause(60);
    Ok(())
}

fn text_error(error: PlanError) -> WireError {
    match error {
        PlanError::Unreachable(chars) => {
            let list: Vec<String> = chars.iter().map(|c| format!("'{c}'")).collect();
            invalid(format!(
                "The keyboard layout cannot type {}; nothing was typed.",
                list.join(", ")
            ))
        }
        PlanError::Layout(message) => invalid(format!("Nothing was typed: {message}.")),
    }
}

const UNKNOWN_LAYOUT: &str = "The keyboard layout is unknown, so nothing was typed.";

/// The strokes for `text`, checked as `perform` would check them.
pub fn strokes_for(text: &str, layout: Option<&KeyTable>) -> Result<Vec<Stroke>, WireError> {
    if text.chars().count() > MAX_TEXT {
        return Err(invalid(format!("One action types at most {MAX_TEXT} characters.")));
    }
    let layout = layout.ok_or_else(|| invalid(UNKNOWN_LAYOUT))?;
    plan_text(layout, text).map_err(text_error)
}

/// Types strokes already planned.
pub fn type_strokes(dev: &mut dyn Device, strokes: &[Stroke]) -> Result<(), WireError> {
    for stroke in strokes {
        press(dev, stroke).map_err(failed)?;
    }
    Ok(())
}

/// Types a saved password and Return. All of it is planned before the first key, and a refusal says nothing about it.
pub fn type_password(dev: &mut dyn Device, value: &str, layout: Option<&KeyTable>) -> Result<(), WireError> {
    let layout = layout.ok_or_else(|| invalid(UNKNOWN_LAYOUT))?;
    // a value saved from `echo pw | ...` ends in a line end: one is dropped. Any other control character would press a key of its
    // own (Return, Tab, Escape) and is refused before anything is typed (review N-812d).
    let value = value.strip_suffix('\n').map(|v| v.strip_suffix('\r').unwrap_or(v)).unwrap_or(value);
    if value.chars().any(char::is_control) {
        return Err(invalid("The saved password holds a control character (a line end or a tab), so nothing was typed."));
    }
    let strokes = plan_text(layout, value)
        .map_err(|_| invalid("The keyboard layout cannot type that password; nothing was typed."))?;
    let enter = plan_named("Return").ok_or_else(|| invalid("There is no Return key."))?;
    type_strokes(dev, &strokes)?;
    press(dev, &enter).map_err(failed)
}

/// Does one action. `screen` is the size now, `seen` the size of the picture the positions came from. Returns the
/// position acted on, or (0, 0) for an action without one.
pub fn perform(
    dev: &mut dyn Device,
    args: &ActArgs,
    screen: (u32, u32),
    seen: (u32, u32),
    layout: Option<&KeyTable>,
) -> Result<(i32, i32), WireError> {
    let positional = matches!(
        args.kind,
        ActKind::Click | ActKind::DoubleClick | ActKind::RightClick | ActKind::Move | ActKind::Drag
    ) || (args.kind == ActKind::Scroll && (args.x.is_some() || args.y.is_some()));
    if positional && screen != seen {
        return Err(WireError::new(
            ErrorKind::Stale,
            "The screen is not the size of the last picture; observe again.",
        ));
    }
    let held: Vec<Event> = args
        .modifiers
        .iter()
        .map(|&m| Event::Key(modifier_code(m), true))
        .collect();
    match args.kind {
        ActKind::WaitSettled => Ok((0, 0)),
        // The service looks the name up and types it with `type_password`; here there is no value to type.
        ActKind::Password => Err(invalid("A saved password is typed by its name.")),
        ActKind::Press => Err(invalid("A control is pressed through the accessibility tree, not the keyboard.")),
        ActKind::Type => {
            let text = args.text.as_deref().ok_or_else(|| invalid("This action needs text."))?;
            let strokes = strokes_for(text, layout)?;
            type_strokes(dev, &strokes)?;
            Ok((0, 0))
        }
        ActKind::Key => {
            let chord = args.key.as_deref().ok_or_else(|| invalid("This action needs a key."))?;
            let stroke = match (plan_named(chord), layout) {
                (Some(stroke), _) => stroke,
                (None, Some(layout)) => plan_key(layout, chord).map_err(text_error)?,
                (None, None) => return Err(invalid(UNKNOWN_LAYOUT)),
            };
            press(dev, &stroke).map_err(failed)?;
            Ok((0, 0))
        }
        ActKind::Click | ActKind::DoubleClick | ActKind::RightClick | ActKind::Move => {
            let target = point(args.x, args.y, screen)?;
            holding(dev, &held, |dev| {
                move_to(dev, target, screen)?;
                dev.pause(60);
                match args.kind {
                    ActKind::Click => click(dev, BUTTON_LEFT),
                    ActKind::RightClick => click(dev, BUTTON_RIGHT),
                    ActKind::DoubleClick => click(dev, BUTTON_LEFT).and_then(|()| click(dev, BUTTON_LEFT)),
                    _ => Ok(()),
                }
            })
            .map_err(failed)?;
            Ok(target)
        }
        ActKind::Drag => {
            let from = point(args.x, args.y, screen)?;
            let to = point(args.x2, args.y2, screen)?;
            holding(dev, &held, |dev| {
                move_to(dev, from, screen)?;
                dev.pause(60);
                holding(dev, &[Event::Button(BUTTON_LEFT, true)], |dev| {
                    for step in 1..=DRAG_STEPS {
                        let part = |a: i32, b: i32| a + ((i64::from(b - a) * step) / DRAG_STEPS) as i32;
                        move_to(dev, (part(from.0, to.0), part(from.1, to.1)), screen)?;
                        dev.pause(40);
                    }
                    Ok(())
                })
            })
            .map_err(failed)?;
            Ok(to)
        }
        ActKind::Scroll => {
            let (dx, dy) = (args.dx.unwrap_or(0), args.dy.unwrap_or(0));
            if dx.unsigned_abs() > MAX_SCROLL as u32 || dy.unsigned_abs() > MAX_SCROLL as u32 {
                return Err(invalid(format!("One action scrolls at most {MAX_SCROLL} notches.")));
            }
            let target = if positional {
                Some(point(args.x, args.y, screen)?)
            } else {
                None
            };
            holding(dev, &held, |dev| {
                if let Some(target) = target {
                    move_to(dev, target, screen)?;
                    dev.pause(60);
                }
                // `dy` positive scrolls the page down, which is the wheel turning toward the person.
                for _ in 0..dy.abs() {
                    dev.emit(Event::Wheel(-dy.signum()))?;
                    dev.pause(15);
                }
                for _ in 0..dx.abs() {
                    dev.emit(Event::HWheel(dx.signum()))?;
                    dev.pause(15);
                }
                Ok(())
            })
            .map_err(failed)?;
            Ok(target.unwrap_or((0, 0)))
        }
    }
}

// Linux uinput (linux/uinput.h).
const UI_SET_EVBIT: u64 = 0x4004_5564;
const UI_SET_KEYBIT: u64 = 0x4004_5565;
const UI_SET_RELBIT: u64 = 0x4004_5566;
const UI_SET_ABSBIT: u64 = 0x4004_5567;
const UI_DEV_SETUP: u64 = 0x405c_5503;
const UI_ABS_SETUP: u64 = 0x401c_5504;
const UI_DEV_CREATE: u64 = 0x5501;
const EV_SYN: u16 = 0;
const EV_KEY: u16 = 1;
const EV_REL: u16 = 2;
const EV_ABS: u16 = 3;
const ABS_X: u16 = 0;
const ABS_Y: u16 = 1;
const REL_HWHEEL: u16 = 6;
const REL_WHEEL: u16 = 8;
const BUS_VIRTUAL: u16 = 6;
/// The compositor has to notice a new device before it listens to it.
const NOTICE: Duration = Duration::from_millis(1500);

#[repr(C)]
struct UinputSetup {
    bus: u16,
    vendor: u16,
    product: u16,
    version: u16,
    name: [u8; 80],
    ff_effects_max: u32,
}

#[repr(C)]
struct AbsSetup {
    code: u16,
    value: i32,
    minimum: i32,
    maximum: i32,
    fuzz: i32,
    flat: i32,
    resolution: i32,
}

const _: () = assert!(std::mem::size_of::<UinputSetup>() == 92);
const _: () = assert!(std::mem::size_of::<AbsSetup>() == 28);

fn ioctl_int(file: &File, request: u64, value: u16) -> io::Result<()> {
    // SAFETY: these requests take an int by value.
    let rc = unsafe { libc::ioctl(file.as_raw_fd(), request as _, libc::c_int::from(value)) };
    if rc < 0 {
        return Err(io::Error::last_os_error());
    }
    Ok(())
}

fn ioctl_ptr<T>(file: &File, request: u64, value: &T) -> io::Result<()> {
    // SAFETY: the request reads a `T` of the size asserted above.
    let rc = unsafe { libc::ioctl(file.as_raw_fd(), request as _, std::ptr::from_ref(value)) };
    if rc < 0 {
        return Err(io::Error::last_os_error());
    }
    Ok(())
}

fn create(name: &str, keys: impl Iterator<Item = u16>, pointer: bool) -> io::Result<File> {
    let file = OpenOptions::new()
        .write(true)
        .custom_flags(libc::O_NONBLOCK)
        .open("/dev/uinput")?;
    ioctl_int(&file, UI_SET_EVBIT, EV_KEY)?;
    for key in keys {
        ioctl_int(&file, UI_SET_KEYBIT, key)?;
    }
    if pointer {
        ioctl_int(&file, UI_SET_EVBIT, EV_REL)?;
        ioctl_int(&file, UI_SET_RELBIT, REL_WHEEL)?;
        ioctl_int(&file, UI_SET_RELBIT, REL_HWHEEL)?;
        ioctl_int(&file, UI_SET_EVBIT, EV_ABS)?;
        for code in [ABS_X, ABS_Y] {
            ioctl_int(&file, UI_SET_ABSBIT, code)?;
            let setup = AbsSetup {
                code,
                value: 0,
                minimum: 0,
                maximum: POINTER_MAX as i32,
                fuzz: 0,
                flat: 0,
                resolution: 0,
            };
            ioctl_ptr(&file, UI_ABS_SETUP, &setup)?;
        }
    }
    let mut setup = UinputSetup {
        bus: BUS_VIRTUAL,
        vendor: 0x1209,
        product: if pointer { 2 } else { 1 },
        version: 1,
        name: [0; 80],
        ff_effects_max: 0,
    };
    setup.name[..name.len()].copy_from_slice(name.as_bytes());
    ioctl_ptr(&file, UI_DEV_SETUP, &setup)?;
    // SAFETY: no argument.
    if unsafe { libc::ioctl(file.as_raw_fd(), UI_DEV_CREATE as _) } < 0 {
        return Err(io::Error::last_os_error());
    }
    Ok(file)
}

/// The real devices. Closing them (drop, or the process dying) removes them.
pub struct Uinput {
    pointer: File,
    keyboard: File,
}

impl Uinput {
    pub fn new() -> io::Result<Uinput> {
        let pointer = create(POINTER_NAME, [BUTTON_LEFT, BUTTON_RIGHT, 0x112].into_iter(), true)?;
        let keyboard = create(KEYBOARD_NAME, 1..249, false)?;
        std::thread::sleep(NOTICE);
        Ok(Uinput { pointer, keyboard })
    }
}

fn send(mut file: &File, kind: u16, code: u16, value: i32) -> io::Result<()> {
    let event = libc::input_event {
        time: libc::timeval { tv_sec: 0, tv_usec: 0 },
        type_: kind,
        code,
        value,
    };
    // SAFETY: input_event is plain data with no padding the kernel reads.
    let bytes =
        unsafe { std::slice::from_raw_parts(std::ptr::from_ref(&event).cast::<u8>(), std::mem::size_of_val(&event)) };
    file.write_all(bytes)
}

impl Device for Uinput {
    fn emit(&mut self, event: Event) -> io::Result<()> {
        let device = match event {
            Event::Key(..) => &self.keyboard,
            _ => &self.pointer,
        };
        match event {
            Event::Move(x, y) => {
                send(device, EV_ABS, ABS_X, x)?;
                send(device, EV_ABS, ABS_Y, y)?;
            }
            Event::Button(code, down) | Event::Key(code, down) => send(device, EV_KEY, code, i32::from(down))?,
            Event::Wheel(notch) => send(device, EV_REL, REL_WHEEL, notch)?,
            Event::HWheel(notch) => send(device, EV_REL, REL_HWHEEL, notch)?,
        }
        send(device, EV_SYN, 0, 0)?;
        std::thread::sleep(Duration::from_millis(4));
        Ok(())
    }

    fn pause(&mut self, ms: u64) {
        std::thread::sleep(Duration::from_millis(ms));
    }
}
