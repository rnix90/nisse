// service.cs: how services are started, asked with .NET (N-927p: the installer of LabVIEW asks for it, and Wine Mono did not have it).
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.ServiceProcess; using Microsoft.Win32;
static class P
{
    static void Main()
    {
        foreach (ServiceStartMode m in Enum.GetValues(typeof(ServiceStartMode))) Console.WriteLine("{0} = {1}", m, (int)m);
        int same = 0, all = 0;
        foreach (var s in ServiceController.GetServices())
        {
            object start; using (var k = Registry.LocalMachine.OpenSubKey(@"System\CurrentControlSet\Services\" + s.ServiceName)) start = k == null ? null : k.GetValue("Start"); if (start == null) continue;
            all++; try { if ((int)s.StartType == (int)start) same++; else Console.WriteLine("  {0}: {1}, and {2} in the registry", s.ServiceName, s.StartType, start); } catch (Exception e) { Exception i = e; while (i.InnerException != null) i = i.InnerException; if (i is System.ComponentModel.Win32Exception && ((System.ComponentModel.Win32Exception)i).NativeErrorCode == 5) all--; else Console.WriteLine("  {0}: {1}", s.ServiceName, i.GetType().Name); }
        }
        Console.WriteLine(all > 3 && same == all ? "all as in the registry" : same + " of " + all + " as in the registry");
        try { Console.WriteLine(new ServiceController("nisse has no such service").StartType); } catch (Exception e) { Console.WriteLine("no such service: {0}, {1}", e.GetType().Name, e.InnerException == null ? "nothing inside" : e.InnerException.GetType().Name); }
    }
}
