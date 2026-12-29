#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927o: nisse's software Vulkan, built with: tools/rpm/mock-build.sh nisse-software-vulkan
#   test_nisse_software_vulkan.sh           what is in the package
#   test_nisse_software_vulkan.sh --live    unpack it into a folder of its own and hand a signal from one device to another (needs gcc, vulkan-headers and vulkan-loader-devel; installs nothing)
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
rpmf="$(find out/rpmbuild/RPMS -name 'nisse-software-vulkan-[0-9]*.rpm' | sort -V | tail -1)"
[ -n "$rpmf" ] || { echo "FAIL: the package is not built (tools/rpm/mock-build.sh nisse-software-vulkan)"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/lib64/nisse/libvulkan_lvp.so /usr/share/nisse/vulkan/software.json; do grep -qx "$f" <<< "$files" && ok "$f" || bad "the package lacks $f"; done
grep -q '"/usr/share/nisse/vulkan/software.json"' services/crates/nisse-winrun/src/graphics.rs && ok "nisse-win-run looks for it there" || bad "nisse-win-run looks elsewhere"
grep -q -E 'vulkan/(icd|implicit_layer|explicit_layer)\.d|^/usr/lib64/[^/]*\.so' <<< "$files" && bad "other programs would find it: $files" || ok "no other program finds it by itself"
[ "$(rpm -qp --provides "$rpmf" | grep -c '\.so')" = 0 ] && ok "it offers the system no libraries" || bad "it provides $(rpm -qp --provides "$rpmf" | grep '\.so')"
rpm -qp --requires "$rpmf" | grep -qx vulkan-loader && ok "it asks for the Vulkan loader" || bad "no Vulkan loader"
grep -q '/usr/share/licenses/nisse-software-vulkan/' <<< "$files" && ok "the license text" || bad "no license text"
[ -f packaging/rpm/nisse-software-vulkan/HOLD ] && ok "it is on hold with nisse's Wine" || bad "it is not on hold"
echo "size: $(du -h "$rpmf" | cut -f1), installed $(($(rpm -qp --qf '%{SIZE}' "$rpmf") / 1048576)) MB"
if [ "${1:-}" = --live ]; then
    w="$(mktemp -d)"
    trap 'rm -rf "$w"' EXIT
    rpm2cpio "$rpmf" | (cd "$w" && cpio -idm --quiet)
    sed "s|/usr/lib64|$w/usr/lib64|" "$w/usr/share/nisse/vulkan/software.json" > "$w/here.json"
    if gcc -Wall -o "$w/ask" tests/rpm/shared_signal.c -lvulkan; then
        said="$(VK_DRIVER_FILES="$w/here.json" timeout 60 "$w/ask" 2>&1)" && ok "$(tail -1 <<< "$said") ($(head -1 <<< "$said"))" || bad "$said"
        # the test itself: Fedora's driver cannot, or this package has done its work and can go
        own="$(ls /usr/share/vulkan/icd.d/lvp_icd*.json 2>/dev/null | head -1)"
        if [ -n "$own" ]; then VK_DRIVER_FILES="$own" timeout 60 "$w/ask" >/dev/null 2>&1 && echo "note: Fedora's driver can do it too now; this package may not be needed any more" || ok "Fedora's own driver cannot, so the test tells them apart"; fi
    else bad "the test program was not built"; fi
fi
[ "$fail" = 0 ] && { echo "PASS: nisse-software-vulkan"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
