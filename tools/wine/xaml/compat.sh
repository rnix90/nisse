# SPDX-License-Identifier: GPL-2.0-or-later
# xcompat.sh: headers of llvm-mingw that need a change, made from its own
python3 - $(ls -d ~/mono-dev/wine-mono-11.3.0/llvm-mingw*)/x86_64-w64-mingw32/include <<'PY'
import sys,re,os
I=sys.argv[1]; C=os.path.expanduser('~/xaml/compat'); s=open(I+'/windows.foundation.h').read()
# BYTE and boolean are the same type in C++, so there can be only one IReference of both; that of boolean goes
a=s.index(' * IReference<boolean > interface'); a=s.rindex('/****',0,a); b=s.index('/****',s.index(' */',a)); s=s[:a]+s[b:]
open(C+'/windows.foundation.h','w').write(s); print('windows.foundation.h: took out',b-a)
PY
