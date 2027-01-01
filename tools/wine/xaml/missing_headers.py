# SPDX-License-Identifier: GPL-2.0-or-later
# missing_headers.py MINGW_INCLUDE: which headers the core of WinUI includes that are neither in its own code nor in those of llvm-mingw (N-927t, step 2)
import os,re,sys,collections
S=os.path.expanduser("~/xaml/src"); M=[os.path.expanduser("~/xaml/compat"),os.path.expanduser("~/xaml/wil"),sys.argv[1]]
have=set()
for r in [S]+M:
    for d,_,fs in os.walk(r):
        for f in fs: have.add(f.lower())
miss=collections.defaultdict(set); n=0
for d,_,fs in os.walk(S+"/dxaml/xcp"):
    if re.search("test|mock",d,re.I): continue
    for f in fs:
        if f.lower().rsplit(".",1)[-1] in("h","cpp","hpp","inl","c","g"):
            n+=1; p=os.path.join(d,f)
            for i in re.findall(r"^\s*#\s*include\s*[<\"]([^>\"]+)",open(p,errors="replace").read(),re.M):
                b=re.split(r"[/\\]",i)[-1].lower()
                if b not in have: miss[b].add(p[len(S)+1:])
print(n,"files;",len(miss),"headers not there")
for b,s in sorted(miss.items(),key=lambda x:-len(x[1])): print(len(s),b,sorted(s)[0])
