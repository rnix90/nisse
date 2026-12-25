# SPDX-License-Identifier: GPL-2.0-or-later
"""The files a live check copies into its session before it starts: newer builds from a tarball, or, with the word "own" in the tarball's place, nothing, so that the check
judges the image as it is. The checks unpack in one of two ways, and "own" must do no harm in either:

    home    into ~/ns, from where the check copies or runs ns/usr/...: usr is then a link to the image's /usr
    root    over /: the tarball is then empty
"""
import io
import tarfile
import tempfile
from pathlib import Path

OWN = "own"


def tarball(given, into, extra=None):
    """The .tgz to serve: `given` itself, or one that leaves the image's own files in place. `extra` is a local program put beside usr (never over a file of the image)."""
    if given != OWN:
        return Path(given)
    if into not in ("home", "root"):
        raise ValueError(f"unpacked where? {into!r}")
    if extra and into == "root":
        raise ValueError("an extra program would land in the image's root folder")
    path = Path(tempfile.mkdtemp(prefix="ownfiles")) / "own.tgz"
    with tarfile.open(path, "w:gz") as t:
        if into == "home":
            link = tarfile.TarInfo("usr")
            link.type, link.linkname, link.mode = tarfile.SYMTYPE, "/usr", 0o777
            t.addfile(link)
        if extra:
            data = Path(extra).read_bytes()
            info = tarfile.TarInfo(Path(extra).name)
            info.size, info.mode = len(data), 0o755
            t.addfile(info, io.BytesIO(data))
    return path
