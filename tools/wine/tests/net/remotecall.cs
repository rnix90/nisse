// SPDX-License-Identifier: GPL-2.0-or-later
// remotecall.cs: a function of an object that lives in another application domain, called with the instruction "call" (as C++/CLI does) and with "callvirt" (as C# does). Both have to run where the
// object is. Mono ran the first kind on the stand-in of the object, which has no fields of its own; the database engine of Power BI Desktop crashed there (nisse's own test).
using System;
using System.Reflection;
using System.Reflection.Emit;

public class Far : MarshalByRefObject
{
    public int number = 1;
    public int Where() { return AppDomain.CurrentDomain.Id; }
    public virtual int WhereVirtual() { return AppDomain.CurrentDomain.Id; }
    public void Add(int n) { number += n; }
    public int Number() { return number; }
    public string Text(string s) { return s + number; }
}
public class Farther : Far
{
    public override int WhereVirtual() { return -base.WhereVirtual(); }
}
static class P
{
    static int bad;
    static void Say(string what, bool ok) { Console.WriteLine((ok ? "ok   " : "FAIL ") + what); if (!ok) bad++; }
    static T Caller<T>(string method, OpCode how) where T : class
    {
        MethodInfo m = typeof(Far).GetMethod(method); ParameterInfo[] ps = typeof(T).GetMethod("Invoke").GetParameters();
        var d = new DynamicMethod(method + how.Name, m.ReturnType, Array.ConvertAll(ps, p => p.ParameterType), typeof(P).Module, true); ILGenerator g = d.GetILGenerator();
        for (int i = 0; i < ps.Length; i++) g.Emit(OpCodes.Ldarg, i);
        g.Emit(how, m); g.Emit(OpCodes.Ret);
        return (T)(object)d.CreateDelegate(typeof(T));
    }
    static int Main()
    {
        AppDomain other = AppDomain.CreateDomain("other"); string here = typeof(P).Assembly.FullName; int home = AppDomain.CurrentDomain.Id;
        var far = (Far)other.CreateInstanceAndUnwrap(here, "Far"); var farther = (Far)other.CreateInstanceAndUnwrap(here, "Farther"); var near = new Farther();
        foreach (OpCode how in new[] { OpCodes.Callvirt, OpCodes.Call })
        {
            var where = Caller<Func<Far, int>>("Where", how); var whereVirtual = Caller<Func<Far, int>>("WhereVirtual", how);
            Say(how.Name + " runs where the object is", where(far) == other.Id);
            Say(how.Name + " runs here for an object from here", where(near) == home);
            Say(how.Name + " of a virtual function", whereVirtual(far) == other.Id);
            // through the stand-in it is always the function of the real object; "call" on an object from here is exactly the function named
            Say(how.Name + " of one that was overridden", whereVirtual(near) == (how == OpCodes.Call ? home : -home));
            Say(how.Name + " of one that was overridden, far away", whereVirtual(farther) == -other.Id);
            Caller<Action<Far, int>>("Add", how)(far, 20);
        }
        Say("the fields are the real object's", Caller<Func<Far, int>>("Number", OpCodes.Call)(far) == 41 && far.Number() == 41);
        Say("with a parameter", Caller<Func<Far, string, string>>("Text", OpCodes.Call)(far, "n") == "n41");
        bool threw = false; try { Caller<Func<Far, int>>("Number", OpCodes.Call)(null); } catch (NullReferenceException) { threw = true; }
        Say("nothing at all", threw);
        Console.WriteLine(bad == 0 ? "PASS" : "FAILED " + bad);
        return bad;
    }
}
