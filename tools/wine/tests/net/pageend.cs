// pageend.cs: a program that still has a page, or parts of it, when its web control is closed, and lets go of them later or never (N-927p). csc -r:System.Windows.Forms.dll
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.Runtime.InteropServices; using System.Threading; using System.Windows.Forms;
static class P
{
    static object kept; static void Pump(Func<bool> until) { for (int t = Environment.TickCount; !until() && Environment.TickCount - t < 15000;) { Application.DoEvents(); Thread.Sleep(5); } }
    [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)] static IntPtr Make() { return More(20); }
    static IntPtr More(int deep) { if (deep > 0) return More(deep - 1); object o = Activator.CreateInstance(Type.GetTypeFromProgID("Scripting.Dictionary")); return Marshal.GetIUnknownForObject(o); }
    [STAThread] static void Main(string[] a)
    {
        string how = a.Length > 0 ? a[0] : "all"; Console.WriteLine("begin");
        foreach (string way in new[] { "page", "element", "both", "never" })
        {
            if (how != "all" && how != way) continue; var f = new Form { ShowInTaskbar = false }; var w = new WebBrowser { Parent = f, ScriptErrorsSuppressed = true }; var h = w.Handle; w.DocumentText = "<!DOCTYPE html><html><head><title>one</title></head><body><p id=q>text</p></body></html>"; Pump(() => w.ReadyState == WebBrowserReadyState.Complete && w.Document.GetElementById("q") != null);
            object d = w.Document.DomDocument, q = w.Document.GetElementById("q").DomElement; w.Dispose(); f.Dispose(); Application.DoEvents();
            if (way == "page" || way == "both") Marshal.FinalReleaseComObject(d); if (way == "element" || way == "both") Marshal.FinalReleaseComObject(q); if (way == "never") kept = d; Application.DoEvents(); GC.Collect(); GC.WaitForPendingFinalizers(); Application.DoEvents(); Console.WriteLine("{0}: went on", way);
        }
        // an object of COM is gone when a program has collected its garbage, which programs for Office do before they end; also one of a thread that has ended does no harm
        IntPtr p = Make(); GC.Collect(); GC.WaitForPendingFinalizers(); GC.Collect(); GC.WaitForPendingFinalizers(); Console.WriteLine("references left: {0}", Marshal.Release(p));
        IntPtr p2 = IntPtr.Zero; var t = new Thread(() => { p2 = Make(); GC.Collect(); GC.WaitForPendingFinalizers(); GC.Collect(); GC.WaitForPendingFinalizers(); Console.WriteLine("in a thread: {0}", Marshal.Release(p2)); Make(); }); t.SetApartmentState(ApartmentState.STA); t.Start(); t.Join(); GC.Collect(); GC.WaitForPendingFinalizers(); Console.WriteLine("end");
    }
}
