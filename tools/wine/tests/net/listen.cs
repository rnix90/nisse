// listen.cs: what HttpListener says when it may not listen (nisse-wine-mono, N-927t). Answers of Windows: listen.windows
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Net;
using System.Net.Sockets;

static class Program
{
    static void Try(string what, Func<object> f)
    {
        string said; try { said = Convert.ToString(f()); } catch (HttpListenerException e) { said = "HttpListenerException " + e.ErrorCode; } catch (Exception e) { said = e.GetType().Name; }
        Console.WriteLine("  " + what + ": " + said);
    }
    static object Listen(string prefix) { using (var l = new HttpListener()) { l.Prefixes.Add(prefix); l.Start(); return l.IsListening; } }
    static string told;
    static void Answer(IAsyncResult a)     // closes what it writes to before it asks how the writing went, as WCF does
    {
        var c = ((HttpListener)a.AsyncState).EndGetContext(a); var o = c.Response.OutputStream; c.Response.SendChunked = true; told = c.Request.ServiceName ?? "no name"; var w = new IAsyncResult[3];
        for (int i = 0; i < 3; i++) w[i] = o.BeginWrite(new byte[100000], 0, 100000, null, null);
        o.Close(); foreach (var x in w) try { o.EndWrite(x); } catch (ObjectDisposedException) { told += " too late"; }
    }
    static void Main()
    {
        Console.WriteLine("listening");
        Try("a port that is not for users", () => Listen("http://+:81/nisse-listen/")); Try("only by its name", () => Listen("http://localhost:81/nisse-listen/") is bool);
        var taken = new TcpListener(IPAddress.Loopback, 0); taken.ExclusiveAddressUse = true; taken.Start(); int port = ((IPEndPoint)taken.LocalEndpoint).Port;
        Try("a port in use", () => Listen("http://127.0.0.1:" + port + "/nisse-listen/")); taken.Stop();
        Try("after it", () => Listen("http://127.0.0.1:" + port + "/nisse-listen/"));
        Try("twice", () => { using (var l = new HttpListener()) { l.Prefixes.Add("http://127.0.0.1:" + port + "/nisse-listen/"); l.Start(); return Listen("http://127.0.0.1:" + port + "/nisse-listen/"); } });
        using (var l = new HttpListener())
        {
            Try("policy", () => l.ExtendedProtectionPolicy.PolicyEnforcement + " " + (l.ExtendedProtectionSelectorDelegate == null) + " " + l.DefaultServiceNames.Count); var t = l.TimeoutManager;
            Try("times", () => t.EntityBody + " " + t.DrainEntityBody + " " + t.RequestQueue + " " + t.IdleConnection + " " + t.HeaderWait + " " + t.MinSendBytesPerSecond);
            Try("other times", () => { t.IdleConnection = TimeSpan.FromSeconds(70); t.MinSendBytesPerSecond = 99; return t.IdleConnection + " " + t.MinSendBytesPerSecond + " " + t.EntityBody; });
            Try("a negative time", () => { t.EntityBody = TimeSpan.FromSeconds(-1); return t.EntityBody; }); Try("too long", () => { t.EntityBody = TimeSpan.FromDays(1); return t.EntityBody; });
            string at = "http://127.0.0.1:" + port + "/nisse-answer/"; l.Prefixes.Add(at); l.Start(); l.BeginGetContext(Answer, l);
            var q = (HttpWebRequest)WebRequest.Create(at); q.Proxy = null; q.Timeout = 10000;
            Try("answered in pieces", () => { using (var r = (HttpWebResponse)q.GetResponse()) using (var m = new System.IO.MemoryStream()) { r.GetResponseStream().CopyTo(m); return m.Length + " " + r.IsMutuallyAuthenticated + " " + r.Headers["Transfer-Encoding"] + " " + told; } });
        }
        Try("no slash at the end", () => Listen("http://127.0.0.1:" + port + "/nisse"));
    }
}
