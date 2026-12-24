# Choose your AI provider (N-920 design, 2026-12-21)

Decided with Bert, one question at a time. The facts below come from one round of plain web searches on 2026-12-21 (no paid tools); each line
says what was read and where. Anything marked UNVERIFIED must be checked before it is built on (a spike step in the N-921 parts).

## The decisions

1. **The list.** The first-boot page offers: Claude, OpenAI, Google, xAI Grok Build, Other API Key, Local Model (N-922). Cursor was proposed, then
   replaced by xAI Grok Build (Bert: "Grok Build replaces Cursor"). Grok models are not offered through any other CLI.
2. **The driver.** Each provider with a coding CLI is driven through its own CLI, signed in like Claude Code is (best fit with subscriptions):
   Claude Code, OpenAI Codex CLI, Google Gemini CLI, xAI Grok Build. Other API Key (DeepSeek and the like) goes through Claude Code pointed at
   the provider's Anthropic-compatible address (`ANTHROPIC_BASE_URL`), or a translating gateway where the provider has none. Each CLI needs its own
   daemon driver and its own answer for the guardrail and the audit (below).
3. **Keys and data.** A pasted key lives in the KDE wallet through the nisse-secrets crate: never in a config file, never in the repo. When a
   provider is picked, one plain sentence says the person's prompts and the files the AI reads go to that company.
4. **The setup page.** One list; right after the pick, a sign-in window (the four CLIs) or a key box (Other API Key). The person may skip and finish
   in Settings. Until a provider is ready, the Local Model (N-922) answers.
5. **Terms.** The provider's own terms and privacy link are shown in a pane, with one Accept each, as the Chrome option has. Nothing is installed for a
   provider whose terms are declined. Each CLI is installed from the vendor's own source, so nisse never redistributes one.

## What the repo has today (verified in the ledger and docs, 2026-12-21)

The daemon's backends are `max` (the Claude CLI's own login) and `ollama`, routed by `backends.toml` (`docs/backends-config.md`). The guardrail, the audit
hook and the snapshot pair are built on Claude Code's hooks and managed settings (N-204, N-226, N-306). The Claude install and sign-in window is N-515b
(`docs/claude-code-setup.md`).

## The facts, per provider

### OpenAI Codex CLI
- Install: `curl -fsSL https://chatgpt.com/codex/install.sh | sh`, npm `@openai/codex`, or Homebrew. Linux is supported.
- Sign-in: running `codex` prompts to sign in with a ChatGPT account (Plus, Pro, Business, Edu, Enterprise; also Free and Go per one page). A key works
  headless: `printenv OPENAI_API_KEY | codex login --with-api-key`. A ChatGPT access token can be read from stdin for scripts.
- Limits: some features need ChatGPT sign-in (cloud features); API-key use is billed at standard API rates.
- Hooks: yes. Events include PreToolUse, PermissionRequest, PostToolUse. Managed hooks can be set in `requirements.toml` under `[hooks]`, pinned with
  `[features].hooks = true`, and `allow_managed_hooks_only = true` ignores user, project and session hooks. So a guardrail and an audit are possible.
- Not found: the binding terms text; how `requirements.toml` pins the sandbox and approval policy (read in N-921a: see the headless protocol section; the binding terms text is still not found).
- Sources: https://developers.openai.com/codex/auth , https://developers.openai.com/codex/hooks , https://developers.openai.com/codex/quickstart

### Google Gemini CLI
- Install: npm `@google/gemini-cli`, Homebrew, or npx. Licence Apache 2.0 (so redistribution is allowed; the nisse plan is still to install from upstream).
- Sign-in: a Google account (free tier, stated by Google as 60 requests a minute and 1,000 a day), a Gemini API key from AI Studio (per-token), or
  Vertex AI. Google's terms differ between the account login (it goes through Gemini Code Assist) and the API key.
- Hooks: yes, BeforeTool and AfterTool, in `settings.json`; BeforeTool can block or rewrite a tool call. System settings at `/etc/gemini-cli/settings.json`
  override user and project files, and a Policy Engine (TOML rules, admin tier wins) allows, denies or asks per tool.
