#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""asks.py PACKAGE.msix|FOLDER WINE-SOURCE : which functions the programs of a package ask Windows for that Wine does not have, or has only as a stub. Reads import tables only, as the loader does."""
import sys,re,struct,zipfile,collections,os
src=sys.argv[2]; have=collections.defaultdict(dict); ords=collections.defaultdict(dict); auto=collections.defaultdict(set)
for d in os.listdir(src+"/dlls"):
    f=f"{src}/dlls/{d}/{d}.spec"
    if not os.path.exists(f): f=f"{src}/dlls/{d}/{d.rsplit('.',1)[0]}.spec"
    if not os.path.exists(f): continue
    n=(d if "." in d and d.rsplit(".",1)[1] in ("drv","exe","sys","acm","cpl","ocx") else d+".dll").lower()
    for l in open(f,encoding="latin-1"):
        l=l.split("#")[0]; m=re.match(r"\s*(@|\d+)\s+(stdcall|cdecl|stub|varargs|extern|thiscall|fastcall|equate|pascal)\s+((?:-\S+\s+)*)([^\s(]+)",l)
        if not m: continue
        o,k,fl,name=m.groups()
        arch=re.search(r"-arch=(\S+)",fl)
        if arch and not any((a[1:] not in ("x86_64","win64","win32") if a[0]=="!" else a in ("x86_64","win64")) for a in arch[1].split(",")): continue
        st="stub" if k=="stub" else "ok"
        if "-noname" not in fl: have[n][name]=st
        if o!="@": ords[n][int(o)]=(st,name)
every=collections.defaultdict(set)
for n,x in have.items():
    for f,st in x.items():
        if st=="ok": every[f].add(n)
def imports(b):
    pe=struct.unpack_from("<I",b,0x3c)[0]
    if b[pe:pe+4]!=b"PE\0\0" or struct.unpack_from("<H",b,pe+24)[0]!=0x20b: return
    ns=struct.unpack_from("<H",b,pe+6)[0]; oh=struct.unpack_from("<H",b,pe+20)[0]; o=pe+24
    secs=[struct.unpack_from("<8sIIII",b,o+oh+40*i) for i in range(ns)]
    def off(r):
        for _,vs,va,rs,rp in secs:
            if va<=r<va+max(vs,rs): return rp+r-va
        raise ValueError
    def s(r): p=off(r); return b[p:b.index(0,p)].decode("latin-1")
    for late,i,sz,nm,th in ((0,1,20,12,0),(1,13,32,4,16)):
        rva=struct.unpack_from("<I",b,o+112+8*i)[0]
        if not rva: continue
        p=off(rva)
        while True:
            name,t,ft=struct.unpack_from("<I",b,p+nm)[0],struct.unpack_from("<I",b,p+th)[0],struct.unpack_from("<I",b,p+16)[0]
            if not name: break
            q=off(t or ft)
            while (v:=struct.unpack_from("<Q",b,q)[0]): yield late,s(name).lower(),(v&0xffff if v>>63 else s(v+2)); q+=8
            p+=sz
if os.path.isdir(sys.argv[1]): files=[(os.path.relpath(os.path.join(r,x),sys.argv[1]),open(os.path.join(r,x),'rb').read()) for r,_,y in os.walk(sys.argv[1]) for x in y if x.lower().endswith((".exe",".dll",".node"))]
else:
    z=zipfile.ZipFile(sys.argv[1]); files=[(i.filename,z.read(i)) for i in z.infolist() if i.filename.lower().endswith((".exe",".dll",".node"))]
own={os.path.basename(n).lower() for n,_ in files}; miss=collections.defaultdict(set); nodll=collections.defaultdict(set); total=0
for fn,b in files:
    try: L=list(imports(b))
    except (ValueError,struct.error,IndexError): print("not read:",fn); continue
    for late,dll,f in L:
        if dll in own: continue
        total+=1; tag=os.path.basename(fn)+("(late)" if late else "")
        if dll.startswith(("api-ms-","ext-ms-")):
            if isinstance(f,str) and f not in every: miss[(dll,f,"missing or stub")].add(tag)
            continue
        if dll not in have and dll not in ords: nodll[dll].add(tag); continue
        if isinstance(f,int):
            if f not in ords[dll]: miss[(dll,f"#{f}","no such number")].add(tag)
            elif ords[dll][f][0]=="stub": miss[(dll,f"#{f} {ords[dll][f][1]}","stub")].add(tag)
        elif have[dll].get(f)!="ok": miss[(dll,f,"stub" if f in have[dll] else "missing")].add(tag)
print(len(files),"programs and libraries,",total,"requests")
for d,t in sorted(nodll.items()): print("NO LIBRARY",d,sorted(t)[:5])
for (d,f,w),t in sorted(miss.items()): print(f"{w:16} {d:32} {f:46} {', '.join(sorted(t)[:4])}")
