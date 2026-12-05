#!/usr/bin/env bash
# Usage: ./format.sh          format src/ in place
#        ./format.sh --check  fail if anything would change (for CI)
set -euo pipefail
cd "$(dirname "$0")"
files=$(git ls-files 'src/*.cpp' 'src/*.h')
if [[ ${1:-} == --check ]]; then
  clang-format --dry-run --Werror $files
else
  clang-format -i $files
fi
