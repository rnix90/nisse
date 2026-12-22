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
- Not found: the binding terms text; how `requirements.toml` pins the sandbox and approval policy (UNVERIFIED, needs a follow-up read).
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
- Sign-in: a browser on first launch; `grok login --device-auth` for a remote machine; an API key by environment variable for scripts (the variable name is
  `XAI_API_KEY` in the official docs and a different one in a third-party guide: UNVERIFIED). Which subscriptions qualify is unclear (UNVERIFIED).
- Hooks: yes, JSON files in `~/.grok/hooks/*.json` and project `.grok/hooks/*.json` (project hooks need a trust step); it also reads Claude Code and
  Cursor hook files. Permission rules, modes, hooks and an OS sandbox are independent layers. Settings cannot be overridden by the user when set in
  `/etc/grok/requirements.toml` (the sources differ on the exact layer order: UNVERIFIED, check the enterprise page).
- Newest of the four CLIs (version 0.1.0 at the time of the sources): expect change.
- Sources: https://docs.x.ai/build/overview , https://docs.x.ai/build/features/hooks , https://docs.x.ai/build/enterprise , https://docs.x.ai/build/features/permissions

### Other API Key (DeepSeek as the worked example)
- DeepSeek documents an Anthropic-compatible address, `https://api.deepseek.com/anthropic`, used by Claude Code with `ANTHROPIC_BASE_URL`, an auth token
  variable and a DeepSeek model name. Model names have changed between versions (read them from the vendor at build time). A third-party page says to use
  the bare `/anthropic` root (Claude Code adds the path itself); a different tutorial recommends an OpenAI-style `/v1`, flagged as possibly outdated.
  Not tested against a live endpoint.
- Other hosts (DeepInfra, for one) also publish an Anthropic-compatible address. A provider with only an OpenAI-style API needs a translating gateway
  (UNVERIFIED which gateway nisse would ship; N-921 decides).
- The guardrail and the audit keep working unchanged here, because Claude Code is still the harness. The cost is a key billed per use and model quirks.
- Sources: https://api-docs.deepseek.com/quick_start/agent_integrations/claude_code/ , https://docs.deepinfra.com/integrations/anthropic.md

### Cursor (dropped)
Researched before it was replaced: its CLI (`agent`, formerly `cursor-agent`) signs in by browser or a `CURSOR_API_KEY`, and has hooks, but the CLI had open
reports of user-level hooks not loading and of an `ask` decision being ignored. Its terms text was not found. Recorded so the choice is not reopened blind.

## The guardrail and audit answer, by provider

| Provider | Hooks | Managed (cannot be switched off by the person) | Plan |
|---|---|---|---|
| Claude | yes | managed settings (built, N-204, N-226) | as built |
| OpenAI Codex | yes | `requirements.toml` managed hooks | a Codex driver installs managed hooks that call the same guard |
| Google Gemini | yes | `/etc/gemini-cli/settings.json` plus Policy Engine, wrapper sets the path | a Gemini driver launches through a wrapper |
| xAI Grok Build | yes | `/etc/grok/requirements.toml` | a Grok driver pins its permission and sandbox settings |
| Other API Key | Claude Code's own | managed settings (built) | no new work for the guard |

Where a CLI's guard cannot be pinned, the setup page says so on screen before the person picks it (the N-921 "done when": the guardrail and audit hold as for
Claude, or the gap is stated).

## Not decided here (left to N-921's parts)

- The wire protocol between the daemon and each CLI (headless mode, JSON output, session handling): not researched in this round.
- Which gateway, if any, ships for an OpenAI-only provider.
- Whether subscriptions for each vendor can be used by a CLI on a computer that is not the vendor's own app: read each vendor's current terms at build time.
