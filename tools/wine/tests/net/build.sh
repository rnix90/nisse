#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# build.sh OUT: builds the .NET test programs of this folder on a Windows computer with the compiler of Visual Studio's build tools, and runs them there: Windows' own answers are the right ones (N-927p)
set -euo pipefail
out="${1:?usage: build.sh OUT_DIR}"; here="$(cd "$(dirname "$0")" && pwd)"
csc="$(ls /c/Program\ Files*/Microsoft\ Visual\ Studio/*/*/MSBuild/Current/Bin/Roslyn/csc.exe | tail -1)"; gac='C:\Windows\Microsoft.NET\assembly\GAC_MSIL'
# the descriptions programs are built with, from the Windows SDK
sdk="$(ls -d /c/Program\ Files\ \(x86\)/Windows\ Kits/10/References/10.* | tail -1)"
contract() { cygpath -w "$(ls "$sdk/Windows.Foundation.$1"/*/*.winmd | tail -1)"; }
facade() { echo "$gac\\$1\\v4.0_4.0.0.0__b03f5f7f11d50a3a\\$1.dll"; }
mkdir -p "$out"; cd "$out"
"$csc" -nologo -platform:x64 -out:refobj.exe "$(cygpath -w "$here/refobj.cs")"
"$csc" -nologo -platform:x64 -out:winrtref.exe "-r:$(facade System.Runtime)" "-r:$(facade System.Threading.Tasks)" "-r:$(facade System.Runtime.InteropServices.WindowsRuntime)" \
    "-r:$gac\\System.Runtime.WindowsRuntime\\v4.0_4.0.0.0__b77a5c561934e089\\System.Runtime.WindowsRuntime.dll" "-r:$(contract UniversalApiContract)" "-r:$(contract FoundationContract)" \
    "-r:$(cygpath -w "$sdk/../../UnionMetadata/Facade/Windows.WinMD")" "$(cygpath -w "$here/winrtref.cs")"
"$csc" -nologo -platform:x64 -unsafe -langversion:latest -out:modlock.exe "$(cygpath -w "$here/modlock.cs")"
for t in sortversion impersonate remotecall certchain oledb cultures nestedvariant sameid givenback webexternal messages reflect oldpage caret fields loaded docmode location evidence travel processes; do "$csc" -nologo -platform:x64 -out:$t.exe "$(cygpath -w "$here/$t.cs")"; done
wpf='C:\Windows\Microsoft.NET\Framework64\v4.0.30319'
"$csc" -nologo -platform:x64 "-r:$wpf\WPF\PresentationCore.dll" "-r:$wpf\WPF\PresentationFramework.dll" "-r:$wpf\WPF\WindowsBase.dll" "-r:$wpf\System.Xaml.dll" -out:fits.exe "$(cygpath -w "$here/fits.cs")"
"$csc" -nologo -platform:x64 -r:System.ServiceProcess.dll -out:service.exe "$(cygpath -w "$here/service.cs")"
"$csc" -nologo -platform:x64 -r:System.DirectoryServices.dll -out:nodomain.exe "$(cygpath -w "$here/nodomain.cs")"
for t in comevents lateiface pagenumbers pageend; do "$csc" -nologo -platform:x64 -r:System.Windows.Forms.dll -out:$t.exe "$(cygpath -w "$here/$t.cs")"; done
"$csc" -nologo -platform:x64 -r:Microsoft.CSharp.dll -out:latebound.exe "$(cygpath -w "$here/latebound.cs")"
# these say in their second comment what they are built with
new="pipeservice services overlap counterset cfgread trust critical listen certhandle byhand"
for t in $new; do read -ra ref <<< "$(sed -n 's|^// REF: ||p' "$here/$t.cs" | tr -d '\r')"; "$csc" -nologo -nowarn:612,618 -platform:x64 "${ref[@]}" -out:$t.exe "$(cygpath -w "$here/$t.cs")"; done
"$csc" -nologo -platform:x86 -unsafe -out:critical32.exe "$(cygpath -w "$here/critical.cs")"
"$csc" -nologo -platform:x86 -r:System.Core.dll -r:System.IdentityModel.dll -out:certhandle32.exe "$(cygpath -w "$here/certhandle.cs")"
cp "$here/pipeservice.exe.config" .
for t in refobj winrtref modlock sortversion impersonate remotecall oledb cultures nestedvariant sameid givenback webexternal messages; do echo "== $t"; "./$t.exe"; done
for t in certchain reflect oldpage caret fields loaded latebound docmode location fits service evidence travel nodomain processes comevents lateiface pagenumbers pageend $new; do { [ $t = latebound ] && ./$t.exe page || ./$t.exe; } | tr -d '\r' | diff - "$here/$t.windows" && echo "$t: as in $t.windows"; done
