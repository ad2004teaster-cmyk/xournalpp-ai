# Windows 11 product rebuild plan

## Product objective

Deliver a complete, reliable Windows 11 x64 application based on the imported XournalAI/Xournal++ codebase. The goal is functional parity with the upstream XournalAI experience plus the agreed handwriting and account-based AI improvements. A successful compiler run or an EXE-shaped file is not a release criterion.

## Non-negotiable product requirements

- Preserve the Xournal++ document model, PDF annotation, pen input, pressure handling, eraser, selection, layers, page management, import/export, plugins, undo/redo and normal file compatibility.
- Preserve XournalAI's MCP server, tools, permission tiers, transaction model, page understanding, native drawing, thinking/cancel/pause and agent collaboration.
- Do not silently remove a feature to make Windows compile. Any platform-specific replacement must have a documented behavior contract and tests.
- AI-generated notes must be real editable document elements: native strokes, shapes, text and LaTeX. Raster images are only for requested illustrations, never as a substitute for handwriting.
- Arabic and English must work in mixed text, with correct Unicode normalization, bidi ordering, shaping, punctuation and numerals.
- Keep the app portable and non-installing. It may use a private temporary runtime extraction directory for a single-file package, and it may write user-requested documents plus necessary user preferences/cache. It must not scatter application files through Windows folders or require administrator privileges.
- Provider authentication must use documented provider sign-in/CLI flows. No browser-cookie scraping, token extraction or pretending a consumer subscription is an API entitlement.

## Architecture decisions

### 1. Keep the upstream application and document engine

The imported application is a C++20/GTK3 Xournal++ fork. Keep its document and drawing model instead of rewriting the notebook engine. Treat Windows support as a first-class platform port, not a separate toy front end.

### 2. Preserve the MCP and safety boundary

Keep the MCP listener bound to loopback, bearer-token authentication, explicit per-tier permissions and destructive actions disabled by default. Preserve transaction drafts, area claims, conflict checks and one-step undo. Add Windows integration tests for local-only binding, authentication failure, permission denial, cancellation and edits made concurrently by the user.

### 3. Replace the VTE dependency on Windows instead of deleting the assistant

The current upstream terminal dock depends on VTE, which is not part of the Windows dependency baseline. The Windows implementation must provide an embedded terminal surface backed by Windows ConPTY and a maintained VT parser/rendering component. It must:
- launch supported agent CLIs as child processes without opening a separate console window;
- stream stdin/stdout/stderr, resize the pseudo-console and handle process exit/cancel;
- support Unicode, IME input, clipboard, selection, scrollback, hyperlinks and common ANSI/VT sequences;
- keep the same dock, tabs, agent session lifecycle and safety controls as the upstream terminal;
- never bypass the app's MCP permissions or expose the local MCP token to unrelated child processes.

The terminal parser/rendering layer should be isolated behind an interface so the Windows backend does not contaminate the GTK/Linux VTE path. Do not claim full terminal parity until the Windows test matrix passes.

### 4. Re-enable local speech input independently

The current CMake configuration disables STT when the VTE terminal is disabled. That coupling is a platform limitation, not a product requirement. Refactor the assistant interfaces so local speech capture/transcription can be enabled independently of the terminal widget. Build and test the whisper.cpp helper on Windows, keep model downloads explicit and visible, and make microphone access opt-in with clear recording state.

### 5. Preserve Lua plugins and GObject introspection

Keep Lua plugin support enabled. Build and package the matching Lua runtime, LuaGObject module, GObject introspection runtime, typelibs and dependent DLLs as a coherent versioned set. Verify both plugin discovery and execution in a clean Windows environment; merely linking the main EXE is insufficient.

### 6. Handwriting engine: reuse, then extend

The upstream `xournal-conspect` skill already provides a vector glyph-to-stroke renderer and a personal glyph capture path. Reuse and productize that engine rather than starting over.

- Latin: preserve existing glyph synthesis, personal glyph capture and pressure/width matching; add tests for punctuation, mixed case, digits, spacing and baseline consistency.
- Arabic: build a contextual glyph inventory (isolated, initial, medial and final forms), joining rules and ligature handling. Use a Unicode shaping/bidi implementation such as HarfBuzz plus FriBidi to determine visual runs and glyph order; do not reverse strings manually.
- Convert shaped glyph IDs into editable vector stroke trajectories. Maintain joins and natural pen lifts, and support diacritics, Arabic and Western digits, punctuation, mixed RTL/LTR text and inline formulas.
- Personal handwriting capture must be RTL-aware and cluster samples by contextual form. Do not label pressure-profile matching as handwriting recognition.
- Keep semantic text, shaping data and layout metadata alongside generated strokes so notes remain searchable and can be regenerated or edited.
- Default output should look like natural student handwriting, with controlled variation in slant, spacing, size, stroke width and pressure. Variation must be bounded and reproducible, not random noise that harms legibility.

