# SPDX-License-Identifier: GPL-2.0-or-later
import sys
import tarfile
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ownfiles  # noqa: E402


def test_a_tarball_is_served_as_given(tmp_path):
    given = tmp_path / "ns.tgz"
    given.write_bytes(b"x")
    assert ownfiles.tarball(str(given), "home") == given


def test_own_in_the_home_folder_is_a_link_to_the_images_files(tmp_path):
    probe = tmp_path / "device_probe"
    probe.write_bytes(b"elf")
    with tarfile.open(ownfiles.tarball("own", "home", probe)) as t:
        usr, extra = t.getmembers()
        assert (usr.name, usr.issym(), usr.linkname) == ("usr", True, "/usr")
        assert (extra.name, extra.mode, t.extractfile(extra).read()) == ("device_probe", 0o755, b"elf")


def test_own_over_the_root_folder_changes_nothing(tmp_path):
    with tarfile.open(ownfiles.tarball("own", "root")) as t:
        assert t.getmembers() == []
    with pytest.raises(ValueError):
        ownfiles.tarball("own", "root", tmp_path / "x")
    with pytest.raises(ValueError):
        ownfiles.tarball("own", "elsewhere")
