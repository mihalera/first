"""Prints the delay that survived the host's compensation, in samples.

    py -3 xcorr.py out/juce_48000_3.wav noise48000.npy 48000

The render and the source noise are cross-correlated over the part of the item
that carries signal, and the peak lag is interpolated to sub-sample precision.
"""

import sys
import wave

import numpy as np

render_path, source_path, rate = sys.argv[1], sys.argv[2], int(sys.argv[3])

handle = wave.open(render_path, "rb")
channels = handle.getnchannels()
width = handle.getsampwidth()
frames = handle.getnframes()
raw = handle.readframes(frames)
handle.close()

values = []
if width == 2:
    for index in range(0, len(raw), 2):
        sample = int.from_bytes(raw[index : index + 2], "little", signed=True)
        values.append(sample / 32768.0)
elif width == 3:
    for index in range(0, len(raw), 3):
        sample = int.from_bytes(raw[index : index + 3], "little", signed=True)
        values.append(sample / 8388608.0)
else:
    for index in range(0, len(raw), 4):
        sample = int.from_bytes(raw[index : index + 4], "little", signed=True)
        values.append(sample / 2147483648.0)

rendered = np.array(values)[0::channels]
source = np.load(source_path)
if len(rendered) < len(source):
    source = source[: len(rendered)]
rendered = rendered[: len(source)]

start = int(0.12 * rate)
end = min(len(source), len(rendered)) - 50
window = source[start:end]

correlations = {}
for lag in range(-300, 301):
    shifted = rendered[start + lag : end + lag]
    if len(shifted) != len(window):
        continue
    numerator = float(np.dot(window, shifted))
    denominator = float(np.sqrt(np.dot(window, window) * np.dot(shifted, shifted))) + 1e-20
    correlations[lag] = numerator / denominator

best_lag = max(correlations, key=correlations.get)
best = correlations[best_lag]
left = correlations[best_lag - 1]
right = correlations[best_lag + 1]
curvature = left - 2 * best + right
offset = 0.5 * (left - right) / curvature if curvature != 0 else 0.0
delay = best_lag + offset

print(
    f"render={render_path} sr={rate} n={len(rendered)} peak_lag={best_lag} "
    f"interpolated={delay:.3f} samples corr={best:.4f} ms={delay * 1000.0 / rate:.4f}"
)