### 7. Account-based AI providers

Separate the provider layer from drawing and MCP. Each provider adapter must declare the official supported sign-in mechanism, capabilities, subscription limitations and required local CLI/runtime. Prefer official account/CLI authentication where offered; do not promise that a ChatGPT, Gemini or Claude consumer subscription grants unrestricted API access. If a provider only offers API-key access for a requested workflow, state that limitation rather than inventing an account-login workaround.

## Windows build and packaging sequence

1. Reproducible dependency environment and compile checks.
2. Full feature build: plugins, audio, MCP, PDF, GTK source view and all supported Windows components.
3. Windows replacements for VTE and the dependent assistant/STT coupling.
4. Portable directory staging with a complete dependency manifest, GTK resources, translations, icons, typelibs, Lua modules and model handling.
5. Automated smoke and integration tests on clean Windows 11 x64 runners/VMs.
6. Single-file self-extracting EXE only after the portable directory is proven. Extraction must use an app-specific temporary directory, validate embedded payload integrity, avoid overwriting user data, handle multiple running instances safely and clean up only its own temporary files.

## Release acceptance matrix

A release candidate is not complete until these are checked on a clean Windows 11 x64 machine:

- Launch and exit as a standard user; no elevation prompt.
- Open/save existing Xournal++ files and PDFs; save/reopen generated files without loss.
- Pen/stylus pressure, eraser, selection, touch/zoom, page/layer operations, undo/redo and clipboard.
- PDF text/render/export, image/SVG import/export, audio recording/playback and Lua plugins.
- MCP loopback security, token handling, permission tiers, transactions, conflicts, cancel/pause and native stroke drawing.
- Embedded agent terminal, multiple sessions, CLI sign-in, Unicode input/output and resize behavior.
- Local speech capture/transcription and clear microphone/model consent.
- Arabic-only, English-only and mixed Arabic/English handwriting, including digits, punctuation, formulas and multi-line layout.
- Single-file package launches on a clean machine, extracts only to its private temp area, runs without installed MSYS2/GTK, and does not leave application files behind after normal exit.
- Repeated startup/shutdown, interrupted extraction, corrupt embedded payload, low disk space and concurrent instances.

## Current status (updated 2026-12-05)

### Verified in CI build #47

- GitHub Actions run [#47](https://github.com/ad2004teaster/xournalpp-ai/actions/runs/47418729637), commit `7817b7f`, completed successfully.
- Windows x64 C++ compilation and installation passed.
- Runtime staging passed the recursive PE import audit and checks for GTK/GIO modules, GdkPixbuf loaders, GI typelibs, LuaGObject and required data directories.
- The Rust self-extracting launcher compiled in release mode.
- A single-file `XournalAI.exe` candidate was uploaded (about 99.7 MB).
- The payload builder now performs ZIP path/duplicate checks and a full CRC integrity test before the payload is embedded.

### Not yet verified

- Launching the candidate on a clean Windows 11 machine without MSYS2/GTK.
- Correct GUI initialization, repeated launch/exit, and temporary-directory cleanup.
- Actual pen/stylus input, pressure, eraser, touch/zoom, clipboard and undo/redo on Windows.
- Opening, saving and reopening Xournal++ documents and PDFs.
- Lua plugin discovery/execution, speech recording/transcription and MCP HTTP/stdio behavior on Windows.
- VTE replacement / embedded agent terminal functionality.
- Integrated AI note-generation UI and Arabic contextual handwriting.

The successful CI run is a build-and-package milestone, not a release acceptance pass. The next work is clean-machine runtime validation, followed by the functional matrix above. Do not publish a stable release or claim feature parity until those tests pass.


## AI provider connection without API keys (2026-12-05)

- The MCP server remains local and token-protected; provider credentials are never imported into xournalai.
- The AI toolbar has a **Connect AI** entry that opens the existing MCP client setup dialog. The unavailable VTE
  Terminal button is hidden in builds where `ENABLE_AI_TERMINAL` is disabled.
- Client snippets include OpenAI Codex CLI (ChatGPT account), Google Antigravity CLI (personal Google account),
  and Claude Code CLI (Claude account). Each official CLI owns its own OAuth flow and credential storage.
- Google individual/free Gemini CLI access ended on 2026-06-18; the supported consumer CLI is Antigravity CLI.
- No automated scraping of ChatGPT/Gemini/Claude web pages, cookies, or session tokens is implemented.
- Windows build validation is still required for the new toolbar and provider snippets before calling this feature
  complete. The Connect dialog configures MCP client access; it does not itself authenticate the provider or bundle
  third-party CLIs.
