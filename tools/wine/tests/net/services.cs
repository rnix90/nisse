// services.cs: services of WCF over HTTP, with JSON, over TCP, through a router, and found by discovery (nisse-wine-mono, N-927t). Answers of Windows: services.windows. Only addresses of this computer
// SPDX-License-Identifier: GPL-2.0-or-later
// REF: -r:System.ServiceModel.dll -r:System.ServiceModel.Web.dll -r:System.ServiceModel.Channels.dll -r:System.ServiceModel.Discovery.dll -r:System.ServiceModel.Routing.dll -r:System.Runtime.Serialization.dll
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Runtime.Serialization;
using System.ServiceModel;
using System.ServiceModel.Channels;
using System.ServiceModel.Description;
using System.ServiceModel.Discovery;
using System.ServiceModel.Dispatcher;
using System.ServiceModel.Routing;
using System.ServiceModel.Web;
using System.Text;
using System.Text.RegularExpressions;

[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8")]

[DataContract(Namespace = "nisse")] public class Part { [DataMember] public string Name; [DataMember] public int Size; [DataMember] public List<double> Values; }
[ServiceContract(Namespace = "nisse")] public interface IShop
{
    [OperationContract] int Add(int a, int b);
    [OperationContract] Part Twice(Part p);
    [OperationContract] Stream Many(int n);
}
[ServiceContract(Namespace = "nisse")] public interface IWeb
{
    [OperationContract, WebGet(UriTemplate = "parts/{name}?size={size}", ResponseFormat = WebMessageFormat.Json)] Part Get(string name, int size);
    [OperationContract, WebGet(UriTemplate = "xml/{name}")] Part GetXml(string name);
    [OperationContract, WebInvoke(Method = "POST", UriTemplate = "parts", RequestFormat = WebMessageFormat.Json, ResponseFormat = WebMessageFormat.Json, BodyStyle = WebMessageBodyStyle.Wrapped)] int Put(Part p, int more);
    [OperationContract, WebGet(UriTemplate = "gone")] void Gone();
    [OperationContract, WebGet(UriTemplate = "raw")] Stream Raw();
}
[ServiceBehavior(InstanceContextMode = InstanceContextMode.Single)] public class Shop : IShop, IWeb
{
    public int Add(int a, int b) { return a + b; }
    public Part Twice(Part p) { return new Part { Name = p.Name + p.Name, Size = p.Size * 2, Values = p.Values.Concat(p.Values).ToList() }; }
    public Stream Many(int n) { return new MemoryStream(Enumerable.Range(0, n).Select(i => (byte)i).ToArray()); }
    public Part Get(string name, int size) { return new Part { Name = name, Size = size, Values = new List<double> { 1.5, 2 } }; }
    public Part GetXml(string name) { return new Part { Name = name }; }
    public int Put(Part p, int more) { return p.Size + more; }
    public void Gone() { throw new WebFaultException<string>("it is gone", HttpStatusCode.Gone); }
    public Stream Raw() { WebOperationContext.Current.OutgoingResponse.ContentType = "text/plain"; return new MemoryStream(Encoding.ASCII.GetBytes("raw text")); }
}

static class Program
{
    static void Try(string what, Func<object> f)
    {
        string said;
        try { said = Convert.ToString(f() ?? "null"); } catch (Exception e) { said = e.GetType().Name; for (var i = e.InnerException; i != null; i = i.InnerException) said += " <- " + i.GetType().Name; }
        Console.WriteLine("  " + what + ": " + said);
    }
    static string Ask(string url, string body)
    {
        var q = (HttpWebRequest)WebRequest.Create(url); q.Proxy = null; q.Timeout = 15000;
        if (body != null) { q.Method = "POST"; q.ContentType = "application/json"; var b = Encoding.UTF8.GetBytes(body); using (var s = q.GetRequestStream()) s.Write(b, 0, b.Length); }
        HttpWebResponse r; try { r = (HttpWebResponse)q.GetResponse(); } catch (WebException e) { if (e.Response == null) throw; r = (HttpWebResponse)e.Response; }
        using (r) using (var t = new StreamReader(r.GetResponseStream())) return (int)r.StatusCode + " " + r.ContentType + " " + t.ReadToEnd();
    }
    static string Say(Part p) { return p.Name + " " + p.Size + " " + string.Join("+", p.Values); }
    static void Use(string what, Binding b, string address)
    {
        Console.WriteLine(what); ServiceHost h = null; IShop c = null; ChannelFactory<IShop> f = null;
        Try("open", () => { h = new ServiceHost(new Shop()); h.AddServiceEndpoint(typeof(IShop), b, address); h.Open(); return h.State; });
        Try("add", () => { f = new ChannelFactory<IShop>(b, address); c = f.CreateChannel(); return c.Add(40, 2); });
        Try("twice", () => Say(c.Twice(new Part { Name = "x", Size = 4, Values = new List<double> { 1, 2.5 } })));
        Try("many", () => { using (var s = c.Many(70000)) { var m = new MemoryStream(); s.CopyTo(m); return m.Length + " " + m.ToArray()[300]; } });
        Try("close", () => { ((IClientChannel)c).Close(); f.Close(); h.Close(); return h.State; });
    }
    static void Main()
    {
        int id = System.Diagnostics.Process.GetCurrentProcess().Id; string root = "http://localhost/Temporary_Listen_Addresses/nisse-" + id + "/";   // where Windows lets every user listen; Linux keeps port 80 for itself
        try { using (var l = new HttpListener()) { l.Prefixes.Add(root.Replace("localhost", "+")); l.Start(); } } catch (HttpListenerException) { root = "http://localhost:8731/nisse-" + id + "/"; }
        long big = 1 << 20; var net = new Random(id); int port = 20000 + net.Next(20000);
        Use("basic HTTP", new BasicHttpBinding { MaxReceivedMessageSize = big, UseDefaultWebProxy = false }, root + "basic");
        Use("HTTP in parts", new BasicHttpBinding { MaxReceivedMessageSize = big, TransferMode = TransferMode.Streamed, UseDefaultWebProxy = false }, root + "streamed");
        Use("WS HTTP without security", new WSHttpBinding(SecurityMode.None) { MaxReceivedMessageSize = big, UseDefaultWebProxy = false }, root + "ws");
        Use("TCP without security", new NetTcpBinding(SecurityMode.None) { MaxReceivedMessageSize = big, HostNameComparisonMode = HostNameComparisonMode.Exact }, "net.tcp://127.0.0.1:" + port + "/shop");
        Use("TCP with the user's sign-in", new NetTcpBinding(SecurityMode.Transport) { MaxReceivedMessageSize = big, HostNameComparisonMode = HostNameComparisonMode.Exact }, "net.tcp://127.0.0.1:" + (port + 1) + "/shop");

        Console.WriteLine("for the web"); WebServiceHost web = null; string at = root + "web/";
        Try("open", () => { web = new WebServiceHost(new Shop(), new Uri(at)); web.AddServiceEndpoint(typeof(IWeb), new WebHttpBinding(), ""); web.Open(); return web.State; });
        Try("JSON", () => Ask(at + "parts/wheel?size=9", null)); Try("XML", () => Ask(at + "xml/wheel", null)); Try("no size", () => Ask(at + "parts/wheel", null));
        Try("posted", () => Ask(at + "parts", "{\"p\":{\"Name\":\"n\",\"Size\":30},\"more\":12}")); Try("gone", () => Ask(at + "gone", null)); Try("raw", () => Ask(at + "raw", null));
        Try("unknown", () => Ask(at + "nothing", null).Substring(0, 13)); Try("wrong method", () => Ask(at + "parts", null).Substring(0, 13));
        Try("a client", () => { using (var f = new WebChannelFactory<IWeb>(new WebHttpBinding { UseDefaultWebProxy = false }, new Uri(at))) { var c = f.CreateChannel(); return Say(c.Get("a b", 3)) + ", " + c.Put(new Part { Size = 5 }, 6); } });
        Try("close", () => { web.Close(); return web.State; });
        Try("templates", () => { var t = new UriTemplate("a/{b}/c?d={d}"); var m = t.Match(new Uri("http://x/"), new Uri("http://x/a/1/c?d=2")); return m.BoundVariables["B"] + " " + m.BoundVariables["d"] + " " + t.BindByPosition(new Uri("http://x/"), "p q", "r&s"); });

        Console.WriteLine("described for scripts");
        Try("script", () => { using (var h = new WebServiceHost(new Shop(), new Uri(root + "script/"))) { var e = h.AddServiceEndpoint(typeof(IShop), new WebHttpBinding(), ""); e.Behaviors.Add(new WebScriptEnablingBehavior()); h.Open(); var s = Ask(root + "script/js", null); return s.Substring(0, 30) + " " + Regex.Matches(s, @"\b(Add|Twice|Part)\b").Count; } });

        Console.WriteLine("through a router");
        Try("routed", () =>
        {
            string to = "net.pipe://localhost/nisse-to-" + id, by = "net.pipe://localhost/nisse-by-" + id; var b = new NetNamedPipeBinding();
            using (var h = new ServiceHost(new Shop())) using (var r = new ServiceHost(typeof(RoutingService)))
            {
                h.AddServiceEndpoint(typeof(IShop), b, to); h.Open(); r.AddServiceEndpoint(typeof(IRequestReplyRouter), b, by);
                var rules = new RoutingConfiguration(); rules.FilterTable.Add(new ActionMessageFilter("nisse/IShop/Add"), new List<ServiceEndpoint> { new ServiceEndpoint(ContractDescription.GetContract(typeof(IRequestReplyRouter)), b, new EndpointAddress(to)) });
                r.Description.Behaviors.Add(new RoutingBehavior(rules)); r.Open();
                using (var f = new ChannelFactory<IShop>(b, by)) { var c = f.CreateChannel(); string said = c.Add(1, 2).ToString(); try { c.Twice(new Part()); } catch (Exception e) { said += ", " + e.GetType().Name; } ((IClientChannel)c).Abort(); return said; }
            }
        });

        Console.WriteLine("found by discovery");
        Try("found", () =>
        {
            string it = "net.pipe://localhost/nisse-it-" + id, seek = "net.pipe://localhost/nisse-seek-" + id;
            using (var h = new ServiceHost(new Shop()))
            {
                h.AddServiceEndpoint(typeof(IShop), new NetNamedPipeBinding(), it); h.AddServiceEndpoint(new DiscoveryEndpoint(new NetNamedPipeBinding(), new EndpointAddress(seek)));
                h.Description.Behaviors.Add(new ServiceDiscoveryBehavior()); h.Open();
                using (var c = new DiscoveryClient(new DiscoveryEndpoint(new NetNamedPipeBinding(), new EndpointAddress(seek))))
                {
                    var yes = c.Find(new FindCriteria(typeof(IShop)) { MaxResults = 1, Duration = TimeSpan.FromSeconds(5) }); var no = c.Find(new FindCriteria(typeof(IWeb)) { Duration = TimeSpan.FromSeconds(1) });
                    return yes.Endpoints.Count + " " + (yes.Endpoints[0].Address.Uri.ToString() == it) + " " + yes.Endpoints[0].ContractTypeNames[0].Name + ", " + no.Endpoints.Count;
                }
            }
        });
        Try("over UDP", () => { var e = new UdpDiscoveryEndpoint(); return e.MulticastAddress + " " + e.Binding.GetType().Name + " " + e.DiscoveryVersion + " " + e.DiscoveryMode + " " + e.TransportSettings.DuplicateMessageHistoryLength; });

        Console.WriteLine("other transports");
        Try("UDP", () => { var b = new UdpBinding(); return b.Scheme + " " + b.MaxRetransmitCount + " " + b.TimeToLive + " " + b.MaxReceivedMessageSize + " " + b.DuplicateMessageHistoryLength + " " + string.Join(" ", b.CreateBindingElements().Select(e => e.GetType().Name)); });
        Try("streams of bytes", () => { var e = new ByteStreamMessageEncodingBindingElement().CreateMessageEncoderFactory().Encoder; var m = e.ReadMessage(new MemoryStream(new byte[] { 65, 66, 67 }), 1000); return e.MediaType + " " + m.Version + " " + Encoding.ASCII.GetString(m.GetBody<byte[]>()); });
    }
}
