#!/usr/bin/env python3
"""Generate SD-card test audio files (MP3, FLAC, WAV, AAC, Opus, short, loud, damaged, UTF-8) via ffmpeg."""
import argparse
import os
import subprocess
import sys


def run_ffmpeg(args):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error"] + args, check=True)


def main():
    ap = argparse.ArgumentParser(description="Generate SONORA SD card test audio suite")
    ap.add_argument("--out", default="test_sd_music", help="Output folder (copy to SD /test_music)")
    args = ap.parse_args()
    out = args.out
    os.makedirs(out, exist_ok=True)

    tracks = [
        ("01_test.mp3",  ["-f", "lavfi", "-i", "sine=frequency=440:duration=15", "-ac", "2", "-ar", "44100", "-b:a", "192k"]),
        ("02_test.flac", ["-f", "lavfi", "-i", "sine=frequency=523:duration=15", "-ac", "2", "-ar", "44100"]),
        ("03_test.wav",  ["-f", "lavfi", "-i", "sine=frequency=659:duration=10", "-ac", "2", "-ar", "44100"]),
        ("04_test.aac",  ["-f", "lavfi", "-i", "sine=frequency=784:duration=15", "-ac", "2", "-ar", "44100", "-b:a", "128k"]),
        ("05_test.opus", ["-f", "lavfi", "-i", "sine=frequency=440:duration=15", "-ac", "2", "-ar", "48000", "-c:a", "libopus", "-b:a", "128k"]),
        ("06_short.opus",["-f", "lavfi", "-i", "sine=frequency=880:duration=0.3", "-ac", "2", "-ar", "48000", "-c:a", "libopus", "-b:a", "96k"]),
        ("07_loud.mp3",  ["-f", "lavfi", "-i", "sine=frequency=110:duration=10", "-af", "volume=-0.5dB", "-ac", "2", "-ar", "44100", "-b:a", "192k"]),
        ("08_This_Is_A_Very_Long_Song_Title_For_Scroll_And_UTF8_Check_日本語_テスト_Москва_Café.mp3",
                         ["-f", "lavfi", "-i", "sine=frequency=330:duration=8", "-ac", "2", "-ar", "44100", "-b:a", "128k"]),
    ]

    for name, ffargs in tracks:
        dst = os.path.join(out, name)
        run_ffmpeg(ffargs + [dst])
        print("Created", dst)

    damaged = os.path.join(out, "99_damaged.mp3")
    with open(damaged, "wb") as f:
        f.write(bytes((i * 73) % 251 for i in range(4096)))
    print("Created", damaged)


if __name__ == "__main__":
    main()
