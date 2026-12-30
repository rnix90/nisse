// givenback.cs: a native program calls a method of an interface that gives an object back, in every way .NET can write that down (N-927p). The dialogs for data of Power BI Desktop
// give their page the object to talk to the program with, like that.
// nisse's own test; SPDX-License-Identifier: LGPL-2.1-or-later
using System; using System.Runtime.InteropServices;
public static class P
{
    static int failed;
    static void Check(string what, bool good) { Console.WriteLine((good ? "ok   " : "FAIL ") + what); if (!good) failed++; }
    [ComVisible(true), ClassInterface(ClassInterfaceType.AutoDispatch)] public class Thing { public int Answer() { return 42; } }
    [ComVisible(true), Guid("7f1e6a51-0d0b-4a5e-9b0c-3a1c2f6f0a01"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface IPlain { [DispId(5)] int Five(); }
    [ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Plain : IPlain { public int Five() { return 5; } }

    [ComVisible(true), Guid("7f1e6a51-0d0b-4a5e-9b0c-3a1c2f6f0a02"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    public interface IGive
    {
        void OutDispatch([MarshalAs(UnmanagedType.IDispatch)] out object o); void RefDispatch([MarshalAs(UnmanagedType.IDispatch)] ref object o); void OutUnknown([MarshalAs(UnmanagedType.IUnknown)] out object o); void RefUnknown([MarshalAs(UnmanagedType.IUnknown)] ref object o);
        void OutInterface([MarshalAs(UnmanagedType.Interface)] out object o); void RefInterface([MarshalAs(UnmanagedType.Interface)] ref object o); [return: MarshalAs(UnmanagedType.IDispatch)] object Return(); [return: MarshalAs(UnmanagedType.Interface)] object ReturnInterface();
        [PreserveSig] int KeepDispatch([Out, MarshalAs(UnmanagedType.IDispatch)] out object o); [PreserveSig] int InOutDispatch([In, Out, MarshalAs(UnmanagedType.IDispatch)] ref object o); void OutTyped(out IPlain o); void OutTypedMarked([MarshalAs(UnmanagedType.Interface)] out IPlain o);
        void OutArray([Out, MarshalAs(UnmanagedType.LPArray)] object[] o); void OutArrayDispatch([Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IDispatch, SizeConst = 1)] object[] o); void OutArrayTyped([Out, MarshalAs(UnmanagedType.LPArray, SizeConst = 1)] IPlain[] o); [PreserveSig] int OutArrayUnknown([Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IUnknown, SizeConst = 1)] object[] o);
    }
    [ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Giver : IGive
    {
        public object give; public object was = "not told";
        public void OutDispatch(out object o) { o = give; } public void RefDispatch(ref object o) { was = o; o = give; } public void OutUnknown(out object o) { o = give; } public void RefUnknown(ref object o) { was = o; o = give; }
        public void OutInterface(out object o) { o = give; } public void RefInterface(ref object o) { was = o; o = give; } public object Return() { return give; } public object ReturnInterface() { return give; }
        public int KeepDispatch(out object o) { o = give; return 1; } public int InOutDispatch(ref object o) { was = o; o = give; return 1; } public void OutTyped(out IPlain o) { o = give as IPlain; } public void OutTypedMarked(out IPlain o) { o = give as IPlain; }
        public void OutArray(object[] o) { o[0] = give; } public void OutArrayDispatch(object[] o) { o[0] = give; } public void OutArrayTyped(IPlain[] o) { o[0] = (IPlain)give; } public int OutArrayUnknown(object[] o) { o[0] = give; return 1; }
    }
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Fn(IntPtr self, IntPtr place);
    static readonly Guid dispatch = new Guid("00020400-0000-0000-c000-000000000046");
    static string Call(int slot, object give, object before)
    {
        var g = new Giver { give = give }; IntPtr p = Marshal.GetComInterfaceForObject(g, typeof(IGive)), place = Marshal.AllocCoTaskMem(16); Marshal.WriteIntPtr(place, before == null ? IntPtr.Zero : Marshal.GetIDispatchForObject(before));
        var f = (Fn)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), (3 + slot) * IntPtr.Size), typeof(Fn)); int hr = f(p, place); IntPtr got = Marshal.ReadIntPtr(place);
        string s = hr.ToString("x8") + " "; if (got == IntPtr.Zero) s += "nothing"; else { object o = Marshal.GetObjectForIUnknown(got); IntPtr d = IntPtr.Zero; Guid iid = dispatch; Marshal.QueryInterface(got, ref iid, out d); s += (ReferenceEquals(o, give) ? "the object" : o.GetType().Name); }
        if ((string)(g.was as string) != "not told") s += ", there was " + (g.was == null ? "nothing" : ReferenceEquals(g.was, before) ? "the one before" : g.was.GetType().Name); return s;
    }
    static void Main()
    {
        string[] names = { "out, IDispatch", "ref, IDispatch", "out, IUnknown", "ref, IUnknown", "out, Interface", "ref, Interface", "returned, IDispatch", "returned, Interface", "out, IDispatch, PreserveSig", "in and out, IDispatch, PreserveSig", "out, typed", "out, typed, Interface" };
        string[] want = { "00000000 the object", "00000000 the object, there was nothing", "00000000 the object", "00000000 the object, there was nothing", "00000000 the object", "00000000 the object, there was nothing", "00000000 the object", "00000000 the object", "00000001 the object", "00000001 the object, there was nothing", "00000000 the object", "00000000 the object" };
        for (int i = 0; i < names.Length; i++) { string s = Call(i, i < 10 ? (object)new Thing() : new Plain(), null); Check(names[i] + (s == want[i] ? "" : ": " + s), s == want[i]); }
        foreach (int i in new[] { 0, 4, 8, 10 }) { string s = Call(i, null, null); Check(names[i] + ", nothing" + (s.EndsWith("nothing") ? "" : ": " + s), s.EndsWith("nothing")); }
        foreach (int i in new[] { 1, 3, 5, 9 }) { string s = Call(i, new Thing(), new Thing()); Check(names[i] + ", with one before" + (s.EndsWith("the one before") ? "" : ": " + s), s.EndsWith("the one before") && s.Contains("the object")); }
        Console.WriteLine(failed == 0 ? "PASS" : "FAILED " + failed);
    }
}
