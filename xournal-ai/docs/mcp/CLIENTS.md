# Connecting an AI agent to xournalai

xournalai runs an MCP server while the application is open. MCP-capable agents can use it, including Claude Code,
OpenAI Codex CLI, Google Antigravity CLI, OpenCode, Cursor, or your own scripts.

- **Endpoint**: `http://127.0.0.1:7474/mcp` (MCP Streamable HTTP; local connections only)
- **Auth**: header `Authorization: Bearer <token>`
- **Token and settings**: `~/.config/xournalpp/mcp.json`. The file is created on first start and is readable only by
  you. Its `_help` section contains ready-made commands with your token filled in.
- **stdio alternative**: `xournalpp --mcp-stdio`. It forwards to the running app and starts it if needed, and it reads
  the token itself.

**The easy way:** *AI Agent → Connect an Agent…* (or the toolbar's **Connect AI** button) shows each client option
with your token and the binary path filled in, ready to copy (also in `mcp.json` under `_help.connect`). The universal `mcpServers` JSON
block (stdio) works with any MCP client.

Replace `<token>` below with the value from `mcp.json`. Client configuration formats change from time to time, so if a
snippet is rejected, check that client's MCP documentation. The endpoint, header and stdio command stay the same.

## Free-account sign-in (no provider API keys)

xournalai does not sign in to consumer accounts, collect OAuth tokens, or automate provider web pages. Use each provider's
**unmodified first-party CLI**: it owns its browser sign-in and local credentials, while xournalai exposes its tools over
MCP. If Firefox is your Windows default browser, the CLI's official OAuth flow normally opens it.

| Provider | Supported first-party client for personal/free accounts | Sign-in |
|---|---|---|
| OpenAI / ChatGPT | Codex CLI | Sign in with your ChatGPT account. Codex is included on Free; usage limits vary by plan. |
| Google / Gemini | Antigravity CLI (`agy`) | Sign in with your personal Google account in the browser. |
| Anthropic / Claude | Claude Code CLI | Sign in with your own Claude account in the official CLI. |

**Important Google change:** Gemini CLI stopped serving individual/free accounts on 18 June 2026. Google moved those
users to Antigravity CLI. Gemini CLI remains for supported enterprise Code Assist and legacy API-key workflows.
Do not use third-party tools to reuse or harvest Gemini CLI OAuth credentials.

### OpenAI Codex CLI — ChatGPT account

Codex is available across ChatGPT plans, including Free (usage limits vary). Install and start the official Codex CLI,
then choose its ChatGPT sign-in flow. Add xournalai once:

```sh
codex mcp add xournalai -- /path/to/xournalpp --mcp-stdio
```

The CLI writes its own MCP configuration under `~/.codex/config.toml`. The credentials remain managed by Codex.

### Google Antigravity CLI — personal Google account

Install the official Antigravity CLI, run `agy`, and complete its Google sign-in flow in the browser. The CLI supports
MCP over Streamable HTTP. Merge this entry into `mcpServers` in
`~/.gemini/config/mcp_config.json` (keep any other servers already in that file):

```json
{
  "mcpServers": {
    "xournalai": {
      "serverUrl": "http://127.0.0.1:7474/mcp",
      "headers": {
        "Authorization": "Bearer <token>"
      }
    }
  }
}
```

Replace `<token>` with the token from xournalai's `mcp.json`. The app's **AI Agent → Connect an Agent…** dialog
shows the exact URL and token for the current session.

### Claude Code CLI — Claude account

Install the official Claude Code CLI and sign in with your own Claude account using its built-in login flow. Add
xournalai once:

```sh
claude mcp add -s user xournalai -- /path/to/xournalpp --mcp-stdio
```

This uses the unmodified Claude Code CLI and its own account authentication. xournalai does not receive or store
Claude credentials or session tokens.

### Keep the canvas assistant running

After the provider is configured and signed in, start its interactive CLI and paste the **Canvas assistant prompt**
from *AI Agent → Connect an Agent…*. It tells the agent to:

1. Read the current document-change cursor with `changes_get`.
2. Wait for new drawing and AI toolbar intents with `wait_for_user`.
3. Handle explicit `intent` events on the requested page/region, using native editable elements and the app's
   transaction tools.
4. Return to waiting after each task.

Keep that provider session open while using the AI toolbar. The app records toolbar requests in its event log; the
connected agent receives them through MCP. This is a user-controlled external agent session, not a hidden browser bot.

## OpenCode — `opencode.json`
```json
{
  "mcp": {
    "xournalai": {
      "type": "remote",
      "url": "http://127.0.0.1:7474/mcp",
      "headers": { "Authorization": "Bearer <token>" },
      "enabled": true
    }
  }
}
```
stdio variant: `"xournalai": { "type": "local", "command": ["xournalpp", "--mcp-stdio"], "enabled": true }`

## OpenAI Codex CLI — `~/.codex/config.toml`
Once, from a terminal:
```sh
codex mcp add xournalai -- /path/to/build/install/bin/xournalpp --mcp-stdio
```
Or by hand:
```toml
[mcp_servers.xournalai]
command = "xournalpp"
args = ["--mcp-stdio"]
```
HTTP variant (token from an environment variable):
```toml
[mcp_servers.xournalai]
url = "http://127.0.0.1:7474/mcp"
bearer_token_env_var = "XOURNALAI_TOKEN"
```

## Cursor — `~/.cursor/mcp.json`
```json
{
  "mcpServers": {
    "xournalai": {
      "url": "http://127.0.0.1:7474/mcp",
      "headers": { "Authorization": "Bearer <token>" }
    }
  }
}
```

## Anything else
- **HTTP**: POST JSON-RPC to the endpoint with `Content-Type: application/json`, the bearer header, and after
  `initialize` the `Mcp-Session-Id` header from the initialize response. `GET` with `Accept: text/event-stream`
  opens the notification stream.
- **stdio**: launch `xournalpp --mcp-stdio` and exchange newline-delimited JSON-RPC over stdin/stdout.

## Options
| Where | Setting | Meaning |
|---|---|---|
| `mcp.json` | `enabled` | Start the server with the app (default `true`) |
| `mcp.json` | `port` | TCP port (default `7474`) |
| `mcp.json` | `permissions` | `read`, `draw`, `ui`, `files` (default on), `destructive` (default off: discard unsaved changes, overwrite files, close without saving) |
| `mcp.json` | `default_layer` | Where agent drawings go: `"current"` (default: your selected layer, so you can erase and edit them right away), `"AI"` (a separate layer you accept, hide or clear from the AI Agent menu) or a layer name |
| `mcp.json` | `animate` | Animate agent drawing by default |
| `mcp.json` | `export_dir` | Folder for renders and exports when no path is given |
| `mcp.json` | `backups` / `backup_dir` | Save a copy of the document before risky agent operations (discarding changes, deleting pages or layers, deleting 20+ elements); the newest 30 are kept |
| command line | `--mcp` / `--no-mcp` | Force the server on or off for this session |
| command line | `--mcp-port=N` | Port for this session. The stdio bridge uses the same flag to find the app |

The **AI Agent → AI Agent Settings…** dialog edits the same file and applies the changes immediately. It is for the
user only: agents cannot open or operate it. After editing `mcp.json` by hand, restart xournalai.

## Historical client matrix (xournalai 1.0.0, 2026-09-29)
Historical result produced by `python3 tools/mcpdoc/client_matrix.py` on 2026-09-29. The script starts a headless xournalai and asks each installed
client for its MCP server status, using a temporary config and never the user's own. No model calls are made. It is not a current compatibility guarantee.

| Client | Version | HTTP | Details |
|---|---|---|---|
| Gemini CLI | 0.52.0 | ✅ | Historical result only; individual/free accounts moved to Antigravity CLI on 2026-06-18 |
| OpenCode | 1.17.8 | ✅ | `opencode mcp list`: xournalai connected |
| Claude Code | 2.1.284 (Claude Code) | ⚠️ | config accepted; project servers need a one-time approval in `claude` (not given by this check) |
| OpenAI Codex CLI | codex-cli 0.116.0 | ⚠️ | config accepted (Codex connects when a session starts; `codex mcp get` shows it as enabled) |
| MCP Python SDK | 1.26.0 | ✅ | full protocol run over HTTP and stdio: initialize, tools, prompts, resources, subscribe (`test_e5_sdk_client.py`) |

✅ connected and listed the tools · ⚠️ configuration accepted, connection not attempted (see details)

## Testing the connection
```sh
python3 test/mcp_integration/run.py      # end-to-end scenarios against the built app (needs xvfb-run)
```
