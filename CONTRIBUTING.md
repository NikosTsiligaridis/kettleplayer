# Contributing to KettlePlayer

Thanks for helping! Bug reports, feature ideas and pull requests are all welcome.

## Reporting a bug
Please include:
- your distribution, desktop (KDE, GNOME…), Wayland or X11, and GPU;
- what you did, what you expected, and what happened;
- for playback problems, a log: `KP_MPV_LOG=v kettleplayer file.mkv 2> log.txt`.

## Building for development
```sh
sudo apt-get install -y build-essential cmake ninja-build pkg-config qt6-base-dev libmpv-dev
cmake -S . -B build -G Ninja -DKP_DEV_HOOKS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```
No root access? `tools/stage-devenv.sh` unpacks the Qt and libmpv development packages into
`.devenv/` instead. Afterwards run `source .devenv/env.sh` and pass
`-DCMAKE_EXE_LINKER_FLAGS="$KP_LINK_FLAGS"` to cmake.

GUI tests can run without a visible window: `QT_QPA_PLATFORM=offscreen`. That mode has no
OpenGL, so no video frames are drawn, but dialogs and logic work. To check video rendering
without a window, use `build/kp-render-probe <media> <seconds> <hwdec> <out.png>`.

## Code layout
```
src/app/       command line, commands, settings, playlist logic
src/engine/    libmpv embedding (OpenGL render API) and the player controller
src/ui/        main window, panels, dialogs, theme
src/subs/      subtitle search/download, Whisper transcription, SRT handling
src/platform/  MPRIS, single instance, screensaver inhibition
src/input/     hotkey map
tests/         Qt Test unit tests
tools/         developer tools (render probe, SVG renderer, dev-env stager)
packaging/     desktop entry, icons, Flatpak manifest
```

## Guidelines
- **C++20 and Qt 6**, in the style of the surrounding code. Every source file starts with
  `// SPDX-License-Identifier: GPL-3.0-or-later`.
- **Keep the GUI thread free:** never block it on the network or on processes. Run external
  tools such as ffmpeg and whisper-server with `QProcess`, asynchronously.
- **Add tests** for logic (parsing, timing, file naming…) in `tests/`.
- **No PotPlayer material.** Don't copy code, artwork, skins, translations or other files from
  PotPlayer. Matching its behaviour and default shortcuts is fine.
- By contributing, you agree that your contribution is licensed under GPL-3.0-or-later.

## Packaging
- Flatpak: `packaging/flatpak/` (build command at the top of the manifest).
- .deb and AppImage: `packaging/debian/build-deb.sh` and `packaging/appimage/build-appimage.sh`
  run inside a clean `ubuntu:<release>` container, exactly as the release workflow does.
- Releases: bump `VERSION` in `CMakeLists.txt`, add a `<release>` to the metainfo, push a `v<version>`
  tag. GitHub Actions builds everything and publishes the release.

## Diagnostics
These environment variables work in every build:

| Variable | Effect |
|---|---|
| `KP_MPV_LOG=v` | mpv log level (`warn` by default) |
| `KP_MPV_OPTS=hwdec=no,…` | extra mpv options |
| `KP_GL=gles` | use OpenGL ES instead of desktop OpenGL |
| `KP_DIAG=1` | render timing and other diagnostics |

Builds made with `-DKP_DEV_HOOKS=ON` also include test hooks:

| Variable | Effect |
|---|---|
| `KP_RUN_COMMANDS=cmd,@500,cmd` | run commands after start (`@ms` waits) |
| `KP_SNAPSHOT=out.png` | save the window and any open dialogs as images, then quit |
| `KP_OPENSUBTITLES_BASE` | point subtitle search at a local mock server |
| `KP_WHISPER_SERVER` | use another whisper-server binary |

Release builds leave all of the test hooks out.
