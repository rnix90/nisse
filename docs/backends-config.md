# Backend configuration (`backends.toml`)

Where it lives: `$NISSE_CONFIG`, else `$XDG_CONFIG_HOME/nisse/backends.toml`, else `~/.config/nisse/backends.toml`. A
missing file means the Max account for everything. The daemon reads it again on every call, so an edit takes effect
without a restart. A file that cannot be used falls back to the Max account with authority supervised (fail closed) and a
`config-warning` record in the audit log (once, not on every call).

```toml
# How much the AI may do without asking: "autonomous" (default) or "supervised". Anything else counts as supervised.
authority = "autonomous"
# How long an approval waits for an answer before it expires and counts as denied. Default 900; zero is refused.
approval_expiry_secs = 900

# Whether a backend that is not reachable steps up to the fallback named in its entry: "on" (default) or "off". Anything
# but exactly "on" counts as off, because a step up can send work off this computer.
fallback = "on"

# The backend used for every kind of work that has no route of its own.
main = "max"

[[backends]]
name = "max"          # names are unique and not empty
kind = "max"          # the Max account, through the CLI's own login; takes no base_url

[[backends]]
name = "desk"
kind = "ollama"       # Ollama's native Anthropic endpoint
base_url = "http://192.0.2.10:11434"   # required, http or https
model = "gpt-oss:20b"                  # required
fallback = "max"      # optional: where to step up to when this one is not reachable

# Per-category routes. Categories: "chat" (conversation and code), "vision" (looking at images) and
# "background" (jobs nobody is waiting on). A category with no entry uses `main`, except "vision" (see The Eye below).
# Anything else is refused.
[routes]
vision = "desk"
```

## Targets

Each backend is one of four targets, read from its kind and address:

| Target | When |
|---|---|
| `max-account` | `kind = "max"` |
| `local-ollama` | `kind = "ollama"` and the host is `localhost`, `127.x.x.x` or `::1` |
| `remote-ollama` | `kind = "ollama"` and any other host (the machine may be away; see N-212 and N-213) |
| `provider-account` | `kind = "codex"`, `"antigravity"`, `"grok"` (N-921b: a vendor's own CLI signed in as the person) or `"api"` (N-921f: a company's Anthropic-compatible address and a key) |

## Provider CLIs (N-921b)

```toml
[[backends]]
name = "openai"
kind = "codex"        # or "antigravity" or "grok"; takes no base_url
model = "gpt-5"       # optional: the CLI's own default when left out
```

