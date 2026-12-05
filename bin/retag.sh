#!/usr/bin/env bash
# Move the latest v* tag to the current HEAD and force-push it, re-triggering the release workflows.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

tag=$(git tag --list 'v*' --sort=-v:refname | head -n1)
[ -n "$tag" ] || { echo "no v* tag found" >&2; exit 1; }

echo "Moving $tag to $(git rev-parse --short HEAD) and force-pushing"
git push origin HEAD
git tag -f "$tag"
git push -f origin "$tag"
