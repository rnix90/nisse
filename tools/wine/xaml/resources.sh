#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# resources.sh WORK WINE: with the toolkit built in WORK/bld, makes the library with its looks beside it (Windows.UI.Xaml.Resources.19H1.dll, N-927t):
# split.py takes generic.xaml apart, the toolkit itself writes the parts in the form it reads fast, and they go into a library that holds nothing else.
set -euo pipefail
work=$1 wine=$2; out=$work/bld/res; themes=$work/src/dxaml/xcp/dxaml/themes; bin=$LLVM_MINGW/bin; mkdir -p "$out"; here=$(cd "$(dirname "$0")" && pwd)
mapfile -t more < <(sed "s|^|$work/muxc/dev/|" "$work/ctl/looks.txt")    # written by controls/make.py
for v in "" _perf2026; do python3 -I "$here/split.py" "$themes/generic$v.xaml" "$out/Styles$v.xaml" "$out/ThemeResources$v.xaml" "${more[@]}"; done
"$bin/x86_64-w64-mingw32-clang++" -municode -static -O1 -o "$out/makexbf.exe" "$here/tests/makexbf.cpp" -lole32
cd "$out"; args=(); for n in Styles ThemeResources Styles_perf2026 ThemeResources_perf2026; do args+=("$n.xaml" "$n.xbf"); done
WINEDEBUG=${WINEDEBUG:--all} "$wine" makexbf.exe ..\\Windows.UI.Xaml.dll "${args[@]}"
{ echo 'LANGUAGE 0, 1'; for n in Styles ThemeResources Styles_perf2026 ThemeResources_perf2026; do echo "$n.xbf 256 \"$n.xbf\""; done; echo "IMAGE_REVEAL_FOCUS PNG \"$work/src/dxaml/xcp/dxaml/images/NineGridFocusGlow.png\""; } > looks.rc
echo "int __stdcall DllMainCRTStartup(void *a, unsigned b, void *c) { return 1; }" > entry.c
"$bin/x86_64-w64-mingw32-windres" looks.rc looks.o
"$bin/x86_64-w64-mingw32-clang" -shared -nostdlib -o ../Windows.UI.Xaml.Resources.19H1.dll entry.c looks.o
ls -l ../Windows.UI.Xaml.Resources.19H1.dll
