// cfgread.cs: sections of a program's own in its configuration file, with elements that read the file themselves (nisse-wine-mono, N-927t). Answers of Windows: cfgread.windows
// SPDX-License-Identifier: GPL-2.0-or-later
// REF: -r:System.Configuration.dll
using System;
using System.Collections.Generic;
using System.Configuration;
using System.IO;
using System.Linq;
using System.Xml;

class Leaf : ConfigurationElement
{
    [ConfigurationProperty("name", IsKey = true)] public string Name { get { return (string)this["name"]; } }
    [ConfigurationProperty("size", DefaultValue = 7)] public int Size { get { return (int)this["size"]; } }
    [ConfigurationProperty("inner")] public Inner Inner { get { return (Inner)this["inner"]; } }
    public void Read(XmlReader r) { DeserializeElement(r, false); }
    public string Home { get { return Inner.Home; } }
    public override string ToString() { return Name + ":" + Size + "(" + Inner.Text + ")"; }
}
class Inner : ConfigurationElement {
    public string Home { get { try { return EvaluationContext == null ? "nothing" : EvaluationContext.GetSection("own") is Own ? "knows its own section" : "another"; } catch (Exception e) { return e.GetType().Name; } } }
    [ConfigurationProperty("text", DefaultValue = "-")] public string Text { get { return (string)this["text"]; } } }
class Needs : ConfigurationElement { [ConfigurationProperty("must", IsRequired = true)] public string Must { get { return (string)this["must"]; } } }
[ConfigurationCollection(typeof(Leaf))] class Leaves : ConfigurationElementCollection
{
    protected override ConfigurationElement CreateNewElement() { return new Leaf(); }
    protected override object GetElementKey(ConfigurationElement e) { return ((Leaf)e).Name; }
    public override string ToString() { return string.Join(" ", this.Cast<Leaf>()); }
}
class Free : ConfigurationElement     // reads what is in it by itself, as the collections of extensions of WCF do
{
    public readonly List<Leaf> All = new List<Leaf>(); public string Seen = "";
    protected override void DeserializeElement(XmlReader reader, bool key)
    {
        var sub = reader.ReadSubtree(); sub.Read();
        while (sub.Read()) if (sub.NodeType == XmlNodeType.Element) { var l = new Leaf(); l.Read(sub); All.Add(l); Seen += " " + sub.NodeType + "/" + sub.Name; }
    }
    public override string ToString() { return string.Join(" ", All) + Seen; }
}
class Own : ConfigurationSection
{
    [ConfigurationProperty("free")] public Free Free { get { return (Free)this["free"]; } }
    [ConfigurationProperty("one")] public Leaf One { get { return (Leaf)this["one"]; } }
    [ConfigurationProperty("two")] public Leaf Two { get { return (Leaf)this["two"]; } }
    [ConfigurationProperty("leaves")] public Leaves Leaves { get { return (Leaves)this["leaves"]; } }
    [ConfigurationProperty("", IsDefaultCollection = true)] public Leaves Rest { get { return (Leaves)this[""]; } }
    [ConfigurationProperty("needs")] public Needs Needs { get { return (Needs)this["needs"]; } }
    public string Odd = "";
    protected override bool OnDeserializeUnrecognizedElement(string name, XmlReader reader) { if (!name.StartsWith("odd")) return false; Odd += " " + name; reader.Skip2(); return true; }
    public override string ToString() { return "free [" + Free + "] one " + One + " two " + Two + " leaves [" + Leaves + "] rest [" + Rest + "] odd [" + Odd + "]"; }
}
static class More { public static void Skip2(this XmlReader r) { if (!r.IsEmptyElement) { int d = r.Depth; while (r.Read() && r.Depth > d) { } } } }

