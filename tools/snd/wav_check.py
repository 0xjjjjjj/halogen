#!/usr/bin/env python3
"""Numeric checks of a halogen audio capture: loudness over time, noise-likeness, clicks.

Usage: wav_check.py capture.wav [--png out.png] [--from S] [--to S]
"""
import argparse
import sys
import wave

import numpy as np


def load(path):
    with wave.open(path, "rb") as w:
        rate, ch, n = w.getframerate(), w.getnchannels(), w.getnframes()
        data = np.frombuffer(w.readframes(n), dtype="<i2").astype(np.float32)
    return rate, data.reshape(-1, ch)


def flatness(x):
    """Spectral flatness of a mono block: ~1 for white noise, near 0 for tonal sound."""
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x)))) + 1e-9
    return float(np.exp(np.mean(np.log(spec))) / np.mean(spec))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("wav")
    ap.add_argument("--png")
    ap.add_argument("--from", dest="t0", type=float, default=0.0)
    ap.add_argument("--to", dest="t1", type=float, default=None)
    a = ap.parse_args()
    rate, d = load(a.wav)
    i0 = int(a.t0 * rate)
    i1 = len(d) if a.t1 is None else min(len(d), int(a.t1 * rate))
    d = d[i0:i1]
    mono = d.mean(axis=1)
    secs = len(d) / rate
    print(f"{a.wav}: {rate} Hz, {d.shape[1]} ch, {secs:.1f} s")
    if len(d) == 0:
        return 1
    rms_l, rms_r = np.sqrt(np.mean(d[:, 0] ** 2)), np.sqrt(np.mean(d[:, -1] ** 2))
    print(f"RMS L {rms_l:.0f} R {rms_r:.0f}  peak {np.abs(d).max():.0f}  L/R corr "
          f"{np.corrcoef(d[:, 0], d[:, -1])[0, 1] if rms_l > 0 and rms_r > 0 else 0:.2f}")
    per = []
    for s in range(int(secs)):
        blk = mono[s * rate:(s + 1) * rate]
        r = float(np.sqrt(np.mean(blk ** 2)))
        f = flatness(blk[:32768]) if r > 1 else 0.0
        per.append((s, r, f))
    loud = [p for p in per if p[1] > 50]
    print(f"seconds with RMS>50: {len(loud)}/{len(per)}")
    if loud:
        fl = np.median([p[2] for p in loud])
        print(f"median spectral flatness of loud seconds: {fl:.3f} (white noise ~0.56 Hann, tonal << 0.3)")
    line = " ".join(f"{int(r)}" for _, r, _ in per[:240])
    print("RMS per second:", line)
    # Clicks: sample-to-sample jumps far above the local level.
    dif = np.abs(np.diff(mono))
    if len(dif) > 1000:
        win = 480
        n = len(dif) // win
        loc = dif[: n * win].reshape(n, win)
        med = np.median(loc, axis=1) + 1.0
        mx = loc.max(axis=1)
        clicks = int(np.sum((mx > 20 * med) & (mx > 2000)))
        print(f"click-like 10 ms windows (jump > 20x local median and > 2000): {clicks}/{n}")
    if a.png:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        fig, ax = plt.subplots(2, 1, figsize=(12, 6), gridspec_kw={"height_ratios": [1, 3]})
        t = np.arange(len(mono)) / rate + a.t0
        step = max(1, len(mono) // 20000)
        ax[0].plot(t[::step], mono[::step], lw=0.4)
        ax[0].set_xlim(t[0], t[-1])
        ax[0].set_ylabel("amplitude")
        ax[1].specgram(mono, NFFT=2048, Fs=rate, noverlap=1024, cmap="magma", xextent=(t[0], t[-1]))
        ax[1].set_ylim(0, 12000)
        ax[1].set_ylabel("Hz")
        ax[1].set_xlabel("s")
        fig.suptitle(a.wav)
        fig.tight_layout()
        fig.savefig(a.png, dpi=80)
        print("png:", a.png)
    return 0


if __name__ == "__main__":
    sys.exit(main())
