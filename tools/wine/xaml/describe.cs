// SPDX-License-Identifier: GPL-2.0-or-later
// describe.cs: write types of Windows from its published description (.winmd) in the language midl3.py reads, with their numbers (N-927t).
//   describe.exe KNOWN.txt NAME... -- FILE.winmd...     KNOWN: names that are described elsewhere, one on each line, "value NAME" for a struct or an enum
//   describe.exe --ids PREFIX -- FILE.winmd...          only "NAME ID MEMBERS", for every interface and delegate whose name begins with PREFIX
// A type that is neither asked for nor known is written as Object (or the number below an enum), so that every method keeps its place.
using System; using System.Collections.Generic; using System.Collections.Immutable; using System.IO; using System.Linq; using System.Reflection; using System.Reflection.Metadata; using System.Reflection.PortableExecutable; using System.Text;
class Names : ISignatureTypeProvider<string, object>
{
    public static string Full(MetadataReader r, StringHandle space, StringHandle name) => r.GetString(space) + "." + r.GetString(name).Split('`')[0];
    public string GetArrayType(string e, ArrayShape s) => e + "[]"; public string GetSZArrayType(string e) => e + "[]"; public string GetByReferenceType(string e) => e + "&"; public string GetPointerType(string e) => e + "*";
    public string GetFunctionPointerType(MethodSignature<string> s) => "?"; public string GetGenericInstantiation(string g, ImmutableArray<string> a) => g + "<" + string.Join(", ", a) + ">";
    public string GetGenericMethodParameter(object c, int i) => "?"; public string GetGenericTypeParameter(object c, int i) => "T" + i; public string GetModifiedType(string m, string u, bool q) => m.EndsWith("IsConst") ? u + " const" : u; public string GetPinnedType(string e) => e;
    public string GetPrimitiveType(PrimitiveTypeCode t) => t == PrimitiveTypeCode.Byte ? "UInt8" : t.ToString();
    public string GetTypeFromDefinition(MetadataReader r, TypeDefinitionHandle h, byte k) { var t = r.GetTypeDefinition(h); return Fix(Full(r, t.Namespace, t.Name)); }
    public string GetTypeFromReference(MetadataReader r, TypeReferenceHandle h, byte k) { var t = r.GetTypeReference(h); return Fix(Full(r, t.Namespace, t.Name)); }
    public string GetTypeFromSpecification(MetadataReader r, object c, TypeSpecificationHandle h, byte k) => r.GetTypeSpecification(h).DecodeSignature(this, c);
    static string Fix(string n) => n == "System.Guid" ? "Guid" : n == "System.Object" ? "Object" : n;
}
static class Describe
{
    static readonly Dictionary<string, (MetadataReader r, TypeDefinitionHandle h)> types = new Dictionary<string, (MetadataReader, TypeDefinitionHandle)>();
    static readonly HashSet<string> known = new HashSet<string>(), asked = new HashSet<string>(); static readonly Names names = new Names(); static readonly List<PEReader> open = new List<PEReader>();
    static string Base(MetadataReader r, EntityHandle h) => h.IsNil ? "" : h.Kind == HandleKind.TypeReference ? names.GetTypeFromReference(r, (TypeReferenceHandle)h, 0) : h.Kind == HandleKind.TypeDefinition ? names.GetTypeFromDefinition(r, (TypeDefinitionHandle)h, 0) : names.GetTypeFromSpecification(r, null, (TypeSpecificationHandle)h, 0);
    static string AttributeName(MetadataReader r, CustomAttribute a) => a.Constructor.Kind == HandleKind.MemberReference ? Base(r, r.GetMemberReference((MemberReferenceHandle)a.Constructor).Parent) : "";
    static string Id(MetadataReader r, CustomAttributeHandleCollection all)
    {
        foreach (var h in all) { var a = r.GetCustomAttribute(h); if (!AttributeName(r, a).EndsWith("Metadata.GuidAttribute")) continue; var b = r.GetBlobReader(a.Value); b.ReadUInt16(); return new Guid(b.ReadUInt32(), b.ReadUInt16(), b.ReadUInt16(), b.ReadByte(), b.ReadByte(), b.ReadByte(), b.ReadByte(), b.ReadByte(), b.ReadByte(), b.ReadByte(), b.ReadByte()).ToString(); }
        return "";
    }
    static string Overload(MetadataReader r, CustomAttributeHandleCollection all) { foreach (var h in all) { var a = r.GetCustomAttribute(h); if (AttributeName(r, a).EndsWith("Metadata.OverloadAttribute")) { var b = r.GetBlobReader(a.Value); b.ReadUInt16(); return b.ReadSerializedString(); } } return null; }
    static string Seen(string t, bool strict)
    {   // what is not described anywhere becomes Object
        if (!strict) return t;
        var outText = new StringBuilder(); int i = 0;
        while (i < t.Length)
        {
            if (!char.IsLetter(t[i])) { outText.Append(t[i++]); continue; }
            int j = i; while (j < t.Length && (char.IsLetterOrDigit(t[j]) || t[j] == '.' || t[j] == '_')) j++;
            string n = t.Substring(i, j - i); i = j;
            if (!n.Contains(".") || known.Contains(n) || asked.Contains(n)) { outText.Append(n); continue; }
            if (types.TryGetValue(n, out var d)) { string b = Base(d.r, d.r.GetTypeDefinition(d.h).BaseType); if (b == "System.Enum") { outText.Append("Int32"); continue; } if (b == "System.ValueType") { Console.Error.WriteLine("a struct nobody describes: " + n); outText.Append(n); continue; } }
            if (i < t.Length && t[i] == '<') { int d2 = 0; do { if (t[i] == '<') d2++; if (t[i] == '>') d2--; i++; } while (d2 > 0); }
            outText.Append("Object");
        }
        return outText.ToString();
    }
    static List<string> Members(MetadataReader r, TypeDefinition t, bool strict)
    {
        var made = new List<string>(); var property = new Dictionary<MethodDefinitionHandle, (string n, bool both)>(); var ev = new Dictionary<MethodDefinitionHandle, (string n, string t)>();
        foreach (var h in t.GetProperties()) { var p = r.GetPropertyDefinition(h); var a = p.GetAccessors(); if (!a.Getter.IsNil) property[a.Getter] = (r.GetString(p.Name), !a.Setter.IsNil); }
        foreach (var h in t.GetEvents()) { var e = r.GetEventDefinition(h); ev[e.GetAccessors().Adder] = (r.GetString(e.Name), Base(r, e.Type)); }
        foreach (var h in t.GetMethods())
        {
            var m = r.GetMethodDefinition(h); string n = r.GetString(m.Name); if (n == ".ctor") continue; var s = m.DecodeSignature(names, null); string back = Seen(s.ReturnType, strict);
            if (property.TryGetValue(h, out var p)) { made.Add($"{back} {p.n}{(p.both ? "" : "{ get; }")};"); continue; }
            if (ev.TryGetValue(h, out var e)) { string h2 = Seen(e.t, strict); made.Add($"event {(h2 == "Object" ? "Windows.Foundation.TypedEventHandler<Object, Object>" : h2)} {e.n};"); continue; }
            if (n.StartsWith("put_") || n.StartsWith("remove_")) continue;
            var given = m.GetParameters().Select(x => r.GetParameter(x)).Where(x => x.SequenceNumber > 0).ToDictionary(x => x.SequenceNumber, x => x); var ps = new List<string>();
            for (int i = 0; i < s.ParameterTypes.Length; i++) { string ty = s.ParameterTypes[i]; given.TryGetValue(i + 1, out var d); bool isOut = (d.Attributes & ParameterAttributes.Out) != 0; string way = isOut ? (ty.EndsWith("[]") ? "ref " : "out ") : ""; if (ty.EndsWith("&") && !isOut) way = "ref const "; ps.Add(way + Seen(ty.Replace("&", "").Replace(" const", ""), strict) + " " + (given.ContainsKey(i + 1) ? r.GetString(d.Name) : "p" + i)); }
            string o = Overload(r, m.GetCustomAttributes()); made.Add($"{(o != null && o != n ? $"[method_name(\"{o}\")] " : "")}{(back == "Void" ? "void" : back)} {(n == "Invoke" ? "" : n)}({string.Join(", ", ps)});");
        }
        return made;
    }
    static void Main(string[] a)
    {
        int cut = Array.IndexOf(a, "--"); foreach (var f in a.Skip(cut + 1)) { var pe = new PEReader(File.OpenRead(f)); open.Add(pe); var r = pe.GetMetadataReader(MetadataReaderOptions.None);    /* as it stands: .NET would show IClosable and Uri as its own */ foreach (var h in r.TypeDefinitions) { var t = r.GetTypeDefinition(h); types[Names.Full(r, t.Namespace, t.Name)] = (r, h); } }
        Console.OutputEncoding = new UTF8Encoding(false); Console.Out.NewLine = "\n";
        if (a[0] == "--ids") { foreach (var kv in types.Where(x => x.Key.StartsWith(a[1])).OrderBy(x => x.Key, StringComparer.Ordinal)) { var t = kv.Value.r.GetTypeDefinition(kv.Value.h); string id = Id(kv.Value.r, t.GetCustomAttributes()); if (id != "") Console.WriteLine($"{kv.Key} {id} {string.Join(" ", Members(kv.Value.r, t, false)).Replace("  ", " ")}"); } return; }
        // the basic ones, which every description has; Wine has some of them without a namespace
        foreach (var n in "IAsyncInfo HResult EventRegistrationToken AsyncStatus IAsyncOperation IAsyncOperationWithProgress IAsyncActionWithProgress AsyncOperationCompletedHandler TypedEventHandler EventHandler IReference IReferenceArray Collections.IIterable Collections.IIterator Collections.IVector Collections.IVectorView Collections.IMap Collections.IMapView Collections.IKeyValuePair Collections.IObservableVector Collections.IObservableMap".Split(' ')) known.Add("Windows.Foundation." + n);
        foreach (var l in File.ReadAllLines(a[0])) known.Add(l.Replace("value ", "").Trim()); var order = new List<string>();
        void Ask(string n) { if (asked.Add(n)) order.Add(n); }
        foreach (var n in a.Take(cut).Skip(1)) { if (!types.ContainsKey(n)) { Console.Error.WriteLine("Windows has no " + n); continue; } Ask(n); }
        for (int i = 0; i < order.Count; i++)
        {   // a class brings what it offers, a struct what is in it
            var (r, h) = types[order[i]]; var t = r.GetTypeDefinition(h); string b = Base(r, t.BaseType);
            if (b == "System.Enum" || b == "System.MulticastDelegate") continue;
            if (b == "System.ValueType") { foreach (var f in t.GetFields()) { string n = r.GetFieldDefinition(f).DecodeSignature(names, null); if (n.Contains(".") && !known.Contains(n)) Ask(n); } continue; }
            foreach (var x in t.GetInterfaceImplementations()) { string n = Base(r, r.GetInterfaceImplementation(x).Interface); if (!n.Contains("<") && !known.Contains(n) && types.ContainsKey(n)) Ask(n); }
            if ((t.Attributes & TypeAttributes.Interface) == 0) { if (b.StartsWith("Windows.") && !known.Contains(b)) Ask(b); string s = order[i].Insert(order[i].LastIndexOf('.') + 1, "I") + "Statics"; if (types.ContainsKey(s) && !known.Contains(s)) Ask(s); }
        }
        Console.WriteLine("// made by tools/wine/xaml/describe.cs from the published description of Windows");
        foreach (var n in order)
        {
            var (r, h) = types[n]; var t = r.GetTypeDefinition(h); int dot = n.LastIndexOf('.'); string sp = n.Substring(0, dot), sh = n.Substring(dot + 1), b = Base(r, t.BaseType), id = Id(r, t.GetCustomAttributes()); string u = id == "" ? "" : $"[uuid({id})] ";
            Console.WriteLine($"namespace {sp}\n{{");
            if (b == "System.Enum")
            {
                var vs = new List<string>(); string under = "";
                foreach (var f in t.GetFields()) { var fd = r.GetFieldDefinition(f); if ((fd.Attributes & FieldAttributes.Static) == 0) { under = fd.DecodeSignature(names, null); continue; } var c = r.GetConstant(fd.GetDefaultValue()); var br = r.GetBlobReader(c.Value); vs.Add(r.GetString(fd.Name) + " = " + (under == "UInt32" ? "0x" + br.ReadUInt32().ToString("x") : br.ReadInt32().ToString())); }
                Console.WriteLine($"    {(under == "UInt32" ? "[flags] " : "")}enum {sh} {{ {string.Join(", ", vs)} }};");
            }
            else if (b == "System.ValueType") Console.WriteLine($"    struct {sh} {{ {string.Join(" ", t.GetFields().Select(f => r.GetFieldDefinition(f)).Select(f => f.DecodeSignature(names, null) + " " + r.GetString(f.Name) + ";"))} }};");
            else if (b == "System.MulticastDelegate") { string m = Members(r, t, true).Last(); int p = m.IndexOf(" ("); Console.WriteLine($"    {u}delegate {m.Substring(0, p)} {sh}{m.Substring(p + 1)}"); }
            else if ((t.Attributes & TypeAttributes.Interface) != 0)
            {
                var need = t.GetInterfaceImplementations().Select(x => Seen(Base(r, r.GetInterfaceImplementation(x).Interface), true)).Where(x => x != "Object").ToList();
                Console.WriteLine($"    {u}interface {sh}{(need.Count > 0 ? " requires " + string.Join(", ", need) : "")}\n    {{"); foreach (var m in Members(r, t, true)) Console.WriteLine("        " + m); Console.WriteLine("    };");
            }
            else
            {
                var has = new List<string>(); if (b.StartsWith("Windows.")) has.Add(b);
                foreach (var x in t.GetInterfaceImplementations()) { var ii = r.GetInterfaceImplementation(x); string nn = Seen(Base(r, ii.Interface), true); if (nn == "Object") continue; bool def = ii.GetCustomAttributes().Any(c => AttributeName(r, r.GetCustomAttribute(c)).EndsWith("DefaultAttribute")); has.Add((def ? "[default] " : "") + nn); }
                Console.WriteLine($"    {((t.Attributes & TypeAttributes.Sealed) == 0 ? "unsealed " : "")}runtimeclass {sh}{(has.Count > 0 ? " : " + string.Join(", ", has) : "")} {{ }};");
            }
            Console.WriteLine("}");
        }
    }
}
