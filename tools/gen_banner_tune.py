#!/usr/bin/env python3
"""Generate the short loopable 3DS home-menu banner tune (original, synthesized)."""
import math, os, struct, wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets", "banner", "banner_tune.wav")
SR = 22050
DUR = 3.6
n = int(SR * DUR)
notes = [  # (start, dur, freq)
    (0.00, 0.34, 261.63), (0.30, 0.34, 329.63), (0.60, 0.34, 392.00), (0.90, 0.60, 523.25),
    (1.50, 0.34, 440.00), (1.80, 0.34, 392.00), (2.10, 0.34, 329.63), (2.40, 1.05, 392.00),
]
samples = [0.0] * n
for start, dur, f in notes:
    i0 = int(start * SR)
    m = int(dur * SR)
    for i in range(m):
        idx = i0 + i
        if idx >= n:
            break
        t = i / SR
        env = min(1.0, t / 0.012) * math.exp(-t * 4.2) * min(1.0, (dur - t) / 0.05)
        v = 0.55 * math.sin(2 * math.pi * f * t)
        v += 0.18 * math.sin(2 * math.pi * f * 2 * t)
        v += 0.10 * math.sin(2 * math.pi * f * 0.5 * t)
        v += 0.07 * (1 if math.sin(2 * math.pi * f * t) > 0 else -1)
        samples[idx] += v * env * 0.34
# gentle square-wave pad for the last chord
for start, dur, f in [(2.40, 1.15, 523.25), (2.40, 1.15, 261.63), (2.40, 1.15, 196.00)]:
    i0 = int(start * SR)
    m = int(dur * SR)
    for i in range(m):
        idx = i0 + i
        if idx >= n:
            break
        t = i / SR
        env = min(1.0, t / 0.04) * min(1.0, (dur - t) / 0.25)
        samples[idx] += 0.11 * math.sin(2 * math.pi * f * t) * env
# fade edges to avoid clicks
fade = int(0.02 * SR)
for i in range(fade):
    samples[i] *= i / fade
    samples[n - 1 - i] *= i / fade
with wave.open(OUT, "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(SR)
    w.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, int(s * 32767)))) for s in samples))
print("generated", OUT)
