// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927m: a Windows package is only used when its signature leads to the root that is asked for and every file is what was signed.
mod common;

use std::fs;
use std::path::{Path, PathBuf};

use common::{files, keys, package, Change};
use nisse_msix::{peek, publisher_id, Identity, MsixError, Package};

fn scratch(name: &str) -> PathBuf {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("msix-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn open(path: &Path) -> Result<Package, MsixError> {
    Package::open_with_root(path, &keys().root)
}

/// Opens and unpacks; the error of whichever refused it. What was refused leaves nothing behind.
fn refused(name: &str, change: Change) -> MsixError {
    let d = scratch(name);
    let into = d.join("apps");
    let error = open(&package(&d, &change)).and_then(|mut p| p.unpack(&into)).expect_err("it should have been refused");
    let left: Vec<_> = fs::read_dir(&into).map(|l| l.map(|e| e.unwrap().file_name()).collect()).unwrap_or_default();
    assert!(left.is_empty(), "left behind: {left:?}");
    error
}

#[test]
fn the_publisher_id_is_windows_own() {
    assert_eq!(publisher_id("CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US"), "8wekyb3d8bbwe");
}

#[test]
fn a_signed_package_is_unpacked_whole() {
    let d = scratch("whole");
    let mut p = open(&package(&d, &Change::default())).unwrap();
    assert_eq!(p.identity(), &Identity { name: "Test.App".into(), version: [1, 2, 3, 4], publisher: common::PUBLISHER.into(), arch: "x64".into() });
    assert_eq!(p.protocols(), ["testlink", "tel"]);
    let at = p.unpack(&d.join("apps")).unwrap();
    assert_eq!(at, d.join("apps").join(p.identity().folder()));
    assert!(p.identity().folder().starts_with("Test.App_1.2.3.4_x64__"));
    for (name, data) in files() {
        assert!(fs::read(at.join(name)).unwrap() == data, "{name} differs");
    }
    assert!(at.join("AppxManifest.xml").is_file());
    assert_eq!(fs::read_dir(d.join("apps")).unwrap().count(), 1);
}

#[test]
fn unpacking_it_again_gives_the_same_folder() {
    let d = scratch("again");
    let mut p = open(&package(&d, &Change::default())).unwrap();
    let first = p.unpack(&d.join("apps")).unwrap();
    fs::write(first.join("Assets/icon.png"), "damaged").unwrap();
    assert_eq!(p.unpack(&d.join("apps")).unwrap(), first);
    assert_eq!(fs::read(first.join("Assets/icon.png")).unwrap(), b"not really a picture");
}

#[test]
fn a_changed_file_is_refused() {
    for name in ["program.exe", "Assets/large.bin", "Assets/icon.png"] {
        assert!(matches!(refused("flip", Change { flip: Some(name), ..Change::default() }), MsixError::Changed(_)), "{name}");
    }
}

#[test]
fn a_file_the_block_list_does_not_name_is_refused() {
    assert!(matches!(refused("extra", Change { extra: Some("more.dll"), ..Change::default() }), MsixError::Changed(_)));
}

#[test]
fn a_file_that_is_missing_is_refused() {
    assert!(matches!(refused("missing", Change { missing: Some("Assets/icon.png"), ..Change::default() }), MsixError::Changed(_)));
}

#[test]
fn a_name_that_leaves_the_folder_is_refused() {
    let d = scratch("escape");
    let e = open(&package(&d, &Change { extra: Some("../x"), ..Change::default() })).and_then(|mut p| p.unpack(&d.join("apps"))).expect_err("refused");
    assert!(matches!(e, MsixError::Changed(_)));
    assert!(!d.join("x").exists() && !d.join("apps/x").exists());
}

#[test]
fn what_was_signed_is_what_counts() {
    for (name, why, change) in [
        ("block-list", "AppxBlockMap.xml is not the one that was signed", Change { other_block_list: true, ..Change::default() }),
        ("publisher", "it names \"CN=Somebody Else, C=US\" and was signed by \"CN=Test Maker, O=Test Maker, C=US\"", Change { other_publisher: true, ..Change::default() }),
        ("mail", "its certificate is not one for programs", Change { no_code_signing: true, ..Change::default() }),
        ("unsigned", "it has no signature", Change { no_signature: true, ..Change::default() }),
    ] {
        let e = refused(name, change);
        assert!(matches!(&e, MsixError::Signature(said) if said == why), "{name}: {e}");
        assert!(e.to_string().ends_with('.'), "{e}");
    }
}

#[test]
fn another_root_is_refused() {
    let d = scratch("root");
    let p = package(&d, &Change::default());
    // Microsoft's own, which did not sign this one
    assert!(matches!(Package::open(&p), Err(MsixError::Signature(why)) if why == "its certificate does not lead to a maker nisse knows"));
}

#[test]
fn a_signature_that_was_touched_is_refused() {
    use std::io::{Read, Write};
    let d = scratch("touched");
    let p = package(&d, &Change::default());
    // the same package, with one byte of the signature changed at a time: near the start, in the middle (a certificate) and at the end (the signature's own value)
    let mut old = zip::ZipArchive::new(fs::File::open(&p).unwrap()).unwrap();
    let mut all: Vec<(String, Vec<u8>)> = Vec::new();
    for i in 0..old.len() {
        let mut e = old.by_index(i).unwrap();
        let mut data = Vec::new();
        e.read_to_end(&mut data).unwrap();
        all.push((e.name().to_string(), data));
    }
    let length = all.iter().find(|(n, _)| n == "AppxSignature.p7x").unwrap().1.len();
    for at in (4..length).step_by(97).chain([length - 1]) {
        let changed = d.join("changed.msix");
        let mut zip = zip::ZipWriter::new(fs::File::create(&changed).unwrap());
        for (name, data) in &all {
            let mut data = data.clone();
            if name == "AppxSignature.p7x" {
                data[at] ^= 0x10;
            }
            zip.start_file(name.as_str(), zip::write::SimpleFileOptions::default()).unwrap();
            zip.write_all(&data).unwrap();
        }
        zip.finish().unwrap();
        assert!(open(&changed).is_err(), "a change at byte {at} of {length} was not noticed");
    }
}

#[test]
fn a_page_saved_as_a_package_is_none() {
    let d = scratch("page");
    fs::write(d.join("a.msix"), "<html>Please sign in to the hotel's network.</html>").unwrap();
    assert!(matches!(open(&d.join("a.msix")), Err(MsixError::NotAPackage)));
    assert!(peek(&d.join("a.msix")).is_none());
    assert!(peek(&d.join("not there.msix")).is_none());
}

#[test]
fn a_package_that_was_cut_off_is_refused() {
    let d = scratch("cut");
    let p = package(&d, &Change::default());
    let all = fs::read(&p).unwrap();
    fs::write(&p, &all[..all.len() - 400]).unwrap();
    assert!(open(&p).is_err());
}

#[test]
fn it_says_who_it_is_before_it_is_checked() {
    let d = scratch("peek");
    let p = package(&d, &Change { no_signature: true, name: Some("MSTeams"), ..Change::default() });
    assert_eq!(peek(&p).unwrap().name, "MSTeams");
}

#[test]
fn the_root_that_comes_with_nisse_is_microsofts() {
    use sha2::{Digest, Sha256};
    let hex: String = Sha256::digest(nisse_msix::MICROSOFT_ROOT).iter().map(|b| format!("{b:02x}")).collect();
    assert_eq!(hex, "847df6a78497943f27fc72eb93f9a637320a02b561d0a91b09e87a7807ed7c61");
}

/// With the real thing, where it is at hand: NISSE_TEAMS_MSIX=.../MSTeams-x64.msix
#[test]
fn the_real_teams_passes() {
    let Some(file) = std::env::var_os("NISSE_TEAMS_MSIX") else { return };
    let mut p = Package::open(Path::new(&file)).unwrap();
    assert_eq!(p.identity().name, "MSTeams");
    assert!(p.identity().folder().ends_with("_x64__8wekyb3d8bbwe"));
    assert!(p.protocols().iter().any(|l| l == "msteams"));
    let at = p.unpack(&scratch("teams")).unwrap();
    assert!(at.join("ms-teams.exe").is_file());
    let _ = fs::remove_dir_all(at.parent().unwrap());
}
