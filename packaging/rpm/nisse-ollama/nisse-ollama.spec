# nisse's baked-in Ollama (ledger N-923a, docs/local-model.md): the upstream source at one pinned tag, built CPU-only. Fedora's own ollama (0.12.11)
# pulls the ROCm stack and has no /v1/messages endpoint, which nisse's Claude Code path needs; this one has it and no GPU runtime. The build fetches
# the Go toolchain the source asks for, the Go modules and the pinned llama.cpp (so the chroot needs the network: ./needs-network). Nothing starts by
# itself: the service unit is a later part (N-923c).
%global debug_package %{nil}
%global _missing_build_ids_terminate_build 0
# the program's own libraries are private to it: not offered to, or required from, the rest of the system
%global __provides_exclude_from ^%{_prefix}/lib/ollama/.*$
%global __requires_exclude ^lib(ggml|llama|mtmd).*\.so.*$

Name:           nisse-ollama
Version:        0.40.25
Release:        1%{?dist}.nisse1
Summary:        Ollama, CPU only, for nisse's local model
# The program is MIT. Its Go modules and the pinned llama.cpp carry their own licenses (llama.cpp is MIT); the full list for the license manifest
# of N-918 was NOT read in this build.
License:        MIT
URL:            https://github.com/ollama/ollama
Source0:        ollama-%{version}.tar.gz
BuildRequires:  cmake >= 3.24
BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  golang
BuildRequires:  git-core
BuildRequires:  make
BuildRequires:  patchelf
Provides:       ollama = %{version}
Conflicts:      ollama

%description
Ollama runs language models on this computer. This build has the CPU backends only (from the oldest x86-64 Atom up) and no GPU runtime. nisse
installs it so that the AI still answers with no internet.

%prep
%autosetup -n ollama-%{version}

%build
# the Go the source asks for is newer than Fedora's: let go fetch that toolchain
export GOTOOLCHAIN=auto
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j%{_smp_build_ncpus}
# the same program again with the version string set (the cmake step leaves it at 0.0.0)
go build -trimpath -ldflags "-s -w -X github.com/ollama/ollama/version.Version=%{version}" -o ollama-nisse .

%install
install -Dpm 0755 ollama-nisse %{buildroot}%{_bindir}/ollama
install -d %{buildroot}%{_prefix}/lib/ollama
cp -a build/lib/ollama/. %{buildroot}%{_prefix}/lib/ollama/
# the build left its own directory in the libraries' runpath: they look next to themselves only
find %{buildroot}%{_prefix}/lib/ollama -type f \( -name '*.so' -o -name '*.so.*' -o -name llama-server -o -name llama-quantize \) \
    -exec patchelf --set-rpath '$ORIGIN' {} +

%check
./ollama-nisse --version 2>&1 | grep -q "%{version}"

%files
%license LICENSE
%{_bindir}/ollama
%{_prefix}/lib/ollama

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 0.40.25-1.nisse1
- First build for nisse: upstream v0.40.25, CPU only, with the version string set (N-923a)
