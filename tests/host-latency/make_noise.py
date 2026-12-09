"""Writes the noise item the host test renders: 0.6 s, 0.1 s of silence first."""

import wave

import numpy as np

rng = np.random.default_rng(1234)

for rate in (44100, 48000):
    count = int(rate * 0.6)
    signal = rng.uniform(-0.5, 0.5, count)
    signal[: int(rate * 0.1)] = 0.0
    frames = (signal * 32767).astype("<i2").tobytes()
    with wave.open(f"noise{rate}.wav", "wb") as handle:
        handle.setnchannels(1)
        handle.setsampwidth(2)
        handle.setframerate(rate)
        handle.writeframes(frames)
    np.save(f"noise{rate}.npy", signal)

print("ok")
