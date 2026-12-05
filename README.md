# QtScreenshot

## Demo

![Qtscreenshot](docs/demo.gif)

## Description

A screenrecorder tool for Linux Wayland Desktops. Implemented using Qt/C++ under the BSD license.

## Build

```bash
cmake -S . -B build
cmake --build build
```

For a debug build, use:
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

### For Mac

cmake -B build -S . -DCMAKE_PREFIX_PATH=/Users/sr/Qt/6.9.1/macos





## Usage

```bash
./build/QtScreenshot
```

## Fonts

Iconfont from https://github.com/tobiasroeder/lucide-icon-font/tree/main

## Author

Stepan Rutz. No warranty, no liability. Use at your own risk.

