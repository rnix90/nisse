// SPDX-License-Identifier: LGPL-2.1-or-later
// xmldom.cpp: XML documents as Windows.Data.Xml.Dom gives them to programs (N-927t; iCUE's installer makes one).
// Build: x86_64-w64-mingw32-g++ -static xmldom.cpp -o xmldom.exe -lruntimeobject -lole32
#include <stdio.h>
#include <string>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <activation.h>
#include <windows.foundation.h>
#include <windows.data.xml.dom.h>
using namespace ABI::Windows::Data::Xml::Dom;
using ABI::Windows::Foundation::IPropertyValue;

struct S { HSTRING h = nullptr; S() {} S(const wchar_t *s) { WindowsCreateString(s, (UINT32)wcslen(s), &h); } ~S() { WindowsDeleteString(h); } operator HSTRING() const { return h; } HSTRING *out() { WindowsDeleteString(h); h = nullptr; return &h; } };
template <typename T> struct P
{
    T *p = nullptr; P() {} P(const P &o) : p(o.p) { if (p) p->AddRef(); } ~P() { if (p) p->Release(); } T *operator->() const { return p; } operator T *() const { return p; } T **out() { if (p) p->Release(); p = nullptr; return &p; }
    template <typename F> explicit P(F *from) { if (from) from->QueryInterface(__uuidof(T), (void **)&p); }
};
static std::string shown(HSTRING h)
{
    UINT32 n; const wchar_t *s = WindowsGetStringRawBuffer(h, &n); std::string out = h ? "'" : "(none)"; char one[12];
    for (UINT32 i = 0; i < n; i++) { if (s[i] >= 32 && s[i] < 127) out += (char)s[i]; else if (s[i] == '\n') out += "\\n"; else if (s[i] == '\r') out += "\\r"; else if (s[i] == '\t') out += "\\t"; else { snprintf(one, sizeof one, "\\x%04x", s[i]); out += one; } }
    return h ? out + "'" : out;
}
static std::string boxed(IInspectable *one)
{
    if (!one) return "nothing"; P<IPropertyValue> v(one); if (!v) return "not a value"; ABI::Windows::Foundation::PropertyType type; S s; v->get_Type(&type); char number[16]; snprintf(number, sizeof number, "%d:", type); v->GetString(s.out()); return number + shown(s);
}
static std::string kind(IInspectable *one) { if (!one) return "nothing"; S s; one->GetRuntimeClassName(s.out()); std::string n = shown(s); return n.compare(0, 22, "'Windows.Data.Xml.Dom.") ? n : n.substr(22, n.size() - 23); }
static std::string xml(IInspectable *one) { P<IXmlNodeSerializer> s(one); S t; if (!s) return "no serializer"; HRESULT hr = s->GetXml(t.out()); char e[16] = ""; if (hr) snprintf(e, sizeof e, "%08lx ", hr); return e + shown(t); }
static std::string inner(IInspectable *one) { P<IXmlNodeSerializer> s(one); S t; if (!s) return "no serializer"; HRESULT hr = s->get_InnerText(t.out()); char e[16] = ""; if (hr) snprintf(e, sizeof e, "%08lx ", hr); return e + shown(t); }
#define say(...) (printf(__VA_ARGS__), fflush(stdout))
static void tree(IXmlNode *node, int depth)
{
    NodeType type; S name; P<IInspectable> value, local, space, prefix; boolean has = 9; P<IXmlNodeList> list; P<IXmlNamedNodeMap> map; UINT32 n = 99, m = 99; HRESULT a, b;
    node->get_NodeType(&type); node->get_NodeName(name.out()); node->get_NodeValue(value.out()); a = node->get_LocalName(local.out()); b = node->get_NamespaceUri(space.out()); node->get_Prefix(prefix.out()); node->HasChildNodes(&has);
    HRESULT c = node->get_ChildNodes(list.out()), d = node->get_Attributes(map.out()); if (list.p) list->get_Length(&n); if (map.p) map->get_Length(&m);
    say("%*s%s type %d name %s value %s local %lx %s space %lx %s prefix %s children %d %lx %u attributes %lx %d\n", depth * 2, "", kind(node).c_str(), type, shown(name).c_str(), boxed(value).c_str(), a, boxed(local).c_str(), b, boxed(space).c_str(), boxed(prefix).c_str(), has, c, n, d, map.p ? (int)m : -1);
    for (UINT32 i = 0; map.p && i < m; i++) { P<IXmlNode> one; map->Item(i, one.out()); if (one.p) tree(one, depth + 2); }
    P<IXmlNode> child; for (node->get_FirstChild(child.out()); child.p;) { tree(child, depth + 1); P<IXmlNode> next; child->get_NextSibling(next.out()); child = P<IXmlNode>(next.p); child.p = next.p; if (next.p) next.p->AddRef(); }
}
static IXmlDocument *fresh(const wchar_t *text, HRESULT *hr = nullptr)
{
    P<IInspectable> one; HRESULT made = RoActivateInstance(S(L"Windows.Data.Xml.Dom.XmlDocument"), one.out()); if (FAILED(made)) { say("no document: %08lx\n", made); exit(1); }
    P<IXmlDocument> doc(one.p); P<IXmlDocumentIO> io(one.p); HRESULT got = text ? io->LoadXml(S(text)) : S_OK; if (hr) *hr = got; else if (got) say("load %08lx\n", got); doc->AddRef(); return doc;
}
static void has(const char *what, IInspectable *one)
{
    static const struct { const char *name; GUID id; } all[] = {
#define one(n) { #n, __uuidof(n) }
        one(IXmlNode), one(IXmlNodeSerializer), one(IXmlNodeSelector), one(IXmlDocument), one(IXmlDocumentIO), one(IXmlDocumentIO2), one(IXmlElement), one(IXmlAttribute), one(IXmlCharacterData), one(IXmlText), one(IXmlComment), one(IXmlCDataSection), one(IXmlProcessingInstruction),
        one(IXmlDocumentFragment), one(IXmlDocumentType), one(IXmlEntityReference), one(IDtdEntity), one(IDtdNotation), one(IXmlNodeList), one(IXmlNamedNodeMap), one(IAgileObject),
#undef one
        { "view", { 0x139d959e, 0xe7b5, 0x5cb6, { 0xa5, 0x96, 0x4b, 0x54, 0x44, 0x78, 0xda, 0x9b } } }, { "iterable", { 0xf1146ffc, 0x8c92, 0x56e8, { 0x93, 0xf1, 0x71, 0x1f, 0x86, 0x72, 0x26, 0x33 } } }, { "marshal", __uuidof(IMarshal) } };
    int trust = -1; say("%s: %s", what, kind(one).c_str()); if (!one) { say("\n"); return; } one->GetTrustLevel((TrustLevel *)&trust); say(" trust %d:", trust);
    for (auto &i : all) { P<IUnknown> got; if (SUCCEEDED(one->QueryInterface(i.id, (void **)got.out()))) say(" %s", i.name); } say("\n");
}
template <typename T> static P<IXmlNode> node(T *one) { return P<IXmlNode>(one); }

