# Releasing

## Cut a release
1. Bump `VERSION` in `CMakeLists.txt` and add a `<release>` entry in
   `packaging/io.github.srutz.qtscreenrecorder.metainfo.xml`.
2. Commit, then `git tag v0.2 && git push origin main v0.2`.
3. GitHub Actions builds the `.deb` (`release-deb`) and the Flatpak bundle
   (`release-flatpak`) and attaches both to the GitHub release for that tag.

## Build locally
```bash
# .deb  ->  build/qtscreenrecorder_<ver>_amd64.deb
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
(cd build && cpack -G DEB)

# Flatpak (needs: flatpak install flathub org.kde.Platform//6.10 org.kde.Sdk//6.10)
flatpak-builder --user --install --force-clean build-flatpak \
    packaging/flatpak/io.github.srutz.qtscreenrecorder.yml
flatpak run io.github.srutz.qtscreenrecorder
```

## Install (users)
- `.deb`: `sudo apt install ./qtscreenrecorder_0.1_amd64.deb`
  (requires a Qt6 at least as new as the one it was built against; see `Depends:`).
- Flatpak bundle: `flatpak install --user qtscreenrecorder.flatpak`

## Flathub (recommended long-term channel)
Before submitting, `packaging/flatpak/flathub-manifest.yml` needs:
- `commit:` set to the release tag's hash (`git rev-list -n1 v0.1`).
- Screenshots in the metainfo (`<screenshots><screenshot type="default"><image>https://raw.githubusercontent.com/srutz/qtscreenrecorder/v0.1/docs/screenshot.png</image></screenshot></screenshots>`).
- A real icon (current SVG is a placeholder) and a `<developer>` / OARS review.
- Check: `flatpak run --command=flatpak-builder-lint org.flatpak.Builder manifest packaging/flatpak/flathub-manifest.yml`.
Then open a PR against https://github.com/flathub/flathub (branch `new-pr`) per
https://docs.flathub.org/docs/for-app-authors/submission. After acceptance Flathub
builds from your tag; later releases are a PR/commit bumping `tag`+`commit` in your
`flathub/io.github.srutz.qtscreenrecorder` repo.

## Apt repository (optional, instead of manual .deb downloads)
Host a signed repo on GitHub Pages (`reprepro` or `aptly`); users add the key and a
`sources.list.d` entry. Only worth it once there are regular releases.
