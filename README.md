# Xournal++ AI — Windows Port

> **Status: experimental development. No working Windows release is available yet.**
>
> This repository is a Windows-focused port and integration effort around [XournalAI](./xournal-ai/), an experimental AI-enabled fork of [Xournal++](https://github.com/xournalpp/xournalpp). The Windows build is still being brought up. CI failures are tracked and fixed as they are found; do not treat this repository as a stable application or download page.

## Project goal

Build a complete Windows 11 x64 desktop application based on XournalAI, retaining the original Xournal++ note-taking, handwriting, drawing and PDF-annotation workflows while making the AI/MCP integration work natively on Windows.

The intended distribution target is a **single portable EXE**. A Rust self-extracting launcher has been added to the build pipeline, but it has not yet passed clean-machine launch and functional testing. Until those tests pass and a release is published, there is no stable Windows release from this repository.

## Upstream project

The application source lives in [`xournal-ai/`](./xournal-ai/). Read its [upstream-derived project documentation](./xournal-ai/README.md) for the application architecture, features, MCP tools, permissions and Linux development instructions.

- [XournalAI source](./xournal-ai/)
- [XournalAI documentation](./xournal-ai/README.md)
- [Windows build workflow](./.github/workflows/windows-build.yml)
- [Build history and logs](../../actions)

## Windows port status

| Area | Current status |
|---|---|
| Windows x64 compilation | Successful in CI build #38; runtime staging is being strengthened |
| GTK3 / MSYS2 UCRT64 toolchain | Configured; full dependency collection and data-file checks are under validation |
| MCP HTTP server and stdio bridge | Windows compatibility changes compile; end-to-end transport tests remain outstanding |
| AI provider/account integration | MCP supports external compatible agents; built-in ChatGPT/Claude/Gemini account sign-in is not implemented |
| Speech-to-text (STT) | Enabled in the CI configuration; runtime still needs Windows testing |
| Built-in AI terminal | Disabled in the current Windows build configuration because the upstream VTE terminal dependency is not supported by this Windows setup |
| Portable single-file EXE | Rust self-extracting launcher and embedded-payload build added; clean-machine launch test still required |
| Arabic handwritten-stroke generation and RTL layout | Not complete; Latin editable-stroke renderer exists upstream, Arabic shaping/glyph coverage and integrated UI remain work items |

## Building on Windows

The supported CI build environment currently uses **MSYS2 UCRT64** with CMake and Ninja. This is intentional: the application depends on GTK3 and its native ecosystem, so changing compilers alone does not remove Windows-specific source incompatibilities.

The canonical build configuration is maintained in [`.github/workflows/windows-build.yml`](./.github/workflows/windows-build.yml). A successful compile was recorded in CI build #37, and build #38 also completed runtime DLL staging and artifact upload. The stricter GTK/GIO/LuaGObject data checks and Rust single-file launcher are now being validated in CI. A successful compile or a generated EXE alone is not a release: clean Windows 11 launch, drawing, PDF, MCP, AI authoring, undo/redo and shutdown tests must pass.

## Development principles

1. Fix Windows incompatibilities in shared source where practical; do not hide failures by disabling core features.
2. Keep MCP functionality enabled and validate both HTTP and stdio transports on Windows.
3. Preserve native, editable Xournal strokes and document data rather than flattening generated notes into screenshots.
4. Do not publish a release until the application launches and its packaged dependencies have been tested on a clean Windows 11 machine.
5. Report unfinished features and CI failures honestly.

## Contributing and issue reports

This is an experimental port. Before reporting a build issue, include the failing [GitHub Actions run](../../actions) and the first compiler error (not just the final `ninja: build stopped` line). Contributions that make the Windows build more portable and testable are welcome.

## License

The source is derived from XournalAI and Xournal++. See the license and notices in [`xournal-ai/`](./xournal-ai/) and the relevant upstream repositories.