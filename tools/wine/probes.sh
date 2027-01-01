#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# probes.sh ENGINE [WORKDIR] [PROBE...]: build the probes of nisse-wine-engine and run them on that Wine; each must answer as Windows did (N-927p).
#   ENGINE   the folder with bin/wine (an unpacked package will do)
#   WORKDIR  keeps the Windows folder, the programs and their answers (default: a new one, removed at the end)
# PROBE_INCLUDES=FOLDER: the headers Wine's build makes (build/include), for two probes that need newer ones than Fedora has.
# PROBE_DXVK=FOLDER: the folder of nisse's DXVK (/usr/share/nisse/wine/dxvk), which the programs then use; needs a Vulkan driver, Mesa's lavapipe will do.
# Needs mingw64-gcc, mingw64-gcc-c++ and Xvfb. What is known to differ stands in probes/known-differences.txt, with the reason.
set -uo pipefail
cd "$(dirname "$0")/../.."
[ -x "${1:-}/bin/wine" ] || { echo "there is no Wine in ${1:-(no folder given)}"; exit 2; }
engine="$(cd "$1" && pwd)"; shift
probes=packaging/rpm/nisse-wine-engine/probes
if [ $# -gt 0 ]; then work="$1"; shift; mkdir -p "$work"; else work="$(mktemp -d -p "$HOME")"; keep=no; fi
work="$(cd "$work" && pwd)"
export WINEPREFIX="$work/prefix" WINEDEBUG=-all WINEDLLOVERRIDES="mshtml=;winemenubuilder.exe=d"
unset WAYLAND_DISPLAY
# an engine without its Mono would ask whether to fetch one, in a window nobody sees
ls -d "$engine"/share/wine/mono/* >/dev/null 2>&1 || { WINEDLLOVERRIDES="$WINEDLLOVERRIDES;mscoree=d"; echo "no Mono in this engine: programs of .NET do not run"; }
if [ -n "${PROBE_DXVK:-}" ]; then mkdir -p "$work/32"; cp "$PROBE_DXVK"/x86_64-windows/{d3d11,dxgi}.dll "$work/"; cp "$PROBE_DXVK"/i386-windows/{d3d11,dxgi}.dll "$work/32/"; WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d11,dxgi=n"; export DXVK_LOG_LEVEL=none; fi
Xvfb -displayfd 3 -screen 0 1280x800x24 3> "$work/display" 2> /dev/null &
xvfb=$!
trap '"$engine/bin/wineserver" -k 2>/dev/null; kill $xvfb 2>/dev/null; [ "${keep:-}" = no ] && rm -rf "$work"' EXIT
for _ in $(seq 40); do [ -s "$work/display" ] && break; sleep 0.25; done
export DISPLAY=":$(cat "$work/display")"
libs="-lsecur32 -ladvapi32 -lole32 -loleaut32 -luuid -lgdi32 -luser32 -lshell32 -lshlwapi -ld3d9 -lopengl32 -ld3d11 -ld2d1 -ldxgi -ldwmapi -lcomctl32 -lpdh -lwer -lversion -lruntimeobject -lwindowscodecs -ldcomp -ldwrite -lsetupapi -liphlpapi -lmsi -lnetapi32 -lwbemuuid -lcfgmgr32 -luxtheme -lntdll"
[ $# -gt 0 ] || set -- $(cd "$probes" && ls -- *.windows | sed 's/\.windows$//') msireg slowservice ownedfocus
# usblist needs a computer with a USB device that is no hub
if ! cat /sys/bus/usb/devices/*/bDeviceClass 2>/dev/null | grep -qvx 09; then
    set -- $(printf '%s\n' "$@" | grep -vx usblist); echo "SKIP usblist: this computer has no USB device"
fi
same=0; differ=0
# these also as 32-bit programs: what they use has code of its own for those, or was wrong only there once
# dchandle is not here: a software graphics card shares no pictures between 32-bit programs (no VK_EXT_map_memory_placed)
also32=" lastdraw d2dedge d2deffect lastframe siblings compose compswap dcrace dcsurface dctree localauth pnpentity devicetree "
for p in "$@"; do
    if grep -q -x -P "$p\t-" "$probes/known-differences.txt"; then echo "$p: not run, known-differences.txt says why"; continue; fi
    src="$probes/$p.c"; cc=x86_64-w64-mingw32-gcc
    [ -f "$src" ] || { src="$probes/$p.cpp"; cc="x86_64-w64-mingw32-g++ -static"; }
    build() { $cc "$@" -w -O1 "$src" -o "$work/$p.exe" $libs 2> "$work/$p.build"; }
    if ! build && ! { [ -n "${PROBE_INCLUDES:-}" ] && build -I "$PROBE_INCLUDES"; }; then echo "$p: does not build: $(grep -m1 -E 'error|undefined|cannot find' "$work/$p.build" | cut -c1-200)"; differ=$((differ + 1)); continue; fi
    (cd "$work" && timeout -k 5 180 "$engine/bin/wine" "$p.exe" > "$p.txt" 2> "$p.err")
    if python3 tools/wine/same.py "$p" "$work/$p.txt" "$probes" > "$work/$p.said" 2>&1; then same=$((same + 1)); else differ=$((differ + 1)); fi
    cat "$work/$p.said"
    if [[ "$also32" == *" $p "* ]]; then
        mkdir -p "$work/32"
        if (cc="${cc/x86_64/i686}"; work="$work/32"; build || { [ -n "${PROBE_INCLUDES:-}" ] && build -I "$PROBE_INCLUDES"; }); then
            (cd "$work/32" && timeout -k 5 180 "$engine/bin/wine" "$p.exe" > "$p.txt" 2> "$p.err")
            if python3 tools/wine/same.py "$p" "$work/32/$p.txt" "$probes" > "$work/32/$p.said" 2>&1; then same=$((same + 1)); else differ=$((differ + 1)); fi
            sed '1s/^/32-bit /' "$work/32/$p.said"
        else echo "32-bit $p: does not build: $(grep -m1 -E 'error|undefined|cannot find' "$work/32/$p.build" | cut -c1-200)"; differ=$((differ + 1)); fi
    fi
done
echo "$same the same as Windows, $differ not"
[ "$differ" = 0 ]
