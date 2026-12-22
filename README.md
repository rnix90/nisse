<p align="center"><img src="assets/logo/svg/nisse-lockup-horizontal.svg" alt="nisse" width="420"></p>

# nisse

A custom Linux distribution, assembled step by step.

Named for the nisse (Danish/Norwegian; Swedish *tomte*), the small bearded household
spirit of Scandinavian folklore that quietly looks after the farm and the family.

## Status

Pre-release (product version 0.2, Milestone 2 closed 2026-12-20). A branded KDE ISO built with kiwi from modified Fedora Materials installs to
disk and boots to Plasma, with a Rust daemon and a QML panel that run Claude Code as the machine's operator: approvals and a
guardrail, an undo net of snapshots, jobs, secrets, updates, setup from a description and moving to a new computer. All of
it is proven in virtual machines; nothing has run on real hardware yet, and there is no published ISO or update channel yet.
The plan and task queue are in `docs/roadmap.md` and `docs/planning/TASK-LEDGER.md`.

## Fedora

nisse contains modified Fedora Materials (Fedora 44's packages, with nisse's own release, logos and look in place of Fedora's). nisse is not provided or
supported by the Fedora Project. Official Fedora Materials are available from https://fedoraproject.org/. nisse does not use the Fedora Remix marks.

Fedora is a trademark or registered trademark of Red Hat, Inc., or its subsidiaries in the United States and other countries.

## Branches

- `main` - stable. Only known-good state lands here.
- `daily` - day-to-day integration. Work lands here first and is promoted to `main`
  once it builds and boots.

## License

GPL-2.0-or-later. See [LICENSE](LICENSE).

Third-party assets keep their own licenses. The bundled Nunito font (`assets/fonts/Nunito/`) is
SIL OFL 1.1. The vendored Fedora kiwi description (`build/kiwi/fedora/`) is GPL-3.0 (see its `COPYING`).

Source files should carry an SPDX header where the format allows it:

```
SPDX-License-Identifier: GPL-2.0-or-later
```
