// comevents.cs: events of objects of COM as programs hear them that carry their descriptions with them ("Embed Interop Types", Visual Studio's own choice), and objects that choose themselves which interfaces they
// answer to (ICustomQueryInterface), on which that rests (N-927p: the sign-in of LabVIEW listens to its page this way). csc -r:System.Windows.Forms.dll
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.Collections.Generic; using System.Reflection; using System.Runtime.InteropServices; using System.Windows.Forms;

[ComVisible(true), Guid("7E1D3A52-0B1C-4B52-9A51-0E6B7D0B1C01"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IOne { [PreserveSig] int One(); }
[ComVisible(true), Guid("7E1D3A52-0B1C-4B52-9A51-0E6B7D0B1C02"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface ITwo { [PreserveSig] int Two(); }

[ComVisible(true), ClassInterface(ClassInterfaceType.AutoDispatch)]
public class Chooser : IOne, ITwo, ICustomQueryInterface
{
    public static readonly Guid Other = new Guid("7E1D3A52-0B1C-4B52-9A51-0E6B7D0B1C03"); public CustomQueryInterfaceResult Two2; public bool Throw; public List<string> Asked = new List<string>();
    public int One() { return 1; } public int Two() { return 2; }
    public CustomQueryInterfaceResult GetInterface(ref Guid iid, out IntPtr ppv)
    {
        ppv = IntPtr.Zero; Asked.Add(P.Name(iid)); if (Throw) throw new InvalidOperationException();
        if (iid == Other) { ppv = Marshal.GetComInterfaceForObject(this, typeof(IOne), CustomQueryInterfaceMode.Ignore); return CustomQueryInterfaceResult.Handled; }
        return iid == typeof(ITwo).GUID ? Two2 : CustomQueryInterfaceResult.NotHandled;
    }
}

// as the compiler puts them into a program
[ComImport, Guid("34A715A0-6587-11D0-924A-0020AFC7AC4D"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)]
public interface DWebBrowserEvents2
{
    [PreserveSig, DispId(250)] void BeforeNavigate2([MarshalAs(UnmanagedType.IDispatch)] object pDisp, ref object URL, ref object Flags, ref object TargetFrameName, ref object PostData, ref object Headers, ref bool Cancel);
    [PreserveSig, DispId(252)] void NavigateComplete2([MarshalAs(UnmanagedType.IDispatch)] object pDisp, ref object URL);
    [PreserveSig, DispId(254)] void OnVisible(bool Visible);
    [PreserveSig, DispId(255)] void OnToolBar(bool ToolBar);
    [PreserveSig, DispId(256)] void OnMenuBar(bool MenuBar);
}
public delegate void BeforeNavigate2Handler(object pDisp, ref object URL, ref object Flags, ref object TargetFrameName, ref object PostData, ref object Headers, ref bool Cancel);
public delegate void NavigateComplete2Handler(object pDisp, ref object URL);
public delegate void OnVisibleHandler(bool v); public delegate void OnToolBarHandler(bool v); public delegate void OnMenuBarHandler(bool v);
[ComEventInterface(typeof(DWebBrowserEvents2), typeof(DWebBrowserEvents2))]
public interface DWebBrowserEvents2_Event { event BeforeNavigate2Handler BeforeNavigate2; event NavigateComplete2Handler NavigateComplete2; event OnVisibleHandler OnVisible; event OnToolBarHandler OnToolBar; event OnMenuBarHandler OnMenuBar; }
[ComImport, Guid("7E1D3A52-0B1C-4B52-9A51-0E6B7D0B1C05"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface NoSuchEvents { [DispId(1)] void Any(); }
[ComEventInterface(typeof(NoSuchEvents), typeof(NoSuchEvents))] public interface NoSuchEvents_Event { event OnVisibleHandler Any; }
// as the full libraries of Office have it: a class of theirs brings the events
[ComEventInterface(typeof(DWebBrowserEvents2), typeof(Provider))] public interface Provided_Event { event OnVisibleHandler OnVisible; event OnToolBarHandler OnToolBar; }
public sealed class Provider : Provided_Event, IDisposable
{
    public static int Made; readonly object on; public Provider(object container) { Made++; on = container; Console.WriteLine("  a provider for {0}", container == null ? "null" : container is System.Runtime.InteropServices.ComTypes.IConnectionPointContainer ? "something with connection points" : "another thing"); }
    public event OnVisibleHandler OnVisible { add { ComEventsHelper.Combine(on, typeof(DWebBrowserEvents2).GUID, 254, value); } remove { ComEventsHelper.Remove(on, typeof(DWebBrowserEvents2).GUID, 254, value); } }
    public event OnToolBarHandler OnToolBar { add { throw new ApplicationException("no tool bar"); } remove { } } public void Dispose() { }
}
public interface Unmarked_Event { event OnVisibleHandler OnVisible; }
class Managed : DWebBrowserEvents2_Event
{
#pragma warning disable 67
    public event BeforeNavigate2Handler BeforeNavigate2; public event NavigateComplete2Handler NavigateComplete2; public event OnVisibleHandler OnVisible; public event OnToolBarHandler OnToolBar; public event OnMenuBarHandler OnMenuBar;
#pragma warning restore 67
    public void Fire() { if (OnVisible != null) OnVisible(true); else Console.WriteLine("  nobody listens"); }
}

static class P
{
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Slot(IntPtr self);
    static readonly Guid unk = new Guid("00000000-0000-0000-C000-000000000046"), disp = new Guid("00020400-0000-0000-C000-000000000046");
    public static string Name(Guid g) { return g == unk ? "IUnknown" : g == disp ? "IDispatch" : g == typeof(IOne).GUID ? "IOne" : g == typeof(ITwo).GUID ? "ITwo" : g == Chooser.Other ? "another" : "something else"; }
    static string Try(Func<string> f) { try { return f(); } catch (Exception e) { return e.GetType().Name + (e.InnerException != null ? " with " + e.InnerException.GetType().Name : ""); } }
    static string Ask(Chooser c, IntPtr p, Guid g)
    {
        IntPtr r; c.Asked.Clear(); int hr = Marshal.QueryInterface(p, ref g, out r); string s = hr.ToString("x"); if (r != IntPtr.Zero) { if (g != unk && g != disp) s += ", method 3 says " + ((Slot)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(r), 3 * IntPtr.Size), typeof(Slot)))(r); Marshal.Release(r); }
        return s + ", it was asked for: " + (c.Asked.Count == 0 ? "nothing" : string.Join(" ", c.Asked));
    }
    static void Set(object b, string name, object v) { b.GetType().InvokeMember(name, BindingFlags.SetProperty, null, b, new[] { v }); }
    static void Pump(int ms, Func<bool> done) { int t = Environment.TickCount; while (Environment.TickCount - t < ms && !done()) { Application.DoEvents(); System.Threading.Thread.Sleep(5); } }

    [STAThread] static void Main()
    {
        Console.OutputEncoding = new System.Text.UTF8Encoding(false);
        foreach (var how in new[] { CustomQueryInterfaceResult.NotHandled, CustomQueryInterfaceResult.Failed, CustomQueryInterfaceResult.Handled })
        {
            var c = new Chooser { Two2 = how }; IntPtr p = Marshal.GetIUnknownForObject(c); Console.WriteLine("an object that says \"{0}\" for ITwo; it was asked for {1} at first", how, c.Asked.Count == 0 ? "nothing" : string.Join(" ", c.Asked));
            foreach (var g in new[] { unk, disp, typeof(IOne).GUID, typeof(ITwo).GUID, Chooser.Other, new Guid("7E1D3A52-0B1C-4B52-9A51-0E6B7D0B1C04") }) Console.WriteLine("  {0}: {1}", Name(g), Try(() => Ask(c, p, g)));
            foreach (var m in new[] { CustomQueryInterfaceMode.Allow, CustomQueryInterfaceMode.Ignore }) { c.Asked.Clear(); Console.WriteLine("  ITwo from .NET, {0}: {1}, it was asked for: {2}", m, Try(() => { IntPtr i = Marshal.GetComInterfaceForObject(c, typeof(ITwo), m); bool z = i == IntPtr.Zero; if (!z) Marshal.Release(i); return z ? "null" : "set"; }), c.Asked.Count == 0 ? "nothing" : string.Join(" ", c.Asked)); }
            c.Asked.Clear(); Console.WriteLine("  ITwo from .NET, no mode: {0}, it was asked for: {1}", Try(() => { IntPtr i = Marshal.GetComInterfaceForObject(c, typeof(ITwo)); bool z = i == IntPtr.Zero; if (!z) Marshal.Release(i); return z ? "null" : "set"; }), c.Asked.Count == 0 ? "nothing" : string.Join(" ", c.Asked));
            Marshal.Release(p);
        }
        { var c = new Chooser { Throw = true }; IntPtr p = Marshal.GetIUnknownForObject(c); Console.WriteLine("an object that throws, IOne: {0}, another: {1}, from .NET: {2}", Try(() => Ask(c, p, typeof(IOne).GUID)), Try(() => Ask(c, p, Chooser.Other)), Try(() => Marshal.GetComInterfaceForObject(c, typeof(IOne)) == IntPtr.Zero ? "null" : "set")); }

        var said = new List<string>(); object b = Activator.CreateInstance(Type.GetTypeFromProgID("Shell.Explorer.2")); // this one has no window and shows nothing
        Func<string, EventInfo> E = n => new ComAwareEventInfo(typeof(DWebBrowserEvents2_Event), n);
        Console.WriteLine("an event: {0}, of {1}, {2}, {3}", E("OnVisible").Name, E("OnVisible").DeclaringType.Name, E("OnVisible").EventHandlerType.Name, E("OnVisible").GetAddMethod() != null); Console.WriteLine("one that is not there: {0}", Try(() => E("Nothing").Name)); Console.WriteLine("without a type: {0}", Try(() => new ComAwareEventInfo(null, "OnVisible").Name));
        OnVisibleHandler v1 = v => said.Add("first " + v), v2 = v => said.Add("second " + v); OnToolBarHandler tb = v => said.Add("tool bar " + v); Func<string> heard = () => { string s = said.Count == 0 ? "nothing" : string.Join(", ", said); said.Clear(); return s; };
        Set(b, "Visible", true); Console.WriteLine("nobody listens: {0}", heard());
        Console.WriteLine("listen: {0}", Try(() => { E("OnVisible").AddEventHandler(b, v1); return "done"; })); Set(b, "Visible", false); Set(b, "ToolBar", 0); Console.WriteLine("one listener: {0}", heard());
        Console.WriteLine("listen more: {0}", Try(() => { E("OnVisible").AddEventHandler(b, v2); E("OnToolBar").AddEventHandler(b, tb); return "done"; })); Set(b, "Visible", true); Set(b, "ToolBar", 1); Console.WriteLine("three listeners: {0}", heard());
        Console.WriteLine("one goes: {0}", Try(() => { E("OnVisible").RemoveEventHandler(b, v1); return "done"; })); Set(b, "Visible", false); Set(b, "ToolBar", 0); Console.WriteLine("two listeners: {0}", heard());
        Console.WriteLine("all go: {0}", Try(() => { E("OnVisible").RemoveEventHandler(b, v2); E("OnToolBar").RemoveEventHandler(b, tb); E("OnVisible").RemoveEventHandler(b, v2); return "done"; })); Set(b, "Visible", true); Set(b, "ToolBar", 1); Console.WriteLine("nobody: {0}", heard());
        Console.WriteLine("is it one with these events: {0}, with others: {1}, not marked as events: {2}", b is DWebBrowserEvents2_Event, b is NoSuchEvents_Event, b is Unmarked_Event); object dict = Activator.CreateInstance(Type.GetTypeFromProgID("Scripting.Dictionary")); Console.WriteLine("an object without events: {0}", dict is DWebBrowserEvents2_Event); Console.WriteLine("made into it: {0}, into others: {1}", Try(() => { var e = (DWebBrowserEvents2_Event)b; return "done"; }), Try(() => { var e = (NoSuchEvents_Event)b; return "done"; }));
        Console.WriteLine("may be assigned: {0}, instance: {1}", typeof(DWebBrowserEvents2_Event).IsAssignableFrom(b.GetType()), typeof(DWebBrowserEvents2_Event).IsInstanceOfType(b));
        Console.WriteLine("listen directly: {0}", Try(() => { ((DWebBrowserEvents2_Event)b).OnVisible += v1; return "done"; })); Set(b, "Visible", false); Console.WriteLine("heard: {0}", heard()); Console.WriteLine("no longer: {0}", Try(() => { ((DWebBrowserEvents2_Event)b).OnVisible -= v1; return "done"; })); Set(b, "Visible", true); Console.WriteLine("heard: {0}", heard());
        Console.WriteLine("listen through a provider: {0}", Try(() => { ((Provided_Event)b).OnVisible += v1; ((Provided_Event)b).OnVisible += v2; return "done"; })); Set(b, "Visible", false); Console.WriteLine("heard: {0}, providers: {1}", heard(), Provider.Made); Console.WriteLine("what it throws: {0}", Try(() => { ((Provided_Event)b).OnToolBar += tb; return "done"; }));
        Console.WriteLine("no longer: {0}", Try(() => { ((Provided_Event)b).OnVisible -= v1; ((Provided_Event)b).OnVisible -= v2; return "done"; })); Set(b, "Visible", true); Console.WriteLine("heard: {0}, providers: {1}", heard(), Provider.Made);
        Guid iid = typeof(DWebBrowserEvents2).GUID; Console.WriteLine("by number: {0}", Try(() => { ComEventsHelper.Combine(b, iid, 254, v1); return "done"; })); Set(b, "Visible", false); Console.WriteLine("heard: {0}", heard());
        Console.WriteLine("taken away by number: {0}, once more: {1}", Try(() => ReferenceEquals(ComEventsHelper.Remove(b, iid, 254, v1), v1) ? "the same" : "another"), Try(() => ComEventsHelper.Remove(b, iid, 254, v1) == null ? "null" : "set")); Set(b, "Visible", true); Console.WriteLine("heard: {0}", heard());
        Console.WriteLine("events it does not have: {0}", Try(() => { ComEventsHelper.Combine(b, new Guid("7E1D3A52-0B1C-4B52-9A51-0E6B7D0B1C04"), 1, v1); return "done"; })); Console.WriteLine("of an object of .NET: {0}", Try(() => { ComEventsHelper.Combine(new object(), iid, 254, v1); return "done"; }));

        // a page, in a window that is never shown
        Marshal.ReleaseComObject(b); var f = new Form(); var w = new WebBrowser { Dock = DockStyle.Fill }; f.Controls.Add(w); IntPtr h1 = f.Handle, h2 = w.Handle; w.Navigate("about:blank"); Pump(8000, () => w.ReadyState == WebBrowserReadyState.Complete); b = w.ActiveXInstance;
        bool stop = false; BeforeNavigate2Handler before = delegate (object d, ref object url, ref object flags, ref object frame, ref object post, ref object head, ref bool cancel) { said.Add("before " + url + ", " + (d == null ? "null" : Marshal.IsComObject(d) ? "an object of COM" : "another") + ", flags " + (flags == null ? "null" : flags.GetType().Name) + ", cancel " + cancel); cancel = stop; }; bool complete = false; NavigateComplete2Handler after = delegate (object d, ref object url) { said.Add("complete " + url); complete = true; };
        Console.WriteLine("listen to pages: {0}", Try(() => { E("BeforeNavigate2").AddEventHandler(b, before); E("NavigateComplete2").AddEventHandler(b, after); return "done"; }));
        object none = Missing.Value; foreach (bool s in new[] { false, true }) { stop = s; complete = false; Console.WriteLine("go: {0}", Try(() => { b.GetType().InvokeMember("Navigate", BindingFlags.InvokeMethod, null, b, new object[] { s ? "about:blank" : "about:blank?2" }); return "done"; })); Pump(s ? 1500 : 8000, () => complete); Console.WriteLine("  {0}: {1}", s ? "stopped by the listener" : "let go", heard()); }
        E("BeforeNavigate2").RemoveEventHandler(b, before); E("NavigateComplete2").RemoveEventHandler(b, after);

        var m2 = new Managed(); Console.WriteLine("an object of .NET with the same events: {0}", Try(() => { E("OnVisible").AddEventHandler(m2, v1); return "done"; })); m2.Fire(); Console.WriteLine("  heard: {0}", heard()); Console.WriteLine("  taken away: {0}", Try(() => { E("OnVisible").RemoveEventHandler(m2, v1); return "done"; })); m2.Fire();
        w.Dispose(); f.Dispose();
    }
}
