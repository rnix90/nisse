// SPDX-License-Identifier: GPL-2.0-or-later
//! Which Direct3D a program on nisse's Wine draws with (N-927l). Office draws its text and icons on one device and shows them with another; Wine's own Direct3D cannot share a
//! picture like that, DXVK can: nisse's own (package nisse-dxvk), which can also show pages the way WebView2 wants to (N-927q), or else the one of Proton-GE. DXVK needs a graphics card, or nisse's own software one (N-927o): Mesa's cannot hand on the signal that the picture is finished.
use std::path::Path;
use std::process::{Command, Stdio};
use std::{fs, io};

/// What DXVK brings for Direct3D 10 and 11.
pub const LIBRARIES: [&str; 3] = ["d3d11.dll", "dxgi.dll", "d3d10core.dll"];
/// What tells the Vulkan loader of nisse's software driver (package nisse-software-vulkan). It lies where the loader does not look by itself, so only who is told uses it.
pub const SOFTWARE: &str = "/usr/share/nisse/vulkan/software.json";
/// nisse's own DXVK (package nisse-dxvk).
pub const DXVK: &str = "/usr/share/nisse/wine/dxvk";
/// The folder's libraries first, for the names above.
pub const OVERRIDES: &str = "d3d11,dxgi,d3d10core=n,b";
/// Where a library for 64-bit and for 32-bit programs is kept, in an engine and in the program's Windows folder.
const PLACES: [(&str, &str); 2] = [("x86_64-windows", "system32"), ("i386-windows", "syswow64")];

/// Whether a graphics card (not the processor) speaks Vulkan here.
pub fn real_card(vulkaninfo: &Path) -> bool {
    let out = Command::new(vulkaninfo).arg("--summary").stdin(Stdio::null()).stderr(Stdio::null()).output();
    out.is_ok_and(|o| {
        let text = String::from_utf8_lossy(&o.stdout);
        text.lines().filter(|l| l.trim_start().starts_with("deviceType")).any(|l| l.contains("_GPU"))
    })
}

/// Puts the libraries of `from` (an engine's `lib/wine`, or DXVK's folder) into the Windows folder, where they are not there already. A program that runs keeps its own copy.
pub fn put(prefix: &Path, from: &Path) -> io::Result<()> {
    for (arch, dir) in PLACES {
        let to = prefix.join("drive_c/windows").join(dir);
        if !to.is_dir() {
            continue;
        }
        for name in LIBRARIES {
            let new = fs::read(from.join(arch).join(name))?;
            let there = to.join(name);
            if fs::read(&there).is_ok_and(|old| old == new) {
                continue;
            }
            let part = to.join(format!("{name}.nisse"));
            fs::write(&part, new)?;
            fs::rename(&part, &there)?;
        }
    }
    Ok(())
}
