#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# wcf-prepare.py REFERENCESOURCE OUT TEXTS.resx...: makes Microsoft's WCF ready to be built for nisse's Mono (ledger N-927t). The code is the part of .NET Framework that Microsoft has opened (MIT) and that
# Mono carries; here it gets the texts, as far as they were opened (the others are from Microsoft's WCF for newer versions of .NET, or made from their names), and the few changes it needs on Mono.
import glob
import json
import os
import re
import shutil
import sys
import xml.etree.ElementTree as ET

ref, out, resources = sys.argv[1], sys.argv[2], sys.argv[3:]
LIBRARIES = ['System.IdentityModel', 'System.ServiceModel', 'System.ServiceModel.Channels', 'System.ServiceModel.Discovery', 'System.ServiceModel.Routing', 'System.ServiceModel.Web']
known = {}
for f in resources:
    for d in ET.parse(f).getroot().iter('data'):
        known.setdefault(d.get('name'), d.findtext('value') or '')
# the texts of the release are in the lists of the open code too, behind a semicolon
for f in sorted(glob.glob(ref + '/System.ServiceModel*/*.txt') + glob.glob(ref + '/System.IdentityModel/*.txt')):
    for k, v in re.findall(r'^;?([A-Za-z]\w*)=([^\r\n]*)', open(f, encoding='utf-8-sig', errors='replace', newline='').read(), flags=re.M):
        known.setdefault(k, v.replace('\\n', '\n').replace('\\r', '\r').replace('\\t', '\t'))


def read(f):
    return open(f, encoding='utf-8-sig', errors='replace', newline='').read().replace('\r\n', '\n')


def write(f, s):
    with open(f, 'w', encoding='utf-8', newline='') as o:
        o.write(s)


def files(lib):
    return sorted(glob.glob('%s/%s/**/*.cs' % (out, lib), recursive=True))


def code(lib):
    return ''.join(read(f) for f in files(lib))


def edit(f, pairs):
    s = read(f)
    for a, b, n in pairs:
        assert s.count(a) == n, (f, s.count(a), a[:90])
        s = s.replace(a, b)
    write(f, s)


def every(lib, pattern, to, where=''):
    """A change in all files of a library, or in those that have WHERE in them; there has to be one."""
    n = 0
    for f in files(lib):
        s = read(f)
        if where in s:
            t, k = re.subn(pattern, to, s, flags=re.M)
            n += k
            if k:
                write(f, t)
    assert n, (lib, pattern)


def text(name):
    if name in known:
        return known[name]
    words = re.sub(r'(?<=[a-z0-9])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])|_', ' ', re.sub(r'\d+$', '', name)).split()
    return ' '.join([words[0]] + [w if w.isupper() and len(w) > 1 else w.lower() for w in words[1:]]) + '.'


GET = ''' internal static string GetString(string text, params object[] args)
 {
  if (args == null || args.Length == 0) return text;
  return text.IndexOf("{0}", System.StringComparison.Ordinal) >= 0 ? string.Format(System.Globalization.CultureInfo.CurrentCulture, text, args) : text + " (" + string.Join(", ", args) + ")";
 }
'''


def texts(lib, namespace, name='SR', kind='static', get=GET):
    """The class with the texts of a library: constants, and functions where its code calls them."""
    s = code(lib)
    used = set(re.findall(r'(?<!System\.)(?<!\w)%s2?\.([A-Za-z0-9_]+)' % name.rstrip('2'), s)) if name != 'AtlasWeb' else set(re.findall(r'AtlasWeb\.([A-Za-z_]+)', s))
    used -= {'GetString', 'GetObject', 'Culture', 'Resources', 'ResourceManager', 'set_Culture', 'get_Culture'}
    called = set(re.findall(r'\b%s2?\.([A-Za-z0-9_]+)\s*\(' % name.rstrip('2'), s)) - set(re.findall(r'\b%s2?\.([A-Za-z0-9_]+)\b(?!\s*\()' % name.rstrip('2'), s))
    lines = ['// made by wcf-prepare.py', 'namespace %s { %s partial class %s {' % (namespace, kind, name)]
    for n in sorted(used):
        t = json.dumps(text(n))
        lines.append(' internal static string %s(params object[] args) { return GetString(%s, args); }' % (n, t) if n in called else ' internal const string %s = %s;' % (n, t))
    if 'SR.Culture' in s or 'SR2.Culture' in s and get:
        lines.append(' internal static System.Globalization.CultureInfo Culture { get; set; }')
    write('%s/%s/%s.nisse.cs' % (out, lib, name), '\n'.join(lines) + '\n' + get + '} }\n')
    print('%s: %d texts, %d of them from their names' % (lib, len(used), sum(n not in known for n in used)))


