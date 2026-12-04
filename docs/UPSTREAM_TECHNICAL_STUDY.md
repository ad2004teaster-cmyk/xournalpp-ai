# Upstream XournalAI technical study

Pinned upstream: `korobool/xournalai` commit `afd201eabefbf3bb4039feef3cbace4b09006775` (2026-11-23 snapshot inspected 2026-12-04).

## Project identity and architecture

- Experimental personal-use fork of Xournal++; upstream explicitly says it is not affiliated with or supported by the Xournal++ team.
- C++20, GTK3, CMake; Xournal++ base version 1.3.7; XournalAI version 1.25.0.
- The AI-facing architecture is an embedded MCP server in `src/core/mcp`. It exposes typed services in `src/core/api`; MCP tool handlers translate JSON to those services and intentionally contain no document logic.
- MCP endpoint is loopback-only (`127.0.0.1:7474/mcp` by default), bearer-token authenticated, Streamable HTTP with stdio bridge. Permissions are separated into read, draw, UI, files and destructive tiers; destructive is off by default.
- The app can be controlled by Claude Code, Gemini CLI, OpenAI Codex CLI, OpenCode, Cursor or another MCP client. This is distinct from the optional built-in terminal assistant.
- AI terminal dock uses VTE (`vte-2.91 >= 0.60`) and runs Claude Code or Codex; it is not the same thing as MCP. The upstream Windows dependency workflow does not install VTE. Windows build must explicitly disable `ENABLE_AI_TERMINAL` unless a supported VTE package/port is established. `ENABLE_STT` depends on the terminal flag in the current CMake configuration, so it is also disabled in this Windows baseline.
- MCP requires libsoup 3 and nlohmann_json; libsoup3 is available as an MSYS2 MinGW64 package and is explicitly added to the Windows build dependencies in our CI workflow.

## AI note creation and handwriting: what upstream already does

The upstream project already implements much more than prompt-to-image:

- `page_render`, `page_elements`, `layout_analyze`, `blocks_render` and PDF text tools let an agent inspect the current document and handwriting.
- `find_free_space` locates unoccupied page regions to avoid overlapping user content.
- `create_strokes` creates editable freehand strokes with per-point pressure or widths and pressure profiles.
- `pen_draw` drives the application's actual synthetic stylus input pipeline, including the current tool, stabilizer and shape recognizer; it can visibly draw at hand speed, erase and select.
- `create_shapes`, `create_text`, `create_latex`, `create_image`, `create_from_svg` and related tools create native editable document elements.
- SVG paths can be converted into pressure-bearing native strokes.
- The separate `user_style` / `match_user` API learns pen pressure, width and taper characteristics from existing strokes. It is a pressure-profile learner, not a character recognizer or complete handwriting font.
- The `skills/xournal-conspect` skill already contains a vector glyph-to-stroke renderer: `conspect.py`, `glyphs_synth.py`, `glyphs_v2.py`, `glyphs_v3.py`, `capture_glyphs.py` and `beautify.py`. It can produce handwritten study sheets and convert SVG paths into editable native strokes. The v3 path uses a personal glyph sample file that is not committed to the repo; without it, the renderer falls back to a designed v2 glyph set. This is more than a generic font, but it is not automatically a copy of every user's handwriting.
- `transaction_begin` creates a private draft layer and claims a page region. `transaction_commit` applies ordered edits as one undo step, with conflict checks against base elements. Transactions prevent multiple agents from overwriting concurrent user edits.
- The Draw API animates stroke insertion by growing the stroke points over time. MCP read/render work is moved off the GTK UI thread and document locks are held briefly to protect pen responsiveness.
- The UI includes thinking zones, cancel/pause controls, Auto-improve, marker-triggered actions and an Ask flow. Upstream describes a handwritten poem completed in the same hand and sketches/diagrams generated directly on the canvas.

## Implications for the requested Windows product

1. Preserve the upstream native-stroke pipeline and MCP APIs before attempting a new handwriting engine.
2. The default "natural student handwriting" requirement needs a glyph/trajectory source for Arabic and Latin. Upstream `match_user` is pressure-style matching, not a full font/handwriting synthesis system. We must not misrepresent it as personalized handwriting. A separate handwriting renderer is a follow-on feature.
3. Arabic handwriting needs a new connected glyph inventory, shaping and bidi layout before trajectory generation. The inspected glyph tables are primarily Latin; the capture script assumes left-to-right x-clustering and is not an Arabic glyph capture system.
4. Keep output as native strokes/shapes/text/SVG-derived strokes. Never flatten a generated notebook page into a single raster image.
5. For robust generation, use the existing layout and free-space tools, render the note sheet to SVG, import paths as native strokes, create formulas as native LaTeX, and use a draft transaction for preview and one-step undo.
6. Windows baseline should keep MCP enabled, and explicitly turn off the VTE terminal and dependent local STT until those dependencies are supported and tested. External MCP agents can still connect to the app.
7. Provider sign-in is outside the MCP drawing engine. Each provider integration must use its own documented account/CLI authorization. Do not share tokens across providers or scrape browser sessions.

## Main source areas to preserve and understand

- `src/core/mcp/`: protocol, server, registry, permissions, transport and tool handlers.
- `src/core/mcp/tools/`: drawing, pen, reading, layout, transactions, file/UI and audio tools.
- `src/core/api/DrawApi.*`, `PenEngine.*`, `Pressure.*`: native drawing insertion, simulated stylus input and pressure profiles.
- `src/core/AgentGate.*`, `src/core/assistant/`: pause/permission and assistant terminal integration.
- `docs/mcp/TOOLS.md`, `docs/mcp/CLIENTS.md`, `docs/mcp/PLAN.md`, `docs/mcp/ROADMAP.md`: MCP contract and client setup.
- `test/mcp_integration/`: extensive end-to-end tests for drawing, editing, transactions, style learning, Auto-improve, Ask, speech and UI responsiveness.
- `windows-setup/package.sh`: existing upstream Windows packaging creates a portable application directory and NSIS installer; it does not create a self-contained single EXE.

## Current implementation status in this repository

- Full upstream source snapshot imported into `xournal-ai/` and verified by CI.
- This document records the initial architecture study.
- Windows compile workflow is being added as the next validation step.
- No Windows binary has been built yet. No claim is made that the requested single-file EXE is already solved.
