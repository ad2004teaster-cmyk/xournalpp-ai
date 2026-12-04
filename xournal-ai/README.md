# Xournal AI — Windows 11 rebuild

This directory is the workspace for rebuilding [korobool/xournalai](https://github.com/korobool/xournalai) for Windows 11.

## Product requirements

- Preserve the Xournal++ notebook interface and core pen/PDF workflows.
- Preserve and adapt the AI features from the upstream XournalAI project.
- Generate editable native notebook content (pen strokes, text, shapes, arrows and highlights), not flattened page screenshots.
- Default AI note style: natural student-like handwriting, with subtle variation in letter size, slant, spacing and stroke weight. Arabic RTL and English LTR must both be handled correctly.
- Support official account-based sign-in where each provider permits third-party integration. Do not require API keys as the only path, impersonate provider clients, or extract/reuse private OAuth tokens.
- Target Windows 11 x64.
- Final distribution target: one portable self-contained EXE, with no installer and no adjacent application folder. Runtime extraction to a private temporary directory may be used only when technically required; user documents and settings must remain untouched.

## Upstream

- Source: https://github.com/korobool/xournalai
- Upstream branch: master
- Upstream technology: C++20, GTK3, CMake
- Upstream base: Xournal++ 1.3.7
- Upstream XournalAI version observed during initial inspection: 1.25.0

The upstream source tree, copyright notices, AUTHORS file and GPL license must be retained when importing and modifying the code. This workspace README is not a substitute for the upstream source import.

## Engineering plan

1. Import the complete upstream source into this directory without flattening or omitting files.
2. Establish a reproducible Windows x64 build and CI checks before changing core behavior.
3. Verify upstream AI terminal, MCP, drawing/editing tools and speech-to-text on Windows.
4. Implement a provider adapter layer for official account sign-in and supported session/CLI integrations.
5. Implement AI-to-notebook authoring as native editable Xournal++ objects with preview, cancellation and undo.
6. Add a handwriting renderer/style engine for natural-looking pen strokes, including Arabic shaping and RTL layout.
7. Package and test the single-EXE portable distribution on clean Windows 11 environments.

## Current status

This is the initial project workspace. The upstream source import and Windows build have not yet been completed.