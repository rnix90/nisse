// SPDX-License-Identifier: GPL-2.0-or-later
//! Reading the picture straight from the graphics card, the second way of seeing. Only untiled 32-bit pictures can be
//! read like this (the virtual card of a test machine; many real cards tile). libdrm is loaded when first needed.

use std::ffi::{c_int, c_void, CStr};
use std::fs::OpenOptions;
use std::os::fd::{AsRawFd, FromRawFd, OwnedFd};

use crate::frame::Frame;

#[repr(C)]
struct Resources {
    count_fbs: c_int,
    fbs: *const u32,
    count_crtcs: c_int,
    crtcs: *const u32,
}

#[repr(C)]
struct Crtc {
    crtc_id: u32,
    buffer_id: u32,
}

#[repr(C)]
struct Framebuffer {
    fb_id: u32,
    width: u32,
    height: u32,
    pixel_format: u32,
    modifier: u64,
    flags: u32,
    handles: [u32; 4],
    pitches: [u32; 4],
    offsets: [u32; 4],
}

type GetResources = unsafe extern "C" fn(c_int) -> *const Resources;
type GetCrtc = unsafe extern "C" fn(c_int, u32) -> *const Crtc;
type GetFb2 = unsafe extern "C" fn(c_int, u32) -> *const Framebuffer;
type HandleToFd = unsafe extern "C" fn(c_int, u32, u32, *mut c_int) -> c_int;

const MODIFIERS_GIVEN: u32 = 1 << 1;
const MAP_DUMB: u64 = 0xc010_64b3;

struct Drm {
    resources: GetResources,
    crtc: GetCrtc,
    fb: GetFb2,
    prime: HandleToFd,
}

fn load() -> Result<Drm, String> {
    // SAFETY: loading a system library by name; the symbols are given the signatures libdrm declares for them.
    unsafe {
        let lib = libc::dlopen(c"libdrm.so.2".as_ptr(), libc::RTLD_NOW);
        if lib.is_null() {
            return Err("libdrm is not installed".into());
        }
        let symbol = |name: &CStr| -> Result<*mut c_void, String> {
            let found = libc::dlsym(lib, name.as_ptr());
            (!found.is_null())
                .then_some(found)
                .ok_or_else(|| format!("libdrm has no {}", name.to_string_lossy()))
        };
        Ok(Drm {
            resources: std::mem::transmute::<*mut c_void, GetResources>(symbol(c"drmModeGetResources")?),
            crtc: std::mem::transmute::<*mut c_void, GetCrtc>(symbol(c"drmModeGetCrtc")?),
            fb: std::mem::transmute::<*mut c_void, GetFb2>(symbol(c"drmModeGetFB2")?),
            prime: std::mem::transmute::<*mut c_void, HandleToFd>(symbol(c"drmPrimeHandleToFD")?),
        })
    }
}

struct Mapping {
    at: *mut c_void,
    len: usize,
}

impl Mapping {
    fn new(fd: c_int, len: usize, offset: u64) -> Option<Mapping> {
        // SAFETY: a new read-only shared mapping; checked below.
        let at = unsafe {
            libc::mmap(
                std::ptr::null_mut(),
                len,
                libc::PROT_READ,
                libc::MAP_SHARED,
                fd,
                offset as libc::off_t,
            )
        };
        (at != libc::MAP_FAILED).then_some(Mapping { at, len })
    }

    fn bytes(&self) -> &[u8] {
        // SAFETY: mapped for `len` bytes until drop.
        unsafe { std::slice::from_raw_parts(self.at.cast(), self.len) }
    }
}

impl Drop for Mapping {
    fn drop(&mut self) {
        // SAFETY: unmaps exactly what `new` mapped.
        unsafe { libc::munmap(self.at, self.len) };
    }
}

fn read_card(drm: &Drm, path: &str) -> Result<Frame, String> {
    let card = OpenOptions::new()
        .read(true)
        .write(true)
        .open(path)
        .map_err(|e| format!("{path}: {e}"))?;
    let fd = card.as_raw_fd();
    // SAFETY: libdrm returns null or a valid structure. These small allocations are left to the process: this path is
    // the rare fallback.
    unsafe {
        let resources = (drm.resources)(fd)
            .as_ref()
            .ok_or_else(|| format!("{path} has no screen"))?;
        let ids = std::slice::from_raw_parts(resources.crtcs, usize::try_from(resources.count_crtcs).unwrap_or(0));
        for &id in ids {
            let Some(crtc) = (drm.crtc)(fd, id).as_ref().filter(|c| c.buffer_id != 0) else {
                continue;
            };
            let fb = (drm.fb)(fd, crtc.buffer_id)
                .as_ref()
                .ok_or("the picture on the card cannot be looked up")?;
            if fb.flags & MODIFIERS_GIVEN != 0 && fb.modifier != 0 {
                return Err(format!(
                    "the picture on the card is tiled (modifier {:#x})",
                    fb.modifier
                ));
            }
            let format = fb.pixel_format.to_le_bytes();
            if &format != b"XR24" && &format != b"AR24" {
                return Err(format!(
                    "the picture on the card has format {}",
                    String::from_utf8_lossy(&format)
                ));
            }
            let (width, height, pitch) = (fb.width as usize, fb.height as usize, fb.pitches[0] as usize);
            let len = pitch
                .checked_mul(height)
                .filter(|_| pitch >= width * 4)
                .ok_or("unusable picture size")?;
            let mut prime: c_int = -1;
            let exported = (drm.prime)(fd, fb.handles[0], libc::O_CLOEXEC as u32, &mut prime) == 0;
            let owned = exported.then(|| OwnedFd::from_raw_fd(prime));
            let mapping = owned
                .as_ref()
                .and_then(|p| Mapping::new(p.as_raw_fd(), len, 0))
                .or_else(|| {
                    let mut map: [u64; 2] = [u64::from(fb.handles[0]), 0];
                    (libc::ioctl(fd, MAP_DUMB as _, map.as_mut_ptr()) == 0).then(|| Mapping::new(fd, len, map[1]))?
                })
                .ok_or("the picture on the card cannot be mapped")?;
            let mut rgb = Vec::with_capacity(width * height * 3);
            for row in mapping.bytes().chunks(pitch).take(height) {
                for pixel in row[..width * 4].as_chunks::<4>().0 {
                    rgb.extend_from_slice(&[pixel[2], pixel[1], pixel[0]]);
                }
            }
            return Ok(Frame {
                w: fb.width,
                h: fb.height,
                rgb,
            });
        }
    }
    Err(format!("{path} is showing nothing"))
}

pub fn capture() -> Result<Frame, String> {
    let drm = load()?;
    let mut last = "no graphics card".to_string();
    for card in 0..4 {
        let path = format!("/dev/dri/card{card}");
        if std::path::Path::new(&path).exists() {
            match read_card(&drm, &path) {
                Ok(frame) => return Ok(frame),
                Err(error) => last = error,
            }
        }
    }
    Err(last)
}
