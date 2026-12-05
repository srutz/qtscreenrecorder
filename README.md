# QtScreenrecorder (Wayland)

## Screenshots

![Light theme](docs/screenrecorder1.png)

![Dark theme, region capture with live preview](docs/screenrecorder2.png)

## Description

A screen recorder for Linux Wayland desktops. **Linux + Wayland only** — X11, Windows and macOS are not supported. Implemented using Qt/C++ under the BSD 3-Clause license (see [LICENSE](LICENSE)).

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

Packages (`.deb` and Flatpak) are attached to the GitHub releases; see [RELEASING.md](RELEASING.md).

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