A provider backend is run by its own driver (`DriverRunner` with a `CliDriver` per vendor, `docs/providers.md`), not by Claude Code: the
message goes to the CLI on standard input, its JSON lines become the chat, and its own session id is kept (in `provider-sessions.json` beside
the sessions file, ids only) so a later message resumes. The daemon never probes one (its own login and network are the CLI's business), a
signed-out CLI is reported in plain words ("... is not signed in. Sign in from Settings, then try again."), and a provider whose driver is
not built yet answers "The ... provider is not set up in this version yet." and never falls back to Claude Code, which would send the work to a
company the person did not pick. The drivers: Codex (N-921c, seen running against a stand-in model server), Antigravity (N-921d) and Grok Build (N-921e), the last two written from the vendors' documentation and never seen running. The Eye (`vision` route)
cannot be a provider CLI: the picture tools only use Claude or an Ollama model, so the file is refused.

## Other API Key (N-921f)

```toml
[[backends]]
name = "deepseek"
kind = "api"
base_url = "https://api.deepseek.com/anthropic"   # required, http or https: the company's Anthropic-compatible address
model = "..."                                      # required: the company's own model name
```

For a provider with only an OpenAI-style API (N-921j), give its address up to and without `/chat/completions` and say so:

```toml
[[backends]]
name = "other"
kind = "api"
style = "openai"                           # absent: Anthropic's style
base_url = "https://api.example.com/v1"
model = "their-model"
```

`services/crates/nisse-gateway` translates between the two. The daemon opens it when a turn starts and closes it when the turn ends: a port of its own on 127.0.0.1 and a
password made for that turn. Claude Code gets those; the provider's key stays in the daemon, so no process of the turn has it. Words, pictures, tools and their results, streams
and errors are translated; a field the provider says it will not take (`max_tokens`, `stream_options` and three more) is left out and the request is asked again. What does not
exist on the other side is dropped: thinking blocks, prompt caching marks, Anthropic's own web search. Tested against a stand-in provider (`cargo test -p nisse-gateway`), not
against a real company.

An `api` backend is run by Claude Code, pointed at the address by its environment (`ANTHROPIC_BASE_URL`, `ANTHROPIC_MODEL`), with the key as
`ANTHROPIC_AUTH_TOKEN`. The key lives only in the wallet, under the secret named `api-key-` and the backend's name in lowercase letters, digits
and dashes (the daemon tells the panel the name as `key_secret`). The daemon reads it when the turn starts and hands it to that turn's process
alone: it is in no config, audit record, session file or debug print (`tests/api_key.rs` checks each), and a turn without the key stops with
"The key for NAME is not in the wallet yet. Add it in Settings, then send the message again." The panel's Settings has a key box per `api`
backend (it enables once the settings are saved, because the wallet name comes from the saved settings) and a "Use DeepSeek Address" button.
The button fills the address only: DeepSeek's own pages disagree on model names (2026-12-22: `deepseek-flash[1m]` on one,
`deepseek-v4-pro[1m]` on another), so the person types the model. Not probed for reachability (a company's address is not a machine that may
be away); the Eye cannot be an `api` backend. A provider that has only an OpenAI-style API is reached
through nisse's gateway: `style = "openai"`, below.

## The Eye (N-621)

