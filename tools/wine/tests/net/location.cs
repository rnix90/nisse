// location.cs: what the old web control says of the address of a page and of a link (N-927p: Adobe's page to sign in looks itself up by it).
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.Diagnostics; using System.IO; using System.Net; using System.Net.Sockets; using System.Text; using System.Threading; using System.Windows.Forms; using Microsoft.Win32;
static class P
{
    const string Key = @"Software\Microsoft\Internet Explorer\Main\FeatureControl\FEATURE_BROWSER_EMULATION";
    static bool done;
    static string Said(WebBrowser w, string script) { try { return Convert.ToString(w.Document.InvokeScript("eval", new object[] { script })); } catch (Exception e) { return e.GetType().Name; } }
    static void Load(WebBrowser w, string url) { done = false; w.Navigate(url); var c = Stopwatch.StartNew(); while (!done && c.ElapsedMilliseconds < 30000) { Application.DoEvents(); Thread.Sleep(5); } }
    [STAThread] static int Main(string[] a)
    {
        string exe = Path.GetFileName(Process.GetCurrentProcess().MainModule.FileName);
        if (a.Length > 0)
        {
            var l = new TcpListener(IPAddress.Loopback, 0); l.Start(); int port = ((IPEndPoint)l.LocalEndpoint).Port;
            var t = new Thread(() => { while (true) try { using (var c = l.AcceptTcpClient()) { var s = c.GetStream(); var r = new StreamReader(s); while (!string.IsNullOrEmpty(r.ReadLine())) { } byte[] b = Encoding.ASCII.GetBytes("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n<!DOCTYPE html><html><head><title>x</title></head><body>x</body></html>"); s.Write(b, 0, b.Length); } } catch { } }) { IsBackground = true }; t.Start();
            using (var f = new Form { ShowInTaskbar = false }) using (var w = new WebBrowser { ScriptErrorsSuppressed = true, Parent = f }) { var made = w.Handle; w.DocumentCompleted += (s, e) => { if (e.Url == w.Url) done = true; };
                foreach (string url in new[] { "http://127.0.0.1:PORT/a/b.html?q=1#h", "https://example.com/", "https://example.com:443/?x", "http://example.com/" })
                {
                    Load(w, url.Replace("PORT", port.ToString())); Console.WriteLine("  {0}: {1}", url, Said(w, "(function(){var n=['protocol','hostname','host','port','pathname','search','hash','origin'],o=[];for(var i=0;i<n.length;i++){var v;try{v=location[n[i]];}catch(e){v='error';}o.push(n[i]+' ['+v+']');}return o.join(' ');})()").Replace(port.ToString(), "PORT"));
                }
                foreach (string url in new[] { "https://example.com/p", "https://example.com:443/p", "https://example.com:8443/p", "http://example.com/p", "http://example.com:80/p", "ftp://example.com/p" })
                    Console.WriteLine("  a link to {0}: {1}", url, Said(w, "(function(){var a=document.createElement('a');a.href='" + url + "';return 'host ['+a.host+'] hostname ['+a.hostname+'] port ['+a.port+'] pathname ['+a.pathname+'] protocol ['+a.protocol+']';})()"));
                Console.Out.Flush(); return 0; } // without this it would go on and start itself again, without end
        }
        foreach (int v in new[] { 7000, 8000, 9000, 10000, 11000 })
        {
            using (var k = Registry.CurrentUser.CreateSubKey(Key)) k.SetValue(exe, v);
            Console.WriteLine(v + ":"); var p = Process.Start(new ProcessStartInfo(Process.GetCurrentProcess().MainModule.FileName, "look") { UseShellExecute = false, RedirectStandardOutput = true }); Console.Write(p.StandardOutput.ReadToEnd()); p.WaitForExit();
        }
        using (var k = Registry.CurrentUser.CreateSubKey(Key)) k.DeleteValue(exe, false);
        return 0;
    }
}
