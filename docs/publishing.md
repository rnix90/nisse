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

On the build host, after the packages are built and the commit is pushed:

    tools/release/publish.py prepare daily KEYID      # nothing leaves the computer
    tools/release/publish.py upload daily --yes       # public from here on

`prepare` takes the newest build of every package, signs it with the package key, and lays out `out/publish/CHANNEL`. `upload` sends the packages that are not there yet and
the index last, so the index never names a missing file. It needs `gh`, signed in.

- **A published package never changes.** Signed files are kept in `out/published`. A build with the same name and version and other contents is refused: raise its Release.
- **Source.** nisse's own packages are built from this repository, and the release notes name the commit; one that is not on GitHub is refused. For programs of others under the GPL
  and its relatives (the patched KDE packages, Sunshine, Moonlight, umu-launcher, Proton) the `.src.rpm` goes along, and `prepare` stops when one is missing.
- File names get only letters, digits, `.`, `_` and `-`: GitHub changes others by itself, and the index would then name a file that is not there.

`tests/release/test_publish.sh` (in the build VM, a throwaway key) installs from what `prepare` lays out with `gpgcheck` and `repo_gpgcheck` on, the index and the packages at two
addresses as on GitHub, and tries `upload` against a stand-in `gh` and a local git repository.

## Not done: the first real one

It needs the real package key (N-904b): made on the build host with a passphrase that only the owner knows and a copy they keep offline. Its public half then goes into `nisse-release`,
the repo files get their address with `gpgcheck=1` and `repo_gpgcheck=1`, and GitHub Pages is switched on for the `gh-pages` branch. The ISO has to be built after that, or the
computers installed from it know no address to update from.
