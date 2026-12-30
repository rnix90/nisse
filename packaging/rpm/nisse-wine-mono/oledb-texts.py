# SPDX-License-Identifier: GPL-2.0-or-later
"""oledb-texts.py Strings.resx: the texts of a corefx library as C# constants, which is what corefx's own build makes of them (nisse, N-927p)."""
import sys
import xml.etree.ElementTree as ET

print("namespace System\n{\n    internal static partial class SR\n    {")
for d in ET.parse(sys.argv[1]).getroot().findall("data"):
    text = (d.findtext("value") or "").replace("\\", "\\\\").replace('"', '\\"').replace("\r", "").replace("\n", "\\n")
    text = "".join(c if ord(c) < 127 else f"\\u{ord(c):04x}" for c in text)
    print(f'        internal const string {d.get("name")} = "{text}";')
print("    }\n}")
