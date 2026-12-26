#!/usr/bin/env python3
"""Optional PC audio loopback test: plays test tones / sweep and records Cardputer headphone out."""
import argparse
import math
import sys

try:
    import numpy as np
    import sounddevice as sd
except ImportError:
    print("Install optional loopback deps: pip install numpy sounddevice", file=sys.stderr)
    sys.exit(2)


def analyze_tone(rec, fs, freq):
    n = len(rec)
    t = np.arange(n) / fs
    win = np.hanning(n)
    sig = rec * win
    spec = np.abs(np.fft.rfft(sig))
    freqs = np.fft.rfftfreq(n, 1.0 / fs)
    bin_idx = int(np.argmin(np.abs(freqs - freq)))
    fund = float(spec[bin_idx])
    tot = float(np.sqrt(np.sum(spec ** 2)))
    rms_dbfs = 20.0 * math.log10(max(1e-9, float(np.sqrt(np.mean(rec ** 2)))))
    thd_pct = 100.0 * math.sqrt(max(0.0, tot * tot - fund * fund)) / max(1e-9, fund)
    return rms_dbfs, thd_pct


def main():
    ap = argparse.ArgumentParser(description="Optional headphone-to-line-in loopback analyzer")
    ap.add_argument("--fs", type=int, default=48000)
    ap.add_argument("--dur", type=float, default=1.5)
    ap.add_argument("--freqs", default="62,250,1000,4000,8000", help="Comma-separated test frequencies")
    args = ap.parse_args()

    for fstr in args.freqs.split(","):
        freq = float(fstr.strip())
        n = int(args.fs * args.dur)
        t = np.arange(n) / args.fs
        tone = (0.5 * np.sin(2.0 * np.pi * freq * t)).astype(np.float32)
        rec = sd.playrec(tone, samplerate=args.fs, channels=1, blocking=True)[:, 0]
        rms_db, thd = analyze_tone(rec[n // 4:], args.fs, freq)
        print(f"freq={freq:6.0f} Hz | level={rms_db:6.2f} dBFS | THD+N={thd:5.2f}%")


if __name__ == "__main__":
    main()
