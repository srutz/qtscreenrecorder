# QtScreenrecorder (Wayland)

[![Release](https://img.shields.io/github/v/release/srutz/qtscreenrecorder)](https://github.com/srutz/qtscreenrecorder/releases/latest)

## Screenshots

![Light theme](docs/screenrecorder1.png)

![Dark theme, region capture with live preview](docs/screenrecorder2.png)

## Description

A screen recorder for Linux Wayland desktops. **Linux + Wayland only** — X11, Windows and macOS are not supported. Implemented using Qt/C++ under the BSD 3-Clause license (see [LICENSE](LICENSE)).

## Integrated editor

Finished recordings can be opened in a built-in editor (requires `ffmpeg` and `ffprobe`). Edits are non-destructive: the original file is kept and the result is exported next to it as `<name>-edit.<ext>`.

![Integrated editor](docs/screenrecorder3.png)

- **Play / Pause** the recording with a timeline showing the current position.
- **Select and cut:** drag on the timeline to select a region, or use **In** / **Out** to mark it at the playhead. **Cut selection** removes the region, **Keep selection** removes everything else. Removed regions are listed and can be restored individually, and **Undo** reverts the last change.
- **Rotate** the video by 90° clockwise or counter-clockwise.
- **Crop** the frame, optionally with a fixed aspect ratio, and reset the crop at any time.
- **Export** as video (MP4/WebM, with Low to Very high quality) or as an animated GIF with selectable frame rate and width.

## Build

[Ninja](https://ninja-build.org/) is recommended as the build generator (faster incremental builds than Make; on Debian/Ubuntu: `sudo apt install ninja-build`):

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

For a debug build, use:
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

To build a specific version, pass `-DAPP_VERSION=...` to the configure step. The version defaults to the one in `CMakeLists.txt` and is used for the in-app version string and the `.deb` package version:
```bash
cmake -S . -B build -G Ninja -DAPP_VERSION=1.2.3
cmake --build build
```

## Install

Download packages from the [latest release](https://github.com/srutz/qtscreenrecorder/releases/latest) (all versions: [Releases](https://github.com/srutz/qtscreenrecorder/releases)):

- Flatpak: [qtscreenrecorder.flatpak](https://github.com/srutz/qtscreenrecorder/releases/latest/download/qtscreenrecorder.flatpak)
  Install with `flatpak install --user qtscreenrecorder.flatpak`
- Debian/Ubuntu: [qtscreenrecorder_amd64.deb](https://github.com/srutz/qtscreenrecorder/releases/latest/download/qtscreenrecorder_amd64.deb)
  Install with `sudo apt install ./qtscreenrecorder_amd64.deb`

See [RELEASING.md](RELEASING.md) for how releases are made.

## Usage

```bash
qtscreenrecorder [options]
```

(When running from a build tree, use `./build/qtscreenrecorder`.)

Options:

```
  -h, --help          Displays help on commandline options.
  --help-all          Displays help, including generic Qt options.
  -t, --theme <mode>  Color scheme: dark, light or system (default).
  --dark              Shortcut for --theme dark.
  --light             Shortcut for --theme light.
```

Examples:

```bash
qtscreenrecorder --help
qtscreenrecorder --theme dark
qtscreenrecorder --light
```

## Fonts

Iconfont from https://github.com/tobiasroeder/lucide-icon-font/tree/main

## License

BSD 3-Clause, see [LICENSE](LICENSE).

## Author

Stepan Rutz (stepan.rutz AT stepanrutz.com). No warranty, no liability. Use at your own risk.

