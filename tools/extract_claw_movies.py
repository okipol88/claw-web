"""Convert the ten Smacker streams of a local Claw CD archive for Replay Movies."""
import argparse
import mmap
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile

NAMES = ("COMBINED", "INTRO", "ESCAPE", "OUT_OF_THE_WOODS", "THE_TAVERN",
         "THE_CHASE", "REUNION", "TIGER_ISLAND", "WE_MEET_AGAIN", "THE_CEREMONY")


def streams(data):
    """Skip padding and use the frame table to avoid signatures inside frames."""
    start = 0
    signature = re.compile(b"SMK[24]")
    while match := signature.search(data, start):
        pos = match.start()
        start = pos + 4
        table = pos + 104
        if table > len(data):
            break
        w, h, count, rate, flags = struct.unpack_from("<IIIiI", data, start)
        if not (0 < w <= 4096 and 0 < h <= 4096 and 0 < count <= 200000):
            continue
        count += flags & 1  # optional loop frame
        trees, = struct.unpack_from("<I", data, pos + 52)
        end = table + 5 * count + trees
        if end > len(data):
            continue
        sizes = struct.iter_unpack("<I", data[table:table + 4 * count])
        end += sum(size & ~3 for size, in sizes)
        if end <= len(data):
            yield pos, end, w, h
            start = end


def convert(data, bounds, dest):
    start, end, _, _ = bounds
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        source = Path(tmp) / "clip.smk"
        output = Path(tmp) / "clip.mp4"
        with source.open("wb") as file:
            file.write(memoryview(data)[start:end])
        subprocess.run([
            "ffmpeg", "-nostdin", "-v", "error", "-xerror", "-f", "smk",
            "-i", str(source), "-map", "0:v:0", "-map", "0:a:0?",
            "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2", "-pix_fmt", "yuv420p",
            "-c:v", "libx264", "-crf", "19", "-c:a", "aac", "-b:a", "160k",
            "-movflags", "+faststart", str(output)
        ], check=True)
        output.replace(dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("folder", type=Path, nargs="?", default=Path("videos"))
    parser.add_argument("--list", action="store_true", help="inspect without writing")
    parser.add_argument("--intro-only", action="store_true")
    args = parser.parse_args()
    with args.archive.open("rb") as file, mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ) as data:
        clips = list(streams(data))
        for i, (start, end, w, h) in enumerate(clips):
            print(f"{i:02}  offset {start}  {end-start} bytes  {w}x{h}")
        if len(clips) != len(NAMES):
            parser.error(f"Found {len(clips)} streams, expected 10. Cannot safely assign names.")
        if args.list:
            return
        if not shutil.which("ffmpeg"):
            parser.error("Install FFmpeg with libx264 and AAC support.")
        args.folder.mkdir(parents=True, exist_ok=True)
        jobs = [(clip, args.folder / (name + ".mp4")) for name, clip in zip(NAMES, clips)
                if not args.intro_only or name == "INTRO"]
        for _, path in jobs:
            if path.exists():
                parser.error(f"{path} exists. Choose a new output directory.")
        for clip, path in jobs:
            print(f"Converting {path}", flush=True)
            convert(data, clip, path)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error))
