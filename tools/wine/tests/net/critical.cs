// critical.cs: handles of the kind CriticalHandle in calls to Windows (nisse-wine-mono, N-927t). Answers of Windows: critical.windows
// SPDX-License-Identifier: GPL-2.0-or-later
// REF: -unsafe
using System;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

class Event : CriticalHandleZeroOrMinusOneIsInvalid
{
    public static int Made, Closed; [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
    Event() { Made++; }
    public Event(IntPtr h) { SetHandle(h); }
    public IntPtr Value { get { return handle; } set { SetHandle(value); } }
    protected override bool ReleaseHandle() { Closed++; return CloseHandle(handle); }
}
class NoWay : CriticalHandleMinusOneIsInvalid { public NoWay(int x) { } protected override bool ReleaseHandle() { return true; } }
abstract class Some : CriticalHandleMinusOneIsInvalid { }

static class Program
{
    const string K = "kernel32";
    [DllImport(K, CharSet = CharSet.Unicode, SetLastError = true)] static extern Event CreateEventW(IntPtr s, bool manual, bool set, string name);
    [DllImport(K, EntryPoint = "CreateEventW", CharSet = CharSet.Unicode)] static extern NoWay CreateNoWay(IntPtr s, bool manual, bool set, string name);
    [DllImport(K, EntryPoint = "CreateEventW", CharSet = CharSet.Unicode)] static extern Some CreateSome(IntPtr s, bool manual, bool set, string name);
    [DllImport(K)] static extern int WaitForSingleObject(Event h, int ms);
    [DllImport(K, SetLastError = true)] static extern bool SetEvent(Event h);
    [DllImport(K)] static extern IntPtr GetCurrentProcess();
    [DllImport(K, SetLastError = true)] static extern bool DuplicateHandle(IntPtr p, Event h, IntPtr q, out Event d, int access, bool inherit, int options);
    [DllImport(K, EntryPoint = "DuplicateHandle", SetLastError = true)] static extern bool DuplicateRef(IntPtr p, Event h, IntPtr q, ref Event d, int access, bool inherit, int options);
    [DllImport(K, EntryPoint = "DuplicateHandle", SetLastError = true)] static extern bool DuplicateNoWay(IntPtr p, Event h, IntPtr q, out NoWay d, int access, bool inherit, int options);
    [DllImport(K, EntryPoint = "lstrlenW")] static extern int Structure(ref Inside s);
    [StructLayout(LayoutKind.Sequential)] struct Inside { public Event E; }

    static void Try(string what, Func<object> f)
    {
        string said;
        try { said = Convert.ToString(f() ?? "null"); } catch (Exception e) { said = e.GetType().Name + " " + e.HResult.ToString("x8"); }
        Console.WriteLine("  " + what + ": " + said);
    }
    static void Main()
    {
        Event e = null, d = null, r = null; var me = GetCurrentProcess();
        Console.WriteLine("critical handles");
        Try("made", () => { e = CreateEventW(IntPtr.Zero, true, false, null); return !e.IsInvalid + " " + !e.IsClosed + " " + Event.Made; });
        Try("given", () => { int a = WaitForSingleObject(e, 0); bool s = SetEvent(e); return a + " " + s + " " + WaitForSingleObject(e, 0); });
        Try("out", () => { bool ok = DuplicateHandle(me, e, me, out d, 0, false, 2); return ok + " " + !d.IsInvalid + " " + (d.Value != e.Value) + " " + Event.Made + " " + WaitForSingleObject(d, 0); });
        Try("out of a call that fails", () => { Event x; var bad = new Event((IntPtr)0x7ffff0); bool ok = DuplicateHandle(me, bad, me, out x, 0, false, 2); bad.SetHandleAsInvalid(); return ok + " " + (x == null ? "nothing" : x.IsInvalid.ToString()); });
        Try("by reference", () => { r = new Event(IntPtr.Zero); var was = r; bool ok = DuplicateRef(me, e, me, ref r, 0, false, 2); return ok + " " + !r.IsInvalid + " the same object " + ReferenceEquals(was, r) + " " + WaitForSingleObject(r, 0); });
        Try("by reference and nothing", () => { Event n = null; return DuplicateRef(me, e, me, ref n, 0, false, 2); });
        Try("nothing", () => WaitForSingleObject(null, 0));
        Try("made without a way", () => CreateNoWay(IntPtr.Zero, true, false, null)); Try("made of no kind", () => CreateSome(IntPtr.Zero, true, false, null));
        Try("out without a way", () => { NoWay n; return DuplicateNoWay(me, e, me, out n, 0, false, 2); });
        Try("inside a structure", () => { var s = new Inside { E = e }; return Structure(ref s); });
        Try("size of it", () => Marshal.SizeOf(typeof(Inside)));
        Try("closed", () => { e.Close(); d.Dispose(); r.Dispose(); r.Dispose(); return e.IsClosed + " " + d.IsClosed + " " + Event.Closed; });
    }
}
