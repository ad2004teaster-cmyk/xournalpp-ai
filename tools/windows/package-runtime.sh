#!/usr/bin/env bash
# Stage the MSYS2 UCRT64 runtime required by the installed XournalAI tree.
# All runtime DLLs are placed beside the executables for normal Windows DLL lookup.
set -euo pipefail

prefix="${1:?usage: package-runtime.sh <install-prefix>}"
prefix="$(cygpath -u "$prefix")"
bin="$prefix/bin"
ucrt_prefix="${MSYSTEM_PREFIX:-/ucrt64}"
mkdir -p "$bin"

[[ -d "$bin" ]] || { echo "Missing install bin directory: $bin" >&2; exit 1; }

declare -A seen=()
queue=()

for exe in "$bin"/*.exe; do
  [[ -f "$exe" ]] && queue+=("$exe")
done
(("${#queue[@]}" > 0)) || { echo "No installed Windows executables found in $bin" >&2; exit 1; }

# Runtime-loaded helpers and modules are not necessarily visible in an executable's
# import table, so stage them explicitly and scan their DLL imports as well.
for helper in gspawn-win64-helper.exe gspawn-win64-helper-console.exe gdbus.exe gdk-pixbuf-query-loaders.exe; do
  source="$ucrt_prefix/bin/$helper"
  if [[ -f "$source" ]]; then
    cp -f "$source" "$bin/$helper"
    queue+=("$bin/$helper")
  else
    echo "Required UCRT64 helper is missing: $source" >&2
    exit 1
  fi
done

copy_tree() {
  local source="$1" relative="$2"
  if [[ -d "$source" ]]; then
    mkdir -p "$prefix/$relative"
    cp -a "$source/." "$prefix/$relative/"
  fi
}

# GdkPixbuf codecs are loaded dynamically.
pixbuf_dir="$ucrt_prefix/lib/gdk-pixbuf-2.0"
copy_tree "$pixbuf_dir" "lib/gdk-pixbuf-2.0"
if [[ -d "$pixbuf_dir" ]]; then
  while IFS= read -r -d '' module; do queue+=("$module"); done \
    < <(find "$pixbuf_dir" -type f -iname '*.dll' -print0)
fi

# GTK modules and GIO modules are also loaded dynamically.
gtk_modules="$ucrt_prefix/lib/gtk-3.0"
copy_tree "$gtk_modules" "lib/gtk-3.0"
if [[ -d "$gtk_modules" ]]; then
  while IFS= read -r -d '' module; do queue+=("$module"); done \
    < <(find "$gtk_modules" -type f -iname '*.dll' -print0)
fi

gio_modules="$ucrt_prefix/lib/gio/modules"
copy_tree "$gio_modules" "lib/gio/modules"
if [[ -d "$gio_modules" ]]; then
  while IFS= read -r -d '' module; do queue+=("$module"); done \
    < <(find "$gio_modules" -type f -iname '*.dll' -print0)
fi

# LuaGObject is used by the bundled Lua plugins. Keep the runtime, Lua modules,
# and typelib repository together; a DLL-only bundle is not sufficient.
for relative in \
  "lib/lua/5.5/LuaGObject" \
  "lib/girepository-1.0" \
  "share/lua/5.5/LuaGObject"; do
  source="$ucrt_prefix/$relative"
  if [[ -d "$source" ]]; then
    mkdir -p "$prefix/$relative"
    cp -a "$source/." "$prefix/$relative/"
  fi
done
for file in \
  "bin/libgirepository-2.0-0.dll" \
  "lib/lua/5.5/LuaGObject/lua_gobject_core.dll" \
  "share/lua/5.5/LuaGObject.lua"; do
  if [[ -f "$ucrt_prefix/$file" ]]; then
    mkdir -p "$prefix/$(dirname "$file")"
    cp -f "$ucrt_prefix/$file" "$prefix/$file"
  fi
done

# LuaGObject's native extension and GI loader must also have their PE imports
# collected; otherwise they can fail only when a Lua plugin is first activated.
for runtime_dll in \
  "$prefix/lib/lua/5.5/LuaGObject/lua_gobject_core.dll" \
  "$prefix/bin/libgirepository-2.0-0.dll"; do
  [[ -s "$runtime_dll" ]] || { echo "Required runtime DLL missing: $runtime_dll" >&2; exit 1; }
  queue+=("$runtime_dll")
done

# Walk the complete PE dependency graph using the PE import tables.
# Do not rely on ldd alone: depending on the MSYS2 environment, ldd may resolve
# against PATH without exposing the exact DLLs that must ship beside the EXE.
is_windows_system_dll() {
  local name="${1,,}" windows_root system_dir
  # Prefer the actual Windows image's system directory over an ever-growing
  # hand-maintained list: DLLs present in System32/SysWOW64 are OS components.
  windows_root="$(cygpath -u "${WINDIR:-C:/Windows}")"
  for system_dir in "$windows_root/System32" "$windows_root/SysWOW64"; do
    if [[ -f "$system_dir/$name" ]]; then
      return 0
    fi
  done
  case "$name" in
    api-ms-win-*|ext-ms-win-*|kernel32.dll|kernelbase.dll|ntdll.dll|user32.dll|gdi32.dll|gdi32full.dll|advapi32.dll|shell32.dll|ole32.dll|oleaut32.dll|comdlg32.dll|comctl32.dll|ws2_32.dll|winmm.dll|version.dll|imm32.dll|shlwapi.dll|setupapi.dll|winspool.drv|dnsapi.dll|secur32.dll|crypt32.dll|bcrypt.dll|bcryptprimitives.dll|rpcrt4.dll|dbghelp.dll|uxtheme.dll|dwmapi.dll|dwrite.dll|d2d1.dll|windowscodecs.dll|gdiplus.dll|wininet.dll|winhttp.dll|msimg32.dll|normaliz.dll|iphlpapi.dll|powrprof.dll|psapi.dll|userenv.dll|mpr.dll|netapi32.dll|wtsapi32.dll|wintrust.dll|imagehlp.dll|msvcrt.dll|ucrtbase.dll|sechost.dll|cfgmgr32.dll|combase.dll|clbcatq.dll|profapi.dll|kernel.appcore.dll|textinputframework.dll|coremessaging.dll|coreuicomponents.dll|oleacc.dll|uiautomationcore.dll|win32u.dll|cryptbase.dll|wldp.dll|wer.dll)
      return 0 ;;
    *) return 1 ;;
  esac
}

find_ucrt_dll() {
  local name="$1" found
  for directory in "$ucrt_prefix/bin" "$ucrt_prefix/lib"; do
    [[ -d "$directory" ]] || continue
    found="$(find "$directory" -maxdepth 1 -type f -iname "$name" -print -quit)"
    if [[ -n "$found" ]]; then printf '%s\n' "$found"; return 0; fi
  done
  return 1
}

index=0
while (( index < ${#queue[@]} )); do
  current="${queue[$index]}"
  ((index+=1))
  [[ -f "$current" ]] || continue
  key="$(basename "$current" | tr '[:upper:]' '[:lower:]')"
  [[ -n "${seen[$key]:-}" ]] && continue
  seen["$key"]=1

  imports="$(objdump -p "$current" 2>/dev/null | awk '/DLL Name:/ { print $3 }' | sort -fu)"
  while IFS= read -r dependency; do
    [[ -n "$dependency" ]] || continue
    if [[ -f "$bin/$dependency" ]]; then
      queue+=("$bin/$dependency")
      continue
    fi
    source="$(find_ucrt_dll "$dependency" || true)"
    if [[ -n "$source" ]]; then
      target="$bin/$(basename "$source")"
      [[ -f "$target" ]] || cp -f "$source" "$target"
      queue+=("$target")
      continue
    fi
    if is_windows_system_dll "$dependency"; then
      continue
    fi
    echo "Unresolved non-system PE import: $dependency (imported by $current)" >&2
    exit 1
  done <<<"$imports"
done

# Explicit regression guards for the exact DLLs missing in the user's Windows
# launch attempt. A successful link is not enough unless these ship in bin/.
for required_dll in \
  libgcc_s_seh-1.dll \
  libwinpthread-1.dll \
  libstdc++-6.dll \
  libcairo-2.dll; do
  if [[ ! -s "$bin/$required_dll" ]]; then
    source="$(find_ucrt_dll "$required_dll" || true)"
    if [[ -n "$source" ]]; then cp -f "$source" "$bin/$required_dll"; fi
  fi
  [[ -s "$bin/$required_dll" ]] || {
    echo "Required Windows runtime DLL was not bundled: $required_dll" >&2
    exit 1
  }
done

# GTK/GLib, Poppler and GtkSourceView need data files in addition to DLLs.
copy_tree "$ucrt_prefix/share/glib-2.0" "share/glib-2.0"
copy_tree "$ucrt_prefix/share/icons" "share/icons"
copy_tree "$ucrt_prefix/share/themes/Adwaita" "share/themes/Adwaita"
copy_tree "$ucrt_prefix/share/poppler" "share/poppler"
copy_tree "$ucrt_prefix/share/gtksourceview-4" "share/gtksourceview-4"
copy_tree "$ucrt_prefix/share/locale" "share/locale"

# LuaGObject is a hard runtime dependency of the shipped Lua plugins.
for required in \
  "$prefix/lib/lua/5.5/LuaGObject/lua_gobject_core.dll" \
  "$prefix/share/lua/5.5/LuaGObject.lua"; do
  [[ -s "$required" ]] || { echo "Required LuaGObject runtime file missing: $required" >&2; exit 1; }
done
if [[ ! -d "$prefix/lib/girepository-1.0" ]] || \
   ! find "$prefix/lib/girepository-1.0" -maxdepth 1 -type f -name '*.typelib' -print -quit | grep -q .; then
  echo "GObject Introspection typelibs were not staged" >&2
  exit 1
fi
for required in \
  "$prefix/share/glib-2.0/schemas/gschemas.compiled" \
  "$prefix/share/poppler" \
  "$prefix/share/gtksourceview-4"; do
  [[ -e "$required" ]] || { echo "Required GTK data missing: $required" >&2; exit 1; }
done

{
  echo "Executables:"
  find "$bin" -maxdepth 1 -type f -iname '*.exe' -printf '%f\n' | sort
  echo
  echo "Bundled DLLs:"
  find "$bin" -maxdepth 1 -type f -iname '*.dll' -printf '%f\n' | sort
  echo
  echo "DLL count: $(find "$bin" -maxdepth 1 -type f -iname '*.dll' | wc -l)"
  echo "GdkPixbuf loaders: $(find "$prefix/lib/gdk-pixbuf-2.0" -type f -iname '*.dll' 2>/dev/null | wc -l)"
  echo "GTK modules: $(find "$prefix/lib/gtk-3.0" -type f -iname '*.dll' 2>/dev/null | wc -l)"
  echo "GIO modules: $(find "$prefix/lib/gio/modules" -type f -iname '*.dll' 2>/dev/null | wc -l)"
  echo "GI typelibs: $(find "$prefix/lib/girepository-1.0" -type f -name '*.typelib' 2>/dev/null | wc -l)"
} > "$prefix/WINDOWS-RUNTIME-MANIFEST.txt"

echo "Runtime staged: $(find "$bin" -maxdepth 1 -type f -iname '*.dll' | wc -l) DLLs"
