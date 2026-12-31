// evidence.cs: what .NET says of where a library comes from and who signed it (N-927p: LabVIEW's license manager asks that of who calls it).
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.Collections; using System.Reflection; using System.Security; using System.Security.Permissions; using System.Security.Policy; using System.Linq;
[Serializable] class Mine : EvidenceBase { public string Said = "mine"; public override EvidenceBase Clone() { return new Mine { Said = Said + " (a copy)" }; } }
static class P
{
    static string Hex(byte[] b) { return b == null ? "nothing" : BitConverter.ToString(b).Replace("-", "").ToLowerInvariant(); }
    static string Try(Func<string> f) { try { return f(); } catch (Exception e) { return e.GetType().Name; } }
    static void Say(string what, Func<string> f) { Console.WriteLine("{0}: {1}", what, Try(f)); }
    static void Of(string name, Assembly a, bool own)
    {
        Console.WriteLine(name); Evidence e = a.Evidence;
        Say("  strong name", () => { var s = e.GetHostEvidence<StrongName>(); return s == null ? "none" : s.Name + " " + s.Version + " " + s.PublicKey.ToString().Substring(0, 24) + "... the assembly's: " + (s.PublicKey.ToString().ToLowerInvariant() == Hex(a.GetName().GetPublicKey())); });
        Say("  zone", () => { var z = e.GetHostEvidence<Zone>(); return z == null ? "none" : z.SecurityZone.ToString(); });
        Say("  url", () => { var u = e.GetHostEvidence<Url>(); return u == null ? "none" : u.Value.StartsWith("file:///").ToString(); });
        Say("  hash", () => { var h = e.GetHostEvidence<Hash>(); return h == null ? "none" : h.SHA1.Length + " " + h.MD5.Length + " " + h.SHA256.Length; });
        if (own) { Say("  from the global cache", () => e.GetHostEvidence<GacInstalled>() == null ? "no" : "yes"); Say("  a publisher", () => e.GetHostEvidence<Publisher>() == null ? "none" : "yes"); } Say("  a site", () => e.GetHostEvidence<Site>() == null ? "none" : "yes"); Say("  a folder", () => e.GetHostEvidence<ApplicationDirectory>() == null ? "none" : "yes"); Say("  something of mine", () => e.GetHostEvidence<Mine>() == null ? "none" : "yes"); Say("  the assembly's own", () => e.GetAssemblyEvidence<Mine>() == null ? "none" : "yes");
        Say("  the same twice", () => ReferenceEquals(e.GetHostEvidence<Zone>(), e.GetHostEvidence<Zone>()) ? "yes" : "no");
    }
    static void Main()
    {
        Of("this program", typeof(P).Assembly, true); Of("System.Xml", typeof(System.Xml.XmlDocument).Assembly, false); Of("mscorlib", typeof(object).Assembly, false);   // Microsoft's have a publisher, Mono's have none
        Console.WriteLine("made by hand"); var e = new Evidence(); Say("  empty", () => (e.GetHostEvidence<Mine>() == null) + " " + (e.GetAssemblyEvidence<Mine>() == null) + " " + e.Count);
        e.AddHostEvidence(new Mine()); e.AddAssemblyEvidence(new Mine { Said = "the assembly's" }); Say("  the host's", () => e.GetHostEvidence<Mine>().Said); Say("  the assembly's", () => e.GetAssemblyEvidence<Mine>().Said); Say("  the host's a second time", () => { try { e.AddHostEvidence(new Mine()); return "taken"; } catch (Exception x) { return x.GetType().Name; } });
        Say("  counted", () => e.Count.ToString()); Say("  another type", () => e.GetHostEvidence<Zone>() == null ? "none" : "yes"); Say("  nothing", () => { e.AddHostEvidence<Mine>(null); return "taken"; });
        Say("  a copy", () => { var c = e.Clone(); return c.GetHostEvidence<Mine>().Said + ", " + c.GetAssemblyEvidence<Mine>().Said; }); Say("  taken away", () => { e.RemoveType(typeof(Mine)); return (e.GetHostEvidence<Mine>() == null) + " " + (e.GetAssemblyEvidence<Mine>() == null) + " " + e.Count; });
        Say("  the old way", () => { var o = new Evidence(new object[] { new Zone(SecurityZone.Internet) }, new object[] { new Mine() }); return o.GetHostEvidence<Zone>().SecurityZone + " " + o.GetAssemblyEvidence<Mine>().Said + " " + (o.GetHostEvidence<Mine>() == null); });
        Say("  not an evidence, the old way", () => { var o = new Evidence(new object[] { "text" }, null); return o.Count + " " + (o.GetHostEvidence<Mine>() == null); });
        Console.WriteLine("copies"); Say("  zone", () => ((Zone)new Zone(SecurityZone.Trusted).Clone()).SecurityZone.ToString()); Say("  url", () => ((Url)new Url("http://example.com/a").Clone()).Value); Say("  site", () => ((Site)new Site("example.com").Clone()).Name); Say("  folder", () => ((ApplicationDirectory)new ApplicationDirectory("C:\\a").Clone()).Directory); Say("  global cache", () => new GacInstalled().Clone().GetType().Name);
        Say("  strong name", () => { var k = new StrongNamePublicKeyBlob(new byte[] { 1, 2, 3 }); var s = new StrongName(k, "n", new Version(1, 2)); var c = (StrongName)s.Clone(); return c.Name + " " + c.Version + " " + c.PublicKey + " " + c.Equals(s) + " " + !ReferenceEquals(c, s); }); Say("  hash", () => { var c = (Hash)Hash.CreateSHA256(new byte[] { 1, 2 }).Clone(); return Hex(c.SHA256); }); Say("  a hash's other kind", () => Hex(Hash.CreateSHA256(new byte[] { 1, 2 }).SHA1));
    }
}
