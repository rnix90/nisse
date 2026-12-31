// refs.cs PROGRAM.exe|LIBRARY.dll...: the members of other libraries that a program of .NET is built against, from its table of references (N-927s). Nothing of its code is read.
// With compare.py: refs.exe FILE | python compare.py lacks MONO.txt says which of them nisse's Mono does not have. csc -r:System.Reflection.Metadata.dll -r:System.Collections.Immutable.dll refs.cs
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.IO; using System.Linq; using System.Reflection.Metadata; using System.Reflection.PortableExecutable; using System.Collections.Generic;
static class P
{
    static string TypeName(MetadataReader m, TypeReferenceHandle h) { var t = m.GetTypeReference(h); string n = m.GetString(t.Name); if (t.ResolutionScope.Kind == HandleKind.TypeReference) return TypeName(m, (TypeReferenceHandle)t.ResolutionScope) + "+" + n; string s = m.GetString(t.Namespace); return s.Length > 0 ? s + "." + n : n; }
    static string Library(MetadataReader m, TypeReferenceHandle h) { var t = m.GetTypeReference(h); return t.ResolutionScope.Kind == HandleKind.TypeReference ? Library(m, (TypeReferenceHandle)t.ResolutionScope) : t.ResolutionScope.Kind == HandleKind.AssemblyReference ? m.GetString(m.GetAssemblyReference((AssemblyReferenceHandle)t.ResolutionScope).Name) : "(itself)"; }
    static TypeReferenceHandle? Generic(MetadataReader m, TypeSpecificationHandle h) { var b = m.GetBlobReader(m.GetTypeSpecification(h).Signature); if (b.ReadByte() != 0x15) return null; b.ReadByte(); var e = b.ReadTypeHandle(); return e.Kind == HandleKind.TypeReference ? (TypeReferenceHandle?)e : null; }
    static void Main(string[] a)
    {
        var all = new SortedSet<string>(StringComparer.Ordinal);
        foreach (string f in a) using (var pe = new PEReader(File.OpenRead(f)))
        {
            if (!pe.HasMetadata) { Console.Error.WriteLine(f + ": not of .NET"); continue; } var m = pe.GetMetadataReader();
            foreach (var h in m.TypeReferences) all.Add(Library(m, h) + "\t" + TypeName(m, h));
            foreach (var h in m.MemberReferences) { var r = m.GetMemberReference(h); TypeReferenceHandle? t = r.Parent.Kind == HandleKind.TypeReference ? (TypeReferenceHandle)r.Parent : r.Parent.Kind == HandleKind.TypeSpecification ? Generic(m, (TypeSpecificationHandle)r.Parent) : null; if (t != null) all.Add(Library(m, t.Value) + "\t" + TypeName(m, t.Value) + "::" + m.GetString(r.Name)); }
        }
        foreach (string s in all) Console.WriteLine(s);
    }
}
