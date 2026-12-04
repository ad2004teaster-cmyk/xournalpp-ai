#!/usr/bin/env bash
# Collect the MSYS2 UCRT64 DLL runtime required by an installed XournalAI tree.
# This deliberately stages dependencies beside the executables so Windows' normal
# DLL search order finds them without modifying the host machine.
set -euo pipefail

prefix="${1:?usage: package-runtime.sh <install-prefix>}"
prefix="$(cygpath -u "$prefix")"
bin="$prefix/bin"
mkdir -p "$bin"

if [[ ! -d "$bin" ]]; then
  echo "Missing install bin directory: $bin" >&2
  exit 1
fi

declare -A seen=()
queue=()

for exe in "$bin"/*.exe; do
  [[ -f "$exe" ]] || continue
  queue+=("$exe")
done

if (("${#queue[@]}" == 0)); then
  echo "No installed Windows executables found in $bin" >&2
  exit 1
fi

# GdkPixbuf loads image codecs dynamically. Ship its modules too; the portable
# launcher will point GDK_PIXBUF_MODULE_FILE at a cache generated after extraction.
loader_dir="/ucrt64/lib/gdk-pixbuf-2.0/2.10.0/loaders"
if [[ -d "$loader_dir" ]]; then
  mkdir -p "$prefix/lib/gdk-pixbuf-2.0/2.10.0/loaders"
  while IFS= read -r -d '' module; do
    target="$prefix/lib/gdk-pixbuf-2.0/2.10.0/loaders/$(basename "$module")"
    cp -f "$module" "$target"
    queue+=("$target")
  done < <(find "$loader_dir" -maxdepth 1 -type f -iname '*.dll' -print0)
fi

# GTK's optional print backend modules are runtime-loaded rather than linked.
gtk_modules="/ucrt64/lib/gtk-3.0/3.0.0"
if [[ -d "$gtk_modules" ]]; then
  mkdir -p "$prefix/lib/gtk-3.0/3.0.0"
  while IFS= read -r -d '' module; do
    target="$prefix/lib/gtk-3.0/3.0.0/$(basename "$module")"
    cp -f "$module" "$target"
    queue+=("$target")
  done < <(find "$gtk_modules" -type f -iname '*.dll' -print0)
fi

# Resolve each executable and DLL recursively. Only copy non-system DLLs from
# this pinned MSYS2 UCRT64 environment; Windows system DLLs remain OS-provided.
index=0
while (( index < ${#queue[@]} )); do
  current="${queue[$index]}"
  ((index+=1))
  [[ -f "$current" ]] || continue
  key="$(basename "$current" | tr '[:upper:]' '[:lower:]')"
  [[ -n "${seen[$key]:-}" ]] && continue
  seen["$key"]=1

  deps="$(ldd "$current" 2>&1 || true)"
  if grep -Eqi 'not found|cannot open shared object' <<<"$deps"; then
    echo "Unresolved dependency while scanning $current:" >&2
    echo "$deps" >&2
    exit 1
  fi

  while IFS= read -r dep; do
    [[ -f "$dep" ]] || continue
    case "$dep" in
      /ucrt64/bin/*.dll|/ucrt64/lib/*.dll)
        target="$bin/$(basename "$dep")"
        if [[ ! -f "$target" ]]; then
          cp -f "$dep" "$target"
        fi
        queue+=("$target")
        ;;
      *)
        # System DLLs (Windows/System32 and API-set DLLs) are not bundled.
        ;;
    esac
  done < <(
    awk '
      /=>/ && $3 ~ /^\// { print $3; next }
      $1 ~ /^\// { print $1 }
    ' <<<"$deps" | sort -u
  )
done

# Bundle GTK/GLib runtime data used by themes, settings and translations.
for data_dir in \
  /ucrt64/share/glib-2.0/schemas \
  /ucrt64/share/themes/Adwaita \
  /ucrt64/share/icons/hicolor \
  /ucrt64/share/locale; do
  if [[ -d "$data_dir" ]]; then
    rel="${data_dir#/ucrt64/}"
    mkdir -p "$prefix/$(dirname "$rel")"
    cp -a "$data_dir" "$prefix/$rel"
  fi
done

# Keep an auditable manifest; this is also used by the CI verification step.
{
  echo "Executables:"
  find "$bin" -maxdepth 1 -type f -iname '*.exe' -printf '%f\n' | sort
  echo
  echo "Bundled DLLs:"
  find "$bin" -maxdepth 1 -type f -iname '*.dll' -printf '%f\n' | sort
  echo
  echo "DLL count: $(find "$bin" -maxdepth 1 -type f -iname '*.dll' | wc -l)"
} > "$prefix/WINDOWS-RUNTIME-MANIFEST.txt"

echo "Runtime dependencies staged: $(find "$bin" -maxdepth 1 -type f -iname '*.dll' | wc -l) DLLs"
