# nisse's baked-in local model (ledger N-923b, docs/local-model.md): Qwen3-VL 2B instruct, the small model that can chat AND read a picture. The files
# are Ollama's own (the manifest and five blobs of qwen3-vl:2b-instruct), laid out the way Ollama's model folder expects them; the service of N-923c
# points OLLAMA_MODELS at /usr/share/nisse/models. The model is Apache-2.0 (the license layer of the model, installed as the license file).
%global debug_package %{nil}
%global _binary_payload w3.zstdio
%global modeldir %{_datadir}/nisse/models

Name:           nisse-model-qwen3-vl
Version:        2b_instruct
Release:        1%{?dist}.nisse1
Summary:        Qwen3-VL 2B instruct, the local model for nisse
License:        Apache-2.0
URL:            https://ollama.com/library/qwen3-vl
Source0:        manifest-2b-instruct.json
Source1:        blob-sha256-2288b043131565ce643c8200cbfdec28f7621b84ffd7cc48336c812740e0b66a
Source2:        blob-sha256-bd2179e37645d5435e0214e5399e5997408a7e9685ba527cbb60726e6a32fd99
Source3:        blob-sha256-4dc7bc5863d7fc3ad784acf677f72f009ab5fd3758855f1996b678b621817190
Source4:        blob-sha256-7339fa418c9ad3e8e12e74ad0fd26a9cc4be8703f9c110728a992b193be85cb2
Source5:        blob-sha256-f6417cb1e26962991f8e875a93f3cb0f92bc9b4955e004881251ccbf934a19d2
BuildArch:      x86_64
Requires:       nisse-ollama

%description
The model nisse uses when there is no internet: it answers questions and describes pictures on this computer. The files are the model's own, laid
out for the Ollama folder. The model's license, Apache-2.0, is installed with it.

%prep

%build

%install
install -Dpm 0644 %{SOURCE0} %{buildroot}%{modeldir}/manifests/registry.ollama.ai/library/qwen3-vl/2b-instruct
for s in %{SOURCE1} %{SOURCE2} %{SOURCE3} %{SOURCE4} %{SOURCE5}; do
    install -Dpm 0644 "$s" "%{buildroot}%{modeldir}/blobs/$(basename "$s" | sed 's/^blob-//')"
done
# the license layer (Source4: the third layer of the manifest, the Apache-2.0 text)
install -Dpm 0644 %{SOURCE4} %{buildroot}%{_licensedir}/%{name}/LICENSE

%files
%license %{_licensedir}/%{name}/LICENSE
%{modeldir}

%changelog
* Tue Dec 22 2026 Bert <266182601+rnix90@users.noreply.github.com> - 2b_instruct-1.nisse1
- First build for nisse: qwen3-vl:2b-instruct from Ollama's registry, pinned by sha256 (N-923b)