shutil.rmtree(out, ignore_errors=True)
for lib in LIBRARIES:
    shutil.copytree('%s/%s' % (ref, lib), '%s/%s' % (out, lib), copy_function=shutil.copyfile)

# System.ServiceModel: transactions between computers need a library that is not open
S = out + '/System.ServiceModel/System/ServiceModel/'
for n in ('WhereaboutsReader', 'WsatConfiguration', 'WsatProxy', 'WsatRegistrationHeader', 'WsatTransactionFormatter', 'WsatTransactionHeader', 'WsatTransactionInfo'):
    os.remove(S + 'Transactions/%s.cs' % n)
D = ref + '/System.Runtime.DurableInstancing/System/Runtime/'
for n in ('TransactedAsyncResult', 'TransactionHelper', 'WorkflowNamespace'):
    shutil.copyfile(D + n + '.cs', out + '/System.ServiceModel/' + n + '.cs')
every('System.ServiceModel', r'System\.ServiceModel\.SR;', 'System.SR;')
for n in ('TimeSpanOrInfiniteConverter', 'SessionIdTypeConverter'):
    f = S + 'Configuration/%s.cs' % n
    s, k = re.subn(r'InternalSR\.IncompatibleArgumentType\(([^;]*)\)\)', r'string.Format("The value has to be of the type {0} and is of {1}.", \1))', read(f))
    assert k, f
    write(f, s)
edit(S + 'Diagnostics/ServiceModelActivity.cs', [('TraceSR.GetString(TraceSR.ActivityBoundary)', '"Activity boundary."', read(S + 'Diagnostics/ServiceModelActivity.cs').count('TraceSR.GetString(TraceSR.ActivityBoundary)') or 1)])
# The original finds the handle that keeps the buffer in place inside the memory of Microsoft's runtime. Here it is a handle of its own.
edit(S + 'Channels/OverlappedContext.cs', [
 ('''            this.nativeOverlapped = this.overlapped.UnsafePack(OverlappedContext.completeCallback, this.bufferHolder);
''','''            this.nativeOverlapped = this.overlapped.UnsafePack(OverlappedContext.completeCallback, null);
''',1),
 ('''            this.pinnedHandle = GCHandle.FromIntPtr(*((IntPtr*)nativeOverlapped +
                (IntPtr.Size == 4 ? HandleOffsetFromOverlapped32 : HandleOffsetFromOverlapped64)));
            this.pinnedTarget = this.pinnedHandle.Target;
''','''            this.pinnedHandle = GCHandle.Alloc(OverlappedContext.dummyBuffer, GCHandleType.Pinned);
''',1),
 ('this.pinnedHandle.Target = this.pinnedTarget;','this.pinnedHandle.Target = buffer;',2),
 ('            this.pinnedTarget = null;\n','            this.pinnedHandle.Free();\n',1),
 ('        object pinnedTarget;\n','',1),
 ('pThis.pinnedTarget = null;','pThis.pinnedHandle.Free();',1),
 ('                    Overlapped.Free(this.nativeOverlapped);\n','                    this.pinnedHandle.Free();\n                    Overlapped.Free(this.nativeOverlapped);\n',1),
 ('            this.bufferPtr = null;\n            this.bufferHolder[0] = OverlappedContext.dummyBuffer;\n','            this.bufferPtr = null;\n            this.pinnedHandle.Target = OverlappedContext.dummyBuffer;\n            this.bufferHolder[0] = OverlappedContext.dummyBuffer;\n',1),
 ('            this.bufferPtr = null;\n            holder = OverlappedContext.dummyBuffer;\n','            this.bufferPtr = null;\n            this.pinnedHandle.Target = OverlappedContext.dummyBuffer;\n            holder = OverlappedContext.dummyBuffer;\n',1),
 ('            pThis.bufferPtr = null;\n            pThis.bufferHolder[0] = OverlappedContext.dummyBuffer;\n','            pThis.bufferPtr = null;\n            pThis.pinnedHandle.Target = OverlappedContext.dummyBuffer;\n            pThis.bufferHolder[0] = OverlappedContext.dummyBuffer;\n',2),
])

# the names of the performance counters, as the code asks for them (they are off unless the configuration of a program turns them on)
names = {}
for a, b in re.findall(r'PerformanceCounterStrings\.(\w+)\.(\w+)', code('System.ServiceModel')):
    names.setdefault(a, set()).add(b)
