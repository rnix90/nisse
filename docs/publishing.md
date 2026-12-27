# Publishing nisse's packages (N-905)

How an installed computer gets nisse's updates: a channel (`stable` from `main`, `daily` from `daily`) is a signed package repository on GitHub.

## Where things are, and why in two places

| What | Where | Limit there (GitHub's documentation, read 2026-12-24) |
|---|---|---|
| The index (`repodata`), its signature and the public key | GitHub Pages: `https://rnix90.github.io/nisse/CHANNEL/x86_64/` | 1 GB for the site, 100 GB a month (a soft limit), 10 minutes to deploy |
| The packages | a GitHub release per channel, `packages-CHANNEL` | under 2 GiB a file, 1000 files, no limit on the total or the traffic |

The packages are 2.4 GB together, so Pages cannot hold them. The largest, the local model, is 1.6 GiB. The index names each package at its address in the release; dnf follows it.
Sources: [GitHub Pages limits](https://docs.github.com/en/pages/getting-started-with-github-pages/github-pages-limits),
[About releases](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases).

## Doing it

A test build for the daily channel, on the computer where `gh` is signed in, after the packages are in the build VM (built there, or handed over from the second computer, `docs/build-host.md`) and the commit is pushed:

    tools/release/daily.sh --dry-run    # says what would be sent
    tools/release/daily.sh              # public from here on

It runs `check_built.py` (no spec newer than its build) and `publish.py prepare` in the build VM, where the key is, fetches only the packages GitHub does not have yet, and runs
`publish.py upload` here. By hand the two steps are `publish.py prepare daily KEYID` and `publish.py upload daily --yes`.

`prepare` takes the newest build of every package, signs it with the package key, and lays out `out/publish/CHANNEL`. `upload` sends the packages that are not there yet and
the index last, so the index never names a missing file. It needs `gh`, signed in.

- **A published package never changes.** Signed files are kept in `out/published`. A build with the same name and version and other contents is refused: raise its Release.
- **On hold.** A package with a file `HOLD` in its packaging folder is not published; the file says why, in one sentence, and `prepare` prints it.
- **Source.** nisse's own packages are built from this repository, and the release notes name the commit; one that is not on GitHub is refused. For programs of others under the GPL
  and its relatives (the patched KDE packages, Sunshine, Moonlight, umu-launcher, Proton) the `.src.rpm` goes along, and `prepare` stops when one is missing.
- File names get only letters, digits, `.`, `_` and `-`: GitHub changes others by itself, and the index would then name a file that is not there.

`tests/release/test_publish.sh` (in the build VM, a throwaway key) installs from what `prepare` lays out with `gpgcheck` and `repo_gpgcheck` on, the index and the packages at two
addresses as on GitHub, and tries `upload` against a stand-in `gh` and a local git repository.

## The keys

- **Daily** (`RPM-GPG-KEY-nisse-daily`, made 2026-12-26): its own key, without a passphrase, in the build VM (`~/.nisse-keys`, outside the repository), so test builds can go out
  without anybody at the keyboard (Bert's choice). The cost: whoever gets into the build VM can sign for the computers that follow daily. A copy is kept on the build host. Bert's
  yes covers uploads to daily, not to stable.
- **Stable**: not made yet. It gets a passphrase only Bert knows and a copy he keeps offline (N-903). Until then `nisse-stable.repo` has no real address, and `nisse-channel` leaves
  it off.

`prepare` refuses a key that is not the one in the `nisse-release` package: computers would refuse everything it signed.

## Which computers get it

- An image built since 2026-12-26 follows daily by itself: every image is a test build until the first stable release. **Before that release `packaging/rpm/nisse-release/channel` goes
  back to `stable`** (N-918).
- One installed before: `curl -fsSL https://rnix90.github.io/nisse/join-daily.sh | sudo sh`, once.
- The updates are counted once a day and offered in "Updates Are Ready". To take them at once: "Update nisse" in the menu, or `sudo nisse-apply-updates run --reboot` (a snapshot first, checked at the next start,
  undone if that fails; `docs/safe-apply.md`).
- Checked over the air 2026-12-26 with `tools/vm/ota_check.py`: an installed 1225c joined, took the build and Fedora's own updates (12 minutes), and its next start was verified.
- The image of 2026-12-26 (`1226`) needs no command: installed fresh, it took the next build in 11 minutes and its next start was verified.
- "Update nisse" was used for real there too (the password typed on the keyboard, in AI Native at 90 %): a build of two packages was on in seconds, and the start after it was verified.
