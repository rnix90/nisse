// SPDX-License-Identifier: GPL-2.0-or-later
//! Which shell a person gets (N-940, docs/superpowers/specs/2026-12-23-ai-native-shell-design.md, "Modes").
//!
//! The install records a base (Traditional Desktop or Handheld) and whether AI Native is wanted. AI Native is used only when it is wanted AND the screen is at least
//! `MIN_WIDTH` pixels wide; otherwise the shell is the base. An unknown width never gives AI Native.

/// AI Native needs a screen at least this many pixels wide (Bert, 2026-12-22).
pub const MIN_WIDTH: u32 = 1080;

/// What the install (or Settings) chose as the computer's own mode.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Base {
    Traditional,
    Handheld,
}

/// The shell that runs.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Shell {
    AiNative,
    Traditional,
    Handheld,
}

/// The base plus whether AI Native is wanted.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Choice {
    pub base: Base,
    pub ai_native: bool,
}

impl Shell {
    /// The Plasma shell package id for `ShellPackage` in plasmashellrc. Handheld has no package of its own yet (its own plan), so it uses the desktop's.
    pub fn package(self) -> &'static str {
        match self {
            Shell::AiNative => "org.nisse.shell",
            Shell::Traditional | Shell::Handheld => "org.kde.plasma.desktop",
        }
    }
}

/// The shell for a choice and the narrowest enabled screen's width (None when it could not be read).
pub fn decide(choice: &Choice, width: Option<u32>) -> Shell {
    if choice.ai_native && width.is_some_and(|w| w >= MIN_WIDTH) {
        return Shell::AiNative;
    }
    match choice.base {
        Base::Traditional => Shell::Traditional,
        Base::Handheld => Shell::Handheld,
    }
}

/// The three answers of the install question `shell-mode`.
pub fn parse_choice(answer: &str) -> Option<Choice> {
    match answer.trim() {
        "ai-native" => Some(Choice { base: Base::Traditional, ai_native: true }),
        "traditional" => Some(Choice { base: Base::Traditional, ai_native: false }),
        "handheld" => Some(Choice { base: Base::Handheld, ai_native: false }),
        _ => None,
    }
}