- Caveat from Google: a user can set `GEMINI_CLI_SYSTEM_SETTINGS_PATH` to skip the system file, so the controls are not a hard boundary unless the CLI is
  launched through a wrapper that sets it (nisse's daemon would be that wrapper).
- Sources: https://geminicli.com/docs/hooks/ , https://geminicli.com/docs/reference/policy-engine/ , https://geminicli.com/docs/cli/enterprise.md

### xAI Grok Build
- Install: `curl -fsSL https://x.ai/cli/install.sh | bash` (puts `grok` and `agent` in `~/.grok/bin`).
- Sign-in: a browser on first launch; `grok login --device-auth` for a remote machine; an API key by environment variable for scripts (the variable is `XAI_API_KEY`: confirmed by the CLI's own message, N-921a). Which subscriptions qualify is still unclear (N-921a: only an API key is confirmed; a SuperGrok plan is billed separately from the API, and browser sign-in may cover it, not confirmed; the driver offers the browser sign-in and the key and lets the vendor decide).
- Hooks: yes, JSON files in `~/.grok/hooks/*.json` and project `.grok/hooks/*.json` (project hooks need a trust step); it also reads Claude Code and
  Cursor hook files. Permission rules, modes, hooks and an OS sandbox are independent layers. Settings cannot be overridden by the user when set in
  `/etc/grok/requirements.toml` (N-921a: the official page puts it at the top; the order below it is from third-party pages, which the driver does not need).
- Newest of the four CLIs (version 0.1.0 at the time of the sources, 1.0.116 on 2026-12-22): expect change.
- Sources: https://docs.x.ai/build/overview , https://docs.x.ai/build/features/hooks , https://docs.x.ai/build/enterprise , https://docs.x.ai/build/features/permissions

### Other API Key (DeepSeek as the worked example)
- DeepSeek documents an Anthropic-compatible address, `https://api.deepseek.com/anthropic`, used by Claude Code with `ANTHROPIC_BASE_URL`, an auth token
  variable and a DeepSeek model name. Model names have changed between versions (read them from the vendor at build time). A third-party page says to use
  the bare `/anthropic` root (Claude Code adds the path itself); a different tutorial recommends an OpenAI-style `/v1`, flagged as possibly outdated.
  Not tested against a live endpoint.
- Other hosts (DeepInfra, for one) also publish an Anthropic-compatible address. A provider with only an OpenAI-style API needs a translating gateway
  (nisse's own, `services/crates/nisse-gateway`, since 2026-12-24: `docs/backends-config.md`).
- The guardrail and the audit keep working unchanged here, because Claude Code is still the harness. The cost is a key billed per use and model quirks.
- Sources: https://api-docs.deepseek.com/quick_start/agent_integrations/claude_code/ , https://docs.deepinfra.com/integrations/anthropic.md

### Cursor (dropped)
Researched before it was replaced: its CLI (`agent`, formerly `cursor-agent`) signs in by browser or a `CURSOR_API_KEY`, and has hooks, but the CLI had open
reports of user-level hooks not loading and of an `ask` decision being ignored. Its terms text was not found. Recorded so the choice is not reopened blind.

## The headless protocol (N-921a, 2026-12-22)

Read from the vendors' pages in plain web searches, and checked by installing each CLI in the build VM and running it signed out
(versions: Codex 0.179.0 and Gemini CLI 0.74.1 from npm, Grok 1.0.116 from the vendor's installer; the Grok page said 0.1.0, so the version moves fast).
No CLI was run signed in: nisse has no account of its own for any of them, so a real answer was never seen. Output shapes of the events are from the
vendors' docs, not from a run.

| | Codex | Gemini CLI | Grok Build |
|---|---|---|---|
| Headless call | `codex exec "prompt"` | `gemini -p "prompt"` | `grok -p "prompt"` (`--single`) |
| Stream | `--json`: JSON lines (thread.started, turn.started, item.*, turn.completed, turn.failed) | `-o stream-json`: JSON lines (init, message, tool_use, tool_result, error, result) | `--output-format streaming-json` (also json, plain, stream-json, streaming-messages-json) |
| Resume | `codex exec resume <id>` or `--last`; the id arrives in thread.started | `--resume latest` or an index | `--resume <id or title>` |
| Auto-approval | `--sandbox <mode>`, approval policy in config | `--approval-mode default/auto_edit/yolo/plan` | `--permission-mode`, `--always-approve` |
| Signed-out result | exit 1: "Not logged in. Run `codex login` or set CODEX_API_KEY." | exit 41: names GEMINI_API_KEY, GOOGLE_GENAI_USE_VERTEXAI, GOOGLE_GENAI_USE_GCA | exit 1, and a JSON error line when streaming |
| Key variable | `CODEX_API_KEY` (not OPENAI_API_KEY) | `GEMINI_API_KEY` | `XAI_API_KEY` (the CLI's own message says so; this settles the earlier doubt) |
| Remote sign-in | `codex login` | browser only for the account route | `grok login --device-code` |
| Needs a git repo | yes unless `--skip-git-repo-check` | no | not found |

Other facts learned from running them signed out:
- Codex warns if `CODEX_HOME` is under `/tmp`: set it to a real directory (the daemon uses the person's home). It also says "Reading additional input from stdin"
  unless stdin is closed: the daemon must close stdin (`</dev/null`) or pass the prompt on stdin on purpose.
- Grok headless should be started with `--no-auto-update` (its docs) so a background update cannot change the CLI under the daemon.
- Stop: not found in any doc; the daemon owns the process and ends its process group, then keeps the session id so a later `resume` works. To be proven
  with a stand-in CLI in N-921b.
- Codex managed settings (the earlier UNVERIFIED): `/etc/codex/requirements.toml` takes `allowed_approval_policies` and `allowed_sandbox_modes` (and from
  Codex 0.138 `allowed_permission_profiles`); that file is the lowest managed source and cloud-managed requirements sit above it; one translated page says
  the `untrusted` approval policy is gone, the English page still lists it: read the English page of the day at build time.
- Grok managed settings (the earlier UNVERIFIED): the official page puts `/etc/grok/requirements.toml` at the top, above user config, env and remote
  settings, and shows a pin such as `[sandbox] profile = "workspace"`; the full layer list above it is from third-party pages. Whether hooks can be pinned
  there was not found: the driver can only rely on a pinned permission and sandbox profile until that is read.

### Google changed the picture (found 2026-12-22)

Google announced on 2026-05-19 that Gemini CLI becomes Antigravity CLI (`agy`). Gemini CLI and Code Assist stopped serving individual users (Google AI
Pro and Ultra, free accounts) on 2026-06-18. Gemini CLI stays usable with paid Gemini or Gemini Enterprise API keys, and for enterprise Code Assist
licence holders. So:
- The "sign in with a Google account" route of the earlier table is gone for a person; only an API key route is left for Gemini CLI.
- Antigravity CLI is not open source (reported by The Register). Headless: `agy -p`, `--output-format json` or `stream-json`; it uses cached credentials from
  one interactive sign-in; an unauthenticated run exits with an auth error. Hooks carry over from Gemini CLI, in `~/.gemini/config/hooks.json` or
  `~/.gemini/antigravity-cli/` (the docs disagree). No managed `/etc` file was found, only cloud admin settings.
- Open bugs reported on its tracker: `agy -p` printed nothing when stdout is a pipe, and a hang in non-TTY runs (not confirmed fixed).
- Terms: Google's forums contain many answers that disagree on whether another program may launch `agy -p` on a person's own account (Section 6 of the
  additional terms); one answer attributed to Google says a third-party agent calling it as a backend can lead to suspension; The New Stack reported the
  terms were later revised in favour of headless use. Not settled: nisse must read Google's current terms page itself before offering this route.

### What this means for N-921b and later
- The three drivers need the same small interface (start with a prompt, read JSON lines, resume by id, stop, report not-signed-in by exit code), so N-921b can
  be built with a stand-in CLI for each shape above.
- Google needs Bert's decision (see `docs/planning/OVERNIGHT-QUESTIONS.md`).

## Read from the vendors' documentation for the Grok and Antigravity drivers (2026-12-22)

Bert approved one plain search and read for each (questions 2 and 10). Nothing here was seen from a running CLI; the drivers' fixtures are written from it and
every file says so.

Grok Build (docs.x.ai headless scripting; the grok-build repository's `14-headless-mode.md`, `10-hooks.md`, `26-config-reference.md`, `18-sandbox.md`):
- `-p/--single PROMPT` or `--prompt-file PATH`; headless mode does NOT read piped standard input, so nisse passes `--prompt-file /dev/stdin` (UNCONFIRMED that it
  reads the device). `--output-format plain|json|streaming-json`. `--always-approve` equals `--permission-mode bypassPermissions`; deny rules, hooks and admin locks
  still apply. `--sandbox off|workspace|read-only|strict` (and `devbox`). `-r/--resume ID`, `-m/--model`, `--no-auto-update`.
- `streaming-json` lines (`type`): `text` (`data`), `thought`, `tool_call` (`toolCallId`, `toolName`, `kind`, `status`, `rawInput`), `tool_call_update`, `usage`
  (token counts), `plan`, `available_commands`, `end` (`sessionId`), `error` (`message`); not exhaustive. Exit 0 ok, 1 error, 130 and 143 signals.
- Hooks: JSON in `~/.grok/hooks/*.json` or TOML `[[hooks.EVENT]]` in `config.toml`, `managed_config.toml` and `requirements.toml`; events include `PreToolUse`
  and `PostToolUse`; stdin has `toolName`, `toolInput`, `sessionId`, `cwd`; a hook denies with `{"decision":"deny"}` or the canonical
  `hookSpecificOutput.permissionDecision`, exit 2 also denies; a crash or a timeout (5 s by default) fails OPEN. Managed hooks in `/etc/grok/requirements.toml` and
  `/etc/grok/managed_config.toml` are enforced; `fail_closed` and signatures concern the synced cache. Credentials: `~/.grok/auth.json`. The signed-out headless
  text is NOT documented.

Antigravity (`agy`; antigravity.google docs headless, permissions, hooks, sandbox, FAQ and terms):
- Terms and FAQ (undated pages): running the unmodified `agy` through its supported interfaces, headless mode and calling it as a tool from another harness included,
  is permitted; forbidden are using its credentials or OAuth tokens inside other software, using it as a raw model proxy for an external agent loop, and sharing or
  reselling entitlements. This settles the terms question of N-921a for nisse's use: the daemon launches the real `agy` and never touches its tokens.
- `agy -p`, `--output-format text|json|stream-json`, `--input-format text|stream-json` (prompts on standard input as `{"event":"user","message":{"content":...}}`),
  `--model`, `--conversation ID`, `-c`, `--sandbox`, `--dangerously-skip-permissions`. Stream: `init`, `step_update`, `result` (see the driver's header). Headless soft-denies
  what needs a yes (exit 0). Unauthenticated: exits with an `authentication required` error.
- Hooks (`PreToolUse` and others) in `~/.gemini/config/hooks.json` or `.agents/hooks.json`; stdin `toolCall {id, name, args}`, `conversationId`; a hook answers
  `{"decision":"allow|deny|ask|..."}` with exit 0. A person's own hooks fail OPEN; only organization-required ones are fail-closed, and the only managed settings are
  cloud admin ones. So the guard on Antigravity can be removed by the person. The old non-TTY stdout bug (issue 76) is closed as fixed in 1.0.15 and 1.1.1 per the tracker.
- Not found: where credentials are cached, the exact signed-out text, the tools' argument names (the guard reads `CommandLine` for `run_command`), whether `-p` takes the
  prompt as its value when the input format is stream-json (nisse does not pass `-p`), and how to install `agy` from a script.

## Gateway candidates for OpenAI-style providers (N-921j, read 2026-12-22, Bert's yes to one plain search)

Only what the candidates' own pages say; every NOT STATED is something the spike still has to run and see.
- claude-code-router (github.com/musistudio/claude-code-router): MIT, needs Node.js 22 or newer, listens on `127.0.0.1:3456` by default, says it supports OpenAI Chat and
  Responses, Anthropic Messages and Gemini protocols. NOT STATED: that it translates Messages requests to OpenAI ones with streaming and tool calls, the config file format, reading a key
  from an environment variable, install size.
- LiteLLM (github.com/BerriAI/litellm): Python, `litellm[proxy]`, has a `/messages` endpoint for Anthropic, with a documented Claude Code setup. NOT CONFIRMED: its license split (the page
  mentions a "Commercial License" for enterprise features), a loopback-only setting (the quickstart binds `0.0.0.0:4000`), Fedora packaging (the package page returned 404).
- Bifrost (github.com/maximhq/bifrost): Apache-2.0, a Go program (`npx` or Docker are the install routes on its page), an Anthropic drop-in path `/anthropic` on port 8080, provider keys
  referenced as `env.NAME` in its configuration. NOT STATED: that the path translates to OpenAI-style providers, a loopback-only setting, install size.
- Anthropic's own gateway page says a gateway may be any program exposing a supported API format and that Anthropic does not support routing Claude Code to non-Claude models through one.

The spike (N-921j) runs each against a stand-in OpenAI-style server with a request that has tools and streaming, and comes back with one recommendation.

## The guardrail and audit answer, by provider

| Provider | Hooks | Managed (cannot be switched off by the person) | Plan |
|---|---|---|---|
| Claude | yes | managed settings (built, N-204, N-226) | as built |
| OpenAI Codex | yes | `requirements.toml` managed hooks | a Codex driver installs managed hooks that call the same guard |
| Google Antigravity | yes (`~/.gemini/config/hooks.json`) | NOTHING a person cannot change: a person's own hooks fail open, and only cloud admin settings are fail-closed | the daemon keeps nisse's hooks in the file before every turn; a person can still remove them, which the setup page says |
| xAI Grok Build | yes | `/etc/grok/requirements.toml` and `managed_config.toml` (hooks in either are enforced, per the docs) | the daemon ships the guard and audit hooks in both files (N-921e); not confirmed with a real Grok |
| Other API Key | Claude Code's own | managed settings (built) | no new work for the guard |

Where a CLI's guard cannot be pinned, the setup page says so on screen before the person picks it (the N-921 "done when": the guardrail and audit hold as for
Claude, or the gap is stated).

## Not decided here (left to N-921's parts)

- The wire protocol between the daemon and each CLI: researched in N-921a (above).
- Which gateway, if any, ships for an OpenAI-only provider: N-921f ships without one (an `api` backend needs an Anthropic-compatible address); Bert is asked in `docs/planning/OVERNIGHT-QUESTIONS.md`.
- Whether subscriptions for each vendor can be used by a CLI on a computer that is not the vendor's own app: read each vendor's current terms at build time.

## Codex, run for real against a stand-in model (N-921c, 2026-12-22)

The real Codex CLI 0.179.0 was run (never signed in) against `tools/provider-probe/codex_stub.py`, a stand-in server that speaks the Responses API
and says what a script tells it to. That makes the CLI's own output, and its hooks, real; only the model is not. The captured streams are in
`services/crates/nisse-daemon/tests/fixtures/codex`.

- **`codex exec --json` events seen:** `thread.started {thread_id}`, `turn.started`, `item.started` and `item.completed` for `command_execution`
  (`command`, `aggregated_output`, `exit_code`, `status`), `item.completed` for `agent_message {text}`, `item.completed` for `error {message, severity}`
  (a "Model metadata ... not found" warning with a custom model), `item.completed` for `tool_call {tool}` when a call was blocked before it ran,
  `turn.completed {usage {input_tokens, cached_input_tokens, cache_write_input_tokens, output_tokens, reasoning_output_tokens}}`, and for a failed turn
  five top-level `error` "Reconnecting... n/5" lines, a final `error`, then `turn.failed {error {message}}` and exit 1. `file_change` and `mcp_tool_call` items
  were NOT produced (the stand-in could not make Codex write a file); their handling follows the documentation and is UNPROVEN.
- **Resume:** `codex exec [flags] resume <thread_id> -` with the message on standard input carries the earlier turn (checked in the next request's history).
  The first turn takes the message on standard input too (`-`).
- **Signed out:** exit 1 and the stderr line "Error: Not logged in. Run `codex login` or set CODEX_API_KEY." (also "Reading prompt from stdin...").
- **Managed hooks work, user hooks did not.** A hook in the person's `config.toml` did NOT run under `codex exec` (the call ran), while the same hook in
  `/etc/codex/requirements.toml` did run: the payload has `session_id` (Codex's thread), `turn_id`, `cwd`, `hook_event_name`, `model`, `permission_mode`,
  `tool_name: "Bash"` (for its `exec_command` tool), `tool_input {command}` and `tool_use_id`, plus `tool_response` for PostToolUse. A hook that prints
  `{"hookSpecificOutput": {"hookEventName": "PreToolUse", "permissionDecision": "deny", "permissionDecisionReason": ...}}` blocks the call: the command did
  not run and the model was told "Command blocked by PreToolUse hook: ...". This is the same output `nisse-guard-hook` already prints for Claude Code.
  `allow_managed_hooks_only` was NOT needed and is not used (it would switch off a person's own hooks in their terminal). Codex also has
  `--dangerously-bypass-hook-trust` and `--ignore-user-config`: nisse starts Codex itself, so a daemon session cannot be given them by the person.
- **Not pinned:** `allowed_approval_policies` and `allowed_sandbox_modes` stay unset, so Codex in a person's terminal keeps its own approvals. In a daemon
  session the daemon passes `approval_policy="never"` and a sandbox (`workspace-write`, or `danger-full-access` for autonomous), and the guard hook is what holds
  a call that needs a person's yes. That means a daemon Codex session's protection is exactly the guard's classification, no more: the same as Claude Code
  run autonomously.
- **Proven live** (`tools/provider-probe/live_codex_guard.sh`: the real daemon, the real Codex CLI, the shipped `codex-requirements.toml`, the real hook
  binaries): a guarded call was held and showed as a daemon approval under the right session with category `outbound`; approved, it ran; a second one,
  denied, did not run; a free call needed no approval; every call is in the audit log as `daemon` under the nisse session (PreToolUse and PostToolUse for
  what ran, PreToolUse only for what was blocked).
- **NOT proven:** a real sign-in, a real model, a real OpenAI answer, `file_change` and MCP items, Codex's behavior when its sign-in expires mid-turn, and
  the installed package (the managed file was installed by hand in the build VM). The install and the sign-in are N-921i.

## Grok Build, run signed out in the build VM (N-921e, 2026-12-22)
- Installed with its own installer through `nisse-fetch-provider grok`: 1.0.116, 211 MB under `~/.grok`, `grok` and `agent` in `~/.grok/bin`. The installer was read
  in full: it downloads in chunks, edits `~/.bashrc` or `~/.zshrc` for PATH, and checks no hash (only HTTPS), unlike Codex's.
- Signed out and headless (`grok -p hello --output-format streaming-json --no-auto-update </dev/null`): one JSON line on standard output
  `{"type":"error","message":"Not signed in. To authenticate without a browser, run:\n  grok login --device-code\n\nAlternatively, set the XAI_API_KEY ..."}`, the same
  text on standard error after "Error: ", and exit 1. The sign-in flag is `grok login --device-auth` (alias `--device-code`).
- Not seen: any event of a real turn. `XAI_API_KEY` set to a key-shaped string still gave "Not signed in" in headless mode, and `XAI_BASE_URL`,
  `XAI_API_BASE_URL`, `XAI_API_HOST` and `GROK_BASE_URL` changed nothing (a logging server saw no request), so no stand-in model server was possible.
- It reads Claude Code's skills folder (`[claude]` entries in `grok inspect`), so a person's `~/.claude/skills` appear in Grok too.
- The driver (N-921e) waits for a decision on where its event shapes come from: OVERNIGHT-QUESTIONS 10.

- **Extra instructions (N-925i, 2026-12-23).** `codex exec -c 'developer_instructions="..."'` adds a developer message of its own to the request and keeps Codex's own instructions; `-c instructions=...` replaces them, so nisse never uses it. The value is a TOML string, so backslashes and quotes are escaped (the experience line has `C:\Users`). Seen in the request body the stand-in model logged.
