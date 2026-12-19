"""Generate CC0 procedural sci-fi creature & combat WAV audio for Phase G."""

import math
import os
import struct
import wave
import numpy as np

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT_DIR = os.path.join(ROOT_DIR, "assets", "audio")
os.makedirs(OUT_DIR, exist_ok=True)
SR = 44100


def write_wav(name, samples):
    samples = np.clip(samples, -0.98, 0.98)
    pcm = (samples * 32767.0).astype(np.int16)
    path = os.path.join(OUT_DIR, name)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())
    print(f"Generated {path} ({len(samples)/SR:.2f}s)")


def make_noise(n, seed=42):
    rng = np.random.default_rng(seed)
    return rng.uniform(-1.0, 1.0, n)


def lowpass(x, alpha):
    y = np.zeros_like(x)
    acc = 0.0
    for i in range(len(x)):
        acc += alpha * (x[i] - acc)
        y[i] = acc
    return y


def main():
    # 1. predator_idle.wav (1.4s): low alien chest rumble + faint clicking
    n = int(SR * 1.4)
    t = np.linspace(0, 1.4, n, endpoint=False)
    env = np.sin(np.pi * t / 1.4) ** 1.3
    growl = np.sin(2 * np.pi * (52.0 + 8.0 * np.sin(2 * np.pi * 2.2 * t)) * t)
    sub = np.sin(2 * np.pi * 28.0 * t)
    clicks = lowpass(make_noise(n, 11), 0.12) * (np.sin(2 * np.pi * 9.0 * t) > 0.75)
    write_wav("predator_idle.wav", env * (0.35 * growl + 0.30 * sub + 0.25 * clicks))

    # 2. predator_step.wav (0.28s): heavy clawed footstep thud
    n = int(SR * 0.28)
    t = np.linspace(0, 0.28, n, endpoint=False)
    thud = np.sin(2 * np.pi * (95.0 * np.exp(-14.0 * t) + 32.0) * t) * np.exp(-13.0 * t)
    grit = lowpass(make_noise(n, 22), 0.18) * np.exp(-22.0 * t)
    write_wav("predator_step.wav", 0.65 * thud + 0.35 * grit)

    # 3. predator_roar.wav (1.1s): menacing alien detection shriek + sub-bass
    n = int(SR * 1.1)
    t = np.linspace(0, 1.1, n, endpoint=False)
    env = np.minimum(1.0, t / 0.08) * np.exp(-2.1 * np.maximum(0.0, t - 0.18))
    f0 = 140.0 + 180.0 * np.exp(-3.5 * t) + 18.0 * np.sin(2 * np.pi * 26.0 * t)
    phase = 2 * np.pi * np.cumsum(f0) / SR
    harm = 0.55 * np.sin(phase) + 0.30 * np.sin(2.03 * phase) + 0.20 * np.sin(3.11 * phase)
    rasp = lowpass(make_noise(n, 33), 0.25) * 0.35
    write_wav("predator_roar.wav", env * (harm + rasp) * 0.75)

    # 4. predator_attack.wav (0.45s): rapid claw slash whoosh + bite snap
    n = int(SR * 0.45)
    t = np.linspace(0, 0.45, n, endpoint=False)
    whoosh_env = np.exp(-((t - 0.14) / 0.07) ** 2)
    whoosh = lowpass(make_noise(n, 44), 0.28) * whoosh_env
    snap = np.sin(2 * np.pi * (240.0 * np.exp(-20.0 * t) + 55.0) * t) * np.exp(-18.0 * np.maximum(0.0, t - 0.08))
    write_wav("predator_attack.wav", 0.65 * whoosh + 0.50 * snap)

    # 5. predator_hit.wav (0.30s): plasma crackle on chitin armor
    n = int(SR * 0.30)
    t = np.linspace(0, 0.30, n, endpoint=False)
    zap = np.sin(2 * np.pi * (620.0 * np.exp(-18.0 * t) + 90.0) * t) * np.exp(-14.0 * t)
    crackle = lowpass(make_noise(n, 55), 0.45) * np.exp(-20.0 * t)
    write_wav("predator_hit.wav", 0.55 * zap + 0.45 * crackle)

    # 6. predator_death.wav (1.4s): descending bio-crystal powerdown & collapse
    n = int(SR * 1.4)
    t = np.linspace(0, 1.4, n, endpoint=False)
    env = np.minimum(1.0, t / 0.06) * np.exp(-1.9 * t)
    f0 = 210.0 * np.exp(-1.5 * t) + 38.0
    phase = 2 * np.pi * np.cumsum(f0) / SR
    body = 0.6 * np.sin(phase) + 0.3 * np.sin(1.98 * phase)
    collapse = np.sin(2 * np.pi * 45.0 * t) * np.exp(-((t - 0.85) / 0.09) ** 2)
    write_wav("predator_death.wav", 0.65 * env * body + 0.45 * collapse)

    # 7. player_hit.wav (0.32s): armor impact + brief shield warning ping
    n = int(SR * 0.32)
    t = np.linspace(0, 0.32, n, endpoint=False)
    impact = np.sin(2 * np.pi * (130.0 * np.exp(-16.0 * t) + 40.0) * t) * np.exp(-12.0 * t)
    ping = np.sin(2 * np.pi * 880.0 * t) * np.exp(-16.0 * t) * 0.22
    write_wav("player_hit.wav", 0.70 * impact + ping)


if __name__ == "__main__":
    main()
