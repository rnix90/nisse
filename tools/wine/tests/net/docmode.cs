// docmode.cs: what mode the old web control shows a page in, by the page and by FEATURE_BROWSER_EMULATION (N-927p, Adobe's installer).
// SPDX-License-Identifier: GPL-2.0-or-later
// The setting is read when the control is loaded, so each value has a process of its own; it is set for this program only and taken away again.
using System; using System.Collections.Generic; using System.Diagnostics; using System.IO; using System.Net; using System.Net.Sockets; using System.Text; using System.Text.RegularExpressions; using System.Threading; using System.Windows.Forms; using Microsoft.Win32;
static class P
{
    const string Key = @"Software\Microsoft\Internet Explorer\Main\FeatureControl\FEATURE_BROWSER_EMULATION", Script = "<script>var said='';try{said=(document.documentMode||0)+' '+document.compatMode+' json '+(typeof JSON!='undefined'?'yes':'no')+' '+((/MSIE [0-9]+|rv:[0-9]+/.exec(navigator.userAgent)||['none'])[0])+' '+((/Trident.[0-9]+/.exec(navigator.userAgent)||['no Trident'])[0])+', sent HEADER';}catch(e){said='failed';}</script>";
    static readonly string[][] Pages = {
        new[] { "no doctype", "", "" }, new[] { "html5", "<!DOCTYPE html>", "" }, new[] { "html4 strict", "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01//EN\" \"http://www.w3.org/TR/html4/strict.dtd\">", "" },
        new[] { "html4 loose", "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01 Transitional//EN\">", "" }, new[] { "meta edge", "<!DOCTYPE html>", "<meta http-equiv='X-UA-Compatible' content='IE=edge'>" }, new[] { "meta 8", "<!DOCTYPE html>", "<meta http-equiv='X-UA-Compatible' content='IE=8'>" },
        new[] { "meta emulate 8", "<!DOCTYPE html>", "<meta http-equiv='X-UA-Compatible' content='IE=EmulateIE8'>" }, new[] { "emulate 8, none", "", "<meta http-equiv='X-UA-Compatible' content='IE=EmulateIE8'>" }, new[] { "meta 5", "<!DOCTYPE html>", "<meta http-equiv='X-UA-Compatible' content='IE=5'>" } };
    static string Page(int i, string frame) { return Pages[i][1] + "<html><head>" + Pages[i][2] + "<title>x</title>" + Script + "</head><body>" + frame + "</body></html>"; }
    static int Serve()
    {
        var l = new TcpListener(IPAddress.Loopback, 0); l.Start();
        var t = new Thread(() => { while (true) { var c = l.AcceptTcpClient(); ThreadPool.QueueUserWorkItem(_ => { try { using (c) { var s = c.GetStream(); var r = new StreamReader(s, Encoding.ASCII); string line = r.ReadLine(), hl, ua = "none"; while (!string.IsNullOrEmpty(hl = r.ReadLine())) if (hl.StartsWith("User-Agent:", StringComparison.OrdinalIgnoreCase)) ua = hl; string path = line.Split(' ')[1]; int n = 0; string body = ""; if (path.StartsWith("/p")) { int.TryParse(path.Substring(2), out n); body = Page(n, ""); } else if (path.StartsWith("/f")) { int.TryParse(path.Substring(2), out n); body = Page(4, "<iframe id='f' src='/p" + n + "'></iframe>"); }
            body = body.Replace("HEADER", (Regex.Match(ua, "MSIE [0-9]+|rv:[0-9]+").Value + " " + Regex.Match(ua, "Trident.[0-9]+").Value).Trim());
            byte[] b = Encoding.ASCII.GetBytes(body), h = Encoding.ASCII.GetBytes("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: " + b.Length + "\r\nConnection: close\r\n\r\n"); s.Write(h, 0, h.Length); s.Write(b, 0, b.Length); s.Flush(); } } catch { } }); } }) { IsBackground = true }; t.Start(); return ((IPEndPoint)l.LocalEndpoint).Port;
    }
    static string Said(WebBrowser w, string script) { try { return Convert.ToString(w.Document.InvokeScript("eval", new object[] { script })); } catch (Exception e) { return e.GetType().Name; } }
    static string Load(WebBrowser w, string url, string script)
    {
        bool done = false; WebBrowserDocumentCompletedEventHandler h = (s, e) => { if (e.Url == w.Url) done = true; }; w.DocumentCompleted += h; w.Navigate(url); var c = Stopwatch.StartNew(); while (!done && c.ElapsedMilliseconds < 20000) { Application.DoEvents(); Thread.Sleep(5); } w.DocumentCompleted -= h; return done ? Said(w, script) : "never done";
    }
    [STAThread] static int Main(string[] a)
    {
        string exe = Path.GetFileName(Process.GetCurrentProcess().MainModule.FileName);
        if (a.Length > 0)
        {
            int port = Serve(); using (var f = new Form { ShowInTaskbar = false }) using (var w = new WebBrowser { ScriptErrorsSuppressed = true, Parent = f }) { var made = w.Handle;
                for (int i = 0; i < Pages.Length; i++) Console.WriteLine("  {0,-16} {1}", Pages[i][0], Load(w, "http://127.0.0.1:" + port + "/p" + i, "said"));
                foreach (int i in new[] { 0, 1, 5 }) Console.WriteLine("  {0,-16} {1}", Pages[i][0] + " in a frame", Load(w, "http://127.0.0.1:" + port + "/f" + i, "document.getElementById('f').contentWindow.said"));
                Console.Out.Flush(); Process.GetCurrentProcess().Kill(); /* the control is let go of by the thread of the finalizers in Mono, which it does not take (WINDOWS-BUGS.md 6) */ }
            return 0;
        }
        foreach (object v in new object[] { null, 7000, 8000, 8888, 9000, 9999, 10000, 10001, 11000, 11001, 12345, 1, "11001" })
        {
            using (var k = Registry.CurrentUser.CreateSubKey(Key)) { if (v == null) k.DeleteValue(exe, false); else k.SetValue(exe, v); }
            Console.WriteLine("{0}:", v == null ? "not set" : v is string ? "a text " + v : v); var p = Process.Start(new ProcessStartInfo(Process.GetCurrentProcess().MainModule.FileName, "look") { UseShellExecute = false, RedirectStandardOutput = true }); Console.Write(p.StandardOutput.ReadToEnd()); p.WaitForExit();
        }
        using (var k = Registry.CurrentUser.CreateSubKey(Key)) k.DeleteValue(exe, false);
        return 0;
    }
}
