// trust.cs: what a program that is fully trusted hears about trust (nisse-wine-mono, N-927t). Answers of Windows: trust.windows
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections;
using System.Linq;
using System.Security;
using System.Security.Permissions;
using System.Security.Policy;

static class Program
{
    static void Try(string what, Func<object> f)
    {
        string said;
        try { said = Convert.ToString(f() ?? "null"); } catch (Exception e) { said = e.GetType().Name + " " + e.HResult.ToString("x8"); }
        Console.WriteLine("  " + what + ": " + said);
    }
    static Evidence Zone(SecurityZone z) { var e = new Evidence(); e.AddHostEvidence(new Zone(z)); return e; }
    static string Set(PermissionSet p) { return p == null ? "null" : p.IsUnrestricted() ? "everything" : p.IsEmpty() ? "nothing" : p.Count > 0 ? "some" : "odd"; }
    static void Main()
    {
        Console.WriteLine("this thread");
        Try("needs its context kept", () => SecurityManager.CurrentThreadRequiresSecurityContextCapture());
        Try("the program", () => AppDomain.CurrentDomain.IsFullyTrusted + " " + AppDomain.CurrentDomain.IsHomogenous + " " + Set(AppDomain.CurrentDomain.PermissionSet));
        Try("its library", () => typeof(Program).Assembly.IsFullyTrusted + " " + Set(typeof(Program).Assembly.PermissionSet) + " " + typeof(Program).Assembly.SecurityRuleSet);
        Console.WriteLine("the manager");
        Try("is granted", () => SecurityManager.IsGranted(new FileIOPermission(PermissionState.Unrestricted)) + " " + SecurityManager.IsGranted(null));
        foreach (SecurityZone z in new[] { SecurityZone.MyComputer, SecurityZone.Intranet, SecurityZone.Trusted, SecurityZone.Internet, SecurityZone.Untrusted }) Try("a sandbox of " + z, () => Set(SecurityManager.GetStandardSandbox(Zone(z))));
        Try("a sandbox of nothing", () => Set(SecurityManager.GetStandardSandbox(null)));
        Try("zone and origin", () => { ArrayList a, b; SecurityManager.GetZoneAndOrigin(out a, out b); return a.Count + " " + b.Count; });
    }
}
