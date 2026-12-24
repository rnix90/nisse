# A local model on every install (N-922 design, 2026-12-22)

Decided with Bert, one question at a time, and measured in the build VM (Fedora 44, 8 fast cores, 16 GB) with the model server held to 3 GB
of memory and 2 CPU cores to stand in for the 4 GB mini PC. The mini PC itself was NOT measured: its CPU is not recorded in the repo, so every
speed below is an upper bound (a desktop-class core), probably several times too fast for an Atom.

## The decisions

1. **The model:** a small instruct model of 1 to 3 billion parameters with an open license (Apache-2.0 or MIT preferred; the license read first).
2. **The runtime:** a CPU-only Ollama baked into the image; the GPU parts stay the optional fetch they are today.
3. **The job:** chat AND the Eye (vision), not chat alone.
4. **Where the files sit:** INSIDE the base image, not in a separate package.
5. **Routing:** no internet steps DOWN to the local model, and the panel says once, in plain words, "Working offline with the local model. It can answer questions and look at pictures, but it cannot change this computer." (Bert, 2026-12-22: this limit applies to the packed-in model; N-923k gives tools to a better model the person chose as the main one)

Bert also said (2026-12-22) that ISO size is not a concern while the image fits a 32 GB USB stick.

## What was found

### The runtime: Fedora's package cannot be used, so build upstream CPU-only

- Fedora 44's `ollama` is 0.12.11 (Apache-2.0 and others, 52 MB download). It depends on the ROCm stack: installing it brought 24 packages, about
  5 GiB. With Bert's answer on size that is allowed, but it does NOT serve the Anthropic Messages endpoint: `POST /v1/messages` returned 404
  (tested). nisse's `ollama` backend kind talks to Claude Code through that endpoint, so Fedora's package cannot be the baked-in runtime. Fedora's
  `llama-cpp` (b6153) also depends on ROCm and is from before llama.cpp's Anthropic endpoint, so it is out too.
- Upstream Ollama v0.40.25 built CPU-only from source in the VM with `cmake -B build && cmake --build build` (about 7 minutes on 8 cores; no GPU
  toolchain installed, so no GPU backend). It needs Go 1.26.12 or newer: Fedora 44 ships 1.26.1, so the build must be allowed to fetch a Go toolchain
  (`GOTOOLCHAIN=auto`) or a newer Go must be packaged. Result: the `ollama` binary (43 MB), `build/lib` (45 MB) and the llama.cpp server with its CPU
  variants (144 MB). The CPU variants run from `sse42` (old Atoms) up to Sapphire Rapids and Zen 4, chosen at run time, so an Atom without AVX is covered.
- It serves `/v1/messages` (tested: a 200 with a Claude-shaped answer). Qwen3 models "think" first by default, which spends tokens; the Anthropic
  answer showed a `thinking` block.
- The build has no version string (`0.0.0` in `/api/version`): the RPM must set it.

### Models (both Apache-2.0: `ollama show --license` prints the Apache License 2.0 text for each)

| Model | Pull size | Memory in use (server, 3 GB limit) | Speed on 2 fast cores |
|---|---|---|---|
| `qwen3:1.7b` (text) | 1.4 GB | 1.87 GB at a 4096 context | 17 to 18 tokens a second for the answer; 28 prompt tokens in 0.06 to 0.6 seconds |
| `qwen3-vl:2b-instruct` (text and pictures) | 1.9 GB | 2.75 GB with one 800x480 picture | an 800x480 picture is about 1070 prompt tokens and took 61 seconds to read; 32 tokens of answer took 2.2 seconds (14.5 a second) |

- The picture test was a drawn screen with three labels. The 2B vision model read all three correctly ("Install nisse", "Next", "Cancel").
- One vision model can answer plain questions too, so a single 1.9 GB model could serve both jobs; two models would not fit in 4 GB at once.
- The first measurement, with Ollama's default thread count (8) on 2 allowed cores, ran at 0.1 tokens a second: a thread count above the cores
  that exist collapses the speed. The service must set the thread count to the machine's real cores (the Modelfile `num_thread`, or the host's CPU
  count read at start), not leave Ollama's guess.

