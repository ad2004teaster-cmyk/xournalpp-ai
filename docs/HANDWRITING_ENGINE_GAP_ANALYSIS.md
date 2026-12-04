# Handwriting engine gap analysis

## What is already present upstream

The source includes a real glyph-to-stroke note renderer under `skills/xournal-conspect/lib`:

- `conspect.py` provides a page layout API (`Sheet`) for text, headings, code, boxes, connectors and other study-note elements.
- `glyphs_synth.py` provides a hand-drawn vector glyph set for Latin lowercase/uppercase, digits and common punctuation.
- `glyphs_v2.py` provides the designed fallback font modeled on the owner's paper handwriting.
- `glyphs_v3.py` cleans and normalizes the owner's captured glyphs without redesigning them; it uses hand-picked variants from a personal glyph JSON.
- `capture_glyphs.py` extracts letter samples from strokes on the canvas into a personal glyph library.
- `beautify.py` smooths/deskews existing handwritten lines and can replace incorrect letters with glyphs copied from the user's own samples.
- `Sheet.save()` produces SVG and preview outputs; the skill imports SVG paths through `create_from_svg`, which converts paths into editable pressure-bearing native strokes. Formulas are inserted separately as native LaTeX elements.

The personal glyph file is intentionally not checked into the repository. The skill uses `$XOURNALAI_GLYPHS` or `~/.local/share/xournalai/glyphs_user_raw.json`. If there is no personal sample library, the renderer falls back to the designed v2 glyph set. This is a useful baseline but must not be described as matching every user's real handwriting.

The separate `user_style` / `match_user` API learns pen pressure, width and taper characteristics from existing strokes. It is a pressure-profile learner, not a character recognizer or complete handwriting font.

## Gaps for this product

1. The upstream built-in glyph set is primarily Latin; Arabic glyph coverage is not implemented as a complete connected handwriting alphabet.
2. Arabic needs contextual glyph forms (isolated, initial, medial, final), joining rules, ligatures, punctuation handling and Unicode bidi runs before layout.
3. The current capture script clusters strokes by horizontal x-overlap and assumes a left-to-right word sample. Arabic capture needs right-to-left ordering and explicit handling of dots/diacritics that may sit above/below or overlap a base letter.
4. The current renderer creates vector paths and then imports them as native strokes; generated content remains editable as strokes, but those strokes are not semantically editable as individual text glyphs unless a parallel text/source representation is maintained.
5. The note-writing pipeline is implemented as an agent skill/script workflow, not yet as a first-class native "Generate handwritten notes" UI with page preview, cancellation, one-click regeneration and robust page overflow management.

## Implementation sequence

- Keep the existing Latin v2/v3 renderer and personal glyph capture workflow intact.
- Add an Arabic glyph inventory with joining groups and contextual variants; start with a specimen-page capture format that labels each glyph rather than relying on automatic x-clustering alone.
- Implement Unicode bidi segmentation and Arabic shaping before glyph lookup; preserve English runs, numbers, formulas and punctuation in their correct direction.
- Add word-level ligature/connection handling, natural baseline/spacing variation and deterministic seeds.
- Extend the sheet renderer with RTL line layout and mixed-direction paragraphs.
- Generate SVG paths, import them as native Xournal++ strokes, and preserve a text/layout sidecar for search and later regeneration.
- Use draft transactions to preview changes and commit each generated block as one undo action.
- Add automated visual and geometry tests for Arabic-only, English-only and mixed Arabic/English pages.

## Honest status

The upstream has a substantial handwritten note renderer already. The Latin handwriting path can be reused; Arabic handwritten glyph generation and the integrated generation UI remain new implementation work. No Arabic handwriting engine or completed single-EXE Windows release is claimed at this stage.
