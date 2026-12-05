#!/usr/bin/env bash
# Run clang-tidy over src/*.cpp using build/compile_commands.json.
# Usage: [ANALYZER=1] ./lint.sh [--fix] [--changed] [files...]
#   --changed  only lint src/*.cpp modified/untracked vs HEAD
set -euo pipefail
cd "$(dirname "$0")"

BUILD_DIR=${BUILD_DIR:-build}
FIX=()
if [[ ${1:-} == --fix ]]; then FIX=(--fix); shift; fi

if [[ ! -f $BUILD_DIR/compile_commands.json ]]; then
  cmake -S . -B "$BUILD_DIR" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
fi

CHANGED=0
if [[ ${1:-} == --changed ]]; then CHANGED=1; shift; fi

if [[ $CHANGED == 1 ]]; then
  mapfile -t files < <({ git diff --name-only HEAD -- 'src/*.cpp'; git ls-files -o --exclude-standard -- 'src/*.cpp'; } | sort -u)
  if [[ ${#files[@]} -eq 0 ]]; then echo "no changed files"; exit 0; fi
elif [[ $# -gt 0 ]]; then files=("$@"); else files=(src/*.cpp); fi

# autogen (moc) must exist so Qt headers/ui_*.h resolve
cmake --build "$BUILD_DIR" --target qtscreenrecorder_autogen >/dev/null 2>&1 || true

# Fast by default: skip the slow path-sensitive analyzer. Set ANALYZER=1 to include it.
CHECKS=()
if [[ ${ANALYZER:-0} != 1 ]]; then CHECKS=(--checks='-clang-analyzer-*'); fi

# One clang-tidy process per file, in parallel. (--fix in parallel is unsafe
# for shared headers, so run serially then.)
JOBS=$(nproc)
if [[ ${#FIX[@]} -gt 0 ]]; then JOBS=1; fi
printf '%s\n' "${files[@]}" |
  xargs -P "$JOBS" -n 1 clang-tidy -p "$BUILD_DIR" --quiet "${CHECKS[@]}" "${FIX[@]}"
