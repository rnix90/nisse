#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# split.py GENERIC.xaml STYLES.xaml THEME.xaml [MORE.xaml...]: MORE are the looks of the controls that have a library of their own. It takes the toolkit's big description of its looks apart into what it reads first (colors, sizes and styles with a name) and the
# styles of the controls, as the open core's own build does (N-927t). Works on the text itself, so nothing in it is written anew.
import re, sys
from xml.parsers import expat

X = "http://schemas.microsoft.com/winfx/2006/xaml"
NOT_THERE = ("TextCommandBarFlyout",)       # in the library of newer controls, which is not part of the core
# the library of controls from the phone is not built yet, and the controls of a film want a ProgressBar: their styles wait
WAITING = ("Pivot", "PivotItem", "PivotHeaderItem", "LoopingSelector", "LoopingSelectorItem", "DatePickerFlyoutPresenter", "TimePickerFlyoutPresenter", "ListPickerFlyoutPresenter",
           "PickerFlyoutPresenter", "MediaTransportControls")


def children(data):
    """(start of the first child, [(name, attributes, text)], the tag that opens the file)"""
    p = expat.ParserCreate(namespace_separator="|"); depth = 0; out = []; begin = None; head = []
    def start(name, attributes):
        nonlocal depth, begin
        if depth == 0: head.append(p.CurrentByteIndex)
        if depth == 1: begin = (p.CurrentByteIndex, name.rpartition("|")[2], attributes)
        depth += 1
    def end(name):
        nonlocal depth
        depth -= 1
        if depth == 1:
            at = p.CurrentByteIndex; stop = at if data[at - 2:at] == b"/>" and data[at:at + 2] != b"</" else data.index(b">", at) + 1     # <A/> ends where it has ended
            out.append((begin[1], begin[2], data[begin[0]:stop].decode("utf-8")))
    p.StartElementHandler = start; p.EndElementHandler = end; p.Parse(data, True)
    return out, data[head[0]:data.index(b">", head[0]) + 1].decode("utf-8")


def in_order(styles):
    """a style comes after those it asks for"""
    have = {k: t for k, t in styles}; done = []
    def put(key, on):
        if key in done or key in on: return
        for other in re.findall(r"\{StaticResource\s+(?:ResourceKey=)?(\w+)\}", have[key]):
            if other in have: put(other, on + [key])
        done.append(key)
    for k, _ in styles: put(k, [])
    return [have[k] for k in done]


def joined(data, more):
    """the looks of one more file put into the big one: its colors and sizes into the same theme, the rest behind. What the big one has already stays as it is."""
    more = re.sub(rb"""\s(?:xmlns:)?contract\d+NotPresent:?[\w.]*\s*=\s*"[^"]*\"""", b"", more); more = re.sub(rb"\bcontract\d+Present:(?=[A-Z])", b"", more)
    # rounded corners came with WinUI 2: in Windows itself these controls have square ones, and neither the radius nor its converters exist
    more = re.sub(rb'''\s[\w.]+\s*=\s*"\{Binding [^"]*CornerRadius[^"]*Converter[^"]*"''', b"", more); more = re.sub(rb"<Setter [^<>]*\{\w+Resource ControlCornerRadius\}[^<>]*/>", b"", more)
    text = data.decode("utf-8-sig"); key = X + "|Key"
    for name, attributes, part in children(more)[0]:
        if name != "ResourceDictionary.ThemeDictionaries":
            text = re.sub(r"(</ResourceDictionary>|</R>)\s*$", lambda m: part + "\n" + m[1] + "\n", text); continue
        for _, a, theme in children(part.replace("<ResourceDictionary.ThemeDictionaries", f'<ResourceDictionary.ThemeDictionaries xmlns="p" xmlns:x="{X}"', 1).encode())[0]:
            begin = text.index(f'<ResourceDictionary x:Key="{a[key]}">'); end = text.index("</ResourceDictionary>", begin)
            new = [t for _, b, t in children(theme.replace("<ResourceDictionary", f'<ResourceDictionary xmlns="p" xmlns:x="{X}"', 1).encode())[0] if f'x:Key="{b[key]}"' not in text[begin:end]]
            text = text[:end] + "\n".join(new) + "\n" + text[end:]
    return text.encode("utf-8")