static const wchar_t page[] = L"<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n<!-- first -->\r\n<?go fast?>\r\n<all xmlns=\"urn:one\" xmlns:p=\"urn:two\" a=\"1\" p:b=\"two &amp; &lt;\">\r\n  <p:in>text &gt; \x00e9</p:in>\r\n  <in/>\r\n  <in id=\"x\">a<![CDATA[<raw>]]>b<!--c--></in>   <last>  </last>\r\n</all>\r\n";

static void documents()
{
    P<IXmlDocument> doc; *doc.out() = fresh(nullptr); P<IXmlElement> root; has("document", doc); say("empty: %s text %s element %08lx %s\n", xml(doc).c_str(), inner(doc).c_str(), doc->get_DocumentElement(root.out()), kind(root).c_str()); tree(node(doc.p), 0);
    *doc.out() = fresh(page); say("page: %s\ntext: %s\n", xml(doc).c_str(), inner(doc).c_str()); tree(node(doc.p), 0);
    S uri; HRESULT hr = doc->get_DocumentUri(uri.out()); say("uri %08lx %s\n", hr, shown(uri).c_str());
    P<IXmlDomImplementation> imp; doc->get_Implementation(imp.out()); say("implementation %s", kind(imp).c_str()); const wchar_t *features[] = { L"XML", L"xml", L"DOM", L"MS-DOM", L"HTML", L"" };
    for (auto f : features) for (auto v : { L"1.0", L"2.0", L"" }) { boolean yes = 9; P<IInspectable> box; P<ABI::Windows::Foundation::IPropertyValueStatics> make; RoGetActivationFactory(S(L"Windows.Foundation.PropertyValue"), __uuidof(ABI::Windows::Foundation::IPropertyValueStatics), (void **)make.out()); make->CreateString(S(v), box.out()); hr = imp->HasFeature(S(f), box, &yes); say(" %lx:%d", hr, yes); } say("\n");
    const wchar_t *bad[] = { L"", L" ", L"<a>", L"<a></b>", L"text", L"<a/><b/>", L"<a b=1/>", L"<a>&what;</a>", L"<!DOCTYPE a><a/>", L"<!DOCTYPE a [<!ENTITY e 'x'>]><a>&e;</a>", L"<a>\x1</a>", L"<p:a/>", L"\xfeff<a/>", L"<?xml version='1.0' encoding='windows-1252'?><a>\x20ac</a>", L" <a/>", L"<a  b = 'x\ty\nz'  />" };
    for (auto b : bad) { *doc.out() = fresh(L"<old/>"); P<IXmlDocumentIO> io(doc.p); hr = io->LoadXml(S(b)); say("load %s: %08lx %s\n", shown(S(b)).c_str(), hr, xml(doc).c_str()); }
}
static void settings()
{
    P<IInspectable> one; HRESULT hr = RoActivateInstance(S(L"Windows.Data.Xml.Dom.XmlLoadSettings"), one.out()); P<IXmlLoadSettings> s(one.p); has("settings", one); if (!s) { say("none %08lx\n", hr); return; } UINT32 depth = 77; boolean a = 9, b = 9, c = 9, d = 9;
    s->get_MaxElementDepth(&depth); s->get_ProhibitDtd(&a); s->get_ResolveExternals(&b); s->get_ValidateOnParse(&c); s->get_ElementContentWhiteSpace(&d); say("settings: depth %u no dtd %d externals %d validate %d space %d\n", depth, a, b, c, d);
    const wchar_t *dtd = L"<!DOCTYPE a [<!ELEMENT a (b*)><!ELEMENT b (#PCDATA)><!ATTLIST b id ID #IMPLIED more CDATA 'given'><!ENTITY e 'x'><!NOTATION n SYSTEM 'n.exe'><!ENTITY pic SYSTEM 'p.gif' NDATA n>]>\n<a>\n <b id='q'>&e;</b>\n</a>";
    for (int i = 0; i < 4; i++)
    {
        P<IXmlDocument> doc; *doc.out() = fresh(nullptr); P<IXmlDocumentIO> io(doc.p); s->put_ProhibitDtd(i == 0); s->put_ElementContentWhiteSpace(i == 2); s->put_ValidateOnParse(i == 3); hr = io->LoadXmlWithSettings(S(dtd), s); say("with a dtd, %d: %08lx %s\n", i, hr, xml(doc).c_str()); if (hr || i == 3) continue; tree(node(doc.p), 0);
        P<IXmlDocumentType> type; doc->get_Doctype(type.out()); has("doctype", type); if (type.p) { S name; P<IXmlNamedNodeMap> entities, notations; UINT32 n = 99, m = 99; type->get_Name(name.out()); type->get_Entities(entities.out()); type->get_Notations(notations.out()); if (entities.p) entities->get_Length(&n); if (notations.p) notations->get_Length(&m); say("doctype %s, %u entities, %u notations\n", shown(name).c_str(), n, m);
            P<IXmlNode> e, o; if (n && entities.p) for (UINT32 k = 0; k < n; k++) { entities->Item(k, e.out()); has("entity", e); P<IDtdEntity> t(e.p); if (t) { P<IInspectable> x, y, z; t->get_PublicId(x.out()); t->get_SystemId(y.out()); t->get_NotationName(z.out()); say(" %s %s %s\n", boxed(x).c_str(), boxed(y).c_str(), boxed(z).c_str()); } } if (m && notations.p) { notations->Item(0, o.out()); has("notation", o); P<IDtdNotation> t(o.p); if (t) { P<IInspectable> x, y; t->get_PublicId(x.out()); t->get_SystemId(y.out()); say(" %s %s\n", boxed(x).c_str(), boxed(y).c_str()); } } }
        P<IXmlElement> by; hr = doc->GetElementById(S(L"q"), by.out()); say("by id %08lx %s", hr, kind(by).c_str()); hr = doc->GetElementById(S(L"zz"), by.out()); say(", other %08lx %s\n", hr, kind(by).c_str());
    }
    P<IXmlDocument> doc; *doc.out() = fresh(nullptr); P<IXmlDocumentIO> io(doc.p); for (UINT32 most : { 0u, 1u, 2u, 3u }) { s->put_MaxElementDepth(most); hr = io->LoadXmlWithSettings(S(L"<a><b><c/></b></a>"), s); say("depth %u: %08lx\n", most, hr); } hr = io->LoadXmlWithSettings(S(L"<a/>"), nullptr); say("no settings: %08lx\n", hr);
}
static void making()
{
    P<IXmlDocument> doc; *doc.out() = fresh(L"<r/>"); P<IXmlElement> root, e; doc->get_DocumentElement(root.out()); P<IXmlNode> r(root.p), got; HRESULT hr; has("element", root);
    hr = doc->CreateElement(S(L"new"), e.out()); say("element %08lx %s %s\n", hr, kind(e).c_str(), xml(e).c_str()); hr = r->AppendChild(node(e.p), got.out()); say("append %08lx %s same %d: %s\n", hr, kind(got).c_str(), got.p == node(e.p).p, xml(doc).c_str());
    for (auto bad : { L"", L"1a", L"a b", L"p:q" }) { P<IXmlElement> x; hr = doc->CreateElement(S(bad), x.out()); say("element %s: %08lx %s\n", shown(S(bad)).c_str(), hr, xml(x).c_str()); }
    P<IXmlText> text; hr = doc->CreateTextNode(S(L"a<b"), text.out()); has("text", text); say("text %08lx %s %s\n", hr, xml(text).c_str(), inner(text).c_str()); node(e.p)->AppendChild(node(text.p), got.out());
    P<IXmlText> tail; hr = text->SplitText(1, tail.out()); say("split %08lx %s %s", hr, xml(text).c_str(), xml(tail).c_str()); node(e.p)->Normalize(); P<IXmlNodeList> kids; UINT32 n = 99; node(e.p)->get_ChildNodes(kids.out()); kids->get_Length(&n); say(", after normalize %u\n", n);
    P<IXmlText> loose; doc->CreateTextNode(S(L""), loose.out()); P<IXmlCharacterData> data(loose.p); S s; if (data) { data->put_Data(S(L"0123456789")); data->get_Length(&n); hr = data->SubstringData(2, 3, s.out()); say("data %u, %08lx %s", n, hr, shown(s).c_str()); hr = data->SubstringData(20, 3, s.out()); say(", far %08lx %s", hr, shown(s).c_str()); hr = data->SubstringData(8, 30, s.out()); say(", long %08lx %s\n", hr, shown(s).c_str());
        hr = data->AppendData(S(L"abc")); say("append %08lx", hr); hr = data->InsertData(1, S(L"_")); say(", insert %08lx", hr); hr = data->DeleteData(3, 2); say(", delete %08lx", hr); hr = data->ReplaceData(0, 1, S(L"XY")); data->get_Data(s.out()); say(", replace %08lx %s", hr, shown(s).c_str()); hr = data->InsertData(99, S(L"_")); say(", far insert %08lx", hr); hr = data->DeleteData(99, 1); say(", far delete %08lx\n", hr); }
    P<IXmlComment> c; hr = doc->CreateComment(S(L" note "), c.out()); has("comment", c); say("comment %08lx %s", hr, xml(c).c_str()); P<IXmlComment> bad; hr = doc->CreateComment(S(L"a--b"), bad.out()); say(", with -- %08lx %s\n", hr, xml(bad).c_str());
    P<IXmlCDataSection> cd; hr = doc->CreateCDataSection(S(L"<x>"), cd.out()); has("cdata", cd); say("cdata %08lx %s %s\n", hr, xml(cd).c_str(), inner(cd).c_str());
    P<IXmlProcessingInstruction> pi; hr = doc->CreateProcessingInstruction(S(L"go"), S(L"fast"), pi.out()); has("instruction", pi); if (pi.p) { S t, d; pi->get_Target(t.out()); pi->get_Data(d.out()); pi->put_Data(S(L"slow")); say("instruction %08lx %s %s %s\n", hr, shown(t).c_str(), shown(d).c_str(), xml(pi).c_str()); }
    P<IXmlEntityReference> er; hr = doc->CreateEntityReference(S(L"amp"), er.out()); has("reference", er); say("reference %08lx %s\n", hr, xml(er).c_str());
    P<IXmlDocumentFragment> f; hr = doc->CreateDocumentFragment(f.out()); has("fragment", f); P<IXmlElement> x, y; doc->CreateElement(S(L"x"), x.out()); doc->CreateElement(S(L"y"), y.out()); node(f.p)->AppendChild(node(x.p), got.out()); node(f.p)->AppendChild(node(y.p), got.out()); say("fragment %08lx %s", hr, xml(f).c_str()); hr = r->InsertBefore(node(f.p), node(e.p), got.out()); say(", put in %08lx %s: %s, left %s\n", hr, kind(got).c_str(), xml(doc).c_str(), xml(f).c_str());
    hr = r->ReplaceChild(node(c.p), node(x.p), got.out()); say("replace %08lx %s %s: %s\n", hr, kind(got).c_str(), xml(got).c_str(), xml(doc).c_str()); hr = r->RemoveChild(node(y.p), got.out()); say("remove %08lx %s: %s\n", hr, xml(got).c_str(), xml(doc).c_str()); hr = r->RemoveChild(node(y.p), got.out()); say("remove again %08lx %s\n", hr, kind(got).c_str());
    hr = r->InsertBefore(node(y.p), nullptr, got.out()); say("before nothing %08lx: %s\n", hr, xml(doc).c_str()); hr = r->AppendChild(nullptr, got.out()); say("append nothing %08lx\n", hr); hr = node(y.p)->AppendChild(r, got.out()); say("append a parent %08lx\n", hr); hr = node(doc.p)->AppendChild(node(x.p), got.out()); say("second root %08lx\n", hr);
    P<IXmlNode> copy; hr = r->CloneNode(false, copy.out()); say("clone %08lx %s", hr, xml(copy).c_str()); hr = r->CloneNode(true, copy.out()); say(", deep %08lx %s\n", hr, xml(copy).c_str()); P<IXmlNode> up; hr = copy->get_ParentNode(up.out()); say("its parent %08lx %s", hr, kind(up).c_str()); P<IXmlDocument> owner; hr = copy->get_OwnerDocument(owner.out()); say(", document %08lx %s", hr, kind(owner).c_str()); hr = node(doc.p)->get_OwnerDocument(owner.out()); say(", the document's %08lx %s\n", hr, kind(owner).c_str());
    P<IXmlDocument> other; *other.out() = fresh(L"<o><k a='1'>t</k></o>"); P<IXmlElement> o; other->get_DocumentElement(o.out()); hr = doc->ImportNode(node(o.p), true, got.out()); say("import %08lx %s", hr, xml(got).c_str()); hr = doc->ImportNode(node(o.p), false, got.out()); say(", shallow %08lx %s", hr, xml(got).c_str()); hr = r->AppendChild(node(o.p), got.out()); say(", append a stranger %08lx: %s | %s\n", hr, xml(doc).c_str(), xml(other).c_str());
    P<IXmlNodeSerializer> ser(root.p); hr = ser->put_InnerText(S(L"1 < 2 & \"3\"")); say("inner text %08lx %s\n", hr, xml(doc).c_str()); P<IXmlNodeSerializer> whole(doc.p); hr = whole->put_InnerText(S(L"x")); say("of the document %08lx %s\n", hr, xml(doc).c_str());
    P<IXmlElement> again; doc->get_DocumentElement(again.out()); P<IUnknown> u1(again.p), u2(root.p); say("as unknown: %d\n", u1.p == u2.p);
    P<ABI::Windows::Foundation::IPropertyValueStatics> make; RoGetActivationFactory(S(L"Windows.Foundation.PropertyValue"), __uuidof(ABI::Windows::Foundation::IPropertyValueStatics), (void **)make.out()); P<IInspectable> box, num; make->CreateString(S(L"val"), box.out()); make->CreateInt32(7, num.out());
    P<IXmlText> v; doc->CreateTextNode(S(L"t"), v.out()); hr = node(v.p)->put_NodeValue(box); say("node value %08lx %s", hr, xml(v).c_str()); hr = node(v.p)->put_NodeValue(num); say(", a number %08lx %s", hr, xml(v).c_str()); hr = node(v.p)->put_NodeValue(nullptr); say(", nothing %08lx %s", hr, xml(v).c_str()); hr = r->put_NodeValue(box); say(", of an element %08lx\n", hr);
    hr = r->put_Prefix(box); say("prefix %08lx\n", hr); P<IXmlDocument> named; *named.out() = fresh(L"<a:r xmlns:a='urn:a' xmlns:b='urn:a'/>"); P<IXmlElement> nr; named->get_DocumentElement(nr.out()); hr = node(nr.p)->put_Prefix(box); say("prefix of an element with a namespace %08lx %s\n", hr, xml(named).c_str());
}
static void attributes()
{
    P<IXmlDocument> doc; *doc.out() = fresh(L"<r b='2' a='1' p:c='3' xmlns:p='urn:p'/>"); P<IXmlElement> r; doc->get_DocumentElement(r.out()); S s; HRESULT hr; P<IXmlAttribute> at, old; P<IInspectable> space, none; P<ABI::Windows::Foundation::IPropertyValueStatics> make; RoGetActivationFactory(S(L"Windows.Foundation.PropertyValue"), __uuidof(ABI::Windows::Foundation::IPropertyValueStatics), (void **)make.out()); make->CreateString(S(L"urn:p"), space.out());
    hr = r->get_TagName(s.out()); say("tag %08lx %s", hr, shown(s).c_str()); hr = r->GetAttribute(S(L"a"), s.out()); say(", a %08lx %s", hr, shown(s).c_str()); hr = r->GetAttribute(S(L"zz"), s.out()); say(", zz %08lx %s", hr, shown(s).c_str()); hr = r->GetAttribute(S(L"p:c"), s.out()); say(", p:c %08lx %s", hr, shown(s).c_str()); hr = r->GetAttributeNS(space, S(L"c"), s.out()); say(", by space %08lx %s", hr, shown(s).c_str()); hr = r->GetAttributeNS(nullptr, S(L"a"), s.out()); say(", no space %08lx %s", hr, shown(s).c_str()); hr = r->GetAttributeNS(space, S(L"zz"), s.out()); say(", not there %08lx %s\n", hr, shown(s).c_str());
    hr = r->GetAttributeNode(S(L"a"), at.out()); has("attribute", at); boolean given = 9; at->get_Specified(&given); at->get_Name(s.out()); say("name %s specified %d xml %s text %s", shown(s).c_str(), given, xml(at).c_str(), inner(at).c_str()); at->put_Value(S(L"9 \" '")); at->get_Value(s.out()); say(" then %s: %s\n", shown(s).c_str(), xml(doc).c_str()); hr = r->GetAttributeNode(S(L"zz"), at.out()); say("no node %08lx %s\n", hr, kind(at).c_str());
    hr = r->SetAttribute(S(L"d"), S(L"4")); say("set %08lx", hr); hr = r->SetAttribute(S(L"b"), S(L"")); say(", empty %08lx", hr); hr = r->SetAttribute(S(L""), S(L"4")); say(", no name %08lx", hr); hr = r->SetAttribute(S(L"1x"), S(L"4")); say(", bad name %08lx: %s\n", hr, xml(doc).c_str());
    hr = r->SetAttributeNS(space, S(L"p:c"), S(L"5")); say("set by space %08lx", hr); hr = r->SetAttributeNS(space, S(L"q:n"), S(L"6")); say(", new %08lx: %s\n", hr, xml(doc).c_str());
    hr = r->RemoveAttribute(S(L"d")); say("remove %08lx", hr); hr = r->RemoveAttribute(S(L"zz")); say(", not there %08lx", hr); hr = r->RemoveAttributeNS(space, S(L"c")); say(", by space %08lx: %s\n", hr, xml(doc).c_str());
    hr = doc->CreateAttribute(S(L"e"), at.out()); at->put_Value(S(L"8")); say("make %08lx %s", hr, xml(at).c_str()); hr = r->SetAttributeNode(at, old.out()); say(", put %08lx old %s", hr, kind(old).c_str()); hr = doc->CreateAttribute(S(L"e"), at.out()); hr = r->SetAttributeNode(at, old.out()); say(", again %08lx old %s", hr, xml(old).c_str()); hr = r->RemoveAttributeNode(at, old.out()); say(", out %08lx %s", hr, xml(old).c_str()); hr = r->RemoveAttributeNode(at, old.out()); say(", twice %08lx: %s\n", hr, xml(doc).c_str());
    hr = doc->CreateAttributeNS(space, S(L"p:z"), at.out()); say("make by space %08lx %s", hr, xml(at).c_str()); hr = r->SetAttributeNodeNS(at, old.out()); say(", put %08lx", hr); hr = r->GetAttributeNodeNS(space, S(L"z"), old.out()); say(", get %08lx %s: %s\n", hr, kind(old).c_str(), xml(doc).c_str()); P<IXmlElement> en; hr = doc->CreateElementNS(space, S(L"p:el"), en.out()); say("element by space %08lx %s", hr, xml(en).c_str()); hr = doc->CreateElementNS(nullptr, S(L"el"), en.out()); say(", none %08lx %s", hr, xml(en).c_str()); hr = doc->CreateElementNS(space, S(L"el"), en.out()); say(", no prefix %08lx %s\n", hr, xml(en).c_str());
    P<IXmlNamedNodeMap> map; P<IXmlNode> one, gone; UINT32 n = 99; node(r.p)->get_Attributes(map.out()); has("map", map); map->get_Length(&n); say("%u attributes:", n); for (UINT32 i = 0; i <= n; i++) { hr = map->Item(i, one.out()); say(" %lx %s", hr, xml(one).c_str()); } say("\n");
    hr = map->GetNamedItem(S(L"a"), one.out()); say("named %08lx %s", hr, kind(one).c_str()); hr = map->GetNamedItem(S(L"zz"), one.out()); say(", not there %08lx %s", hr, kind(one).c_str()); hr = map->RemoveNamedItem(S(L"a"), one.out()); say(", remove %08lx %s", hr, xml(one).c_str()); hr = map->RemoveNamedItem(S(L"a"), gone.out()); say(", again %08lx %s", hr, kind(gone).c_str()); hr = map->SetNamedItem(one, gone.out()); say(", put %08lx %s", hr, kind(gone).c_str()); hr = map->GetNamedItemNS(space, S(L"z"), one.out()); say(", by space %08lx %s", hr, xml(one).c_str()); hr = map->RemoveNamedItemNS(space, S(L"z"), one.out()); say(", remove %08lx %s", hr, xml(one).c_str()); hr = map->SetNamedItemNS(one, gone.out()); say(", put %08lx %s: %s\n", hr, kind(gone).c_str(), xml(doc).c_str());
}
static void lists()
{
    typedef ABI::Windows::Foundation::Collections::IVectorView<IXmlNode *> View; typedef ABI::Windows::Foundation::Collections::IIterable<IXmlNode *> Iterable; typedef ABI::Windows::Foundation::Collections::IIterator<IXmlNode *> Iterator;
    P<IXmlDocument> doc; *doc.out() = fresh(L"<r xmlns:p='urn:p'><k n='1'/><k n='2'><k n='3'/></k><p:k n='4'/><j/></r>"); HRESULT hr; UINT32 n = 99; P<IXmlNodeList> l; P<IXmlNode> one; P<IXmlElement> r; doc->get_DocumentElement(r.out());
    for (auto name : { L"k", L"*", L"p:k", L"zz", L"" }) { n = 99; hr = doc->GetElementsByTagName(S(name), l.out()); if (l.p) l->get_Length(&n); say("by name %s %08lx %u;", shown(S(name)).c_str(), hr, n); } say("\n"); r->GetElementsByTagName(S(L"k"), l.out()); l->get_Length(&n); has("list", l); say("below the root %u\n", n);
    for (UINT32 i : { 0u, 2u, 3u, 99u }) { hr = l->Item(i, one.out()); say("item %u %08lx %s; ", i, hr, xml(one).c_str()); } say("\n");
    P<View> v(l.p); if (v) { n = 99; v->get_Size(&n); say("view %u", n); hr = v->GetAt(1, one.out()); say(", at 1 %08lx %s", hr, xml(one).c_str()); hr = v->GetAt(7, one.out()); say(", at 7 %08lx", hr); boolean found = 9; UINT32 at = 99; v->GetAt(1, one.out()); hr = v->IndexOf(one, &at, &found); say(", index %08lx %u %d", hr, at, found); hr = v->IndexOf(node(r.p), &at, &found); say(", not there %08lx %u %d", hr, at, found); IXmlNode *many[5] = {}; n = 99; hr = v->GetMany(1, 5, many, &n); say(", many %08lx %u\n", hr, n); }
    P<Iterable> i(l.p); P<Iterator> it; if (i && SUCCEEDED(i->First(it.out()))) { boolean more = 9; it->get_HasCurrent(&more); say("iterator %s", kind(it).c_str()); while (more == 1) { hr = it->get_Current(one.out()); say(" %lx %s", hr, xml(one).c_str()); hr = it->MoveNext(&more); } hr = it->get_Current(one.out()); say(" then %08lx", hr); hr = it->MoveNext(&more); say(" %08lx %d\n", hr, more); }
    P<IXmlNodeSelector> d(doc.p); P<IInspectable> space; P<ABI::Windows::Foundation::IPropertyValueStatics> make; RoGetActivationFactory(S(L"Windows.Foundation.PropertyValue"), __uuidof(ABI::Windows::Foundation::IPropertyValueStatics), (void **)make.out()); make->CreateString(S(L"xmlns:z='urn:p'"), space.out());
    for (auto path : { L"//k", L"/r/k[@n>1]", L"//@n", L"r/j", L"zz", L"//p:k", L"//[", L"" }) { n = 99; l.out(); hr = d->SelectNodes(S(path), l.out()); if (l.p) l->get_Length(&n); say("select %s %08lx %d", shown(S(path)).c_str(), hr, (int)n); hr = d->SelectSingleNode(S(path), one.out()); say(", one %08lx %s\n", hr, xml(one).c_str()); }
    n = 99; hr = d->SelectNodesNS(S(L"//z:k"), space, l.out()); if (l.p) l->get_Length(&n); say("with a space %08lx %d", hr, (int)n); hr = d->SelectSingleNodeNS(S(L"//z:k"), space, one.out()); say(", one %08lx %s", hr, xml(one).c_str()); hr = d->SelectSingleNodeNS(S(L"//j"), nullptr, one.out()); say(", no space %08lx %s", hr, xml(one).c_str()); hr = d->SelectSingleNode(S(L"//z:k"), one.out()); say(", later without %08lx %s\n", hr, xml(one).c_str());
    node(r.p)->get_ChildNodes(l.out()); l->get_Length(&n); P<IXmlElement> e; doc->CreateElement(S(L"more"), e.out()); node(r.p)->AppendChild(node(e.p), one.out()); UINT32 m = 99; l->get_Length(&m); say("children %u, with one more %u\n", n, m); P<IXmlNode> a, b; node(r.p)->get_LastChild(a.out()); a->get_PreviousSibling(b.out()); say("last %s before it %s\n", xml(a).c_str(), xml(b).c_str());
}
int main(int argc, char **argv)
{
    HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED); (void)hr; struct { const char *name; void (*run)(); } parts[] = { { "documents", documents }, { "settings", settings }, { "making", making }, { "attributes", attributes }, { "lists", lists } };
    for (auto &p : parts) { if (argc > 1 && strcmp(argv[1], p.name)) continue; say("== %s\n", p.name); p.run(); } return 0;
}
