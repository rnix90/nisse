// sameid.cs: an object of .NET that has the same interface of COM more than once, written down by several people (N-927p). The web page control of .NET has one, a program that derives from it
// often adds its own. Which of them a native program gets decides whose methods are called: Power BI Desktop answers with nothing in its own and counts on the one of .NET.
// nisse's own test; SPDX-License-Identifier: LGPL-2.1-or-later
using System; using System.Runtime.InteropServices;
public static class P
{
    static int failed;
    static void Is(string what, string got, string want) { Console.WriteLine((got == want ? "ok   " : "FAIL ") + what + (got == want ? "" : ": " + got)); if (got != want) failed++; }
    const string ID = "7f1e6a51-0d0b-4a5e-9b0c-3a1c2f6f0a21", ID2 = "7f1e6a51-0d0b-4a5e-9b0c-3a1c2f6f0a22";
    [ComImport, Guid(ID), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IFirst { [PreserveSig] int Who(); }
    [ComImport, Guid(ID), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface ISecond { [PreserveSig] int Who(); }
    [ComImport, Guid(ID), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IThird { [PreserveSig] int Who(); }
    [ComImport, Guid(ID2), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IMore : ISecond { [PreserveSig] new int Who(); [PreserveSig] int More(); }
    [ComVisible(true)] public class Base : IFirst { int IFirst.Who() { return 1; } }
    [ComVisible(true)] public class Derived : Base, ISecond { int ISecond.Who() { return 2; } }
    [ComVisible(true)] public class DerivedTwice : Derived, IThird { int IThird.Who() { return 3; } }
    [ComVisible(true)] public class Both : IFirst, ISecond { int IFirst.Who() { return 1; } int ISecond.Who() { return 2; } }
    [ComVisible(true)] public class BothTurned : ISecond, IFirst { int IFirst.Who() { return 1; } int ISecond.Who() { return 2; } }
    [ComVisible(true)] public class Again : Base, IFirst { int IFirst.Who() { return 4; } }
    [ComVisible(true)] public class AgainAndSecond : Base, ISecond, IFirst { int IFirst.Who() { return 4; } int ISecond.Who() { return 2; } }
    [ComVisible(true)] public class With2 : Base, IMore { int ISecond.Who() { return 2; } int IMore.Who() { return 5; } int IMore.More() { return 6; } }
    public class Empty { } [ComVisible(true)] public class OnlyDerived : Empty, ISecond { int ISecond.Who() { return 2; } }
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Fn(IntPtr self);
    static int Slot(IntPtr p, int slot) { return ((Fn)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), slot * IntPtr.Size), typeof(Fn)))(p); }
    static string Ask(object o, string id, Type first)
    {
        IntPtr u = first == null ? Marshal.GetIUnknownForObject(o) : Marshal.GetComInterfaceForObject(o, first), p; Guid g = new Guid(id); string s = first == null ? "" : Slot(u, 3) + " then ";
        int hr = Marshal.QueryInterface(u, ref g, out p); if (hr != 0) return s + hr.ToString("x8"); s += Slot(p, 3); if (id == ID2) s += " more " + Slot(p, 4); return s;
    }
    static void Main()
    {
        Is("the base has it", Ask(new Base(), ID, null), "1"); Is("a derived class has another one", Ask(new Derived(), ID, null), "1"); Is("and one derived from that a third", Ask(new DerivedTwice(), ID, null), "1");
        Is("one class has both", Ask(new Both(), ID, null), "1"); Is("in the other order", Ask(new BothTurned(), ID, null), "2"); Is("the derived class has the same one again", Ask(new Again(), ID, null), "4"); Is("again, and another one", Ask(new AgainAndSecond(), ID, null), "4");
        Is("by a larger interface", Ask(new With2(), ID, null), "1"); Is("the larger interface", Ask(new With2(), ID2, null), "5 more 6"); Is("only the derived class has it", Ask(new OnlyDerived(), ID, null), "2");
        Is("asked for by the type of the derived class", Ask(new Derived(), ID, typeof(ISecond)), "2 then 1"); Is("asked for by the type of the base", Ask(new Derived(), ID, typeof(IFirst)), "1 then 1");
        Console.WriteLine(failed == 0 ? "PASS" : "FAILED " + failed);
    }
}
