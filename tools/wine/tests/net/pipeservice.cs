// pipeservice.cs: a service and its client that talk through a named pipe (WCF), by code and by the program's configuration (nisse-wine-mono, N-927t). Answers of Windows: pipeservice.windows
// SPDX-License-Identifier: GPL-2.0-or-later
// REF: -r:System.ServiceModel.dll -r:System.Runtime.Serialization.dll -r:System.Configuration.dll
using System;
using System.Collections.Generic;
using System.Configuration;
using System.Linq;
using System.Runtime.Serialization;
using System.ServiceModel;
using System.ServiceModel.Channels;
using System.ServiceModel.Description;
using System.Threading;
using System.Threading.Tasks;

[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8")]

[DataContract] public class Sensor { [DataMember] public string Name; [DataMember] public double Value; [DataMember] public List<int> Past = new List<int>(); [DataMember] public Sensor Next; }
[DataContract] public class Trouble { [DataMember] public int Code; }
public interface IListen { [OperationContract(IsOneWay = true)] void Changed(string what, int value); }

[ServiceContract(CallbackContract = typeof(IListen), SessionMode = SessionMode.Required)]
public interface IMonitor
{
    [OperationContract] int Add(int a, int b);
    [OperationContract] Sensor[] Read(string filter);
    [OperationContract, FaultContract(typeof(Trouble))] void Fail(bool known);
    [OperationContract] int Count();
    [OperationContract] void Watch(int times);
    [OperationContract] byte[] Big(byte[] data);
    [OperationContract(IsOneWay = true)] void Tell(string what);
    [OperationContract] string Told();
    [OperationContract] Task<string> Slowly(string what);
    [OperationContract] string Who();
}

[ServiceBehavior(InstanceContextMode = InstanceContextMode.PerSession, ConcurrencyMode = ConcurrencyMode.Reentrant)]
public class Monitor1 : IMonitor
{
    int calls; string told = "nothing";
    public int Add(int a, int b) { calls++; return a + b; }
    public Sensor[] Read(string filter) { return new[] { new Sensor { Name = filter + "-cpu", Value = 41.5, Past = { 1, 2, 3 }, Next = new Sensor { Name = "inner", Value = -1 } }, null }; }
    public void Fail(bool known) { if (known) throw new FaultException<Trouble>(new Trouble { Code = 7 }, "a known trouble"); throw new InvalidOperationException("a secret"); }
    public int Count() { return ++calls; }
    public void Watch(int times) { var c = OperationContext.Current.GetCallbackChannel<IListen>(); for (int i = 1; i <= times; i++) c.Changed("fan", i * 100); }
    public byte[] Big(byte[] data) { return data.Reverse().ToArray(); }
    public void Tell(string what) { told = what; }
    public string Told() { return told; }
    public async Task<string> Slowly(string what) { await Task.Delay(50); return what + ", later"; }
    public string Who() { var s = ServiceSecurityContext.Current; return s == null ? "nobody" : s.WindowsIdentity.Name == System.Security.Principal.WindowsIdentity.GetCurrent().Name ? "this user" : "another"; }
}

[ServiceContract] public interface ISimple { [OperationContract] string Say(string what); }
public class Simple : ISimple { public string Say(string what) { return "said: " + what; } }
public class SimpleClient : ClientBase<ISimple>, ISimple { public SimpleClient(string name, string address) : base(name, address) { } public string Say(string what) { return Channel.Say(what); } }

class Ear : IListen { public readonly List<string> Heard = new List<string>(); public readonly ManualResetEvent Done = new ManualResetEvent(false); public void Changed(string what, int value) { lock (Heard) { Heard.Add(what + " " + value); if (Heard.Count == 3) Done.Set(); } } }

static class Program
{
    static void Try(string what, Func<object> f)
    {
        string said;
        try { said = Convert.ToString(f() ?? "null", System.Globalization.CultureInfo.InvariantCulture); } catch (Exception e) { said = e.GetType().Name + (e.InnerException != null ? " <- " + e.InnerException.GetType().Name : ""); }
        Console.WriteLine("  " + what + ": " + said);
    }

    static void Main()
    {
        string root = "net.pipe://localhost/nisse-" + System.Diagnostics.Process.GetCurrentProcess().Id;
        Console.WriteLine("by code");
        var binding = new NetNamedPipeBinding(NetNamedPipeSecurityMode.Transport) { MaxReceivedMessageSize = 4 << 20 }; binding.ReaderQuotas.MaxArrayLength = 4 << 20;
        Try("defaults", () => { var b = new NetNamedPipeBinding(); return b.Scheme + " " + b.TransferMode + " " + b.MaxReceivedMessageSize + " " + (b.MaxConnections == 12 * Environment.ProcessorCount) + " " + b.Security.Mode + " " + b.Security.Transport.ProtectionLevel + " " + b.HostNameComparisonMode + " " + b.EnvelopeVersion; });
        Try("its parts", () => string.Join(", ", binding.CreateBindingElements().Select(e => e.GetType().Name)));
        var host = new ServiceHost(typeof(Monitor1), new Uri(root));
        host.AddServiceEndpoint(typeof(IMonitor), binding, "monitor");
        Try("before", () => host.State + " " + host.BaseAddresses.Count + " " + host.Description.Endpoints.Count);
        Try("open", () => { host.Open(); return host.State; });
        Try("listens at", () => host.ChannelDispatchers.Count + " " + host.ChannelDispatchers[0].Listener.Uri.Segments.Last());
        var ear = new Ear(); var factory = new DuplexChannelFactory<IMonitor>(new InstanceContext(ear), binding, new EndpointAddress(root + "/monitor")); IMonitor m = factory.CreateChannel();
        Try("add", () => m.Add(40, 2));
        Try("read", () => { var s = m.Read("x"); return s.Length + " " + s[0].Name + " " + s[0].Value.ToString(System.Globalization.CultureInfo.InvariantCulture) + " " + string.Join("+", s[0].Past) + " " + s[0].Next.Name + " " + (s[1] == null); });
        Try("one session, one object", () => m.Count() + " " + m.Count());
        Try("another session", () => { var n = factory.CreateChannel(); var r = n.Count(); ((ICommunicationObject)n).Close(); return r; });
        Try("calls back", () => { m.Watch(3); ear.Done.WaitOne(5000); return string.Join(", ", ear.Heard); });
        Try("a known fault", () => { try { m.Fail(true); return "none"; } catch (FaultException<Trouble> e) { return e.Detail.Code + " " + e.Message + " " + ((ICommunicationObject)m).State; } });
        Try("an unknown fault", () => { try { m.Fail(false); return "none"; } catch (FaultException e) { return e.GetType().Name + " " + e.Code.Name + " tells the secret: " + e.Message.Contains("secret") + " " + ((ICommunicationObject)m).State; } });
        m = factory.CreateChannel();
        Try("one way", () => { m.Tell("hello"); return m.Told(); });
        Try("async", () => m.Slowly("done").Result);
        Try("many at once", () => { var t = Enumerable.Range(0, 20).Select(i => Task.Run(() => { var c = factory.CreateChannel(); int r = c.Add(i, i); ((ICommunicationObject)c).Close(); return r; })).ToArray(); Task.WaitAll(t); return t.Sum(x => x.Result); });
        Try("a big one", () => { var d = new byte[1 << 20]; for (int i = 0; i < d.Length; i++) d[i] = (byte)(i * 7); var r = m.Big(d); return r.Length + " " + r.Reverse().SequenceEqual(d); });
        Try("who calls", () => m.Who());
        Try("close", () => { ((ICommunicationObject)m).Close(); return ((ICommunicationObject)m).State; });
        Try("after it", () => m.Add(1, 1));
        Try("nobody there", () => { var c = new DuplexChannelFactory<IMonitor>(new InstanceContext(ear), binding, new EndpointAddress(root + "/other")).CreateChannel(); return c.Add(1, 1); });
        Try("close the service", () => { factory.Close(); host.Close(); return host.State; });

        Console.WriteLine("by configuration");
        var config = ConfigurationManager.OpenExeConfiguration(ConfigurationUserLevel.None); string file = config.FilePath;
        Try("the file", () => System.IO.File.Exists(file));
        ServiceHost two = null;
        Try("service", () => { two = new ServiceHost(typeof(Simple)); return two.BaseAddresses.Count + " " + two.Description.Endpoints.Count + " " + two.Description.Endpoints[0].Address.Uri + " " + two.Description.Endpoints[0].Binding.GetType().Name; });
        Try("its binding", () => { var b = (NetNamedPipeBinding)two.Description.Endpoints[0].Binding; return b.Name + " " + b.MaxReceivedMessageSize + " " + b.ReceiveTimeout + " " + b.SendTimeout + " " + b.Security.Mode + " " + b.MaxConnections + " " + b.ReaderQuotas.MaxStringContentLength + " " + b.TransferMode; });
        Try("its behavior", () => two.Description.Behaviors.Find<ServiceDebugBehavior>().IncludeExceptionDetailInFaults + " " + (two.Description.Behaviors.Find<ServiceMetadataBehavior>() != null));
        Try("open", () => { two.Open(); return two.State; });
        SimpleClient client = null;
        Try("client", () => { client = new SimpleClient("SimplePipe", "net.pipe://localhost/nisse-simple/say"); return client.Endpoint.Name + " " + client.Endpoint.Binding.GetType().Name + " " + ((NetNamedPipeBinding)client.Endpoint.Binding).MaxReceivedMessageSize + " " + client.State; });
        Try("says", () => client.Say("hi"));
        Try("factory by name", () => { var f = new ChannelFactory<ISimple>("SimplePipe"); var c = f.CreateChannel(); string s = c.Say("again"); f.Close(); return s; });
        Try("unknown name", () => new ChannelFactory<ISimple>("Nothing"));
        Try("its own description", () => { var mex = new MetadataExchangeClient(MetadataExchangeBindings.CreateMexNamedPipeBinding()); var set = mex.GetMetadata(new EndpointAddress("net.pipe://localhost/nisse-simple/mex")); var ends = new WsdlImporter(set).ImportAllEndpoints(); return string.Join(", ", ends.Select(e => e.Contract.Name + " " + e.Binding.GetType().Name + " " + e.Contract.Operations.Count)); });
        Try("close", () => { client.Close(); two.Close(); return client.State + " " + two.State; });
    }
}
