// SPDX-License-Identifier: GPL-2.0-or-later
// impersonate.cs: WindowsIdentity.Impersonate (IntPtr.Zero) is Microsoft's documented way to stop acting as somebody else for a while; Mono took it for an error, and Power BI Desktop ended there
// (nisse's own test)
using System;
using System.Runtime.InteropServices;
using System.Security.Principal;

static class P
{
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool ImpersonateSelf(int level);
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool RevertToSelf();
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool OpenThreadToken(IntPtr thread, uint access, bool asSelf, out IntPtr token);
    [DllImport("kernel32.dll")] static extern IntPtr GetCurrentThread();
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    static int bad;
    static void Say(string what, bool ok) { Console.WriteLine((ok ? "ok   " : "FAIL ") + what); if (!ok) bad++; }
    static bool Acting() { IntPtr t; bool ok = OpenThreadToken(GetCurrentThread(), 8, true, out t); if (ok) CloseHandle(t); return ok; }
    static int Main()
    {
        try
        {
            string me = WindowsIdentity.GetCurrent().Name;
            using (WindowsIdentity.Impersonate(IntPtr.Zero)) Say("nobody else to stop acting as", !Acting() && WindowsIdentity.GetCurrent().Name == me);
            Say("and after it", !Acting());
            Say("acting", ImpersonateSelf(2) && Acting());
            WindowsImpersonationContext c = WindowsIdentity.Impersonate(IntPtr.Zero);
            Say("not acting for a while", !Acting());
            c.Undo();
            Say("acting again", Acting());
            RevertToSelf();
        }
        catch (Exception e) { Say(e.GetType().Name + ": " + e.Message, false); }
        Console.WriteLine(bad == 0 ? "PASS" : "FAILED " + bad);
        return bad;
    }
}