The eye is the model that looks at the screen for the AI (nisse's screen tools, `docs/nisse-screen.md`). It is the
`vision` route; with no such route it is the system's default in `/etc/nisse/eye.toml`, and with neither it is Claude,
the session's own model. A missing route never means `main` here.

```toml
# /etc/nisse/eye.toml: one backend without a name
kind = "ollama"
base_url = "http://127.0.0.1:11436"
model = "qwen3-vl:8b-instruct"
```

`eye_pictures = false`, at the top of `backends.toml`, is "Never Send Pictures to Claude": with a model eye the screen
tools hand the session words and positions only, and never fall back to Claude when the eye cannot be reached. It governs
those tools; an AI with a shell could still take a screenshot itself. The eye's `fallback` is never followed. A
`backends.toml` or `eye.toml` that cannot be understood makes the picture tools refuse.

With `eye_pictures = false` and no eye chosen anywhere (no `vision` route and no system eye), the eye is the backend named by `offline` (N-923e): the
local model looks at the screen, so "Never Send Pictures to Claude" works on every install and not only where a person runs their own model. A person
who has not asked for it keeps Claude as the eye, and a chosen eye (a route, or the system's) always wins.

## What is refused

An Ollama backend without a `base_url` or a `model`; an address that is not an http or https web address; a Max backend
with a `base_url`; two backends with one name, or an empty name; a `main` or a route that names no backend; a route for a
category that does not exist (a typo would otherwise silently route nothing).

`Config::backend_for(category)` is the one place that turns a category into a backend; N-211 and N-213 build on it.

## When a backend is away (N-212, N-213)

Decision (Bert, 2026-11-14): by default a turn steps up by itself through the fallbacks named in the config and the chat
is told; a config switch turns that off.

- Before a turn goes to an Ollama backend, the daemon checks that it is there: it connects to the address and, for http,
  asks `GET /api/version` (any answer below 500 counts; a failing server, silence for 2 seconds, something that is not
  http and a closed port do not; https is checked by connecting only). The Max account is never probed.
- If the backend is not reachable, the turn goes to the backend named in its `fallback`, then that one's `fallback`, and so
  on. The chat gets a first line such as `[desk is not reachable; using max for this message]` and the audit log a
  `backend-fallback` record. Only fallbacks the file names are ever used: nothing reaches the cloud unless the Max account
  is written into a chain. A fallback to a backend that names none ends the chain.
- If nothing in the chain is reachable, or there is no fallback, or `fallback = "off"`, the turn fails with a plain message
  naming what was tried (and saying fallbacks are switched off when that is why); it is never sent anywhere else.
- A machine that comes and goes would bounce a session between backends, so a result is remembered (30 seconds while
  up, 5 while down) and a backend that was down must answer twice in a row before it is used again; one that was up is
  dropped on its first failure.
- A `fallback` that names no backend, names itself, or leads back into its own chain is refused when the file is read.
- `ResolveBackend(category)` on D-Bus gives the same answer a turn would get (`name`, `target`, `fell_back`, `note`), for
  every tool that needs a backend.

## Editing it from the panel (N-216)

The Settings tab of the panel reads the config with `GetConfig` and saves it with `SetConfig(config_json, by)`. A save is
checked exactly like the file is (an invalid config is refused with the reason and nothing is written), the previous file is
kept next to it as `backends.toml.bak` (even a broken one), the file is rewritten from the settings (so comments in a
hand-edited file are not kept; the file says so in its first line), and the change is audited as `config-changed` with the
device and the names of the backends (no addresses). It takes effect on the next message because the daemon reads the file
every time. A file the daemon cannot use shows in the panel with the reason, and saving replaces it.

The panel edits: authority, how long an approval waits (seconds), whether fallbacks are on, the backends (name, kind, address,
model, fallback; renaming and removing follow every reference), the main backend and the three routes (the "vision" one is the row "Eye", with "Never Send Pictures to
Claude"). Not edited there: the
CLI hang limit (still `NISSE_CLI_HUNG_SECS` in the daemon's environment, default 10 minutes) and the guardrail hold (derived
from the approval wait, capped at 1100 seconds).

## When the internet is away (N-923d)

`offline = "NAME"` at the top of the file names the backend a turn steps down to when the computer has no way out to the internet. It must be an
Ollama backend (the local model; the Max account and the provider CLIs need the internet themselves). While offline, a turn for the Max account, a
provider CLI or an `api` backend (an `api` backend at a private home-network address needs no internet and is left alone) runs on the offline backend as
chat only: Claude Code is started with no tools, a short system prompt and no project settings, because the full agent prompt is thousands of tokens that a
small model on a small computer cannot read in a useful time (`docs/local-model.md`). Whether an Ollama backend's turns may use tools (N-923k, Bert 2026-12-22): `tools = false` on the backend switches them off; not said means yes, but only for a model of 7 billion
parameters or more, whose size the daemon asks Ollama for (`POST /api/show`, remembered 10 minutes). A smaller model, and one whose size cannot be found, answers chat only (no tools,
a short system prompt), whatever the internet, and the chat is told why once per session. `tools` is refused on any other kind. The packed-in 2B model is therefore chat only; a
bigger model the person picks as the main backend gets tools. The settings page has an Allow Tools switch on each Ollama backend, greyed out below 7 billion.

The chat is told once per spell offline: "Working offline with the
local model. It can answer questions and look at pictures, but it cannot change this computer." It is said again after the internet has been back and goes away again. With no `offline` key nothing steps down.

Whether the internet is away is NetworkManager's own connectivity check (none, behind a captive portal and limited all count as away); when NetworkManager
or the system bus cannot be read, the internet is believed to be there, so a computer without it is never cut off from the cloud.

The system's own file, `/etc/nisse/backends.toml` (shipped by `nisse-local-model`), is the config of anyone with no `backends.toml` of their own: the Max
account as main, the local model as `local`, and `offline = "local"`. A file Settings writes takes its place. A damaged system file falls back to the Max
account alone.
