// lateiface.cs: interfaces of COM that a program describes and that can only be called late, by the numbers of their members ("dispinterfaces": the page of a web control as LabVIEW's sign-in has it, much of Office)
// (N-927p). Such an interface has no table of functions to call. csc lateiface.cs
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.Collections; using System.Reflection; using System.Runtime.CompilerServices; using System.Runtime.InteropServices;

public enum How { Binary = 0, Text = 1 }

// a dictionary of Windows' own, as if it could only be called late
[ComImport, Guid("42C642C1-97E1-11CF-978F-00A02463E06F"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)]
public interface ILate
{
    void _VtblGap1_2();
    [DispId(0)] object this[object Key] { [DispId(0)] get; [DispId(0)] set; }
    [DispId(1)] void Add(ref object Key, ref object Item);
    [DispId(2)] int Count { [DispId(2)] get; }
    [DispId(3)] bool Exists(ref object Key);
    [DispId(4)] object Items();
    [DispId(6)] object Keys();
    void _VtblGap2_5();
    [DispId(8)] void RemoveAll();
    [DispId(9)] How CompareMode { [DispId(9)] get; [DispId(9)] set; }
}
// the same with other types than the object's, without numbers, with numbers it does not have, and with an HRESULT as the answer
[ComImport, Guid("42C642C1-97E1-11CF-978F-00A02463E06F"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)]
public interface IOdd
{
    [DispId(1)] void Add(string Key, int Item);
    [DispId(1)] void AddRef(ref string Key, ref int Item);
    [DispId(0)] int GetNumber([In] string Key);
    int Count { get; }
    bool Exists(object Key);
    void NoSuchThing();
    [DispId(4711)] void NoSuchNumber();
    [DispId(1)] void Add();
    [DispId(3)] int ExistsNumber(string Key);
    [PreserveSig, DispId(1)] int AddQuietly(string Key, int Item);
    [PreserveSig, DispId(2)] int CountQuietly();
    [DispId(0)] void GetOut(string Key, [Out] out object Value);
}
[ComImport, Guid("42C642C1-97E1-11CF-978F-00A02463E06F"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface INumbers { [DispId(0)] int this[string Key] { [DispId(0)] get; [DispId(0)] set; } [DispId(2)] long Count { get; } }
[ComImport, Guid("42C642C1-97E1-11CF-978F-00A02463E06F"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface IShorts { [DispId(0)] short this[string Key] { [DispId(0)] get; } [DispId(2)] short Count { get; } }
[ComImport, Guid("42C642C1-97E1-11CF-978F-00A02463E06F"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface ITexts { [DispId(0)] string this[string Key] { [DispId(0)] get; } [DispId(2)] string Count { get; } }
[ComImport, Guid("42C642C1-97E1-11CF-978F-00A02463E06F"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface IDates { [DispId(0)] DateTime this[string Key] { [DispId(0)] get; } [DispId(2)] double Count { get; } }
[ComImport, Guid("42C642C1-97E1-11CF-978F-00A02463E06F"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface IYes { [DispId(0)] bool this[string Key] { [DispId(0)] get; } [DispId(2)] object Count { get; } }
[ComImport, Guid("3050F55F-98B5-11CF-BB82-00AA00BDCE0B"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)]
public interface IPage
{
    void _VtblGap1_2();
    [DispId(1004)] IElement body { [return: MarshalAs(UnmanagedType.Interface)] [DispId(1004)] get; }
    [DispId(1012)] string title { [param: In, MarshalAs(UnmanagedType.BStr)] [DispId(1012)] set; [return: MarshalAs(UnmanagedType.BStr)] [DispId(1012)] get; }
    [DispId(1018)] string readyState { [return: MarshalAs(UnmanagedType.BStr)] [DispId(1018)] get; }
    [DispId(1054)] void write([In, MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_VARIANT)] params object[] psarray);
    [DispId(1057)] void close();
    [DispId(1067)] IElement createElement([In, MarshalAs(UnmanagedType.BStr)] string eTag);
    [DispId(1088)] IElement getElementById([In, MarshalAs(UnmanagedType.BStr)] string v);
}
[ComImport, Guid("3050F1FF-98B5-11CF-BB82-00AA00BDCE0B"), InterfaceType(ComInterfaceType.InterfaceIsDual)]
public interface IElement
{
    void _VtblGap1_7();
    string tagName { [return: MarshalAs(UnmanagedType.BStr)] get; }
    IElement parentElement { [return: MarshalAs(UnmanagedType.Interface)] get; }
}
[ComImport, Guid("7E1D3A52-0B1C-4B52-9A51-0E6B7D0B1C09"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface INotThere { [DispId(1)] void Any(); }

static class P
{
    static string Show(object o) { return o == null ? "null" : o is Array ? o.GetType().Name + " " + string.Join(",", ((IEnumerable)o).Cast()) : Marshal.IsComObject(o) ? "an object of COM" : o.GetType().Name + " " + Convert.ToString(o, System.Globalization.CultureInfo.InvariantCulture); }
    static System.Collections.Generic.IEnumerable<string> Cast(this IEnumerable e) { foreach (object o in e) yield return Show(o); }
    static void Try(string what, Func<object> f) { string s; try { s = Show(f()); } catch (Exception e) { s = e.GetType().Name + " " + e.HResult.ToString("x") + (e.InnerException != null ? " with " + e.InnerException.GetType().Name : ""); } Console.WriteLine("  {0}: {1}", what, s); }
    static void Do(string what, Action a) { Try(what, () => { a(); return "done"; }); }

    [STAThread] static void Main()
    {
        Console.OutputEncoding = new System.Text.UTF8Encoding(false); object raw = Activator.CreateInstance(Type.GetTypeFromProgID("Scripting.Dictionary")); var d = (ILate)raw; object a = "a", b = "b", one = 1, x = "x", nul = null;
        Console.WriteLine("a dictionary"); Try("how it compares", () => d.CompareMode); Do("compare as text", () => d.CompareMode = How.Text); Try("now", () => d.CompareMode); Do("add", () => d.Add(ref a, ref one)); Do("add again", () => d.Add(ref a, ref one)); Try("how many", () => d.Count); Try("is there", () => d.Exists(ref a)); object A = "A"; Try("is there in capitals", () => d.Exists(ref A)); Try("another is not", () => d.Exists(ref b));
        Try("item", () => d[a]); Do("set it", () => d[a] = "z"); Try("item", () => d[a]); Do("set another", () => d[b] = null); Try("item that is nothing", () => d[b]); Try("keys", () => d.Keys()); Try("items", () => d.Items()); Try("the key is still", () => a); Do("compare otherwise with things in it", () => d.CompareMode = How.Binary); Do("a key that is nothing", () => d.Add(ref nul, ref x)); Try("how many", () => d.Count); Do("remove all", () => d.RemoveAll()); Try("how many", () => d.Count);
        var o = (IOdd)raw; Console.WriteLine("with other types"); Do("add", () => o.Add("n", 7)); string k = "r"; int v = 8; Do("add by reference", () => o.AddRef(ref k, ref v)); Try("after it", () => k + v); Try("a property called as a method", () => o.GetNumber("n"));
        foreach (object thing in new object[] { 7, "not a number", "12", null, 100000, true, 2.5, new DateTime(2026, 12, 31), DBNull.Value, raw })
        {
            object key = "t"; d[key] = thing; Console.WriteLine(" {0}", Show(thing)); Try("as a number", () => ((INumbers)raw)["t"]); Try("as a short number", () => ((IShorts)raw)["t"]); Try("as a text", () => ((ITexts)raw)["t"]); Try("as a date", () => ((IDates)raw)["t"]); Try("as yes or no", () => ((IYes)raw)["t"]);
        }
        Do("set a number", () => ((INumbers)raw)["u"] = 5); Try("it is", () => d["u"]); Try("the count, long", () => ((INumbers)raw).Count); Try("short", () => ((IShorts)raw).Count); Try("a text", () => ((ITexts)raw).Count); Try("with a point", () => ((IDates)raw).Count); Try("as it is", () => ((IYes)raw).Count);
        Console.WriteLine("without numbers"); Try("the count", () => o.Count); Try("is there", () => o.Exists("n")); Do("no such name", () => o.NoSuchThing()); Do("no such number", () => o.NoSuchNumber()); Do("too few arguments", () => o.Add()); Try("yes or no as a number", () => o.ExistsNumber("n"));
        Console.WriteLine("with an HRESULT"); Try("add", () => o.AddQuietly("q", 1)); Try("add again", () => o.AddQuietly("q", 1)); Try("the count", () => o.CountQuietly()); Try("in an argument", () => { object r; o.GetOut("n", out r); return r; });
        Console.WriteLine("an interface it does not have"); Do("ask", () => ((INotThere)raw).Any());
        Console.WriteLine("by reflection"); Try("the count", () => typeof(ILate).GetProperty("Count").GetValue(raw, null));

        var p = (IPage)Activator.CreateInstance(Type.GetTypeFromProgID("htmlfile")); Console.WriteLine("a page"); Do("write by name", () => p.GetType().InvokeMember("write", BindingFlags.InvokeMethod, null, p, new object[] { "<html><head><title>one</title></head><body><p id=q>", "text</p></body></html>" })); Do("close", () => p.close()); Try("title", () => p.title); Do("set it", () => p.title = "two"); Try("title", () => p.title); Try("body", () => p.body.tagName); Try("a paragraph", () => p.getElementById("q").tagName); Try("what it is in", () => p.getElementById("q").parentElement.tagName); Try("none", () => p.getElementById("nothing")); Try("a new one", () => p.createElement("b").tagName);
    }
}
