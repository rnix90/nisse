// processes.cs: the processes 0 and 4 of every Windows, and the counters of a process, with which a program finds the one that started it (N-927t; the service of Corsair iCUE)
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.ComponentModel; using System.Diagnostics; using System.Linq; using System.Threading;
static class P
{
    static void Try(string what, Func<object> f) { string s; try { s = Convert.ToString(f(), System.Globalization.CultureInfo.InvariantCulture); } catch (Exception e) { s = e.GetType().Name; } Console.WriteLine("  {0}: {1}", what, s); }
    static long Raw(string counter, string instance) { using (var c = new PerformanceCounter("Process", counter, instance, true)) return c.RawValue; }
    static PerformanceCounterType Type(string counter) { using (var c = new PerformanceCounter("Process", counter, "Idle", true)) return c.CounterType; }
    static string Near(long a, long b) { return a > 0 && b > 0 && a < 3 * b && b < 3 * a ? "about the same" : a + " and " + b; }

    static int Main(string[] a)
    {
        if (a.Length > 0)   // started by the first one: who started me?
        {
            string name = Process.GetCurrentProcess().ProcessName; int id = Process.GetCurrentProcess().Id, found = 0; string mine = null;
            for (int i = 0; i < 50 && mine == null; i++) { string n = i == 0 ? name : name + "#" + i; try { if ((int)Raw("ID Process", n) == id) mine = n; } catch (InvalidOperationException) { break; } }
            if (mine != null) found = (int)Raw("Creating Process ID", mine); Console.WriteLine("  found myself among two of one name: {0}, and who started me: {1}", mine != null, found == int.Parse(a[0])); return 0;
        }
        Console.OutputEncoding = new System.Text.UTF8Encoding(false); var me = Process.GetCurrentProcess(); string my = me.ProcessName;
        Console.WriteLine("the processes of every Windows"); Try("name of 0", () => Process.GetProcessById(0).ProcessName); Try("name of 4", () => Process.GetProcessById(4).ProcessName); Try("a number of nobody", () => Process.GetProcessById(3).ProcessName); Try("0 in the list", () => Process.GetProcesses().Any(p => p.Id == 0)); Try("4 in the list", () => Process.GetProcesses().Any(p => p.Id == 4)); Try("0 by its name", () => Process.GetProcessesByName("Idle").Length); Try("session of 0", () => Process.GetProcessById(0).SessionId); Try("window of 0", () => Process.GetProcessById(0).MainWindowHandle); Try("has 0 ended", () => Process.GetProcessById(0).HasExited); Try("when 0 began", () => Process.GetProcessById(0).StartTime); Try("the handle of 0", () => Process.GetProcessById(0).Handle != IntPtr.Zero);
        Console.WriteLine("the counters of this program"); Try("number", () => Raw("ID Process", my) == me.Id); Try("threads", () => Raw("Thread Count", my) > 0); Try("handles", () => Raw("Handle Count", my) > 0); Try("priority", () => Raw("Priority Base", my)); Try("working set", () => { me.Refresh(); return Near(Raw("Working Set", my), me.WorkingSet64); }); Try("private memory", () => { me.Refresh(); return Near(Raw("Private Bytes", my), me.PrivateMemorySize64); }); Try("address space", () => Raw("Virtual Bytes", my) > 0); Try("peak of the working set", () => { long now = Raw("Working Set", my); return Raw("Working Set Peak", my) >= now; }); Try("address space of it", () => { me.Refresh(); return Near(Raw("Virtual Bytes", my), me.VirtualMemorySize64); }); Try("threads of it", () => me.Threads.Count > 0); Try("seconds since the start", () => { using (var c = new PerformanceCounter("Process", "Elapsed Time", my, true)) { c.NextValue(); float v = c.NextValue(); return v >= 0 && v < 60; } });
        Try("time it worked", () => { using (var c = new PerformanceCounter("Process", "% Processor Time", my, true)) { c.NextValue(); var t = Stopwatch.StartNew(); while (t.ElapsedMilliseconds < 1000) { } float v = c.NextValue(); return v > 50 && v < 250 ? "about one processor" : v.ToString(); } });
        Try("time of all together", () => { using (var c = new PerformanceCounter("Process", "% Processor Time", "_Total", true)) { c.NextValue(); Thread.Sleep(500); float v = c.NextValue(); return v > 50 * Environment.ProcessorCount ? "all processors" : v.ToString(); } });
        Console.WriteLine("how they count"); foreach (string n in new[] { "ID Process", "Creating Process ID", "Thread Count", "Handle Count", "Priority Base", "Working Set", "Private Bytes", "Virtual Bytes", "Elapsed Time", "% Processor Time", "% User Time", "% Privileged Time", "Page Faults/sec", "IO Read Bytes/sec" }) Try(n, () => Type(n));
        Console.WriteLine("what is not there"); Try("a program of nobody", () => Raw("ID Process", "nobody-has-this")); Try("a counter of nobody", () => Raw("Nothing Like It", my)); Try("no program", () => Raw("ID Process", "")); Try("in capitals", () => Raw("id process", my.ToUpperInvariant()) == me.Id);
        Console.WriteLine("the category"); var k = new PerformanceCounterCategory("Process"); Try("is there", () => PerformanceCounterCategory.Exists("Process")); Try("has the counter", () => PerformanceCounterCategory.CounterExists("Creating Process ID", "Process")); Try("has one of nobody", () => PerformanceCounterCategory.CounterExists("Nothing Like It", "Process")); Try("has this program", () => k.InstanceExists(my)); Try("has one of nobody", () => k.InstanceExists("nobody-has-this")); Try("its programs", () => { var n = k.GetInstanceNames(); return string.Join(", ", new[] { "_Total", "Idle", "System", my }.Where(x => n.Contains(x, StringComparer.OrdinalIgnoreCase)).Select(x => x == my ? "this one" : x)); }); Try("kind", () => k.CategoryType);
        Console.WriteLine("a second one"); using (var p = Process.Start(new ProcessStartInfo(me.MainModule.FileName, me.Id.ToString()) { UseShellExecute = false, RedirectStandardOutput = true })) { Console.Write(p.StandardOutput.ReadToEnd().Replace("\r", "").Replace("\n", Environment.NewLine)); p.WaitForExit(); }
        return 0;
    }
}
