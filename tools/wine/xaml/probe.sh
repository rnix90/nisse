# SPDX-License-Identifier: GPL-2.0-or-later
# xprobe.sh DIRS...: which files of WinUI's core does llvm-mingw accept? Syntax only, 8 at a time.
cd ~/xaml; M=$(ls -d ~/mono-dev/wine-mono-11.3.0/llvm-mingw*); X=src/dxaml/xcp
[ -f vfs.yaml -a "$NEWVFS" = "" ] || python3 - $M <<'PY'
import os,sys,json
roots=[os.path.expanduser('~/xaml/src'),os.path.expanduser('~/xaml/compat'),sys.argv[1]+'/x86_64-w64-mingw32/include',os.path.expanduser('~/xaml/wil')]
def node(p):
    out=[]
    for e in sorted(os.scandir(p),key=lambda e:e.name):
        if e.is_dir(): c=node(e.path); c and out.append({'type':'directory','name':e.name,'contents':c})
        elif e.name.lower().rsplit('.',1)[-1] in ('h','hpp','inl','inc','g','ipp') or '.' not in e.name: out.append({'type':'file','name':e.name,'external-contents':e.path})
    return out
os.makedirs(roots[1],exist_ok=True)
json.dump({'version':0,'case-sensitive':'false','overlay-relative':'false','roots':[{'type':'directory','name':r,'contents':node(r)} for r in roots if node(r)]},open('vfs.yaml','w'))
PY
INC="-I$HOME/xaml/compat -I$HOME/xaml/$X -I$HOME/xaml/$X/components -I$HOME/xaml/$X/inc -I$HOME/xaml/$X/pal/inc -I$HOME/xaml/$X/core/inc -I$HOME/xaml/$X/components/base/inc -I$HOME/xaml/$X/components/comptree/inc -I$HOME/xaml/$X/components/com/inc -I$HOME/xaml/$X/components/math/inc $(find $HOME/xaml/$X/components $HOME/xaml/$X/core $HOME/xaml/$X/plat $HOME/xaml/$X/win -type d -iname inc | sed 's/^/-I/' | tr '\n' ' ') -I$HOME/xaml/wil/include"
DEF="-DMIDL_NS_PREFIX=1 -DWIN64 -D_WIN64 -D_AMD64_ -DAMD64 -DUNICODE -D_UNICODE -D_HAS_EXCEPTIONS=0 -DNDEBUG -DRESULT_DIAGNOSTICS_LEVEL=0 -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DNTDDI_VERSION=0x0A00000C -DWIL_SUPPRESS_EXCEPTIONS -D_STL140_"
export CC="$M/bin/x86_64-w64-mingw32-clang++ -fsyntax-only -std=c++20 -fms-extensions -fdelayed-template-parsing -fdeclspec -fno-exceptions -fno-rtti -w -ferror-limit=30 -include nisse_first.h -ivfsoverlay $HOME/xaml/vfs.yaml $DEF $INC"
rm -rf res; mkdir res; for d in "$@"; do find $X/$d -name "*.cpp" | grep -vi "unittest\|/test\|mock"; done > list.txt
xargs -a list.txt -P 8 -I{} sh -c 'o=res/$(echo {} | tr / _).txt; d=$(dirname {}); timeout 60 $CC -I$d -I$d/.. -I$d/../inc {} > $o 2>&1 && echo ok > $o.ok'
echo "files $(wc -l < list.txt), accepted $(ls res/*.ok 2>/dev/null | wc -l)"; cat res/*.txt | grep -a "error:" | sed "s/.*error: //" | sed "s/'[^']*xaml[^']*'/'...'/" | sort | uniq -c | sort -rn | head -${TOP:-24} | cut -c1-190
