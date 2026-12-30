// cultures.cs: the cultures Windows knows and Mono's own table does not (N-927p). Power BI Desktop makes the Mongolian of China and stops without it.
// nisse's own test; SPDX-License-Identifier: LGPL-2.1-or-later
using System; using System.Globalization;
static class P
{
    static int failed;
    static void Check(string what, bool good) { Console.WriteLine((good ? "ok   " : "FAIL ") + what); if (!good) failed++; }
    static readonly string[] known = {
        "040a es-ES | es spa ESP | neutral False parent es",
        "0446 pa-IN | pa pan PAN | neutral False parent pa-Guru",
        "0850 mn-Mong-CN | mn mon MNG | neutral False parent mn-Mong",
        "0c50 mn-Mong-MN | mn mon MNM | neutral False parent mn-Mong",
        "0481 mi-NZ | mi mri MRI | neutral False parent mi",
        "0483 co-FR | co cos COS | neutral False parent co",
        "0488 wo-SN | wo wol WOL | neutral False parent wo",
        "0065 dv | dv div DIV | neutral True parent ",
        "0465 dv-MV | dv div DIV | neutral False parent dv",
        "044f sa-IN | sa san SAN | neutral False parent sa",
        "0092 ku | ku kur KUR | neutral True parent ",
        "0492 ku-Arab-IQ | ku kur KUR | neutral False parent ku-Arab",
        "046d ba-RU | ba bak BAS | neutral False parent ba",
        "0474 gn-PY | gn grn GRN | neutral False parent gn",
        "0459 sd-Deva-IN | sd snd ZZZ | neutral False parent sd-Deva",
        "0859 sd-Arab-PK | sd snd SIP | neutral False parent sd-Arab",
        "045c chr-Cher-US | chr chr CRE | neutral False parent chr-Cher",
        "085d iu-Latn-CA | iu iku IUK | neutral False parent iu-Latn",
        "0486 quc-Latn-GT | quc quc QUC | neutral False parent quc-Latn",
        "0471 kr-Latn-NG | kr kau ZZZ | neutral False parent kr-Latn",
        "0467 ff-Latn-NG | ff ful ZZZ | neutral False parent ff-Latn",
        "0478 ii-CN | ii iii III | neutral False parent ii",
        "0461 ne-NP | ne nep NEP | neutral False parent ne",
    };
    static string Line(CultureInfo c) { return c.LCID.ToString("x4") + " " + c.Name + " | " + c.TwoLetterISOLanguageName + " " + c.ThreeLetterISOLanguageName + " " + c.ThreeLetterWindowsLanguageName + " | neutral " + c.IsNeutralCulture + " parent " + c.Parent.Name; }
    static void Main()
    {
        var day = new DateTime(2026, 12, 30, 17, 5, 9);
        foreach (var x in known)
        {
            string said; CultureInfo c = null;
            try { c = new CultureInfo(Convert.ToInt32(x.Substring(0, 4), 16), false); said = Line(c); } catch (Exception e) { said = e.GetType().Name; }
            Check(x + (said == x ? "" : ": " + said), said == x);
            if (c == null) continue;
            try
            {
                var n = 1234567.5.ToString("N2", c); var d = day.ToString("d", c); var l = day.ToString("D", c) + day.ToString("T", c) + (-3.25).ToString("C", c) + 0.5.ToString("P", c);
                Check("  its numbers and dates", double.Parse(n, NumberStyles.Number, c) == 1234567.5 && DateTime.Parse(d, c).Date == day.Date && l.Length > 20 && c.DateTimeFormat.DayNames.Length == 7 && c.DateTimeFormat.GetMonthName(12).Length > 0 && c.NumberFormat.NumberGroupSizes.Length > 0);
            }
            catch (Exception e) { Check("  its numbers and dates: " + e.GetType().Name + " " + e.Message, false); }
        }
        Check("by its name", new CultureInfo("mi-NZ").LCID == 0x481 && new CultureInfo("MN-mong-cn").Name == "mn-Mong-CN");
        try { new CultureInfo(0x3ffe); Check("a number nobody has", false); } catch (CultureNotFoundException) { Check("a number nobody has", true); }
        var copy = (CultureInfo) new CultureInfo(0x850).Clone(); copy.NumberFormat.NumberDecimalSeparator = "!"; Check("a copy can be changed", 1.5.ToString(copy) == "1!5" && 1.5.ToString(new CultureInfo(0x850, false)) != "1!5");
        Console.WriteLine(failed == 0 ? "PASS" : "FAILED " + failed);
    }
}
