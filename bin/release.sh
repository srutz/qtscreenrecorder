#!/usr/bin/env bash
# Usage:
#   bin/release.sh            tag v<VERSION> and push it; GitHub Actions builds + attaches .deb and Flatpak
#   bin/release.sh --local    build the .deb locally and upload it to the GitHub release with gh
#                             (creates the release if missing; pushes the tag too)
set -euo pipefail
cd "$(dirname "$0")/.."

LOCAL=0
[[ "${1:-}" == "--local" ]] && LOCAL=1

VERSION=$(sed -n 's/^project(qtscreenrecorder VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[[ -n "$VERSION" ]] || { echo "cannot read VERSION from CMakeLists.txt" >&2; exit 1; }
TAG="v$VERSION"

[[ -z "$(git status --porcelain)" ]] || { echo "working tree not clean; commit first" >&2; exit 1; }
[[ "$(git rev-parse --abbrev-ref HEAD)" == "main" ]] || { echo "not on main" >&2; exit 1; }
grep -q "version=\"$VERSION\"" packaging/io.github.srutz.qtscreenrecorder.metainfo.xml \
    || { echo "no <release version=\"$VERSION\"> in metainfo.xml" >&2; exit 1; }

if ! git rev-parse -q --verify "refs/tags/$TAG" >/dev/null; then
    git tag "$TAG"
fi
git push origin main "$TAG"

if [[ $LOCAL -eq 0 ]]; then
    echo "Pushed $TAG. GitHub Actions will build and attach the .deb and Flatpak."
    exit 0
fi

command -v gh >/dev/null || { echo "gh not installed" >&2; exit 1; }
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j"$(nproc)"
(cd build-release && cpack -G DEB)
DEB=$(ls build-release/qtscreenrecorder_*"${VERSION}"*.deb)

if gh release view "$TAG" >/dev/null 2>&1; then
    gh release upload "$TAG" "$DEB" --clobber
else
    gh release create "$TAG" "$DEB" --title "$TAG" --generate-notes
fi
echo "Uploaded $DEB to release $TAG"
