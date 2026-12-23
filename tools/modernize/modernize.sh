#!/usr/bin/env bash
# The mechanical pass over engine, game and tools; ./tools/modernize/modernize.sh --help.
set -euo pipefail

usage() {
    cat <<'TEXT'
tools/modernize/modernize.sh [--steps <list>] [--build <dir>]... [--jobs <n>] [--root <dir>] [--force]

  --steps   comma separated, run in this order whatever the order given:
              comments     comments that give addresses or quote another build (comment-marks.lua)
              win32        files of win32 folders, branches for 32-bit Windows, their CMake lines (arch-macros.txt)
              pragma-once  include guards of our headers (public-headers.txt keep theirs)
              tidy         clang-tidy fixes that keep the compiled code (clang-tidy.yaml); needs --build
              format       clang-format with clang-format.yaml; not in the default list
            default: comments,win32,pragma-once,tidy
  --build   a build folder configured with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON and built once; may be given more
            than once, the fixes of all of them are joined
  --jobs    processes for clang-tidy and clang-format; default: half of the processors, 8 at most
  --root    the top folder of the tree; default: the one this script is in
  --force   run although the tree has changes that are not committed

Needs on the PATH: git, luajit, and for tidy and format clang-tidy and clang-format (or $LUAJIT, $CLANG_TIDY,
$CLANG_FORMAT). The files are the tracked ones of engine, game and tools without those of exclude.txt.
TEXT
}

tool="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$tool/../.." && pwd)"
steps="comments,win32,pragma-once,tidy"
builds=()
processors="$(nproc 2>/dev/null || echo 2)"
jobs=$(( processors / 2 )); (( jobs < 1 )) && jobs=1; (( jobs > 8 )) && jobs=8
force=0

fail() { echo "$1" >&2; exit "${2:-1}"; }

while [[ $# -gt 0 ]]; do
    case "$1" in
        --steps)   steps="$2"; shift 2 ;;
        --build)   builds+=("$2"); shift 2 ;;
        --jobs)    jobs="$2"; shift 2 ;;
        --root)    [[ -d "$2" ]] || fail "no such folder: $2" 2; root="$(cd "$2" && pwd)"; shift 2 ;;
        --force)   force=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

# Everything is checked here, before the first step writes.
[[ "$steps" =~ ^[a-z0-9-]+(,[a-z0-9-]+)*$ ]] || fail "--steps takes names separated by commas, without spaces: '$steps'" 2
for step in ${steps//,/ }; do
    case "$step" in
        comments|win32|pragma-once|tidy|format) ;;
        *) fail "unknown step: $step" 2 ;;
    esac
done
wanted() { [[ ",$steps," == *",$1,"* ]]; }
[[ "$jobs" =~ ^[0-9]+$ ]] && (( jobs >= 1 )) || fail "--jobs takes a number, 1 or more: '$jobs'" 2

luajit="${LUAJIT:-luajit}"
command -v "$luajit" >/dev/null || fail "luajit not found: put it on the PATH or set LUAJIT."
command -v git >/dev/null || fail "git not found: put it on the PATH."

# Paths in the form the native programs read.
native() { if command -v cygpath >/dev/null; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }

top="$(git -C "$root" rev-parse --show-toplevel 2>/dev/null)" || fail "$root is not in a git work tree." 2
[[ "$(native "$top")" == "$(native "$root")" ]] || fail "--root must be the top folder of the tree: $top" 2
[[ -n "$(git -C "$root" ls-files -- engine game tools | head -n 1)" ]] || fail "$root has no tracked file in engine, game or tools." 2
if [[ $force -eq 0 && -n "$(git -C "$root" status --porcelain --untracked-files=no -- engine game tools CMakeLists.txt cmake)" ]]; then
    fail "the tree has changes that are not committed: commit them, or pass --force." 2
fi

