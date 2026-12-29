// SPDX-License-Identifier: GPL-2.0-or-later
//! What a few programs need in their Windows folder before their first start (N-927k): the list is `windows-recipes.toml`. It is made inside the program's own folder, as the
//! person, once. The doctor mends what failed; a recipe is for a program that fails in a way its log does not explain.
use std::fs;
use std::path::Path;

use serde::Deserialize;

/// Where the package puts the list.
pub const RECIPE_LIST: &str = "/usr/share/nisse/windows-recipes.toml";
/// A version resource is looked for in files up to this size; the installers this is for are a few megabytes.
const MAX_FILE: u64 = 64 * 1024 * 1024;

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Install {
    /// The maker's own address.
    pub url: String,
    pub args: Vec<String>,
}

/// A program its maker gives out as a Windows package (N-927m): nisse does what the maker's small installer would do.
#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Package {
    /// What the package calls itself.
    pub name: String,
    /// The maker's own address, which leads to the current version.
    pub url: String,
    /// The file in it that is started.
    pub program: String,
    /// The picture in it that becomes the icon.
    pub icon: String,
    /// The kinds of links it opens here; the others its package asks for stay with what the person has chosen.
    #[serde(default)]
    pub links: Vec<String>,
    /// Where the menu puts it.
    #[serde(default)]
    pub categories: String,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Value {
    pub key: String,
    pub name: String,
    /// `string`, `dword`, or `font`: the name of a font, written as the LOGFONTW Windows keeps for menus and messages.
    #[serde(rename = "type")]
    pub kind: String,
    pub data: String,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Recipe {
    pub id: String,
    pub title: String,
    /// The product name and the original file name of the program's version resource: a file can be renamed, these stay.
    pub product: String,
    pub file: String,
    /// It takes long and shows little: the panel says how much has arrived.
    #[serde(default)]
    pub long: bool,
    /// Libraries for which the program's own come before Wine's.
    #[serde(default)]
    pub overrides: Vec<String>,
    #[serde(default)]
    pub install: Vec<Install>,
    #[serde(default)]
    pub registry: Vec<Value>,
    #[serde(default)]
    pub package: Option<Package>,
}

#[derive(Debug, Default, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Recipes {
    #[serde(default)]
    recipe: Vec<Recipe>,
}

impl Recipes {
    /// A list that is missing or damaged is empty.
    pub fn load(path: &Path) -> Recipes {
        fs::read_to_string(path).ok().and_then(|t| Recipes::from_text(&t).ok()).unwrap_or_default()
    }

    pub fn from_text(text: &str) -> Result<Recipes, String> {
        toml::from_str(text).map_err(|e| e.to_string())
    }

    pub fn recipes(&self) -> &[Recipe] {
        &self.recipe
    }

    /// The recipe of a package, by the name the package has.
    pub fn for_package(&self, name: &str) -> Option<&Recipe> {
        self.recipe.iter().find(|r| r.package.as_ref().is_some_and(|p| p.name == name))
    }

    pub fn find(&self, exe: &Path) -> Option<&Recipe> {
        if self.recipe.is_empty() {
            return None;
        }
        let (product, file) = identity(exe)?;
        self.recipe.iter().find(|r| r.product == product && r.file.eq_ignore_ascii_case(&file))
    }
}

/// The product name and the original file name a program says of itself, from its version resource.
pub fn identity(exe: &Path) -> Option<(String, String)> {
    if fs::metadata(exe).ok()?.len() > MAX_FILE {
        return None;
    }
    let bytes = fs::read(exe).ok()?;
    let mark: Vec<u8> = "VS_VERSION_INFO".encode_utf16().flat_map(u16::to_le_bytes).collect();
    let at = bytes.windows(mark.len()).position(|w| w == mark)?;
    let units: Vec<u16> = bytes[at..bytes.len().min(at + 8192)].chunks_exact(2).map(|c| u16::from_le_bytes([c[0], c[1]])).collect();
    let texts: Vec<String> = units.split(|u| *u == 0).filter(|t| !t.is_empty()).map(String::from_utf16_lossy).collect();
    // each text has its length and kind in front, which can look like a character
    let after = |name: &str| texts.iter().position(|t| t.ends_with(name)).and_then(|i| texts.get(i + 1)).cloned();
    Some((after("ProductName")?, after("OriginalFilename")?))
}

/// A LOGFONTW: 12 pixels high, of normal weight, for any language, and the name in 32 characters.
fn logfont(face: &str) -> Vec<u8> {
    let mut out: Vec<u8> = [-12i32, 0, 0, 0, 400].iter().flat_map(|n| n.to_le_bytes()).collect();
    out.extend([0, 0, 0, 1, 0, 0, 0, 0]);
    out.extend(face.encode_utf16().take(31).flat_map(u16::to_le_bytes));
    out.resize(92, 0);
    out
}

impl Recipe {
    /// The registry part as a file `reg import` reads.
    pub fn reg_file(&self) -> String {
        let quoted = |t: &str| format!("\"{}\"", t.replace('\\', "\\\\").replace('"', "\\\""));
        let mut out = String::from("Windows Registry Editor Version 5.00\r\n");
        if !self.overrides.is_empty() {
            out += "\r\n[HKEY_CURRENT_USER\\Software\\Wine\\DllOverrides]\r\n";
            for name in &self.overrides {
                out += &format!("{}=\"native,builtin\"\r\n", quoted(name));
            }
        }
        for v in &self.registry {
            let data = match v.kind.as_str() {
                "dword" => format!("dword:{:08x}", v.data.parse::<u32>().unwrap_or(0)),
                "font" => format!("hex:{}", logfont(&v.data).iter().map(|b| format!("{b:02x}")).collect::<Vec<_>>().join(",")),
                _ => quoted(&v.data),
            };
            out += &format!("\r\n[{}]\r\n{}={data}\r\n", v.key, quoted(&v.name));
        }
        out
    }
}

/// The megabytes in a folder, for the progress line.
pub fn megabytes(dir: &Path) -> u64 {
    fn walk(dir: &Path) -> u64 {
        let Ok(list) = fs::read_dir(dir) else { return 0 };
        list.filter_map(|e| e.ok())
            .map(|e| match e.file_type() {
                Ok(t) if t.is_dir() => walk(&e.path()),
                Ok(t) if t.is_file() => e.metadata().map(|m| m.len()).unwrap_or(0),
                _ => 0,
            })
            .sum()
    }
    walk(dir) / (1024 * 1024)
}
