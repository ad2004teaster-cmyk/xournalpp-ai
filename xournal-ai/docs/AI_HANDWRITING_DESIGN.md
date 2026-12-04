# Implementation design: AI handwriting and native notebook authoring

## Goal

An AI command must be able to create a complete set of notes directly on the active Xournal++ page. The output must be real notebook content, not a raster image pasted as a page background.

## Authoring pipeline

1. Read the active page bounds, existing objects, PDF/background geometry and current zoom-independent page coordinates.
2. Ask the selected provider for a structured document plan (sections, paragraphs, lists, equations, diagrams, labels and semantic relationships). Provider output is data; it never receives direct unrestricted file-system or shell access.
3. Run deterministic layout for the page size, writing direction, margins, line spacing and collision avoidance.
4. Render the planned content into native Xournal++ objects:
   - pen strokes for handwriting, underlines, arrows and freehand diagrams;
   - native text objects where exact text editing is more important than handwriting appearance;
   - native geometric objects for shapes and connectors;
   - image objects only for genuinely visual assets, never as a flattened substitute for editable notes.
5. Insert the generated objects as one undoable transaction, with preview, cancel and regenerate controls.
6. Preserve source text and layout metadata so the user can revise or regenerate a section later.

## Natural handwriting engine

The default style is a student-like handwritten style, not a slanted system font.

- Render glyphs as vector pen trajectories compatible with Xournal++ stroke objects.
- Vary glyph variants, baseline, slant, spacing and stroke width within controlled limits.
- Model pen-up/pen-down transitions and joins rather than outlining every character as an isolated filled shape.
- Support pressure-aware width when pressure data is available; otherwise use subtle deterministic variation.
- Keep a reproducible random seed per generated block so undo/redo and document reload do not change the handwriting.
- Keep an optional semantic text representation linked to each generated stroke group for search, accessibility and later editing.

### Arabic and mixed-direction text

- Use Unicode bidirectional resolution and proper Arabic shaping before stroke generation.
- Select the correct isolated/initial/medial/final glyph forms and connect joining letters naturally.
- Keep punctuation, numerals, Latin words and formulas in their correct directional runs.
- Layout must be tested with Arabic-only, English-only and mixed Arabic/English paragraphs.
- Never reverse the input string manually as a substitute for bidi processing.

## Provider and account model

Use a provider adapter interface with separate capability declarations for:
- official account sign-in;
- supported CLI/session bridge;
- structured response / tool calling;
- image input;
- context limits and usage reporting.

Only documented, permitted authentication flows may be used. Do not embed provider secrets, scrape browser cookies, impersonate official clients, or reuse private OAuth tokens. API-key configuration may exist as an optional fallback, but it is not the required/default setup.

A provider is shown as available only after its authentication and terms-compatible integration have been verified. ChatGPT, Claude and Gemini must not be presented as interchangeable if their official account entitlements differ.

## Windows 11 portable packaging

- Build x64 from a pinned, reproducible toolchain.
- Bundle application resources, GTK runtime, plugins, translations, required DLLs and speech assets into the final distribution.
- The final release target is one EXE. If GTK or another runtime requires extracted files, extract to an application-owned temporary directory and clean it safely; do not write beside the EXE or alter user documents.
- Keep user settings and notebooks in explicit user-data locations only when the user saves them; do not silently scatter application files across the system.
- Verify launch, drawing, PDF import/export, AI authoring, undo/redo and clean shutdown on a clean Windows 11 VM.

## Required acceptance tests

- Generate a two-page Arabic lecture summary with handwriting, headings, arrows and a diagram; all generated strokes remain selectable and editable.
- Generate mixed Arabic/English notes with equations and punctuation; reading order and joining are correct.
- Cancel generation midway without leaving partial objects.
- Undo once to remove the whole generated block; redo restores it exactly.
- Generate on a page containing existing handwriting and PDF content without overwriting or moving existing objects.
- Launch the final EXE on a clean Windows 11 machine with no preinstalled GTK, CLI agent or developer toolchain.
- Confirm no API key is required for any provider integration advertised as account-based.

## Status

Design specification only. The source import, renderer implementation, provider integrations, Windows packaging and acceptance tests are not yet complete.
