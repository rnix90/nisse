// pagenumbers.cs: the members of a page by their published numbers, as a program calls them that has the description of the page with it, in the old and the new modes of pages (N-927p: LabVIEW's sign-in asks its page
// for "body" by number). csc -r:System.Windows.Forms.dll
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.IO; using System.Net; using System.Runtime.InteropServices; using System.Text; using System.Threading; using System.Windows.Forms;

[ComImport, Guid("00020400-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IRaw
{
    [PreserveSig] int GetTypeInfoCount(out int n); [PreserveSig] int GetTypeInfo(int i, int lcid, out IntPtr t);
    [PreserveSig] int GetIDsOfNames(ref Guid riid, [MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.LPWStr)] string[] names, int n, int lcid, [Out, MarshalAs(UnmanagedType.LPArray)] int[] ids);
    [PreserveSig] int Invoke(int id, ref Guid riid, int lcid, short flags, ref System.Runtime.InteropServices.ComTypes.DISPPARAMS p, IntPtr result, IntPtr info, IntPtr arg);
}

static class P
{
    static string Show(object o) { return o == null ? "null" : Marshal.IsComObject(o) ? "an object" : o.GetType().Name + " " + o; }
    // flags: 1 call, 2 get, 4 set
    static int Call(object on, int id, int flags, object[] args, out object back)
    {
        int size = IntPtr.Size == 8 ? 24 : 16; IntPtr v = Marshal.AllocCoTaskMem(size * (args.Length + 1)), put = Marshal.AllocCoTaskMem(4); for (int i = 0; i < size * (args.Length + 1); i++) Marshal.WriteByte(v, i, 0); Marshal.WriteInt32(put, -3);
        for (int i = 0; i < args.Length; i++) Marshal.GetNativeVariantForObject(args[args.Length - 1 - i], v + size * (i + 1)); Guid none = Guid.Empty; var p = new System.Runtime.InteropServices.ComTypes.DISPPARAMS { cArgs = args.Length, rgvarg = v + size, cNamedArgs = flags == 4 ? 1 : 0, rgdispidNamedArgs = flags == 4 ? put : IntPtr.Zero };
        int hr = ((IRaw)on).Invoke(id, ref none, 0x409, (short)flags, ref p, flags == 4 ? IntPtr.Zero : v, IntPtr.Zero, IntPtr.Zero); back = hr == 0 && flags != 4 ? Marshal.GetObjectForNativeVariant(v) : null; return hr;
    }
    static object Say(string what, object on, int id, int flags, params object[] args) { object back; int hr = Call(on, id, flags, args, out back); Console.WriteLine("  {0}: {1}", what, hr != 0 ? hr.ToString("x") : flags == 4 ? "done" : Show(back)); return back; }
    static void Same(string name, object on, int published) { var ids = new int[1]; Guid none = Guid.Empty; int hr = ((IRaw)on).GetIDsOfNames(ref none, new[] { name }, 1, 0x409, ids); Console.WriteLine("  the number of {0}: {1}", name, hr != 0 ? hr.ToString("x") : ids[0] == published ? "the published one" : "another"); }

    static string page; static int Serve()
    {
        var l = new HttpListener(); int port = 0; for (int p = 18431; port == 0; p++) { try { l = new HttpListener(); l.Prefixes.Add("http://127.0.0.1:" + p + "/"); l.Start(); port = p; } catch (HttpListenerException) { } }
        new Thread(() => { while (true) { var c = l.GetContext(); var b = Encoding.UTF8.GetBytes(page); c.Response.ContentType = "text/html; charset=utf-8"; c.Response.AddHeader("Cache-Control", "no-store"); c.Response.OutputStream.Write(b, 0, b.Length); c.Response.Close(); } }) { IsBackground = true }.Start(); return port;
    }

    [STAThread] static void Main()
    {
        Console.OutputEncoding = new UTF8Encoding(false); int port = Serve();
        foreach (string mode in new[] { "IE=7", "IE=8", "IE=9", "IE=10", "IE=11" }) using (var f = new Form { ShowInTaskbar = false }) using (var w = new WebBrowser { ScriptErrorsSuppressed = true, Parent = f })
        {
            page = "<!DOCTYPE html><html><head><meta http-equiv='X-UA-Compatible' content='" + mode + "'><title>one</title></head><body><p id='q' class='c' style='overflow:hidden'>text</p><script>document.mine=5;document.getElementById('q').mine='m';</script></body></html>";
            var made = w.Handle; bool done = false; w.DocumentCompleted += (s, e) => done = true; w.Navigate("http://127.0.0.1:" + port + "/" + mode.Substring(3)); for (int t = Environment.TickCount; !done && Environment.TickCount - t < 20000;) { Application.DoEvents(); Thread.Sleep(5); }
            Console.WriteLine("{0}: {1}", mode, done ? "there" : "not there"); object d = w.Document.DomDocument; 
            object b = Say("body", d, 1004, 2); Say("title", d, 1012, 2); Say("set title", d, 1012, 4, "two"); Say("title", d, 1012, 2); Say("state", d, 1018, 2); object win = Say("window", d, 1034, 2); object all = Say("documentElement", d, 1075, 2); object q = Say("getElementById", d, 1088, 1, "q"); object n = Say("createElement", d, 1067, 1, "b"); Say("a number of nothing", d, 1999, 2); Say("a method as a property", d, 1088, 2); Say("a property as either", d, 1012, 3);
            Same("body", d, 1004); Same("title", d, 1012); Same("mine", d, 0); { var ids = new int[1]; Guid none = Guid.Empty; ((IRaw)d).GetIDsOfNames(ref none, new[] { "mine" }, 1, 0x409, ids); Say("mine by its number", d, ids[0], 2); ((IRaw)d).GetIDsOfNames(ref none, new[] { "body" }, 1, 0x409, ids); Say("body by the number it says", d, ids[0], 2); }
            if (q != null) { Say("tagName", q, -2147417108 + 0, 2); Say("className", q, -2147417111, 2); Say("id", q, -2147417110, 2); Say("parentElement", q, -2147418104, 2); Say("innerText", q, -2147417085, 2); Say("set innerText", q, -2147417085, 4, "new"); Say("innerText", q, -2147417085, 2); { object h; Call(q, -2147417055, 2, new object[0], out h); Console.WriteLine("  scrollHeight: {0}", h is int && (int)h > 9 && (int)h < 40 ? "of one line" : Show(h)); } object st = Say("style", q, -2147418038, 2); if (st != null) { Say("overflow", st, -2147413102, 2); Say("set overflow", st, -2147413102, 4, "scroll"); Say("overflow", st, -2147413102, 2); } Say("getAttribute", q, -2147417610, 1, "id", 0); Same("tagName", q, -2147417108); }
            if (win != null) { Say("document of the window", win, 1151, 2); Same("document", win, 1151); }
        }
    }
}
