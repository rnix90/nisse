// SPDX-License-Identifier: GPL-2.0-or-later
// sortversion.cs: the version of the sorting rules, which Mono had not written; programs that keep sorted data ask for it, and Power BI Desktop at its start (nisse's own test)
using System;
using System.Globalization;

static class P
{
    static int bad;
    static void Say(string what, bool ok) { Console.WriteLine((ok ? "ok   " : "FAIL ") + what); if (!ok) bad++; }
    static SortVersion Of(string culture) { return new CultureInfo(culture).CompareInfo.Version; }
    static int Main()
    {
        try
        {
            SortVersion v = CultureInfo.InvariantCulture.CompareInfo.Version;
            Say("a version", v.FullVersion != 0 && v.SortId != Guid.Empty);
            Say("the same twice", v.Equals(CultureInfo.InvariantCulture.CompareInfo.Version));
            Say("English sorts by the common rules", Of("en-US").SortId == new Guid("00000001-57ee-1e5c-00b4-d0000bb1e11e"));
            Say("Swedish and Japanese have rules of their own", Of("sv-SE").SortId == new Guid("0000001a-57ee-1e5c-00b4-d0000bb1e11e") && Of("ja-JP").SortId == new Guid("00000046-57ee-1e5c-00b4-d0000bb1e11e"));
            // Microsoft's documented way to tell the rules of ICU, which newer versions of .NET use, from those of Windows
            byte[] b = v.SortId.ToByteArray(); int icu = b[3] << 24 | b[2] << 16 | b[1] << 8 | b[0];
            Say("not ICU", icu != v.FullVersion);
        }
        catch (Exception e) { Say(e.GetType().Name, false); }
        Console.WriteLine(bad == 0 ? "PASS" : "FAILED " + bad);
        return bad;
    }
}
