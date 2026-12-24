# SPDX-License-Identifier: GPL-2.0-or-later
"""Puts the panel's window out of several of panel_shots.py's pictures side by side. Usage: python tools/vm/panel_sheet.py DIR OUT.png NAME..."""
import sys
from pathlib import Path

from PIL import Image

where, out, names = Path(sys.argv[1]), sys.argv[2], sys.argv[3:]
sheet = Image.new("RGB", (len(names) * 500 - 20, 760), (90, 90, 90))
for k, name in enumerate(names):
    shot = Image.open(where / f"{name}.png").convert("RGB")
    left = (shot.width - 480) // 2
    sheet.paste(shot.crop((left, 10, left + 480, 770)), (k * 500, 0))
sheet.save(out)
