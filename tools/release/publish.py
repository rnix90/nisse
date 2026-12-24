#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Publishes nisse's packages as an update channel (N-905, docs/publishing.md).

  publish.py prepare CHANNEL KEYID   on the build host: picks the newest build of every package, signs it, and lays out what goes where in out/publish/CHANNEL:
                                     assets/ (the packages, for a GitHub release) and site/ (the signed index and the key, for GitHub Pages). Nothing leaves the computer.
  publish.py upload CHANNEL --yes    sends the packages that are not there yet, and only then the index that names them. Anyone can see what it sends, from then on.

Two places because of their limits: GitHub Pages holds 1 GB and nisse's packages are 2.4; a file in a release may be 2 GiB and a release has no total.
A package that was published once is never replaced by another file of the same name and version: computers that have it would not notice.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REPO = os.environ.get("NISSE_GITHUB_REPO", "rnix90/nisse")
MAX_ASSET = 2 * 1024**3 - 1
MAX_ASSETS = 1000
# licenses that ask for the source next to the program
COPYLEFT = re.compile(r"\b(A?GPL|LGPL|MPL|EPL|CDDL)-")


class Refused(Exception):
    pass


def run(*cmd, **more):
    return subprocess.run([str(c) for c in cmd], check=True, text=True, capture_output=True, **more).stdout


def safe_name(name):
    """GitHub changes some characters in a file's name on its own, and then the index would name a file that is not there. dnf does not care what a package file is called."""
    return re.sub(r"[^A-Za-z0-9._-]", ".", name)


def describe(rpm):
    """What rpm says about a package file."""
    fields = "%{NAME}\t%{EPOCHNUM}\t%{VERSION}\t%{RELEASE}\t%{ARCH}\t%{LICENSE}\t%{SOURCERPM}\t%{SHA256HEADER}"
    name, epoch, version, release, arch, license_, source, digest = run("rpm", "-qp", "--nosignature", "--qf", fields, rpm).split("\t")
    return {"file": Path(rpm), "name": name, "evr": (epoch, version, release), "arch": arch, "license": license_, "source": source, "digest": digest}


def newest(packages):
    """The newest build of every package."""
    import rpm

    best = {}
    for p in packages:
        old = best.get((p["name"], p["arch"]))
        if old is None or rpm.labelCompare(p["evr"], old["evr"]) > 0:
            best[(p["name"], p["arch"])] = p
    return sorted(best.values(), key=lambda p: p["name"])


def sources_for(packages, built):
    """The source packages that go along: for every program that is not nisse's own and whose license asks for it. nisse's own source is the public repository."""
    found = {f.name: f for f in built.rglob("*.src.rpm")}
    out, missing = {}, []
    for p in packages:
        if ".nisse" not in p["source"] or not COPYLEFT.search(p["license"]):
            continue
        if p["source"] in found:
            out[p["source"]] = found[p["source"]]
        else:
            missing.append(f"{p['name']} ({p['source']})")
    if missing:
        raise Refused("their license asks for the source, which is not here: " + ", ".join(sorted(set(missing))))
    return out


def prepare(channel, key, built, out, store, assets_url):
    packages = newest(describe(f) for f in built.joinpath("RPMS").rglob("*.rpm") if "-debuginfo-" not in f.name and "-debugsource-" not in f.name)
    if not packages:
        raise Refused(f"there are no packages under {built}")
    sources = sources_for(packages, built)
    # signed once and kept: signing again makes another file, and a published one never changes
    store.mkdir(parents=True, exist_ok=True)
    fresh = []
    for p in packages:
        kept = store / safe_name(p["file"].name)
        if not kept.exists():
            fresh.append(p)
        elif describe(kept)["digest"] != p["digest"]:
            raise Refused(f"{p['file'].name} was published before with other contents: raise its Release and build it again")
    with tempfile.TemporaryDirectory(dir=store.parent) as work:
        work = Path(work)
        (work / "new").mkdir()
        for p in fresh:
            shutil.copy(p["file"], work / "new" / safe_name(p["file"].name))
        if fresh:
            env = {**os.environ, "NISSE_REPO_SRC": str(work / "new"), "NISSE_REPO_OUT": str(work / "signed")}
            run(ROOT / "tools/rpm/sign-repo.sh", key, env=env)
            for f in (work / "signed").glob("*.rpm"):
                shutil.move(f, store / f.name)
    shutil.rmtree(out, ignore_errors=True)
    assets, site = out / "assets", out / "site" / channel / "x86_64"
    assets.mkdir(parents=True)
    site.mkdir(parents=True)
    for p in packages:
        shutil.copy(store / safe_name(p["file"].name), assets)
    run("createrepo_c", "--quiet", "--baseurl", assets_url.rstrip("/") + "/", "--outputdir", site, assets)
    sign = ["gpg", "--batch", "--yes", "--pinentry-mode", "loopback"]
    if os.environ.get("NISSE_SIGN_PASSFILE"):
        sign += ["--passphrase-file", os.environ["NISSE_SIGN_PASSFILE"]]
    run(*sign, "--detach-sign", "--armor", "-u", key, "-o", site / "repodata/repomd.xml.asc", site / "repodata/repomd.xml")
    (out / "site" / "RPM-GPG-KEY-nisse").write_text(run("gpg", "--batch", "--armor", "--export", key))
    # the source packages are beside the programs and not in the index: they are for people, not for dnf
    for name, f in sources.items():
        shutil.copy(f, assets / safe_name(name))
    big = [f.name for f in assets.iterdir() if f.stat().st_size > MAX_ASSET]
    if big or len(list(assets.iterdir())) > MAX_ASSETS:
        raise Refused(f"more than a release holds: {', '.join(big) or 'too many files'}")
    commit = os.environ.get("NISSE_COMMIT") or run("git", "-C", ROOT, "rev-parse", "HEAD").strip()
    (out / "notes.md").write_text(
        f"The packages of nisse's {channel} channel. A computer that follows the channel gets them by itself; there is nothing to download here by hand.\n\n"
        f"nisse's own packages are built from this repository, commit {commit}. The source of the programs nisse changes or builds from others is in the `.src.rpm` files.\n"
    )
    (out / "commit").write_text(commit + "\n")
    size = sum(f.stat().st_size for f in assets.iterdir())
    print(f"{len(packages)} packages ({len(fresh)} newly signed) and {len(sources)} source packages, {size / 1e9:.1f} GB: {out}")


