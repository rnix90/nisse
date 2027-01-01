# SPDX-License-Identifier: GPL-2.0-or-later
# midl3.py OUT.idl [--ids TABLE] [--wine INCLUDE] [--import FILE.idl]... IN.idl...: the toolkit's description of itself, written so that Wine's widl can read it (N-927t, step 2).
#   midl3.py --test            try the rules on a small description
#   midl3.py --known INCLUDE   the names Wine's own descriptions have, for describe.cs
# WinUI is described in the newer form of the language (MIDL 3.0), in which a class is written with its members and the interfaces are made from it; widl knows only the older form, with
# every interface written out. The rules are in Microsoft's documentation, "Synthesizing interfaces" in the MIDL 3.0 reference. All files become one, because they refer to each other.
#   TABLE   lines "NAME ID" with the numbers the interfaces have in Windows; one that is not in it gets a number made from its name
import os, re, sys, uuid

OWN = uuid.UUID("6f1f6a2e-3d0b-4f0e-9f57-6e6973736500")  # the space for numbers made from names
BASIC = {"Boolean": "boolean", "String": "HSTRING", "Object": "IInspectable*", "Double": "DOUBLE", "Single": "FLOAT", "Int16": "INT16", "UInt16": "UINT16", "Int32": "INT32", "UInt32": "UINT32",
         "Int64": "INT64", "UInt64": "UINT64", "UInt8": "BYTE", "Char": "WCHAR", "Guid": "GUID", "HRESULT": "HRESULT", "Windows.Foundation.HResult": "HRESULT", "Windows.Foundation.EventRegistrationToken": "EventRegistrationToken",
         "HSTRING": "HSTRING", "UINT16": "UINT16", "WCHAR": "WCHAR", "IInspectable": "IInspectable*", "INT32": "INT32", "UINT32": "UINT32", "DOUBLE": "DOUBLE", "FLOAT": "FLOAT", "boolean": "boolean", "BYTE": "BYTE",
         "INT64": "INT64", "UINT64": "UINT64", "GUID": "GUID"}
FC = "Windows.Foundation.Collections."
SHORT = {**{n: FC + n for n in ("IIterable", "IIterator", "IVector", "IVectorView", "IObservableVector", "IMap", "IMapView", "IKeyValuePair", "IObservableMap", "IMapChangedEventArgs", "VectorChangedEventHandler", "MapChangedEventHandler")},
         **{n: "Windows.Foundation." + n for n in ("IReference", "IReferenceArray", "IAsyncOperation", "IAsyncOperationWithProgress", "IAsyncActionWithProgress", "TypedEventHandler", "EventHandler", "AsyncOperationCompletedHandler")}}
# what comes with a type: a vector can be walked through, and so on
COMES_WITH = {FC + "IVector": [FC + "IVectorView", FC + "IIterable"], FC + "IVectorView": [FC + "IIterable"], FC + "IIterable": [FC + "IIterator"], FC + "IObservableVector": [FC + "IVector", FC + "VectorChangedEventHandler"],
              FC + "VectorChangedEventHandler": [], FC + "IMap": [FC + "IMapView"], "Windows.Foundation.IAsyncOperation": ["Windows.Foundation.AsyncOperationCompletedHandler"]}
DELEGATES = {FC + "VectorChangedEventHandler", FC + "MapChangedEventHandler", "Windows.Foundation.TypedEventHandler", "Windows.Foundation.EventHandler"}

TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|cpp_quote\("(?:[^"\\]|\\.)*"\)|^[ \t]*#[^\n]*|(?P<s>"(?:[^"\\]|\\.)*")|(?P<w>[A-Za-z_][\w.]*)|(?P<n>-?\d\w*(?:\.\d+)?)|(?P<p><<|[^\s])', re.S | re.M)


class Reader:
    def __init__(self, text, name):
        self.t = [m.group() for m in TOKEN.finditer(text) if m.lastgroup]
        self.i, self.name = 0, name

    def peek(self, k=0): return self.t[self.i + k] if self.i + k < len(self.t) else ""
    def next(self): self.i += 1; return self.t[self.i - 1]
    def take(self, x):
        if self.peek() == x: self.i += 1; return True
        return False
    def need(self, x):
        if not self.take(x): raise SyntaxError(f"{self.name}: wanted {x!r}, found {' '.join(self.t[max(0, self.i - 12):self.i + 6])!r}")

    def attrs(self):
        found = {}
        while self.peek() == "[" and self.peek(1) != "]":
            self.next(); depth, part = 0, []
            while True:
                x = self.next()
                if depth == 0 and x in ",]":
                    if part:
                        v = part[2:-1]
                        if v and v[0][0] == '"': found[part[0]] = v[0].strip('"'); found["id of " + v[0].strip('"')] = "".join(v[2:])  # a name can have its number behind it
                        else: found[part[0]] = "".join(v)
                    part = []
                    if x == "]": break
                    continue
                depth += (x == "(") - (x == ")"); part.append(x)
        return found

    def type(self):
        name = self.next(); args = []
        if self.take("<"):
            while True:
                args.append(self.type())
                if self.take(">"): break
                self.need(",")
        while self.take("*"): pass
        array = self.peek() == "[" and self.peek(1) == "]"
        if array: self.i += 2
        return (SHORT.get(name, name) if args else name, tuple(args), array)

    def params(self):
        self.need("("); out = []
        while not self.take(")"):
            a = self.attrs(); way = ""
            while self.peek() in ("out", "ref", "in", "const"): way += self.next() + " "
            t = self.type(); out.append((t, self.next(), way.split(), a)); self.take(",")
        return out


class Member:  # kind: property, event, method, constructor
    def __init__(self, kind, name, type, params=(), attrs=None, words=(), ro=False, block=None):
        self.kind, self.name, self.type, self.params, self.attrs, self.words, self.ro, self.block = kind, name, type, params, attrs or {}, words, ro, block


class Maker:
    def __init__(self, ids=None, values=()):
        self.ids, self.values = ids or {}, set(values)  # values: names outside of these files that are a struct or an enum
        self.enums, self.structs, self.delegates, self.interfaces, self.classes, self.contracts, self.used, self.order = {}, {}, {}, {}, {}, {}, {}, []
        self.own_ids, self.outside = [], set()

    # --- reading
    def read(self, text, name):
        r = Reader(text, name)
        while r.peek():
            if r.take("import"):
                while r.next() != ";": pass
            elif r.take("namespace"): ns = r.next(); self.namespace(r, ns)
            else: raise SyntaxError(f"{name}: {r.peek()!r} outside of a namespace")

    def namespace(self, r, ns):
        r.need("{")
        while not r.take("}"):
            if r.take("namespace"): self.namespace(r, ns + "." + r.next()); continue
            if r.take(";"): continue
            if r.take("declare"):
                r.need("{")
                while not r.take("}"): r.need("interface"); self.use(r.type()); r.need(";")
                continue
            a = r.attrs(); words = []
            while r.peek() in ("unsealed", "static", "partial", "sealed"): words.append(r.next())
            kind = r.next()
            if kind == "delegate":
                back = r.type(); n = ns + "." + r.next(); self.delegates[n] = (a, back, r.params()); self.take_end(r); continue
            n = ns + "." + r.next()
            if kind == "apicontract": self.contracts[n] = a.get("contractversion", "1"); r.need("{"); r.need("}")
            elif kind == "attribute": self.skip(r)
            elif kind == "enum":
                if r.take(":"): r.next()
                r.need("{"); vals = []
                while not r.take("}"):
                    r.attrs(); v = r.next(); num = []
                    if r.take("="):
                        while r.peek() not in (",", "}"): num.append(r.next())
                    vals.append((v, " ".join(num))); r.take(",")
                self.enums[n] = (a, vals)
            elif kind == "struct":
                r.need("{"); f = []
                while not r.take("}"):
                    r.attrs(); t = r.type()
                    while True:
                        f.append((t, r.next()))
                        if not r.take(","): break
                    r.need(";")
                self.structs[n] = (a, f)
            elif kind == "interface":
                needs = []
                if r.take("requires") or r.take(":"):
                    while True:
                        r.attrs(); needs.append(r.type())
                        if not r.take(","): break
                if r.take(";"): continue
                self.interfaces[n] = (a, needs, self.members(r, n)); self.order.append(n)
            elif kind == "runtimeclass":
                if r.take(";"): continue
                bases = []
                if r.take(":"):
                    while True:
                        b = r.attrs(); bases.append((r.type(), b))
                        if not r.take(","): break
                if r.take(";"): body = []
                else: body = self.members(r, n)
                self.classes[n] = (a, words, bases, body)
            else: raise SyntaxError(f"{r.name}: {kind!r} in {ns}")
            self.take_end(r)

    def take_end(self, r): r.take(";")

    def skip(self, r):
        r.need("{"); d = 1
        while d: x = r.next(); d += (x == "{") - (x == "}")

    def members(self, r, owner, block=None):
        r.need("{"); out = []; short = owner.rsplit(".", 1)[-1]
        while not r.take("}"):
            if r.take(";"): continue
            a = r.attrs()
            if r.peek() == "{": out += self.members(r, owner, a); continue
            words = []
            while r.peek() in ("static", "protected", "overridable", "event", "unsealed"): words.append(r.next())
            if r.peek() == short and r.peek(1) == "(":
                r.next(); out.append(Member("constructor", a.get("method_name", "CreateInstance"), None, r.params(), a, words, block=block)); r.need(";"); continue
            if r.take("void"): t = None
            else: t = r.type()
            while True:
                n = r.next()
                if "event" in words: out.append(Member("event", n, t, (), a, words, block=block))
                elif r.peek() == "(": out.append(Member("method", a.get("method_name", n), t, r.params(), dict(a, was=n), words, block=block))
                else:
                    ro = False
                    if r.take("{"):
                        got = []
                        while not r.take("}"):
                            x = r.next()
                            if x in ("get", "set"): got.append(x)
                        ro = "set" not in got
                    out.append(Member("property", n, t, (), a, words, ro, block))
                if not r.take(","): break
            r.need(";")
        return out

    # --- types
    def value(self, n): return n in self.enums or n in self.structs or n in self.values

    def use(self, t):
        name, args, _ = t
        for x in args: self.use(x)
        if args:
            key = (name, args)
            if key in self.used: return
            self.used[key] = True
            for c in COMES_WITH.get(name, []): self.use((c, args, False))
        elif name not in BASIC and not any(name in d for d in (self.enums, self.structs, self.delegates, self.interfaces, self.classes)): self.outside.add(name)

    def of_delegates(self, args): return any(n in self.delegates or self.of_delegates(more) for n, more, _ in args)

    def idl(self, t):
        name, args, _ = t
        if args: return f"{name}<{', '.join(self.idl(a) for a in args)}>*"
        return BASIC.get(name) or (name if self.value(name) else name + "*")

    def returned(self, t, name="result"):
        self.use(t)
        if t[2]: return [f"[out] UINT32* {name}Size", f"[out, size_is(, *{name}Size), retval] {self.idl(t)}** {name}"]
        return [f"[out, retval] {self.idl(t)}* {name}"]

    def given(self, params):
        out = []
        for t, n, way, _ in params:
            self.use(t); ty = self.idl(t); n = {"interface": "interface_", "default": "default_", "string": "string_", "handle": "handle_", "object": "object_", "version": "version_", "source": "source", "ref": "ref_"}.get(n, n)
            if t[2] and "out" in way: out += [f"[out] UINT32* {n}Size", f"[out, size_is(, *{n}Size)] {ty}** {n}"]
            elif t[2] and "ref" in way and "const" not in way: out += [f"[in] UINT32 {n}Size", f"[out, size_is({n}Size)] {ty}* {n}"]
            elif t[2]: out += [f"[in] UINT32 {n}Size", f"[in, size_is({n}Size)] {ty}* {n}"]
            else: out.append(f"[{'out' if 'out' in way else 'in'}] {ty}{'*' if 'out' in way else ''} {n}")
        return out

    def methods(self, members, composed=None):
        out = []; names = {}
        for m in members: names[m.attrs.get("was")] = names.get(m.attrs.get("was"), 0) + 1
        for m in members:
            if m.kind == "property":
                out.append(f"[propget] HRESULT {m.name}({', '.join(self.returned(m.type, 'value'))});")
                if not m.ro: out.append(f"[propput] HRESULT {m.name}({', '.join(self.given([(m.type, 'value', [], {})]))});")
            elif m.kind == "event":
                self.use(m.type)
                out += [f"[eventadd] HRESULT {m.name}([in] {self.idl(m.type)} handler, [out, retval] EventRegistrationToken* token);", f"[eventremove] HRESULT {m.name}([in] EventRegistrationToken token);"]
            elif m.kind == "constructor":
                p = self.given(m.params)
                if composed[1]: p += ["[in] IInspectable* baseInterface", "[out] IInspectable** innerInterface"]
                out.append(f"HRESULT {m.name}({', '.join(p + [f'[out, retval] {composed[0]}* instance'])});")
            else:
                a = f'[overload("{m.attrs["was"]}")] ' if names[m.attrs["was"]] > 1 else ""
                if a and "default_overload" in m.attrs: a = a[:-2] + ", default_overload] "
                out.append(f"{a}HRESULT {m.name}({', '.join(self.given(m.params) + (self.returned(m.type) if m.type else []))});")
        return out

    # --- making
    def id(self, name, attrs=None):
        if name in self.ids: return self.ids[name]
        if attrs and attrs.get("uuid"): return attrs["uuid"].lower()
        self.own_ids.append(name); return str(uuid.uuid5(OWN, name))

    def make(self, imports):
        bodies = {}  # interface -> (attrs, owner or None, needs, methods)
        for n, (a, needs, ms) in self.interfaces.items(): bodies[n] = (a, None, needs, self.methods(ms))
        classes = []
        for n, (a, words, bases, ms) in self.classes.items():
            ns, short = n.rsplit(".", 1); base = None; has = []; default = None; extra = []; sealed = "unsealed" not in words
            for (t, b) in bases:
                if not t[1] and (t[0] in self.classes or not re.match(r"I[A-Z]", t[0].rsplit(".", 1)[-1])): base = t[0]; self.use(t)
                else: self.use(t); has.append(self.idl(t).rstrip("*")); default = has[-1] if "default" in b else default
            blocks = []
            for m in ms:
                if not any(m.block is x for x in blocks): blocks.append(m.block)
            if None not in blocks: blocks.insert(0, None)
            # a block of a later contract makes interfaces with the next number (IThing2), and blocks of one contract make one
            def since(b): x = re.findall(r"\d+", str(b.get("contract", ""))); return int(x[-1]) if x and "feature" not in b else None
            later = {}
            for b in blocks:
                if b is not None and since(b): later.setdefault(since(b), []).append(b)
            groups = [[None]] + [later[v] for v in sorted(later)] + [[b] for b in blocks if b is not None and not since(b)]; number = {}
            for group_ in groups:
                b = group_[0]; mine = [m for m in ms if any(m.block is x for x in group_)]; attrs_ = {k: v for x in reversed(group_) for k, v in (x or a).items()}; get = attrs_.get
                def group(f): return [m for m in mine if f(m.words, m.kind)]
                plain = group(lambda w, k: k != "constructor" and not {"static", "protected", "overridable"} & set(w))
                def named(key, usual):
                    number[usual] = number.get(usual, 0) + 1
                    return get(key) or f"{ns}.I{short}{usual}" + ("" if b is None else str(number[usual]) if since(b) and number[usual] > 1 else "" if since(b) else "Feature_" + get("feature", "").replace("Feature_", ""))
                if plain or (b is None and "default_interface" in a) or (b is not None and not since(b) and "interface_name" in b) or (b is None and not has and [m for m in ms if "static" not in m.words]):
                    i = named("interface_name", ""); bodies[i] = ({"uuid": get("id of " + i, "")}, n, [], self.methods(plain)); (has.insert(0, i) if b is None else has.append(i))
                    if b is None and not default: default = i
                for words_, key, usual, mark in (("protected", "protected_name", "Protected", "protected"), ("overridable", "overridable_name", "Overrides", "overridable")):
                    g = group(lambda w, k: words_ in w and k != "constructor")
                    if g: i = named(key, usual); bodies[i] = ({"uuid": get("id of " + i, "")}, n, [], self.methods(g)); has.append(f"[{mark}] {i}" if mark == "protected" else i)  # widl has no word for "overridable"
                g = group(lambda w, k: "static" in w)
                if g: i = named("static_name", "Statics"); bodies[i] = ({"uuid": get("id of " + i, "")}, n, [], self.methods(g)); extra.append(f"static({i}, CONTRACT)")
                makers = group(lambda w, k: k == "constructor")
                if sealed and [m for m in makers if not m.params]: extra.append("activatable(CONTRACT)")
                if sealed: makers = [m for m in makers if m.params]
                if makers or get("constructor_name") or (b is None and not sealed and not [m for m in ms if m.kind == "constructor" and (m.block is None or since(m.block))]):
                    i = named("constructor_name", "Factory"); bodies[i] = ({"uuid": get("id of " + i, "")}, n, [], self.methods(makers, (n + "*", not sealed))[:])
                    extra.append(f"activatable({i}, CONTRACT)" if sealed else f"composable({i}, {'protected' if [m for m in makers if 'protected' in m.words] or not makers else 'public'}, CONTRACT)")
            if not ms and f"{ns}.I{short}Statics" in self.interfaces: extra.append(f"static({ns}.I{short}Statics, CONTRACT)")    # as describe.cs writes them: the interface on its own
            if not default and has: default = has[0]
            classes.append((n, base, has, default, extra))
        for n, (a, back, ps) in self.delegates.items(): self.delegates[n] = (a, back, ps, self.given(ps) + ([] if back[0] == "void" else self.returned(back)))
        out = ["// made by tools/wine/xaml/midl3.py", "#ifdef __WIDL__", "#pragma winrt ns_prefix", "#endif"] + [f'import "{i}";' for i in imports]
        out += ['cpp_quote("#pragma push_macro(\\"GetCurrentTime\\")")', 'cpp_quote("#undef GetCurrentTime")']
        spaces = {}
        def put(n, lines): spaces.setdefault(n.rsplit(".", 1)[0], []).extend(lines)
        def flush():
            for ns, lines in spaces.items():
                if lines: out.append(f"namespace {ns} {{"); out.extend("    " + x for x in lines); out.append("}")
            spaces.clear()
        for n, v in self.contracts.items(): put(n, [f"[contractversion({v}.0)] apicontract {n.rsplit('.', 1)[1]} {{}};"])
        flush()
        contract = next((c for c in self.contracts if c.endswith("WinUIContract")), next(iter(self.contracts), "Windows.UI.Xaml.WinUIContract")); version = contract + ", 1.0"
        for kind, all_ in (("enum", self.enums), ("struct", self.structs)):
            for n in all_: x = n.rsplit(".", 1)[1]; put(n, [f"typedef {kind} {x} {x};"])
        flush()
        for n, (a, vals) in self.enums.items():
            flags = "flags" in a; put(n, [f"[contract({version}){', flags' if flags else ''}] enum {n.rsplit('.', 1)[1]} {{ " + ", ".join(v + (f" = {x}" if x else "") for v, x in vals) + " };"])
        flush(); done = set()
        def struct(n):
            if n in done: return
            done.add(n)
            for t, _ in self.structs[n][1]:
                self.use(t)
                if t[0] in self.structs: struct(t[0])
            put(n, [f"[contract({version})] struct {n.rsplit('.', 1)[1]} {{ " + " ".join(f"{self.idl(t)} {f};" for t, f in self.structs[n][1]) + " };"]); flush()
        for n in bodies: put(n, [f"interface {n.rsplit('.', 1)[1]};"])
        for n in self.classes: put(n, [f"runtimeclass {n.rsplit('.', 1)[1]};"])
        flush()
        for n in self.structs: struct(n)
        # the same type with other contents, each after what it is made of
        made = {False: [], True: []}
        for name, args in self.used:
            if name.endswith(".IReference") and (args[0][0] in self.delegates or args[0][0].endswith("EventHandler")): continue  # a boxed delegate: named by the description, used by nobody, and widl writes its name wrong
            made[self.of_delegates(args)].append(f"        interface {self.idl((name, args, False))[:-1]};")
        flush()
        def declare(all_):
            if all_: out.extend(["namespace Windows.Foundation {", "    declare {"] + list(dict.fromkeys(all_)) + ["    }", "}"])
        # a delegate may be told such a type, and such a type may be made of a delegate
        declare(made[False])
        for n, (a, back, ps, text) in self.delegates.items(): put(n, [f"[contract({version}), uuid({self.id(n, a)})] delegate HRESULT {n.rsplit('.', 1)[1]}({', '.join(text)});"])
        flush()
        declare(made[True])
        for n, (a, owner, needs, ms) in bodies.items():
            for t in needs: self.use(t)
            needs = " requires " + ", ".join(self.idl(t).rstrip("*") for t in needs) if needs else ""
            put(n, [f"[contract({version}), uuid({self.id(n, a)}){f', exclusiveto({owner})' if owner else ''}] interface {n.rsplit('.', 1)[1]} : IInspectable{needs}", "{"] + ["    " + m for m in ms] + ["}"])
        for n, base, has, default, extra in classes:
            put(n, [f"[contract({version}), marshaling_behavior(agile){''.join(', ' + e.replace('CONTRACT', version) for e in extra)}] runtimeclass {n.rsplit('.', 1)[1]}{' : ' + base if base else ''}", "{"] +
                [("    [default] " if h == default else "    " + (h[:h.index("]") + 2] if h[0] == "[" else "")) + "interface " + h.split("] ")[-1] + ";" for h in has] + ["}"])
        flush(); out.append('cpp_quote("#pragma pop_macro(\\"GetCurrentTime\\")")')
        return "\n".join(out) + "\n"


def described(folder):
    """every type in Wine's own descriptions: full name -> (file, whether it is a struct or an enum)"""
    found = {}
    for f in sorted(os.listdir(folder)):
        if not f.startswith(("windows.", "microsoft.")) or not f.endswith(".idl"): continue
        spaces = []; depth = 0
        text = re.sub(r"//[^\n]*|/\*.*?\*/", "", open(os.path.join(folder, f), errors="replace").read(), flags=re.S)
        for m in re.finditer(r"\bnamespace\s+([\w.]+)\s*\{|\b(struct|enum|interface|runtimeclass|delegate\s+\w+)\s+(\w+)\s*(?=[\[:({\n])|[{}]", text):
            if m[1]: spaces.append((depth, m[1])); depth += 1
            elif m[3]: found.setdefault(".".join(x for _, x in spaces) + "." + m[3], (f, m[2] in ("struct", "enum")))
            elif m[0] == "{": depth += 1
            else:
                depth -= 1
                if spaces and spaces[-1][0] == depth: spaces.pop()
    return found


def test():
    m = Maker({"A.B.IThing": "11111111-2222-3333-4444-555555555555"}, {"Windows.Foundation.Size"})
    m.read('''#include "x.h"
import "other.idl";
cpp_quote("#if 0")
namespace A.B {
 [contractversion(12)] apicontract WinUIContract{};
 [contract(A.B.WinUIContract, 1)] [flags] enum Kind { None, All = 0xFFFFFFFF, };
 [contract(A.B.WinUIContract, 1)] delegate void Told(Object sender, A.B.Thing e);
 interface IAloneStatics { void Do(); }; runtimeclass Alone { };
 delegate void Many(Windows.Foundation.Collections.IIterable<A.B.Thing> all, Windows.Foundation.IReference<A.B.Kind> k);
 interface IShape requires A.B.IOther { Int32[] Sides(); String Name{ get; }; };
 [constructor_name("A.B.IBaseFactory")] [default_interface] unsealed runtimeclass Base : A.B.IShape { };
 [contract(A.B.WinUIContract, 1)] unsealed runtimeclass Thing : A.B.Base
 {
  [method_name("CreateInstance")] Thing();
  Double Width; Windows.Foundation.Size Size{ get; };
  event A.B.Told Said;
  event Windows.Foundation.EventHandler<Object> Opened; event Windows.Foundation.EventHandler<IInspectable> Shut;
  [method_name("PutTwo")] void Put(A.B.Kind k, Object o);
  [method_name("PutOne"), default_overload] void Put(Object o);
  static A.B.Base Common{ get; };
  protected Boolean Inner;
  overridable void OnPut(Windows.Foundation.Collections.IVector<A.B.Thing> all);
  [feature(Feature_X)] [interface_name("A.B.IThingFeature_X", 22222222-2222-3333-4444-555555555555)] { Boolean New; }
 };
 runtimeclass Closed { Closed(); Closed(String s); Int32 N; };
 runtimeclass Tools { static void Do(); };
 [contract(A.B.WinUIContract, 1)] unsealed runtimeclass Aged { Int32 One; static void First();
  [contract(A.B.WinUIContract, 4)] { Int32 Four; static void Fourth(); }
  [contract(A.B.WinUIContract, 2)] { Int32 Two; }
  [contract(A.B.WinUIContract, 4)] { Int32 AlsoFour; }
  [contract(A.B.WinUIContract, 12)] [feature(Feature_X)] [interface_name("A.B.IAgedFeature_X")] [constructor_name("A.B.IAgedFactoryFeature_X")] { [method_name("CreateIt")] Aged(Int32 n); } };
}''', "test")
    text = m.make(["inspectable.idl"]); flat = re.sub(r"\s+", " ", text)
    for want in ["enum Kind { None, All = 0xFFFFFFFF };", "delegate HRESULT Told([in] IInspectable* sender, [in] A.B.Thing* e);", "uuid(11111111-2222-3333-4444-555555555555), exclusiveto(A.B.Thing)] interface IThing : IInspectable",
                 "[propget] HRESULT Width([out, retval] DOUBLE* value); [propput] HRESULT Width([in] DOUBLE value);", "[propget] HRESULT Size([out, retval] Windows.Foundation.Size* value);",
                 "[eventadd] HRESULT Said([in] A.B.Told* handler, [out, retval] EventRegistrationToken* token);", '[overload("Put")] HRESULT PutTwo([in] A.B.Kind k, [in] IInspectable* o);',
                 '[overload("Put"), default_overload] HRESULT PutOne([in] IInspectable* o);', "interface IThingStatics : IInspectable { [propget] HRESULT Common([out, retval] A.B.Base** value); }",
                 "interface IThingProtected : IInspectable { [propget] HRESULT Inner(", "HRESULT OnPut([in] Windows.Foundation.Collections.IVector<A.B.Thing*>* all);", "uuid(22222222-2222-3333-4444-555555555555), exclusiveto(A.B.Thing)] interface IThingFeature_X : IInspectable { [propget] HRESULT New(",
                 "HRESULT CreateInstance([in] IInspectable* baseInterface, [out] IInspectable** innerInterface, [out, retval] A.B.Thing** instance);", "composable(A.B.IThingFactory, public,", "composable(A.B.IBaseFactory, protected,",
                 "interface IBaseFactory : IInspectable { }", "runtimeclass Thing : A.B.Base { [default] interface A.B.IThing; [protected] interface A.B.IThingProtected; interface A.B.IThingOverrides; interface A.B.IThingFeature_X; }",
                 "HRESULT CreateInstance([in] HSTRING s, [out, retval] A.B.Closed** instance);", "activatable(A.B.WinUIContract, 1.0), activatable(A.B.IClosedFactory,", "HRESULT Sides([out] UINT32* resultSize, [out, size_is(, *resultSize), retval] INT32** result);",
                 "interface Windows.Foundation.Collections.IIterator<A.B.Thing*>;", "interface IShape : IInspectable requires A.B.IOther", "static(A.B.IToolsStatics, A.B.WinUIContract, 1.0)] runtimeclass Tools { }", "static(A.B.IAloneStatics, A.B.WinUIContract, 1.0)] runtimeclass Alone { }",
                 "interface IAged2 : IInspectable { [propget] HRESULT Two(", "interface IAged3 : IInspectable { [propget] HRESULT Four(", "HRESULT AlsoFour([in] INT32 value); }", "interface IAgedStatics2 : IInspectable { HRESULT Fourth(); }",
                 "interface IAgedFeature_X : IInspectable { }", "interface IAgedFactory : IInspectable { }", "interface IAgedFactoryFeature_X : IInspectable { HRESULT CreateIt("]:
        assert want in flat, f"not there: {want}\n{text}"
    assert text.index("interface Windows.Foundation.Collections.IIterable<A.B.Thing*>;") < text.index("delegate HRESULT Many("), "a delegate before what it is told"
    assert "ITools " not in flat
    assert text.count("  interface Windows.Foundation.EventHandler<IInspectable*>;") == 1, "declared twice: widl only finishes the last one"
    print("PASS")


def main(args):
    out = args.pop(0); wine = {}; ids = {}; values = {FC + "CollectionChange"}; imports = []; files = []
    while args:
        x = args.pop(0)
        if x == "--ids": ids = dict(line.split()[:2] for line in open(args.pop(0)) if line.strip() and line[0] != "#")
        elif x == "--wine": wine = described(args.pop(0)); values |= {n for n, (f, v) in wine.items() if v}
        elif x == "--import": imports.append(args.pop(0))
        else: files.append(x)
    m = Maker(ids, values)
    for f in files: m.read(open(f, encoding="latin-1").read(), os.path.basename(f))
    text = m.make(imports + ["@"]); mine = {**m.enums, **m.structs, **m.delegates, **m.interfaces, **m.classes}; need = sorted(m.outside - set(mine))
    text = text.replace('import "@";\n', "".join(f'import "{f}";\n' for f in sorted({wine[n][0] for n in need if n in wine} - set(imports)))); open(out, "w", newline="\n").write(text)
    print(f"{len(m.enums)} enums, {len(m.structs)} structs, {len(m.delegates)} delegates, {len(m.classes)} classes, {text.count(' : IInspectable')} interfaces, {len(m.used)} generic types; {len(m.own_ids)} numbers made from names")
    print("nobody describes:", " ".join(n for n in need if n not in wine))


if __name__ == "__main__":
    if sys.argv[1:] == ["--test"]: test()
    elif sys.argv[1] == "--known": print("\n".join(("value " if v else "") + n for n, (f, v) in described(sys.argv[2]).items()))
    else: main(sys.argv[1:])
