# nisse - project rules

nisse is a custom Fedora 44 based, AI-native KDE Plasma distro that Bert (Robert Nix) builds with Claude. Branches:
`main` (stable) and `daily` (integration; work here). Public mirror: github.com/rnix90/nisse.

## Working protocol - READ THIS FIRST

`docs/planning/TASK-LEDGER.md` is the source of truth for what to do next. The trigger phrase is **"next nisse task"**
(also "nisse next"). Plain "next task" belongs to the Cozy Crab project. On the trigger: take the first open task in
the ledger, give Bert that one task only (phone-sized, with a concrete proposal), develop it until he approves, then do
the work, commit, tick the box, update the NOW pointer, commit, and reply exactly **"Ready for next nisse task."**
Every time you prompt for the next task, open with a quick status read: steps completed, steps remaining and a rough
completion percentage by actual amount of work (`python tools/ledger/progress.py`; Bert, 2026-11-14).
Never batch, never work ahead. The ledger's PROTOCOL, GATES and Ledger rules sections are the full text.

The design is `docs/superpowers/specs/2026-10-28-nisse-os-design.md` (plus the kiwi amendment). The roadmap is the why
and shape; the ledger is the queue. Check the ledger structure with `python tools/ledger/check.py`.

## Standing rules

1. **Questions to Bert are asked one at a time**, through the interactive prompt. Never batched, never in prose.
2. **Plan before code.** A decision gets agreed first; a design task is not started by writing code.
3. **Ask before spending**: several agents, broad web research, paid services.
4. **Every merge to `main` gets a scrub first** (code, docs, ledger: stale claims, contradictions, orphans,
   supersessions, unowned work). Findings go in `docs/planning/MERGE-SCRUBS.md`, newest first. Record, then merge.
5. **No invented facts.** An unverified mechanism is a spike or verify step, not an assumption.
6. **Built, tested, never called is the recurring bug**: grep for a runtime caller, and let the ISO gates catch what unit
   tests miss.
7. **Fix minor review findings too**, unless Bert's decision is needed.
8. **ASCII only** in everything authored (code, docs, commit messages, SVGs, notifications). No codepoint above 127.
9. **Public repo**: no credentials, no network addresses, nothing personal or homelab-specific in the repo or image.
10. **Customizations ship as RPMs** in the nisse repo, never as hand edits to the image. Every ISO claim is checked by
    a test. TDD: a failing test first.
11. License: GPL-2.0-or-later with an SPDX header on original files. The bundled Nunito font is SIL OFL 1.1.
12. **The name is lowercase: "nisse"**, everywhere it is printed, including at the start of a sentence (Bert,
    2026-11-13). Only what a system fixes stays capitalised (file and QML names such as `Nisse.kiwi`, `Nisse.Panel`,
    `Nisse.profile`, the kiwi profile `Nisse-Live`, ids such as `NisseEmber`); `tools/repo/lowercase_name.py` lists them
    and `tests/repo/test_lowercase_name.sh` enforces the rule. The ISO volume label is lowercase too (the launcher shows
    it). "Ember", the palette, keeps its capital.
13. **Every full sentence nisse writes ends with punctuation** (. ? ! or a colon); labels, buttons and menu entries stay bare
    (Bert, 2026-11-25). `tools/repo/sentence_punctuation.py` guards the shipped strings; what is judged a label is listed with its
    reason in `tools/repo/sentence_labels.txt`. Lowercase log-style error fragments and upstream's own strings are outside it.
14. **Short strings are in headline case** ("Computer Settings"; labels, buttons, menu entries, headings, names of things up to about five
    words; Bert, 2026-11-26). The name stays lowercase inside one ("Earlier Versions of nisse"). `tools/repo/headline_case.py` guards
    it; what is judged not to be a short string is listed with its reason in `tools/repo/headline_exceptions.txt`. Notification titles
    and the Plymouth messages stay as they are.

## Tooling notes

- The ISO is built by kiwi-ng in a Fedora 44 build VM (QEMU) on the Windows host; helpers: `tools/build/vm.sh`,
  `build/build-iso.sh`; see `docs/build-host.md`. A full build is about 33 minutes. Builds go to the second computer first
  (`tools/build/runner.sh`, same document); the VM signs, publishes and is the fallback.
- The Bash tool collapses backslashes: write files containing them with Write or Edit. Never `pkill -f` over ssh.
- Brand art review page: `docs/brand-art.md`. Never delete its out directory by hand (it holds the comments).
