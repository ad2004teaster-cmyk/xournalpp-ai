#!/usr/bin/env python3
"""Create and validate the compressed runtime embedded by the Rust Windows launcher."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import sys
import zipfile

FIXED_TIME = (2025, 1, 1, 0, 0, 0)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("install_prefix", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    source = args.install_prefix.resolve()
    output = args.output.resolve()
    if not (source / "bin" / "xournalpp.exe").is_file():
        raise SystemExit(f"Missing installed application: {source / 'bin' / 'xournalpp.exe'}")
    if not (source / "WINDOWS-RUNTIME-MANIFEST.txt").is_file():
        raise SystemExit("Runtime manifest is missing; refusing to package an incomplete tree")

    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists():
        output.unlink()

    file_count = 0
    written_names: set[str] = set()
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for current, directories, filenames in os.walk(source):
            directories.sort()
            filenames.sort()
            current_path = Path(current)
            for filename in filenames:
                path = current_path / filename
                relative = path.relative_to(source).as_posix()
                parts = Path(relative).parts
                if relative.startswith("/") or not parts or ".." in parts or "\\" in relative:
                    raise SystemExit(f"Unsafe runtime path: {relative}")
                if relative in written_names:
                    raise SystemExit(f"Duplicate runtime path: {relative}")
                written_names.add(relative)
                info = zipfile.ZipInfo(relative, date_time=FIXED_TIME)
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = 0o100644 << 16
                with path.open("rb") as handle:
                    archive.writestr(info, handle.read(), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
                file_count += 1

    with zipfile.ZipFile(output, "r") as archive:
        names_list = archive.namelist()
        names = set(names_list)
        if len(names_list) != len(names):
            raise SystemExit("Portable payload contains duplicate ZIP entries")
        corrupt = archive.testzip()
        if corrupt is not None:
            raise SystemExit(f"Portable payload failed its CRC integrity check: {corrupt}")
        required = {
            "bin/xournalpp.exe",
            "bin/xournalpp-wrapper.exe",
            "bin/xournalai-stt.exe",
            "bin/gdk-pixbuf-query-loaders.exe",
            "bin/gspawn-win64-helper.exe",
            "bin/gspawn-win64-helper-console.exe",
            "bin/gdbus.exe",
            "bin/libgirepository-2.0-0.dll",
            "WINDOWS-RUNTIME-MANIFEST.txt",
            "lib/lua/5.5/LuaGObject/lua_gobject_core.dll",
            "share/lua/5.5/LuaGObject.lua",
            "share/glib-2.0/schemas/gschemas.compiled",
        }
        missing = sorted(required - names)
        if missing:
            raise SystemExit("Portable payload is incomplete; missing: " + ", ".join(missing))
        if not any(name.startswith("lib/gdk-pixbuf-2.0/2.10.0/loaders/") and name.lower().endswith(".dll") for name in names):
            raise SystemExit("Portable payload has no GdkPixbuf image loaders")
        if not any(name.startswith("lib/girepository-1.0/") and name.endswith(".typelib") for name in names):
            raise SystemExit("Portable payload has no GObject Introspection typelibs")

    print(f"Created and CRC-verified {output} ({output.stat().st_size:,} bytes; {file_count:,} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