with open(out + '/System.ServiceModel/PerformanceCounterStrings.nisse.cs', 'w', newline='\n') as o:
    o.write('namespace System.ServiceModel.Diagnostics { static class PerformanceCounterStrings {\n')
    for a in sorted(names):
        o.write(' internal static class %s {\n'%a)
        for b in sorted(names[a]):
            t={'EndpointPerfCounters':'ServiceModelEndpoint 4.0.0.0','OperationPerfCounters':'ServiceModelOperation 4.0.0.0','ServicePerfCounters':'ServiceModelService 4.0.0.0'}.get(b) or re.sub(r'(?<=[a-z])(?=[A-Z])',' ',re.sub(r'^[ES](?=[A-Z])','',b)).replace(' Per Second',' Per Second')
            o.write('  internal const string %s = "%s";\n'%(b,t))
        o.write(' }\n')
    o.write('} }\n')
texts('System.IdentityModel', 'System')
texts('System.ServiceModel', 'System')

# the libraries beside it
texts('System.ServiceModel.Channels', 'System.ServiceModel.Channels')
every('System.ServiceModel.Discovery', r'^ *using SR2? = .*\n', '', 'namespace System.ServiceModel.Discovery.Configuration')
every('System.ServiceModel.Discovery', r'^(namespace System\.ServiceModel\.Discovery\.Configuration\s*\{)', r'\1\n    using SR = System.ServiceModel.Discovery.SR;\n    using SR2 = System.ServiceModel.Discovery.SR;')
every('System.ServiceModel.Discovery', r'(System\.)?\bServiceModel\.SR\b', 'System.SR')
texts('System.ServiceModel.Discovery', 'System.ServiceModel.Discovery')
every('System.ServiceModel.Routing', r'(System\.)?\bServiceModel\.SR\b', 'System.SR')
every('System.ServiceModel.Routing', r'^( *)using System.ServiceModel.Routing;', r'\1using System.ServiceModel.Routing;\n\1using SR = System.ServiceModel.Routing.SR;')
texts('System.ServiceModel.Routing', 'System.ServiceModel.Routing')

# System.ServiceModel.Web describes services to scripts with some classes of System.Web.Extensions
W = out + '/System.ServiceModel.Web/'
os.mkdir(W + 'Script')
for n in ('ClientProxyGenerator', 'ServicesUtilities', 'WebServiceData', 'WebServiceEnumData', 'WebServiceMethodData', 'WebServiceParameterData', 'WebServiceTypeData'):
    shutil.copyfile('%s/System.Web.Extensions/Script/Services/%s.cs' % (ref, n), W + 'Script/%s.cs' % n)
s, a = re.subn(r'        internal const string _profileServiceFileName.*?(?=        internal WebServiceData\(\) \{)', '', read(W + 'Script/WebServiceData.cs'), flags=re.S)
s, b = re.subn(r'#pragma warning disable 0436\n.*?RegisterConverters\([^\n]*\n', '', s, flags=re.S)
assert (a, b) == (1, 1)
write(W + 'Script/WebServiceData.cs', s)
every('System.ServiceModel.Web', r'JavaScriptSerializer\.SerializeInternal\(', 'new JavaScriptSerializer().Serialize(')
write(W + 'Script/glue.cs', '''// What the classes above take from the rest of ASP.NET's library (nisse, N-927t). SPDX-License-Identifier: MIT
namespace System.Web.Script.Serialization
{
	static class ObjectConverter
	{
		internal static bool IsClientInstantiatableType (Type t, JavaScriptSerializer serializer) { return t != null && !t.IsAbstract && !t.IsInterface && !t.IsArray && (t.IsValueType || t.GetConstructor (Type.EmptyTypes) != null); }
		internal static object ConvertObjectToType (object o, Type type, JavaScriptSerializer serializer) { return serializer.ConvertToType (o, type); }
	}
}
''')
s = read(W + 'SR.cs')
i = s.index('    /// <summary>\n    ///    This is a stub')
write(W + 'SR.cs', s[:i] + '''    sealed partial class SR2
    {
        internal sealed class Texts { internal string GetString(string text, CultureInfo culture) { return text; } }
        internal static readonly Texts ResourceManager = new Texts();
        internal static CultureInfo Culture { get { return null; } }
        internal static string GetString(string text, params object[] args) { return GetString(Culture, text, args); }
        internal static string GetString(CultureInfo culture, string text, params object[] args)
        {
            if (args == null || args.Length == 0) return text;
            return text.IndexOf("{0}", StringComparison.Ordinal) >= 0 ? string.Format(culture, text, args) : text + " (" + string.Join(", ", args) + ")";
        }
    }
}
''')
every('System.ServiceModel.Web', r'(System\.)?\bServiceModel\.SR\b', 'System.SR')
texts('System.ServiceModel.Web', 'System.ServiceModel', 'SR2', 'sealed', '')
texts('System.ServiceModel.Web', 'System.Web.Resources', 'AtlasWeb')