static class Program
{
    static int n;
    static void Try(string what, string xml)
    {
        string file = Path.Combine(Path.GetTempPath(), "nisse-cfgread-" + System.Diagnostics.Process.GetCurrentProcess().Id + "-" + ++n + ".config"), said;
        File.WriteAllText(file, "<?xml version=\"1.0\"?>\n<configuration><configSections><section name=\"own\" type=\"Own, cfgread\"/></configSections>" + xml + "<appSettings><add key=\"k\" value=\"v\"/><add key=\"l\" value=\"w\"/></appSettings></configuration>");
        try { var c = ConfigurationManager.OpenMappedExeConfiguration(new ExeConfigurationFileMap { ExeConfigFilename = file }, ConfigurationUserLevel.None); said = c.GetSection("own") + " settings " + string.Join(" ", c.AppSettings.Settings.AllKeys); } catch (Exception e) { said = e.GetType().Name; }
        Console.WriteLine("  " + what + ": " + said); File.Delete(file);
    }
    static void Home(string what, Func<Own> f)
    {
        string said; try { var o = f(); said = string.Join(", ", new[] { o.One, o.Two }.Concat(o.Leaves.Cast<Leaf>()).Select(l => l.Home)); } catch (Exception e) { said = e.GetType().Name; }
        Console.WriteLine("  " + what + ": " + said);
    }
    static Own Open(string xml)
    {
        string file = Path.Combine(Path.GetTempPath(), "nisse-cfgread-" + System.Diagnostics.Process.GetCurrentProcess().Id + "-" + ++n + ".config");
        File.WriteAllText(file, "<?xml version=\"1.0\"?>\n<configuration><configSections><section name=\"own\" type=\"Own, cfgread\"/></configSections>" + xml + "</configuration>");
        try { return (Own)ConfigurationManager.OpenMappedExeConfiguration(new ExeConfigurationFileMap { ExeConfigFilename = file }, ConfigurationUserLevel.None).GetSection("own"); } finally { File.Delete(file); }
    }
    static void Main()
    {
        Console.WriteLine("where elements belong");
        Home("written", () => Open("<own><one name=\"a\"><inner text=\"x\"/></one><two name=\"b\"/><leaves><add name=\"c\"/></leaves></own>"));
        Home("not written", () => Open("<own/>")); Home("no section", () => Open("")); Console.WriteLine("  of no file: " + new Inner().Home);
        Home("a new section", () => { var c = ConfigurationManager.OpenExeConfiguration(ConfigurationUserLevel.None); var o = new Own(); c.Sections.Add("own", o); return o; });
        Console.WriteLine("sections");
        Try("empty", "<own/>"); Try("open and closed", "<own></own>"); Try("only space", "<own>\n  \n</own>");
        Try("one", "<own><one name=\"a\" size=\"1\"/></own>"); Try("one and two", "<own><one name=\"a\"/><two name=\"b\"/></own>"); Try("on lines of their own", "<own>\n <one name=\"a\"/>\n <two name=\"b\"/>\n</own>");
        Try("open ones", "<own><one name=\"a\"></one><two name=\"b\">  </two></own>"); Try("with an inner", "<own><one name=\"a\"><inner text=\"x\"/></one><two name=\"b\"><inner text=\"y\"></inner></two></own>");
        Try("a comment between", "<own><!-- c --><one name=\"a\"/><!-- d --><two name=\"b\"/><!-- e --></own>");
        Try("its own reading", "<own><free><x name=\"a\"/><x name=\"b\"/><x name=\"c\"/></free><one name=\"z\"/></own>"); Try("with open ones", "<own><free><x name=\"a\"></x><x name=\"b\"><inner text=\"i\"/></x><x name=\"c\"/></free><one name=\"z\"/></own>"); Try("on lines", "<own>\n<free>\n<x name=\"a\"/>\n<x name=\"b\"/>\n</free>\n<one name=\"z\"/>\n</own>"); Try("nothing to read", "<own><free/><one name=\"z\"/></own>");
        Try("a collection", "<own><leaves><add name=\"a\"/><add name=\"b\"/><add name=\"c\"/></leaves><one name=\"z\"/></own>"); Try("removed and cleared", "<own><leaves><add name=\"a\"/><remove name=\"a\"/><add name=\"b\"/><clear/><add name=\"c\"/></leaves><one name=\"z\"/></own>"); Try("with open adds", "<own><leaves><add name=\"a\"></add><add name=\"b\"><inner text=\"x\"/></add><add name=\"c\"/></leaves><two name=\"z\"/></own>");
        Try("without a name of its own", "<own><add name=\"a\"/><one name=\"z\"/><add name=\"b\"/><leaves><add name=\"c\"/></leaves></own>");
        Try("odd ones", "<own><odd1/><one name=\"a\"/><odd2 x=\"1\"><y/></odd2><two name=\"b\"/><odd3/></own>"); Try("unknown", "<own><what/></own>"); Try("unknown attribute", "<own what=\"1\"/>"); Try("twice", "<own><one name=\"a\"/><one name=\"b\"/></own>"); Try("needed", "<own><needs/></own>"); Try("needed and there", "<own><needs must=\"1\"/><one name=\"a\"/></own>"); Try("words", "<own>words</own>"); Try("words behind", "<own><one name=\"a\"/>words</own>"); Try("a wrong number", "<own><one size=\"x\"/></own>");
    }
}
