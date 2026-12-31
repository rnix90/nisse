// travel.cs: a culture that was serialized, or went into another part of a program, still knows its dates, numbers and letters (N-927p: the license manager of LabVIEW hands one over).
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.Globalization; using System.IO; using System.Runtime.Serialization.Formatters.Binary; using System.Threading;
public class Far : MarshalByRefObject
{
    public string Say(CultureInfo c) { return P.Say(c); }
    public CultureInfo Back(CultureInfo c) { return c; }
    public string AsCurrent(CultureInfo c) { var old = Thread.CurrentThread.CurrentCulture; try { Thread.CurrentThread.CurrentCulture = c; return new DateTime(2026, 12, 31).ToString("D") + " " + (1234567.891).ToString("N2"); } finally { Thread.CurrentThread.CurrentCulture = old; } }
}
static class P
{
    static string Try(Func<string> f) { try { return f(); } catch (Exception e) { return e.GetType().Name; } }
    public static string Say(CultureInfo c)
    {
        return Try(() => c.Name) + ", " + Try(() => c.DateTimeFormat.ShortDatePattern) + ", " + Try(() => c.DateTimeFormat.GetMonthName(3)) + ", " + Try(() => c.NumberFormat.NumberDecimalSeparator) + ", " + Try(() => c.TextInfo.ToUpper("istra\u00dfe").Length + " " + (int)c.TextInfo.ToUpper("i")[0]) + ", " + Try(() => c.Calendar.GetType().Name) + ", " + Try(() => c.OptionalCalendars.Length > 0 ? "calendars" : "no calendars") + ", " + Try(() => c.CompareInfo.Compare("a", "B") < 0 ? "a before B" : "B before a") + ", read only " + Try(() => c.IsReadOnly.ToString()) + ", " + Try(() => c.Parent.Name) + ", " + Try(() => c.UseUserOverride.ToString());
    }
    static T Copy<T>(T o) { var f = new BinaryFormatter(); var m = new MemoryStream(); f.Serialize(m, o); m.Position = 0; return (T)f.Deserialize(m); }
    static void Main()
    {
        Console.OutputEncoding = new System.Text.UTF8Encoding(false); var d = AppDomain.CreateDomain("far"); var far = (Far)d.CreateInstanceAndUnwrap(typeof(Far).Assembly.FullName, "Far");
        foreach (string n in new[] { "en-US", "de-DE", "ja-JP", "tr-TR", "ar-SA", "fr", "", "en-DE" })
        {
            var c = new CultureInfo(n, false); string here = Say(c); Console.WriteLine("\"{0}\": serialized {1}, over there {2}, and back {3}", n, Try(() => Say(Copy(new CultureInfo(n, false))) == here ? "the same" : Say(Copy(new CultureInfo(n, false)))), Try(() => far.Say(new CultureInfo(n, false)) == here ? "the same" : far.Say(new CultureInfo(n, false))), Try(() => Say(far.Back(new CultureInfo(n, false))) == here ? "the same" : Say(far.Back(new CultureInfo(n, false)))));
        }
        Console.WriteLine("as the current one over there: {0}", Try(() => far.AsCurrent(new CultureInfo("de-DE", false)))); Console.WriteLine("one that is only to be read: {0}", Try(() => Copy(CultureInfo.GetCultureInfo("de-DE")).IsReadOnly.ToString()));
        var m = new CultureInfo("en-US", false); m.DateTimeFormat.ShortDatePattern = "yyyy.MM.dd"; m.NumberFormat.NumberDecimalSeparator = "!"; Console.WriteLine("one that was changed: {0}", Try(() => { var c = Copy(m); return c.DateTimeFormat.ShortDatePattern + " " + c.NumberFormat.NumberDecimalSeparator + " " + 1.5.ToString(c) + " " + c.DateTimeFormat.GetDayName(DayOfWeek.Monday); }));
        Console.WriteLine("its parts alone: {0}, {1}, {2}", Try(() => Copy(new CultureInfo("de-DE", false).DateTimeFormat).LongDatePattern), Try(() => Copy(new CultureInfo("de-DE", false).NumberFormat).CurrencySymbol.Length.ToString()), Try(() => Copy(new CultureInfo("de-DE", false).TextInfo).ToUpper("a"))); AppDomain.Unload(d);
    }
}
