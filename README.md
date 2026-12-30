# Media for GameTiger

Plays videos from the microSD card of the [GameTiger](https://github.com/codetiger/GameTiger) console, with sound, at 30 pictures per second. Photos and audio may follow, hence the name. It is a program for the slot of the console: `media.tiger` goes into the folder `apps` of the card, and the home screen shows it with its own name and icon. It needs firmware newer than v0.8.0.

## Videos

The console plays its own format, `.gtv`, which it reads from the card while it plays. `tools/video.py` converts a video, and needs ffmpeg and NumPy:

```sh
python3 tools/video.py input.mp4            # writes input.gtv
```

Copy the result into the folder `videos` of the card. In a video, A pauses, left and right jump, and B or Select go back to the list. The format is described in `src/engine/video.h`, which `tools/video.py` has to match. `tools/video_frames.cpp` unpacks a video with the decoder of the player, for pictures of it on a computer.

## Building

```sh
git submodule update --init sdk
export PICO_SDK_PATH=/path/to/pico-sdk      # 2.3.1
./build.sh                                  # writes build/media.tiger
sdk/tools/memory.sh build/gametiger_media.elf 200
tests/run.sh                                # on the computer, with sanitizers
```

`build.sh` needs the Arm toolchain, CMake, and Python with Pillow and NumPy for the icons. A tag such as `v1.0.0` makes the workflow publish `media.tiger` as a release.

## Parts

| Path | Contents |
|---|---|
| `src/engine/video.cpp` | The decoder |
| `src/screens/videoscreen.cpp` | The screen that plays a video while it reads the file |
| `src/screens/videofiles.cpp` | Which files are videos |
| `src/registry.cpp` | The program starts with the list of videos from the SD card |
| `app.json`, `assets` | The name and icons for the home screen. `sdk/tools/icons.py` writes `assets/generated/listSprite.h` from `assets/icon.png`. |
| `sdk` | The engine of GameTiger, a submodule from [GameTiger-console/sdk](https://github.com/GameTiger-console/sdk) |

A picture only stores what changed, so nothing may draw over a playing video without restoring its pixels.

## How it works

Videos are too large for the flash, so `src/screens/videoscreen.cpp` reads them from the card while they play. `src/engine/video.h` describes the format:

- Each packet has a picture and its part of the sound, as plain samples.
- A picture has blocks of 4x4 pixels, which are the same as before, or have one, two or four colors. The program draws them straight into the frame buffer, in about 3 ms.
- Every two seconds there is a key picture, which does not need the ones before it. Left and Right go to one of those.
- The sound sets the pace. Input with 30 pictures per second runs 0.5 % slower, so that each picture takes exactly two frames of the display. With 24 or 25, some take two frames and others three.

The converter keeps to `--rate`, 800 KB per second by default. It also follows how full the buffer of the console is, so that a picture never comes too late. If a slow card cannot keep up, convert with a lower rate. While paused, the buffer holds the pixels under the bar, as there is no other memory for them. `tools/video.py` has to match the format, as well as `SAMPLE_RATE` and `FRAME_TIME_US` of the SDK.

## License

MIT, see [LICENSE](LICENSE). The engine in `sdk` lists its components in `sdk/THIRD_PARTY.md`.
