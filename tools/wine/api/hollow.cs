// hollow.cs LIBRARY.dll...: the members of nisse's Mono that are there but throw NotImplementedException somewhere, which a list of names does not show (N-927s). For Mono's own libraries only.
// Built as refs.cs. The same lines as refs.exe writes, so that "comm -12" of both says what a program uses and does not get.
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.IO; using System.Reflection.Metadata; using System.Reflection.Metadata.Ecma335; using System.Reflection.PortableExecutable; using System.Collections.Generic;
static class P
{
    static string Name(MetadataReader m, TypeDefinitionHandle h) { var t = m.GetTypeDefinition(h); string n = m.GetString(t.Name), s = m.GetString(t.Namespace); return !t.GetDeclaringType().IsNil ? Name(m, t.GetDeclaringType()) + "+" + n : s.Length > 0 ? s + "." + n : n; }
    static void Main(string[] a)
    {
        var all = new SortedSet<string>(StringComparer.Ordinal);
        foreach (string f in a) using (var pe = new PEReader(File.OpenRead(f)))
        {
            if (!pe.HasMetadata) continue; var m = pe.GetMetadataReader(); if (!m.IsAssembly) continue; string lib = m.GetString(m.GetAssemblyDefinition().Name); var bad = new HashSet<int>();
            foreach (var h in m.MemberReferences) { var r = m.GetMemberReference(h); if (r.Parent.Kind == HandleKind.TypeReference && m.GetString(m.GetTypeReference((TypeReferenceHandle)r.Parent).Name) == "NotImplementedException") bad.Add(MetadataTokens.GetToken(h)); }
            foreach (var h in m.TypeDefinitions) if (m.GetString(m.GetTypeDefinition(h).Name) == "NotImplementedException") foreach (var c in m.GetTypeDefinition(h).GetMethods()) bad.Add(MetadataTokens.GetToken(c));
            foreach (var h in m.TypeDefinitions) foreach (var x in m.GetTypeDefinition(h).GetMethods())
            {
                var d = m.GetMethodDefinition(x); if (d.RelativeVirtualAddress == 0) continue; byte[] il = pe.GetMethodBody(d.RelativeVirtualAddress).GetILBytes();
                for (int i = 0; i + 5 <= il.Length; i++) if (il[i] == 0x73 && bad.Contains(BitConverter.ToInt32(il, i + 1))) { all.Add(lib + "\t" + Name(m, h) + "::" + m.GetString(d.Name)); break; }
            }
        }
        foreach (string s in all) Console.WriteLine(s);
    }
}