def split(data):
    all_, head = children(data); key = X + "|Key"; themes = []; others = []; named = []; controls = []; gone = [a[key] for n, a, t in all_ if n in NOT_THERE and key in a]
    for name, attributes, text in all_:
        if name in NOT_THERE or name == "Style" and key not in attributes and attributes.get("TargetType") in WAITING: continue
        for g in gone: text = re.sub(r"[ \t]*<Setter [^<>]*\{StaticResource " + g + r"\}\"\s*/>\r?\n?", "", text)
        if name == "ResourceDictionary.ThemeDictionaries": themes.append(text)
        elif name != "Style": others.append(text)
        elif key in attributes: named.append((attributes[key], text))
        else: controls.append(text)
    tail = "\n</" + re.match(r"<([\w:.]+)", head).group(1) + ">\n"
    whole = lambda parts: (head + "\n" + "\n".join(parts) + tail).encode("utf-8")
    return whole(controls), whole(themes + others + in_order(named))


def test():
    t = f'''<!-- x --><R xmlns="p" xmlns:x="{X}">
<ResourceDictionary.ThemeDictionaries><ResourceDictionary x:Key="Default"><A x:Key="a">1</A></ResourceDictionary></ResourceDictionary.ThemeDictionaries>
<T x:Key="t">2</T><TextCommandBarFlyout x:Key="no"/>
<Style x:Key="second" B="{{StaticResource first}}"/><Style TargetType="Button"><Setter V="&lt;"/><Setter P="c" V="{{StaticResource no}}" /></Style><Style TargetType="Pivot"/><Style x:Key="first" TargetType="Q"></Style></R>'''.encode()
    s, m = split(t); s = s.decode(); m = m.decode()
    assert 'TargetType="Button"><Setter V="&lt;"/></Style>' in s and "first" not in s and s.startswith("<R xmlns=") and s.endswith("</R>\n")
    assert m.index('x:Key="a"') < m.index('x:Key="t"') < m.index('x:Key="first"') < m.index('x:Key="second"') and "Pivot" not in s + m and "Button" not in m and "TextCommand" not in m
    j = joined(t, f'''<R xmlns="p" xmlns:x="{X}" xmlns:contract7Present="q" xmlns:contract7NotPresent="r"><ResourceDictionary.ThemeDictionaries><ResourceDictionary x:Key="Default"><A x:Key="a">9</A><A x:Key="b">3</A></ResourceDictionary>
</ResourceDictionary.ThemeDictionaries><Style TargetType="Bar"><Setter contract7Present:V="1" contract7NotPresent:V="2"/><Setter Property="CornerRadius" Value="{{ThemeResource ControlCornerRadius}}" /><Q RadiusX="{{Binding CornerRadius, Converter={{StaticResource C}}}}"/></Style></R>'''.encode()); s2, m2 = (x.decode() for x in split(j))
    assert 'x:Key="b">3' in m2 and ">9<" not in m2 and '<Style TargetType="Bar"><Setter V="1"/><Q/></Style>' in s2, (s2, m2)
    for x in (s, m, s2, m2): expat.ParserCreate().Parse(x, True)
    print("PASS")


if __name__ == "__main__":
    if sys.argv[1:] == ["--test"]: test()
    else:
        data = open(sys.argv[1], "rb").read()
        for more in sys.argv[4:]: data = joined(data, open(more, "rb").read())
        styles, theme = split(data); open(sys.argv[2], "wb").write(styles); open(sys.argv[3], "wb").write(theme)
        print(f"styles {len(styles)}, themes {len(theme)}")
