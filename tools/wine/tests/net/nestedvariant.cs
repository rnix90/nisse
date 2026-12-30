// nestedvariant.cs: a native program calls an object of .NET by IDispatch with an argument that is a reference to a reference (N-927p). Internet Explorer gives the data of a form
// like that to every listener of BeforeNavigate2, so the event Navigating of a WebBrowser did not come at all.
// nisse's own test; SPDX-License-Identifier: LGPL-2.1-or-later
using System; using System.Runtime.InteropServices;
public static class P
{
    static int failed;
    static void Check(string what, bool good) { Console.WriteLine((good ? "ok   " : "FAIL ") + what); if (!good) failed++; }
    [ComVisible(true), ClassInterface(ClassInterfaceType.AutoDispatch)] public class Target { public object Seen; public bool Called; public object New; [DispId(77)] public void Hear(ref object data) { Called = true; Seen = data; if (New != null) data = New; } [DispId(78)] public void Plain(object data) { Called = true; Seen = data; } }
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int InvokeFn(IntPtr self, int id, ref Guid riid, int lcid, short flags, ref DISPPARAMS dp, IntPtr result, IntPtr excep, IntPtr err);
    #pragma warning disable 649
    struct DISPPARAMS { public IntPtr args, named; public int count, namedCount; }
#pragma warning restore 649
    const short BYREF = 0x4000, VARIANT = 12, BSTR = 8, I4 = 3, EMPTY = 0;
    static readonly int size = IntPtr.Size == 8 ? 24 : 16;
    static IntPtr New() { var p = Marshal.AllocCoTaskMem(size); for (int i = 0; i < size; i++) Marshal.WriteByte(p, i, 0); return p; }
    static IntPtr To(IntPtr inner) { var p = New(); Marshal.WriteInt16(p, (short)(BYREF | VARIANT)); Marshal.WriteIntPtr(p, 8, inner); return p; }
    static int Invoke(object o, int id, IntPtr arg)
    {
        var d = Marshal.GetIDispatchForObject(o); var f = (InvokeFn)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(d), 6 * IntPtr.Size), typeof(InvokeFn));
        var dp = new DISPPARAMS { args = arg, count = 1 }; var none = Guid.Empty; int hr = f(d, id, ref none, 0, 1, ref dp, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero); Marshal.Release(d); return hr;
    }
    static string Show(object o) { return o == null ? "null" : o.GetType().Name + " " + (o is Array ? ((Array)o).Length.ToString() : o.ToString()); }
    static void Try(string what, object value, int id, int depth, object change, string want)
    {
        var t = new Target { New = change }; var inner = New(); if (value != null) Marshal.GetNativeVariantForObject(value, inner); var arg = inner; for (int i = 0; i < depth; i++) arg = To(arg);
        int hr = Invoke(t, id, arg); string got = hr.ToString("x8") + " " + (t.Called ? "called with " + Show(t.Seen) : "not called") + (change != null ? ", there is " + Show(Marshal.GetObjectForNativeVariant(inner)) : "");
        if (depth > 1) got += Marshal.ReadInt16(arg) == (short)(BYREF | VARIANT) && Marshal.ReadInt16(Marshal.ReadIntPtr(arg, 8)) == (short)(BYREF | VARIANT) ? "" : ", the references changed";
        Check(what + (got == want ? "" : ": " + got), got == want);
    }
    static void Main()
    {
        foreach (int id in new[] { 77, 78 }) { string m = id == 77 ? "by reference" : "by value";
            Try(m + ", nothing", null, id, 1, null, "00000000 called with null"); Try(m + ", a text", "text", id, 1, null, "00000000 called with String text");
            Try(m + ", nested, nothing", null, id, 2, null, "00000000 called with null"); Try(m + ", nested, a text", "text", id, 2, null, "00000000 called with String text"); Try(m + ", nested, bytes", new byte[] { 1, 2, 3 }, id, 2, null, "00000000 called with Byte[] 3"); Try(m + ", nested, a number", 5, id, 2, null, "00000000 called with Int32 5"); }
        Try("changed", 5, 77, 1, 6, "00000000 called with Int32 5, there is Int32 6"); Try("changed to a text", 5, 77, 1, "new", "00000000 called with Int32 5, there is String new"); Try("a text changed to a number", "old", 77, 1, 7, "00000000 called with String old, there is Int32 7"); Try("nothing changed to a number", null, 77, 1, 7, "00000000 called with null, there is Int32 7"); Try("nested, changed", 5, 77, 2, 6, "00000000 called with Int32 5, there is Int32 6"); Try("nested, changed to a text", 5, 77, 2, "new", "00000000 called with Int32 5, there is String new");
        Try("nested twice", 5, 77, 3, null, "80020008 not called");
        Console.WriteLine(failed == 0 ? "PASS" : "FAILED " + failed);
    }
}
