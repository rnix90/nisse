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
type Free = unsafe extern "C" fn(*const c_void);

const MODIFIERS_GIVEN: u32 = 1 << 1;
const MAP_DUMB: u64 = 0xc010_64b3;

struct Drm {
    resources: GetResources,
    crtc: GetCrtc,
    fb: GetFb2,
    prime: HandleToFd,
    free_resources: Free,
    free_crtc: Free,
    free_fb: Free,
}

/// Gives a structure from libdrm back when it goes out of use (review N-812d: they were left to the process).
struct Owned<T> {
    at: *const T,
    free: Free,
}

impl<T> Owned<T> {
    fn get(&self) -> Option<&T> {
        // SAFETY: libdrm returned null or a valid structure, alive until dropped here.
        unsafe { self.at.as_ref() }
    }
}

impl<T> Drop for Owned<T> {
    fn drop(&mut self) {
        if !self.at.is_null() {
            // SAFETY: the matching drmModeFree function for what libdrm gave.
            unsafe { (self.free)(self.at.cast()) };
        }
    }
}

/// The picture's pixels as RGB, from 32-bit B, G, R, X pixels that start `offset` bytes in, `pitch` bytes a row. None when the
/// buffer is too short for that or a row is narrower than the picture.
pub fn rgb_from_xrgb(bytes: &[u8], offset: usize, pitch: usize, width: usize, height: usize) -> Option<Vec<u8>> {
    if pitch < width.checked_mul(4)? || height == 0 {
        return None;
    }
    let end = offset.checked_add(pitch.checked_mul(height - 1)?)?.checked_add(width * 4)?;
    let picture = bytes.get(offset..end)?;
    let mut rgb = Vec::with_capacity(width * height * 3);
    for row in 0..height {
        let row = &picture[row * pitch..row * pitch + width * 4];
        for pixel in row.as_chunks::<4>().0 {
            rgb.extend_from_slice(&[pixel[2], pixel[1], pixel[0]]);
        }
    }
    Some(rgb)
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
            free_resources: std::mem::transmute::<*mut c_void, Free>(symbol(c"drmModeFreeResources")?),
            free_crtc: std::mem::transmute::<*mut c_void, Free>(symbol(c"drmModeFreeCrtc")?),
            free_fb: std::mem::transmute::<*mut c_void, Free>(symbol(c"drmModeFreeFB2")?),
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
    // SAFETY: libdrm returns null or a valid structure; each is given back when its Owned goes.
    unsafe {
        let resources = Owned { at: (drm.resources)(fd), free: drm.free_resources };
        let resources = resources.get().ok_or_else(|| format!("{path} has no screen"))?;
        let ids = std::slice::from_raw_parts(resources.crtcs, usize::try_from(resources.count_crtcs).unwrap_or(0));
        for &id in ids {
            let crtc = Owned { at: (drm.crtc)(fd, id), free: drm.free_crtc };
            let Some(crtc) = crtc.get().filter(|c| c.buffer_id != 0) else {
                continue;
            };
            let fb = Owned { at: (drm.fb)(fd, crtc.buffer_id), free: drm.free_fb };
            let fb = fb.get().ok_or("the picture on the card cannot be looked up")?;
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
            // the picture starts offsets[0] bytes into the buffer (review N-812d)
            let offset = fb.offsets[0] as usize;
            let len = pitch
                .checked_mul(height)
                .and_then(|n| n.checked_add(offset))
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
            let rgb = rgb_from_xrgb(mapping.bytes(), offset, pitch, width, height).ok_or("unusable picture size")?;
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
