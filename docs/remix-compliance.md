# Fedora remix and trademark compliance (N-902)

nisse is a public repository and will be a public ISO built from Fedora 44. This page checks the image and the repository
against Fedora's rules for derived distributions. Status 2026-12-22: **audit done, two decisions wait on Bert.** The Remix page was read on 2026-12-09; on 2026-12-22 Bert supplied a summary of the
current trademark guidelines (`docs/fedora-trademark-rules.md`, a condensed restatement of the Fedora Docs page, which wins over it).

## Sources

| Source | Read | Notes |
|---|---|---|
| [Remix, Fedora Project Wiki](https://fedoraproject.org/wiki/Remix) | yes, 2026-12-09 | no last-updated date shown; oldid 549811 |
| [Fedora trademark guidelines](https://docs.fedoraproject.org/en-US/legal/trademarks/) | **summary only** (2026-12-22) | the page blocks automated readers (Anubis; not worked around); Bert supplied a summary of it, kept as `docs/fedora-trademark-rules.md`. Nothing here was checked against the page itself |
| [Legal:Trademark guidelines](https://fedoraproject.org/wiki/Legal:Trademark_guidelines) | **no** | allowed by Bert (2026-12-09); the page now redirects (HTTP 301) to the docs page above, so it holds no text of its own |
| [Legal:Secondary trademark usage guidelines](https://fedoraproject.org/wiki/Legal:Secondary_trademark_usage_guidelines) | yes (2026-12-09) | "The Fedora Remix Design: Usage Guidelines": only how the Remix design may look (colors, backgrounds, arrangement, proportions) and that it "can be used without permission to mark content that is derived in part from Fedora"; nisse does not use that design, and the page does not address the open items below |
| Search result summaries of the above (2026-12-09) | as leads only | secondhand: nothing below rests on them alone |

## What the Remix page says (quoted)

- A remix may have "a completely different name"; "You are free to choose whether or not to use the 'Fedora Remix' name or
  logo." If that name is used, "you may not separate the words "Fedora" and "Remix.""
- A remix that changes Fedora removes "the fedora-logos, fedora-release, and fedora-release-notes packages and replac[es]
  them with equivalents" (Fedora's generic-logos, generic-release and generic-release-notes, or "your own").
- "as long as you do that, you don't need any special permission to use the Fedora Remix mark"; the Fedora name and the
  official marks: "You may not use these without permission, except as written in our trademark guidelines."
- A remix "can have different artwork and logos that do not use the Fedora trademarks or the Fedora Remix marks."

## The image and the repository against it

| Rule | nisse | Checked by |
|---|---|---|
| fedora-release replaced | `nisse-release` (Conflicts fedora-release, fedora-release-identity, generic-release and their -common; Provides system-release) | `tests/iso/test_iso_contents.sh` (nisse-release installed, fedora-release-kde absent) |
| fedora-logos replaced | `nisse-branding` (Conflicts fedora-logos; nisse art under the file names the system looks for) | the ISO test: fedora-logos and generic-logos absent, every placeholder path replaced or dropped |
| fedora-release-notes removed | absent: the ISO test refuses it, and passed on the 2026-12-09 ISO (GATE 5) | the ISO test (added 2026-12-09) |
| Own name, not "Fedora" | os-release: `NAME="nisse"`, `ID=nisse`, `PRETTY_NAME="nisse ..."`, `CPE_NAME=cpe:/o:nisse:...`; `/etc/fedora-release` (kept as a file name for software that reads it) says "nisse release ..." | nisse-release spec; the ISO test |
| No Fedora logo or artwork | the art is nisse's own (`docs/approved-art.md`, `tests/rpm/test_approved_art.sh`); the boot, login and installer art are replaced | the approved-art and placeholder tests |
| Not called "Fedora Remix" | nisse does not use the Fedora Remix name or logo | (nothing to check) |

## Against the trademark summary (2026-12-22)

nisse is modified Fedora, so section 3.2 and 3.3 of the summary apply (the Remix route). The rule that mattered most: the Fedora mark may not be used "to refer to
work that includes or derives from Fedora Materials" except with the Remix marks and their conditions.

| Rule (summary section) | nisse | Checked by |
|---|---|---|
| fedora-logos, fedora-release, fedora-release-notes removed (3.2) | yes, see the table above | the ISO test |
| Prominent notice: not provided or supported by the Fedora Project, and where official Fedora Materials are, with the link (3.2) | **README: added 2026-12-22** ("Fedora" section). The kiwi description and the nisse-release description say it in short. NOT YET in the image or on a download page: N-902a | `tests/repo/test_fedora_marks.sh` (README, kiwi, release spec) |
| Says it contains modified Fedora Materials, and where to get unmodified ones (3.3) | README: added | the same test |
| Own name more prominent than any Fedora Remix mark (3.3) | nisse does not use the Remix marks at all | nothing to check |
| Not "Fedora-based", not "a Fedora ..." (3.3, section 7) | README, kiwi description and nisse-release description reworded | the same test |
| Attribution line (7) | README: "Fedora is a trademark or registered trademark of Red Hat, Inc., ..." | the same test |
| No Fedora trade dress, logos or product names (1) | nisse art only; no desktop entry or panel string names Fedora; the vendored Design Suite entries are only made under a profile nisse does not use | the same test, the approved-art tests |
| Pre-release check 1: no product, domain or company name contains "Fedora" | none does | (by reading) |

## Answers to the four open items

1. **What nisse is built on.** Say "built from modified Fedora Materials" plus the notice; do not say "Fedora-based" or "a Fedora ...". Done in the README, the kiwi
   description and the nisse-release description. Whether "Fedora 44" may still be named as the base version is not answered by the summary (OVERNIGHT-QUESTIONS 12).
2. **Identity strings kept for compatibility** (`/etc/fedora-release`, `ID_LIKE=fedora`, the COPR mapping). They are identifiers software reads, not names shown to a
   person, and nothing in the summary forbids them; but the summary does not mention them either, so this is a judgement, not a finding. Kept; the summary's own
   advice for an uncovered use is to ask the Fedora Council (OVERNIGHT-QUESTIONS 12).
3. **Fedora artwork by name**: the image test refuses fedora-logos and generic-logos and every placeholder path is replaced; the vendored kiwi description makes
   Fedora Design Suite entries only under the `Design_suite` profile, which nisse does not use. Nothing left to file.
4. **The public ISO page** (N-918) must carry the same notice, a link to https://fedoraproject.org/, the attribution line, and show the nisse name more prominently
   than any Fedora mark: added to N-918's checklist.

## Filed

- N-902a (done 2026-12-22): the notice inside the image: the welcome tour's "About nisse and Fedora" page (the tour opens at first login and from the menu), and the same words as /usr/share/nisse/FEDORA-NOTICE in nisse-release; tests in `tests/repo/test_fedora_marks.sh`, the tour's QML tests, and `tests/iso/test_iso_contents.sh` (queued for the rebuild). The tour's first page no longer says "Fedora Linux". Not seen on a real screen yet.
- N-918 gets the download-page and release-note items of point 4.