def upload(channel, out, pages):
    """The packages first and the index last, so the index never names a file that is not there."""
    assets, tag = out / "assets", f"packages-{channel}"
    commit = (out / "commit").read_text().strip()
    if subprocess.run(["gh", "api", f"repos/{REPO}/commits/{commit}", "--silent"], capture_output=True).returncode != 0:
        raise Refused(f"commit {commit[:12]} is not on GitHub: push it first, the packages point at it as their source")
    seen = subprocess.run(["gh", "release", "view", tag, "--repo", REPO, "--json", "assets"], capture_output=True, text=True)
    if seen.returncode != 0:
        # never the "latest release": that is where people look for the ISO
        run("gh", "release", "create", tag, "--repo", REPO, "--title", f"Packages of the {channel} channel", "--notes-file", out / "notes.md", "--prerelease", "--latest=false", "--target", commit)
        there = {}
    else:
        there = {a["name"]: a for a in json.loads(seen.stdout)["assets"]}
        run("gh", "release", "edit", tag, "--repo", REPO, "--notes-file", out / "notes.md")
    sent = 0
    for f in sorted(assets.iterdir()):
        have = there.get(f.name)
        if have is None:
            run("gh", "release", "upload", tag, f, "--repo", REPO)
            sent += 1
        elif have["size"] != f.stat().st_size or have.get("digest") not in (None, "sha256:" + hashlib.file_digest(f.open("rb"), "sha256").hexdigest()):
            raise Refused(f"{f.name} is published with other contents: raise its Release and build it again")
    with tempfile.TemporaryDirectory() as work:
        git = ["git", "-C", work]
        run("git", "init", "--quiet", "--initial-branch=gh-pages", work)
        run(*git, "remote", "add", "origin", pages)
        if subprocess.run([*git, "fetch", "--quiet", "--depth=1", "origin", "gh-pages"], capture_output=True).returncode == 0:
            run(*git, "reset", "--quiet", "--hard", "FETCH_HEAD")
        shutil.rmtree(Path(work) / channel, ignore_errors=True)
        shutil.copytree(out / "site", work, dirs_exist_ok=True)
        (Path(work) / ".nojekyll").touch()
        run(*git, "add", "-A")
        if run(*git, "status", "--porcelain"):
            run(*git, "commit", "--quiet", "-m", f"The {channel} channel at {commit[:12]}")
            run(*git, "push", "--quiet", "origin", "gh-pages")
    print(f"{channel}: {sent} files sent, {len(list(assets.iterdir())) - sent} were there; the index is up")


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("step", choices=["prepare", "upload"])
    p.add_argument("channel", choices=["stable", "daily"])
    p.add_argument("key", nargs="?")
    p.add_argument("--yes", action="store_true", help="really send it: it is public from then on")
    p.add_argument("--built", type=Path, default=ROOT / "out/rpmbuild")
    p.add_argument("--out", type=Path)
    p.add_argument("--store", type=Path, default=ROOT / "out/published")
    p.add_argument("--assets-url")
    p.add_argument("--pages", default=f"https://github.com/{REPO}.git")
    a = p.parse_args(argv)
    out = a.out or ROOT / "out/publish" / a.channel
    try:
        if a.step == "prepare":
            if not a.key:
                p.error("prepare needs the id of the signing key")
            prepare(a.channel, a.key, a.built, out, a.store, a.assets_url or f"https://github.com/{REPO}/releases/download/packages-{a.channel}")
        elif not a.yes:
            raise Refused("this makes the packages public: say --yes when that is meant")
        else:
            upload(a.channel, out, a.pages)
    except Refused as why:
        print(f"publish.py: {why}", file=sys.stderr)
        return 1
    except subprocess.CalledProcessError as e:
        print(f"publish.py: {' '.join(e.cmd[:4])} failed: {(e.stderr or '').strip()[-600:]}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