buildsN=()
if wanted tidy; then
    tidy="${CLANG_TIDY:-clang-tidy}"
    command -v "$tidy" >/dev/null || fail "clang-tidy not found: put it on the PATH or set CLANG_TIDY."
    [[ ${#builds[@]} -gt 0 ]] || fail "the tidy step needs --build <dir>." 2
    for build in "${builds[@]}"; do
        [[ -f "$build/compile_commands.json" ]] \
            || fail "$build has no compile_commands.json: configure it with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON." 2
        buildsN+=("$(native "$(cd "$build" && pwd)")")
    done
fi
if wanted format; then
    format="${CLANG_FORMAT:-clang-format}"
    command -v "$format" >/dev/null || fail "clang-format not found: put it on the PATH or set CLANG_FORMAT."
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
toolN="$(native "$tool")"; rootN="$(native "$root")"; workN="$(native "$work")"

# The list is taken again before each step: a step may remove files.
list() { git -C "$root" ls-files -z -- engine game tools CMakeLists.txt cmake > "$work/files"; }
lua() { local script="$1"; shift; "$luajit" "$toolN/$script" "$@"; }

if wanted comments; then list; lua comments.lua "$toolN" "$rootN" "$workN/files"; fi

if wanted win32; then
    list
    lua arch32.lua "$toolN" "$rootN" "$workN/files"
    # The folders that the removed files leave empty.
    find "$root/engine" "$root/game" "$root/tools" -depth -type d -name win32 -empty -delete 2>/dev/null || true
fi

if wanted pragma-once; then list; lua pragma-once.lua "$toolN" "$rootN" "$workN/files"; fi

if wanted tidy; then
    # The header filter is a regular expression: the characters of the path that mean something in one are escaped.
    rootE="$(printf '%s' "$rootN" | sed 's/[][\\.^$*+?(){}|]/\\&/g')"
    export MODERNIZE_TIDY="$tidy" MODERNIZE_CONFIG="$toolN/clang-tidy.yaml" MODERNIZE_HEADERS="^$rootE/(engine|game|tools)/"
    # A round applies the fixes of every unit; a fix that touched the text of another one waits for the next round.
    for round in 1 2 3 4 5; do
        list
        rm -f "$work"/fixes-*.yaml "$work"/fixes-*.log "$work"/fixes-*.code "$work/result" "$work/units"
        lua tidy.lua list "$toolN" "$rootN" "$workN/files" "$workN" "${buildsN[@]}"
        units=$(( $(tr -cd '\0' < "$work/units" | wc -c) / 3 ))
        [[ "$units" -gt 0 ]] || fail "tidy: no translation unit of the tree in the build folder, nothing applied."
        # Each unit leaves its exit code; clang-tidy ends with 0 when it only has warnings to report.
        ran=0
        xargs -0 -n 3 -P "$jobs" bash -c '
            "$MODERNIZE_TIDY" -p "$2" --config-file="$MODERNIZE_CONFIG" --header-filter="$MODERNIZE_HEADERS" \
                --export-fixes="$1" --quiet "$3" > "${1%.yaml}.log" 2>&1
            echo "$? $3" > "${1%.yaml}.code"' _ < "$work/units" || ran=$?
        cat "$work"/fixes-*.code 2>/dev/null | grep -v '^0 ' > "$work/failed" || true
        done=$(cat "$work"/fixes-*.code 2>/dev/null | wc -l)
        grep -l -E '(^|[^a-z-])error: |LLVM ERROR' "$work"/fixes-*.log > "$work/errors" 2>/dev/null || true
        if [[ "$ran" -ne 0 || "$done" -ne "$units" || -s "$work/failed" || -s "$work/errors" ]]; then
            echo "tidy: nothing applied. $units units, $done ran to their end, $(wc -l < "$work/failed") ended with an error code, $(wc -l < "$work/errors") logs hold an error." >&2
            head -n 3 "$work/failed" | sed 's/^/tidy: exit code and unit: /' >&2
            if [[ -s "$work/errors" ]]; then grep -m 3 -E 'error: |LLVM ERROR' "$(head -n 1 "$work/errors")" >&2; fi
            exit 1
        fi
        lua tidy.lua apply "$toolN" "$rootN" "$workN/files" "$workN"
        read -r applied left < "$work/result"
        [[ "$left" -gt 0 ]] || break
        [[ "$round" -lt 5 ]] || fail "tidy: fixes still left after 5 rounds."
    done
fi

if wanted format; then
    list
    lua format-list.lua "$toolN" "$rootN" "$workN/files" "$workN/format"
    xargs -0 -n 40 -P "$jobs" "$format" -i --style="file:$toolN/clang-format.yaml" < "$work/format"
    echo "format: $(tr -cd '\0' < "$work/format" | wc -c) files given to clang-format"
fi