### What Claude Code can do with a small model (measured)

- Full Claude Code (tools, its own system prompt) against `qwen3:1.7b`: its first request is at least 4096 tokens, and processing them took 94
  seconds at 44 tokens a second on 2 fast cores; the run was cut at 100 seconds without an answer. On an Atom this is minutes before the first
  word, and the context needed (Claude Code assumes 1M for an unknown model; the server's 4096 truncates it) does not fit a 4 GB machine's memory.
  Full agent work (tools that change the machine) is therefore NOT offered by the local model.
- Claude Code trimmed to chat (`--tools "" --system-prompt "..." --setting-sources "" --strict-mcp-config --no-session-persistence`): a request of 471
  tokens answered "Hello, world!" in 18 seconds (including loading the model). So offline chat through Claude Code works, without tools.
- Claude Code prints a warning for a model name it does not know ("assumes a context window of 1m tokens"); the daemon must set the window it
  documents for a gateway model, or the warning appears in the chat.

## What this means for the design

- Offline, nisse answers questions and describes pictures; it does not run machine-changing tools. The panel's one line says so in plain words next to
  "Working offline with the local model." Bert is asked to confirm this limit (`docs/planning/OVERNIGHT-QUESTIONS.md`).
- The baked-in files are the Ollama build and one model (the 2B vision model is the candidate for both jobs). Ollama and its libraries are about 0.2 GB,
  the model 1.9 GB.
- The Eye through the local model: a 61-second picture on fast cores means minutes on a 4 GB Atom, so the local Eye is for the AI's occasional look,
  not for every step; the panel says when it is looking.

## NOT measured

- Anything on the mini PC (its CPU, whether it has AVX, its real memory use with the desktop running).
- The ISO's added size (the image carries about 2.1 GB of uncompressed files; compression is measured at the first build).
- A model other than the two above (the candidate list was not compared: Qwen3-VL 2B was picked because it is small, Apache-2.0 and reads text in
  a picture; Llama 3.2 is out for its community license, and Phi-4-mini is 3.8 B, over the 1 to 3 B range).
- Model quality beyond one picture and one sentence.

## The build (N-923), in lettered parts

- N-923a: the Ollama RPM (CPU-only from upstream source with a pinned tag, the version string set, a newer Go fetched or packaged, built in mock),
  with the license manifest entry.
- N-923b: the model RPM (qwen3-vl:2b-instruct) with its Apache-2.0 text, installed into the model folder, in the base image.
- N-923c: the service (a systemd unit, the thread count from the machine's cores, loopback only, off until needed so it holds no memory).
- N-923d: the daemon's offline step-down (no internet routes to the local backend), the one plain line in the panel, and chat through trimmed Claude
  Code with the window set.
- N-923e: the local Eye (the screen tools' vision route points at the baked-in model when nothing else is set).
- N-923f: tests with a stand-in server; a QEMU run at 4 GB with the network cut; measured on the mini PC; `docs/local-model.md` updated with real numbers.
- N-923g: the ISO rebuild and the install harness run.

## Built so far (2026-12-22)

- N-923a, `nisse-ollama`: upstream v0.40.25, CPU only, 22 MB RPM (86 MB installed), built in mock in about 25 minutes (network needed for the Go toolchain,
  the modules and the pinned llama.cpp). rpm refused it first because the build left its directory in the libraries' runpath; the spec rewrites it with patchelf.
- N-923b, `nisse-model-qwen3-vl`: the model's own files (manifest and five blobs, 1.9 GB, each pinned by sha256) as a 1.7 GB RPM under `/usr/share/nisse/models`,
  with the Apache-2.0 text as its license file. The image grows by about 1.8 GB.
- N-923c, `nisse-local-model`: three units. A socket on 127.0.0.1:11436 is the only thing up at rest. The first connection starts a `systemd-socket-proxyd`, which
  needs `nisse-local-model.service` (private port 11435, one request at a time, one model in memory, a throwaway user, a read-only system, a memory ceiling of 75%,
  killed first when memory runs out). The proxy exits after 5 quiet minutes and the server stops with it (StopWhenUnneeded), so the model's memory is free again.
  Ollama does not tell systemd when it is ready and the proxy would drop the very first connection, so the start waits for the private port.
- Found on the way: Ollama 0.40 writes a metadata folder into its model folder, which fails on a read-only `/usr`. The service's own writable folder under
  `/var/lib` therefore holds symlinks to the baked-in manifest and blobs; the baked-in files are never touched.
- Proved in the build VM: at rest the server is not running; the first connection starts it and is answered; the model is listed; nothing is open beyond loopback;
  the server stops after the idle time and a later connection starts it again; a real answer to a one-line question took 3.4 seconds with 2.5 GB resident (8 fast
  cores, so an upper bound on speed, not a measure of the mini PC).
- NOT done: the daemon's offline step-down and the panel line (N-923d), the local Eye (N-923e), a 4 GB QEMU run with the network cut and the mini PC (N-923f), the thread
  count on a machine where Ollama guesses wrong (it picked 8 on a 2-core limit in the spike; on a real machine its default has not been measured), and the ISO.

## The Eye (N-923e, 2026-12-22)

- With "Never Send Pictures to Claude" on and no eye chosen anywhere, the screen tools use the local model as the eye (`Config::eye`); the setting is offered in
  Settings whenever a local model is named for offline use. By default the eye is still Claude: nothing changes for a person who has not asked.
- Proved in the build VM through the sandboxed service: the 800x480 test screen was read correctly ("Install nisse", "Next", "Cancel") in 24.5 seconds including
  loading the model (1070 prompt tokens); the service's memory peak was 3.98 GB on this 16 GB machine. That peak counts the model files held in the page cache
  as well as the working memory, so it is not a measure of what a 4 GB computer needs: it MAY not fit there, and the first look may be slow. N-923f measures it
  on a 4 GB machine; if it does not fit, the options are a smaller picture, the 1.7B text model for chat only, or a longer wait.
- NOT built: the panel line that says the AI is looking (the screen service already marks its use for the panel; whether the local eye needs its own wording is
  left to N-923f).

## Measured at 4 GB with the network cut (N-923f, 2026-12-24)

`tools/vm/offline_check.py`: the live system (the harder case, what it writes sits in memory) with 4096 MB, two cores of a Ryzen 7 5800X, the network cable pulled, SELinux enforcing,
no Claude Code on it. The question goes to the nisse daemon, as the panel sends it.

| | |
|---|---|
| At rest | 1771 MB used, 2125 MB available, the model server not running |
| First question after a start | 269 s to the first word: nearly all of it reads the 1.9 GB model from the compressed image on a virtual CD. An installed disk was not measured |
| Next question in the same chat | 21 s to the first word, 24 s in all; it remembered the first |
| Speed | reads 14.7 and writes 12.3 tokens a second |
| A picture of the screen, 800x500 | 123 s, 1086 tokens, and it read the names of both icons, the time and the date |
| Model server | 2359 MB in use, 2559 MB at its highest |
| Whole computer while it answers | 732 MB available, 1.3 to 1.7 GB in compressed swap; nothing was killed |

So 4 GB is enough, with nothing to spare: other programs are pushed into compressed swap while the model is loaded. The mini PC is still not measured.

What the check found, all fixed the same day:
- **The local model had never answered on any image.** SELinux refused port 11436 to its socket, because systemd opens a socket under the type of the program its service names, and
  `systemd-socket-proxyd` may open only a few ports. The build VM is permissive, so its tests passed. The unit starts a two-line script instead (nisse-local-model 0.1-5), and
  `tests/rpm/test_nisse_local_model.sh` refuses the old form.
- A computer that has never been online has no Claude Code, and offline chat went through Claude Code. The daemon now asks the model itself when Claude Code is not there
  (`local_chat.rs`).
- A server that needs more than two seconds to start counted as away. One on this computer is waited for, up to a minute.
- A busy computer that was slow to say whether it is online was taken to be online, and the question went looking for Claude. What was known before now stands.
