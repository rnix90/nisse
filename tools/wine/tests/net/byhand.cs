// byhand.cs: whether somebody can see the program, which services ask to know if they were started by hand (nisse-wine-mono, N-927t). Answers of Windows: byhand.windows.
// SPDX-License-Identifier: GPL-2.0-or-later
// REF: -r:System.ServiceProcess.dll
// Mono always said yes: a service with the usual switch (Corsair's) waited for a person and never reported. "byhand.exe install" tries such a service; it is for a test installation only, never for a real computer.
using System; using System.Diagnostics; using System.IO; using System.Runtime.InteropServices; using System.ServiceProcess;
class Byhand : ServiceBase
{
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern IntPtr CreateWindowStation(string name, int flags, int access, IntPtr security);
    [DllImport("user32.dll", SetLastError = true)] static extern bool SetProcessWindowStation(IntPtr station);
    [DllImport("user32.dll")] static extern IntPtr GetProcessWindowStation();
    static void Sc(string args) { using (var p = Process.Start(new ProcessStartInfo("sc.exe", args) { UseShellExecute = false, RedirectStandardOutput = true })) { p.StandardOutput.ReadToEnd(); p.WaitForExit(); } }
    static void Main(string[] args)
    {
        if (args.Length == 1 && args[0] == "serve") { if (Environment.UserInteractive) System.Threading.Thread.Sleep(-1); else Run(new Byhand { ServiceName = "nissebyhand" }); return; }
        if (args.Length == 1 && args[0] == "install")
        {
            Sc("create nissebyhand binPath= \"" + typeof(Byhand).Assembly.Location + " serve\"");
            try { using (var s = new ServiceController("nissebyhand")) { s.Start(); s.WaitForStatus(ServiceControllerStatus.Running, TimeSpan.FromSeconds(40)); Console.WriteLine("the service runs"); s.Stop(); s.WaitForStatus(ServiceControllerStatus.Stopped, TimeSpan.FromSeconds(20)); Console.WriteLine("and stops"); } }
            catch (Exception e) { Console.WriteLine("the service: " + (e.InnerException ?? e).Message); }
            Sc("delete nissebyhand"); return;
        }
        Console.WriteLine("on the desktop: " + Environment.UserInteractive);
        IntPtr old = GetProcessWindowStation(), own = CreateWindowStation(null, 0, 0x37f, IntPtr.Zero);
        Console.WriteLine("a station nobody sees: " + (own != IntPtr.Zero && SetProcessWindowStation(own)) + ", " + Environment.UserInteractive);
        Console.WriteLine("back again: " + SetProcessWindowStation(old) + ", " + Environment.UserInteractive);
    }
}
