// counterset.cs: a program that offers counters of its own, System.Diagnostics.PerformanceData (nisse-wine-mono, N-927t). Nothing is installed. Answers of Windows: counterset.windows
// SPDX-License-Identifier: GPL-2.0-or-later
// REF: -r:System.Core.dll
using System;
using System.Diagnostics.PerformanceData;

static class Program
{
    static void Try(string what, Func<object> f)
    {
        string said;
        try { said = Convert.ToString(f() ?? "null"); } catch (Exception e) { said = e.GetType().Name + " " + e.HResult.ToString("x8"); }
        Console.WriteLine("  " + what + ": " + said);
    }
    static readonly Guid provider = new Guid("5c1e6a10-7f0d-4b57-9c1e-2d1f5b0a7e01");
    static CounterSet Set(int n, CounterSetInstanceType type) { return new CounterSet(provider, new Guid(0x1e6a5c10, (short)n, 1, 1, 2, 3, 4, 5, 6, 7, 8), type); }

    static void Main()
    {
        Console.WriteLine("numbers");
        Try("kinds of counters", () => string.Join(" ", Array.ConvertAll((CounterType[])Enum.GetValues(typeof(CounterType)), t => t + "=" + (int)t)));
        Try("kinds of sets", () => string.Join(" ", Array.ConvertAll((CounterSetInstanceType[])Enum.GetValues(typeof(CounterSetInstanceType)), t => t + "=" + (int)t)));
        Console.WriteLine("a set");
        Try("made", () => { using (Set(1, CounterSetInstanceType.Multiple)) return "fine"; });
        Try("made twice", () => { using (Set(2, CounterSetInstanceType.Single)) using (Set(2, CounterSetInstanceType.Single)) return "fine"; });
        Try("made again", () => { Set(3, CounterSetInstanceType.Single).Dispose(); using (Set(3, CounterSetInstanceType.Single)) return "fine"; });
        Try("of no kind", () => Set(4, (CounterSetInstanceType)77));
        var s = Set(5, CounterSetInstanceType.Multiple);
        Try("without counters", () => s.CreateCounterSetInstance("a"));
        Try("a counter", () => { s.AddCounter(1, CounterType.RawData32); return "fine"; });
        Try("the same number", () => { s.AddCounter(1, CounterType.RawData64); return "fine"; });
        Try("with a name", () => { s.AddCounter(2, CounterType.RateOfCountPerSecond64, "Speed"); return "fine"; });
        Try("the same name", () => { s.AddCounter(3, CounterType.RawData64, "Speed"); return "fine"; });
        Try("no name", () => { s.AddCounter(3, CounterType.RawData64, null); return "fine"; });
        Try("an empty name", () => { s.AddCounter(3, CounterType.RawData64, ""); return "fine"; });
        Try("of no type", () => { s.AddCounter(4, (CounterType)123); return "fine"; });
        Try("an instance without a name", () => s.CreateCounterSetInstance(null));
        Try("an instance with an empty one", () => s.CreateCounterSetInstance(""));
        Try("an instance", () => s.CreateCounterSetInstance("a"));
        s.Dispose();
        Try("after the end", () => { s.AddCounter(9, CounterType.RawData32); return "fine"; });
    }
}
