# Fedora remix and trademark compliance (N-902)

nisse is a public repository and will be a public ISO built from Fedora 44. This page checks the image and the repository
against Fedora's rules for derived distributions. Status 2026-12-09: **partly done.** The Remix page was read; the current
trademark guidelines could not be (see Sources), so the points that depend on them are open.

## Sources

| Source | Read | Notes |
|---|---|---|
| [Remix, Fedora Project Wiki](https://fedoraproject.org/wiki/Remix) | yes, 2026-12-09 | no last-updated date shown; oldid 549811 |
| [Fedora trademark guidelines](https://docs.fedoraproject.org/en-US/legal/trademarks/) | **no** | the page answers automated readers with a bot challenge (Anubis); it was not worked around |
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

## Open: needs the trademark guidelines

1. **Saying what nisse is built on.** The README says "A branded Fedora 44 KDE live ISO"; os-release has `ID_LIKE="fedora"`.
   Whether this wording is allowed, and in what form ("based on Fedora", "Built on Fedora Linux"), is in the trademark
   guidelines, not the Remix page.
2. **Identity strings that keep Fedora's names for compatibility**: the file name `/etc/fedora-release`, `ID_LIKE=fedora`,
   and the COPR chroot mapping in nisse-release (os-release ID nisse pointed at Fedora's chroots).
3. **Fedora artwork still in the image by name** (icons of Fedora's own apps, such as Anaconda's), if any is a Fedora mark.
4. **The public ISO's description and download page** (N-918) must follow the same rules.

To finish: the trademark guidelines page (docs.fedoraproject.org/en-US/legal/trademarks/) read by a person, as it blocks
automated readers and the wiki page now only redirects there; then each open item is answered here and any change is filed
as a task.
