// SPDX-License-Identifier: GPL-2.0-or-later
// refobj.cs: does .NET hand back a Windows object asked for with "ref", "out" and [In, Out] ref? (nisse's own test)
using System;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;

public static class P
{
    [DllImport("ole32.dll", EntryPoint = "CreateBindCtx")] static extern int ByOut(uint r, out IBindCtx c);
    [DllImport("ole32.dll", EntryPoint = "CreateBindCtx")] static extern int ByRef(uint r, ref IBindCtx c);
    [DllImport("ole32.dll", EntryPoint = "CreateBindCtx")] static extern int ByInOut(uint r, [In, Out] ref IBindCtx c);
    [DllImport("ole32.dll", EntryPoint = "CreateBindCtx")] static extern int ByRefObject(uint r, [MarshalAs(UnmanagedType.IUnknown)] ref object c);
    // a function that ignores what it is given (64 bit only): the object stays, and so does its count of owners
    [DllImport("kernel32.dll", EntryPoint = "GetCurrentProcessId")] static extern uint Untouched(uint r, ref IBindCtx c);
    [DllImport("kernel32.dll", EntryPoint = "GetCurrentProcessId")] static extern uint UntouchedIn(uint r, [In] ref IBindCtx c);
    static int Owners(IntPtr p) { Marshal.AddRef(p); return Marshal.Release(p); }

    // the other direction: Windows calls into .NET
    [ComVisible(true), Guid("5b8a7a52-3f0f-4a53-9a83-6a0c3a4a8f11"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    public interface ITake { void Swap(ref IBindCtx c); void Keep(ref IBindCtx c); void Look([In] ref IBindCtx c); void Drop(ref IBindCtx c); void Give(out IBindCtx c); }
    [ComVisible(true), ClassInterface(ClassInterfaceType.None)]
    public class Take : ITake
    {
        public IBindCtx other, seen;
        public void Swap(ref IBindCtx c) { seen = c; c = other; }
        public void Keep(ref IBindCtx c) { seen = c; }
        public void Look([In] ref IBindCtx c) { seen = c; c = null; }
        public void Drop(ref IBindCtx c) { seen = c; c = null; }
        public void Give(out IBindCtx c) { c = other; }
    }
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Slot(IntPtr self, ref IntPtr c);
    static Slot At(IntPtr p, int n) { return (Slot)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), n * IntPtr.Size), typeof(Slot)); }

    static void IntoNet()
    {
        IBindCtx one, two; ByOut(0, out one); ByOut(0, out two);
        IntPtr p1 = Marshal.GetComInterfaceForObject(one, typeof(IBindCtx)), p2 = Marshal.GetComInterfaceForObject(two, typeof(IBindCtx));
        var t = new Take { other = two }; IntPtr p = Marshal.GetComInterfaceForObject(t, typeof(ITake));
        IntPtr c = p1; Marshal.AddRef(c); int n1 = Owners(p1), n2 = Owners(p2);
        int hr = At(p, 3)(p, ref c);
        Say("into .NET: ref arrives", hr == 0 && t.seen == one); Say("into .NET: ref goes back changed", c == p2);
        Say("into .NET: the old one is let go", Owners(p1) == n1 - 1); Say("into .NET: the new one is held", Owners(p2) == n2 + 1);
        if (c == p2) Marshal.Release(c);
        c = p1; Marshal.AddRef(c); n1 = Owners(p1);
        for (int i = 0; i < 100; i++) At(p, 4)(p, ref c);
        Say("into .NET: ref left alone", c == p1 && Owners(p1) == n1);
        for (int i = 0; i < 100; i++) At(p, 5)(p, ref c);
        Say("into .NET: [In] ref does not go back", c == p1 && Owners(p1) == n1 && t.seen == one);
        At(p, 6)(p, ref c); Say("into .NET: ref goes back empty", c == IntPtr.Zero && Owners(p1) == n1 - 1);
        c = (IntPtr)1; n2 = Owners(p2); At(p, 7)(p, ref c); Say("into .NET: out does not look at what was there", c == p2 && Owners(p2) == n2 + 1);
        c = IntPtr.Zero; At(p, 3)(p, ref c); Say("into .NET: ref arrives empty", t.seen == null && c == p2);
        GC.KeepAlive(t); GC.KeepAlive(one);
    }
    static int bad;
    static void Say(string what, bool ok) { Console.WriteLine((ok ? "ok   " : "FAIL ") + what); if (!ok) bad++; }
    static bool Works(IBindCtx c) { if (c == null) return false; IRunningObjectTable t; c.GetRunningObjectTable(out t); return t != null; }

    static int Main()
    {
        IBindCtx a = null, b = null, c = null; object d = null;
        Say("out", ByOut(0, out a) == 0 && Works(a));
        Say("ref", ByRef(0, ref b) == 0 && Works(b));
        Say("[In, Out] ref", ByInOut(0, ref c) == 0 && Works(c));
        Say("ref object", ByRefObject(0, ref d) == 0 && d is IBindCtx);
        IBindCtx was = b; int hr = ByRef(0, ref b);
        Say("ref replaces an object", hr == 0 && b != null && Works(b) && Works(was));
        for (int i = 0; i < 2000; i++) { IBindCtx x = null; ByRef(0, ref x); if (i % 500 == 0) { GC.Collect(); GC.WaitForPendingFinalizers(); } }
        Say("many times", Works(b));
        if (b == null) ByOut(0, out b); IntPtr pb = Marshal.GetComInterfaceForObject(b, typeof(IBindCtx)); int n = Owners(pb); was = b;
        for (int i = 0; i < 100; i++) Untouched(0, ref b);
        Say("ref left alone", b == was && Owners(pb) == n);
        for (int i = 0; i < 100; i++) UntouchedIn(0, ref b);
        Say("[In] ref", b == was && Owners(pb) == n);
        try { IntoNet(); } catch (Exception e) { Say("into .NET: " + e.GetType().Name + " " + e.Message, false); }
        Console.WriteLine(bad == 0 ? "PASS" : "FAILED " + bad);
        return bad;
    }
}
