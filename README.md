# XournalAI — Windows 11 x64 port

> **Status: experimental validation. CI build #47 successfully compiled, staged and packaged a single-file EXE candidate. It is not yet a verified Windows release.**

This repository ports [XournalAI](./xournal-ai/), an AI-enabled Xournal++ fork, to Windows 11 x64. The product target is a complete, reliable notebook application with native pen input, PDF annotation, AI/MCP tools and a single portable EXE.

## Current verified status

The latest successful build is [GitHub Actions run #47](https://github.com/ad2004teaster/xournalpp-ai/actions/runs/47418729637), commit `7817b7f`.

| Area | Evidence / status |
|---|---|
| Windows x64 C++ build | Passed in run #47 |
| Runtime dependency staging | Passed PE import audit and required GTK/GIO/LuaGObject data checks in run #47 |
| Rust single-file launcher | Release build passed in run #47 |
| Portable EXE artifact | Uploaded: `XournalAI-Windows-x64-portable-exe-candidate` (about 99.7 MB) |
| Clean Windows launch | **Not yet tested** |
| GUI, pen/stylus, PDF, save/reopen | **Not yet tested on Windows** |
| MCP HTTP/stdio end-to-end on Windows | **Not yet tested** |
| STT and Lua plugin execution on Windows | **Not yet tested** |
| Embedded VTE/agent terminal | Disabled in the current Windows configuration; Windows replacement remains planned |
| AI handwritten notes | Existing upstream Latin vector-stroke renderer can be reused; integrated UI and complete Arabic RTL handwriting remain unfinished |

A successful CI build proves that the source compiled and the package was assembled; it does not prove that the GUI launches or that every feature works on a clean Windows 11 machine. Do not treat the candidate artifact as a stable release.

## Native Gemini API writer (experimental)

The `feature/gemini-native-agent` branch now contains an in-app **Write with Gemini directly on the page** action.
It accepts a Google AI Studio API key and a writing request, calls the Gemini Developer API over HTTPS, validates
the returned stroke JSON, and passes the result to XournalAI's existing `create_strokes` tool. The intended result
is editable native pen ink, not a pasted image or a text box. The API key is used for the request and is not written
to the MCP configuration file.

The current implementation targets `gemini-3.8-flash`. Google model availability and free-tier eligibility are
controlled by the user's Google AI Studio project; quotas can vary, and a valid key does not guarantee free-tier
access. This feature is **not yet build-verified or runtime-tested**. In particular, handwriting fidelity and
Arabic RTL letter shaping must be tested on real notebook pages before this can be described as finished.

## AI accounts without API keys

The application exposes its document tools through a local, token-protected MCP server. To use personal/free
consumer accounts without API keys, connect through each provider's own first-party CLI:

- **ChatGPT Free:** OpenAI Codex CLI, signed in with the user's ChatGPT account.
- **Google Gemini free account:** Google Antigravity CLI (`agy`). Google retired the individual/free Gemini CLI
  sign-in path on 18 June 2026.
- **Claude account:** the unmodified Claude Code CLI, signed in through its own account flow.

The CLI owns its OAuth/browser login and stores its own credentials. xournalai only provides the MCP tools; it does
not collect provider passwords, browser cookies, OAuth tokens, or session files. If Firefox is the system default
browser, the official sign-in flow can open Firefox.

Use **AI Agent → Connect an Agent…** or the toolbar's **Connect AI** button for the per-client MCP configuration.
See [MCP client setup](./xournal-ai/docs/mcp/CLIENTS.md) for the current steps and limitations. Browser-page automation
of consumer chat sites is deliberately not used: it is brittle and can violate provider rules.

## Get the build candidate

Open [run #47 artifacts](https://github.com/ad2004teaster/xournalpp-ai/actions/runs/47418729637) and download **XournalAI-Windows-x64-portable-exe-candidate**. The artifact is a ZIP container holding one `XournalAI.exe`; the intended end-user deliverable remains one EXE, not a ZIP installer.

## Project documentation

- [Windows 11 product plan and release acceptance matrix](./docs/WINDOWS_11_PRODUCT_PLAN.md)
- [Handwriting engine gap analysis](./docs/HANDWRITING_ENGINE_GAP_ANALYSIS.md)
- [Windows build workflow](./.github/workflows/windows-build.yml)
- [Imported XournalAI source](./xournal-ai/)
- [Upstream XournalAI documentation](./xournal-ai/README.md)

## Next validation gates

1. Launch the candidate on a clean Windows 11 x64 machine as a standard user, without MSYS2/GTK installed.
2. Verify extraction, startup, shutdown and cleanup of the private temporary runtime.
3. Exercise document open/save/reopen, pen pressure, eraser, undo/redo, PDF import/export and Lua plugins.
4. Test MCP loopback security, authentication, permission checks, transactions and cancellation.
5. Restore or replace the Windows terminal functionality and verify speech input independently.
6. Complete the first-class AI note-generation UI and Arabic/English mixed-direction handwriting tests before claiming feature completeness.

## Development principles

- Preserve the upstream document model and editable native strokes; never flatten generated notes into screenshots.
- Fix Windows incompatibilities at their source instead of silently dropping core functionality.
- Keep the MCP listener local, authenticated and permission-gated.
- Use documented provider authentication; never scrape browser cookies or imply consumer subscriptions include API access.
- Publish no stable release until the clean-machine and feature acceptance tests pass.

## License

The source is derived from XournalAI and Xournal++. See the license and notices in [`xournal-ai/`](./xournal-ai/) and the relevant upstream repositories.
