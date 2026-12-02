# KettlePlayer

PotPlayer is the best video player on Windows. It isn't on Linux and never will be. So I built
one for Linux.

KettlePlayer is heavily inspired by PotPlayer. It has the same shortcuts, the same right-click
menu that does everything, and the same playlist, A-B repeat and subtitle tools. Under the hood
it's libmpv and Qt 6.

![KettlePlayer playing Idiocracy](docs/screenshot.png)
<sub>A scene from *Idiocracy*, an award-winning social documentary.</sub>

## Status
Version 0.1. It plays anything mpv plays, which is most things.

## What it does
- **Playback:** hardware decoding (VA-API, NVDEC, Vulkan), frame stepping, speed control, A-B
  repeat, chapters, resume where you left off.
- **Opening files:** open one episode and the rest of the folder gets queued. Drag and drop,
  URLs, M3U8 and a PotPlayer-style command line also work. Launch it ten times and you still get
  one window.
- **Subtitles:** anything libass renders, plus sync and styling. It downloads subtitles from
  OpenSubtitles.com. If nobody has written them, Whisper transcribes the audio on your own GPU.
- **Video:** zoom, stretch, pan, rotate, flip, deinterlace, colour controls, screenshots, and a
  preview when you hover over the seek bar.
- **Desktop:** Wayland and X11, media keys and MPRIS. The screen stays awake during a film. It
  can also shut the PC down when the playlist ends, for whoever falls asleep during episode two.
- **Settings:** Preferences (F5), remappable keys and mouse buttons, Control Panel (F7) and presets.

## Install
Download from the [Releases page](https://github.com/NikosTsiligaridis/kettleplayer/releases):
- **Flatpak**, for any distro: `flatpak install --user KettlePlayer-<version>-x86_64.flatpak`.
  Whisper comes built in.
- **AppImage**, for Ubuntu 24.04, Debian 13, Fedora 40 or newer: `chmod +x` it and run it. Nothing
  to install, nothing left behind.
- **.deb**, for Ubuntu 24.04 and 26.04: `sudo apt install ./kettleplayer_<version>_ubuntu24.04_amd64.deb`.

Or build it yourself.

## Build
Ubuntu / Debian:
```sh
sudo apt-get install -y build-essential cmake ninja-build pkg-config qt6-base-dev libmpv-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/kettleplayer video.mkv
```

To install it for your user, with an app-menu entry, "Open With" and an icon:
```sh
cmake --install build --prefix ~/.local
```

You need CMake ≥ 3.21, a C++20 compiler, Qt 6 (Core, Gui, Widgets, OpenGL, DBus, Network) and
libmpv. It's developed on Qt 6.11 with libmpv 0.41, and the release builds also cover Ubuntu
24.04 (Qt 6.4, libmpv 0.37). Anything older might work, or not.

### Optional
- **Whisper subtitles:** `sudo apt-get install whisper.cpp-tools libggml0-backend-vulkan ffmpeg`.
  The first time, it asks before downloading a speech model (490 MB by default) from
  [Hugging Face](https://huggingface.co/ggerganov/whisper.cpp). Each model is checked against a
  pinned checksum, because it's the internet.
- **Subtitle downloads:** get a free API key at
  [opensubtitles.com/api](https://www.opensubtitles.com/api) and enter it in
  Preferences → Subtitles.

## Keys
These are PotPlayer's defaults, and all of them can be changed in Preferences.

| Key | Action | Key | Action |
|---|---|---|---|
| `Space` | play / pause | `Enter` | fullscreen |
| `←` `→` | seek (`Ctrl`/`Shift` for bigger steps) | `↑` `↓` | volume |
| `D` `F` | previous / next frame | `M` | mute |
| `X` `C` `Z` | slower / faster / normal speed | `Alt+V` `Alt+A` `Alt+L` | cycle video / audio / subtitle track |
| `PgUp` `PgDn` | previous / next file | `F5` `F6` `F7` | preferences / playlist / control panel |

The full map is in [`resources/hotkeys.default.toml`](resources/hotkeys.default.toml).

## Privacy
There's no telemetry. It only goes online when you ask it to:
- open a URL;
- search for subtitles, which sends your key and the file's hash and name to OpenSubtitles;
- download a Whisper model.

Whisper itself runs on your machine.

## Contributing
Issues and pull requests are welcome. See [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Not PotPlayer
This is an independent project, written from scratch. It contains no PotPlayer code, artwork or
files, and it isn't affiliated with or endorsed by Kakao Corp. Also, it's a kettle, not a pot.
Different kitchenware entirely.

## License
[GPL-3.0-or-later](LICENSE). Built on [mpv](https://mpv.io/), FFmpeg, libass and
[Qt](https://www.qt.io/). Whisper support uses [whisper.cpp](https://github.com/ggml-org/whisper.cpp).
