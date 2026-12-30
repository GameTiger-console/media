"""Records a few seconds of videos as GIF files, for the README of GameTiger.

Usage: record.py --videos folder [name ...]    (default: all of them)

The videos are not part of the repository: --videos is the folder with the files that
tools/video.py made. tools/video_frames.cpp unpacks them with the decoder of this program.
Needs a C++ compiler and Pillow.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

ROOT_DIR = Path(__file__).resolve().parent.parent
SIZE = (320, 240)
FPS = 25 # GIF files count in 1/100 seconds

# name: (file, first and last second, pictures per second). Busy pictures make large files.
VIDEOS = {
    "bad-apple": ("bad_apple.gtv", 52, 60, 25),
    "big-buck-bunny": ("big_buck_bunny.gtv", 108, 114, 12.5),
}


def readFrames(path):
    data = path.read_bytes()
    size = SIZE[0] * SIZE[1] * 3
    return [Image.frombytes("RGB", SIZE, data[i:i + size]) for i in range(0, len(data) - size + 1, size)]

def saveGif(frames, path, fps=FPS):
    # The same colors for all pictures, so that only changed pixels need space
    samples = frames[::max(len(frames) // 24, 1)]
    sheet = Image.new("RGB", (SIZE[0], SIZE[1] * len(samples)))
    for i, frame in enumerate(samples):
        sheet.paste(frame, (0, i * SIZE[1]))
    palette = sheet.quantize(255, method=Image.Quantize.MEDIANCUT, kmeans=1)
    frames = [frame.quantize(palette=palette, dither=Image.Dither.NONE) for frame in frames]
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=round(1000 / fps), loop=0, optimize=False)
    print(f"{path}: {len(frames) / fps:.0f} seconds, {path.stat().st_size / 1e6:.1f} MB")

def recordVideo(path, start, end, fps, output):
    with tempfile.TemporaryDirectory() as folder:
        raw, program = Path(folder) / "frames.raw", Path(folder) / "video_frames"
        source = ROOT_DIR / "src"
        run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-I", source, "-I", ROOT_DIR / "sdk" / "src",
             ROOT_DIR / "tools" / "video_frames.cpp", source / "engine" / "video.cpp", "-o", program])
        run([program, path, raw, start, end, fps])
        saveGif(readFrames(raw), output, fps)

def run(command, **options):
    result = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **options)
    if result.returncode != 0:
        sys.exit(result.stdout)

def main():
    parser = argparse.ArgumentParser(description="Record videos as GIF files")
    parser.add_argument("names", nargs="*", help=", ".join(VIDEOS) + " (default: all)")
    parser.add_argument("--videos", type=Path, required=True, help="folder with " + " and ".join(video[0] for video in VIDEOS.values()))
    parser.add_argument("--output", type=Path, default=ROOT_DIR / "docs" / "images")
    args = parser.parse_args()
    names = args.names or list(VIDEOS)
    for name in names:
        if name not in VIDEOS:
            parser.error("unknown name: " + name)
        if not (args.videos / VIDEOS[name][0]).is_file():
            parser.error(f"--videos has to be the folder with {VIDEOS[name][0]}")
    args.output.mkdir(parents=True, exist_ok=True)

    def record(name):
        file, *options = VIDEOS[name]
        recordVideo(args.videos / file, *options, args.output / (name + ".gif"))

    with ThreadPoolExecutor(4) as pool:
        list(pool.map(record, names))


if __name__ == "__main__":
    main()
