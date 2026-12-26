#!/usr/bin/env python3
"""Generate the short, hand-tuned OGG effects used by GameAudio.

Run from the project root:

    python tools/generate_audio.py

The sounds are deliberately small and mono: a paper/wood/ceramic palette that
matches the halftone canteen visuals. No external sample library is required.
The script writes temporary WAV data and encodes OGG Vorbis with ffmpeg.
"""

from __future__ import annotations

import math
import subprocess
import wave
from pathlib import Path

import numpy as np

SR = 44100
ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "Resources" / "audio"
RNG = np.random.default_rng(20261226)


def t_axis(duration: float) -> np.ndarray:
    return np.arange(int(SR * duration), dtype=np.float64) / SR


def envelope(t: np.ndarray, attack: float = 0.004, decay: float = 0.08) -> np.ndarray:
    return np.minimum(t / max(attack, 1e-5), 1.0) * np.exp(-t / max(decay, 1e-5))


def sine(freq: float, duration: float, decay: float, amp: float = 1.0,
         attack: float = 0.004) -> np.ndarray:
    t = t_axis(duration)
    return amp * np.sin(2.0 * np.pi * freq * t) * envelope(t, attack, decay)


def triangle(freq: float, duration: float, decay: float, amp: float = 1.0,
             attack: float = 0.004) -> np.ndarray:
    t = t_axis(duration)
    wave_shape = (2.0 / np.pi) * np.arcsin(np.sin(2.0 * np.pi * freq * t))
    return amp * wave_shape * envelope(t, attack, decay)


def square(freq: float, duration: float, decay: float, amp: float = 1.0,
           attack: float = 0.004) -> np.ndarray:
    t = t_axis(duration)
    return amp * np.sign(np.sin(2.0 * np.pi * freq * t)) * envelope(t, attack, decay)


def noise(duration: float, decay: float, amp: float = 1.0,
          attack: float = 0.003, lowpass: int = 1) -> np.ndarray:
    t = t_axis(duration)
    raw = RNG.standard_normal(t.size)
    if lowpass > 1:
        raw = np.convolve(raw, np.ones(lowpass) / lowpass, mode="same")
    return amp * raw * envelope(t, attack, decay)


def mix(*parts: np.ndarray) -> np.ndarray:
    length = max(part.size for part in parts)
    out = np.zeros(length, dtype=np.float64)
    for part in parts:
        out[:part.size] += part
    return out


def place(base: np.ndarray, part: np.ndarray, at: float) -> np.ndarray:
    offset = int(SR * at)
    out = np.zeros(max(base.size, offset + part.size), dtype=np.float64)
    out[:base.size] += base
    out[offset:offset + part.size] += part
    return out


def fade_edges(x: np.ndarray, seconds: float = 0.008) -> np.ndarray:
    n = min(int(SR * seconds), x.size // 2)
    if n <= 0:
        return x
    out = x.copy()
    out[:n] *= np.linspace(0.0, 1.0, n)
    out[-n:] *= np.linspace(1.0, 0.0, n)
    return out


def write(name: str, samples: np.ndarray) -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    samples = np.clip(samples, -0.95, 0.95)
    pcm = (samples * 32767.0).astype("<i2")
    stem = Path(name).stem
    wav_path = OUT / f"{stem}.wav"
    ogg_path = OUT / f"{stem}.ogg"
    with wave.open(str(wav_path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(SR)
        wav.writeframes(pcm.tobytes())
    # Cocos2d-x 4.0 的 Windows AudioEngine 只解码 ogg/mp3；WAV 仅作为中间文件。
    # 本机 ffmpeg 的 Vorbis 编码器要求双声道，所以把单声道复制成左右声道。
    subprocess.run(
        ["ffmpeg", "-y", "-loglevel", "error", "-i", str(wav_path),
         "-ac", "2", "-c:a", "vorbis", "-strict", "-2", str(ogg_path)],
        check=True,
    )
    wav_path.unlink(missing_ok=True)


def make_ui_click() -> None:
    write("ui_click.wav", mix(
        sine(1180.0, 0.075, 0.018, 0.32),
        sine(2360.0, 0.05, 0.012, 0.12),
        noise(0.035, 0.012, 0.08, lowpass=2),
    ))


def make_pickup() -> None:
    write("pickup.wav", mix(
        triangle(430.0, 0.12, 0.045, 0.34),
        sine(860.0, 0.08, 0.03, 0.16),
        noise(0.035, 0.012, 0.10, lowpass=2),
    ))


def make_place() -> None:
    write("place.wav", mix(
        sine(190.0, 0.14, 0.055, 0.40),
        sine(95.0, 0.16, 0.07, 0.22),
        noise(0.04, 0.015, 0.12, lowpass=3),
    ))


def make_plate() -> None:
    write("plate.wav", mix(
        sine(1760.0, 0.22, 0.065, 0.28),
        sine(2640.0, 0.18, 0.045, 0.18),
        sine(3520.0, 0.14, 0.032, 0.10),
        noise(0.045, 0.015, 0.12, lowpass=2),
    ))


def make_chop() -> None:
    write("chop.wav", mix(
        noise(0.09, 0.022, 0.36, lowpass=2),
        sine(170.0, 0.11, 0.035, 0.34),
        sine(340.0, 0.06, 0.018, 0.12),
    ))


def make_chop_loop() -> None:
    out = np.zeros(int(SR * 0.66), dtype=np.float64)
    for at in (0.0, 0.18, 0.36):
        out = place(out, mix(
            noise(0.09, 0.022, 0.34, lowpass=2),
            sine(170.0, 0.11, 0.035, 0.30),
        ), at)
    write("chop_loop.wav", fade_edges(out, 0.015))


def make_chop_done() -> None:
    write("chop_done.wav", mix(
        sine(880.0, 0.30, 0.11, 0.30),
        sine(1320.0, 0.24, 0.08, 0.18),
        noise(0.03, 0.01, 0.08, lowpass=2),
    ))


def make_sizzle_start() -> None:
    write("sizzle_start.wav", fade_edges(mix(
        noise(0.34, 0.12, 0.32, lowpass=1),
        noise(0.22, 0.07, 0.20, lowpass=4),
    ), 0.02))


def make_sizzle_loop() -> None:
    t = t_axis(1.35)
    hiss = RNG.standard_normal(t.size)
    hiss = np.convolve(hiss, np.ones(3) / 3, mode="same")
    # Slow amplitude drift plus fast crackle make the loop feel like a hot pan.
    drift = 0.72 + 0.18 * np.sin(2.0 * np.pi * 0.9 * t)
    crackle = 1.0 + 0.35 * (RNG.random(t.size) > 0.94)
    out = 0.20 * hiss * drift * crackle
    write("sizzle_loop.wav", fade_edges(out, 0.04))


def make_cook_done() -> None:
    write("cook_done.wav", mix(
        sine(1046.5, 0.36, 0.13, 0.30),
        sine(1568.0, 0.28, 0.09, 0.18),
    ))


def make_burn() -> None:
    write("burn.wav", fade_edges(mix(
        noise(0.55, 0.22, 0.34, lowpass=2),
        square(118.0, 0.35, 0.16, 0.12),
        sine(62.0, 0.45, 0.20, 0.18),
    ), 0.02))


def make_serve() -> None:
    out = np.zeros(int(SR * 0.75), dtype=np.float64)
    for at, freq, amp in ((0.0, 880.0, 0.30), (0.08, 1320.0, 0.20), (0.16, 1760.0, 0.12)):
        out = place(out, sine(freq, 0.55, 0.18, amp), at)
    write("serve.wav", fade_edges(out, 0.02))


def make_mission() -> None:
    out = np.zeros(int(SR * 0.95), dtype=np.float64)
    out = place(out, mix(sine(92.0, 0.18, 0.06, 0.42), noise(0.08, 0.02, 0.18, lowpass=3)), 0.0)
    for at, freq, amp in ((0.12, 660.0, 0.26), (0.22, 990.0, 0.20), (0.32, 1320.0, 0.14)):
        out = place(out, sine(freq, 0.55, 0.18, amp), at)
    write("mission.wav", fade_edges(out, 0.02))


def make_trash() -> None:
    write("trash.wav", fade_edges(mix(
        noise(0.28, 0.08, 0.30, lowpass=2),
        sine(120.0, 0.20, 0.07, 0.22),
    ), 0.02))


def make_error() -> None:
    write("error.wav", mix(
        square(180.0, 0.16, 0.06, 0.22),
        square(150.0, 0.18, 0.07, 0.16),
        noise(0.04, 0.012, 0.08, lowpass=2),
    ))


def make_pause() -> None:
    write("pause.wav", fade_edges(mix(
        sine(520.0, 0.18, 0.06, 0.24),
        sine(390.0, 0.20, 0.07, 0.18),
    ), 0.02))


def make_resume() -> None:
    write("resume.wav", fade_edges(mix(
        sine(390.0, 0.18, 0.06, 0.24),
        sine(520.0, 0.20, 0.07, 0.18),
    ), 0.02))


def make_start() -> None:
    out = np.zeros(int(SR * 0.62), dtype=np.float64)
    for at, freq, amp in ((0.0, 523.25, 0.26), (0.08, 659.25, 0.20), (0.16, 783.99, 0.14)):
        out = place(out, sine(freq, 0.48, 0.16, amp), at)
    write("start.wav", fade_edges(out, 0.02))


def make_finish() -> None:
    out = np.zeros(int(SR * 1.05), dtype=np.float64)
    for at, freq, amp in ((0.0, 523.25, 0.28), (0.11, 659.25, 0.23),
                          (0.22, 783.99, 0.18), (0.34, 1046.5, 0.14)):
        out = place(out, sine(freq, 0.65, 0.22, amp), at)
    write("finish.wav", fade_edges(out, 0.02))


def make_timeout() -> None:
    write("timeout.wav", fade_edges(mix(
        sine(330.0, 0.22, 0.09, 0.28),
        sine(220.0, 0.26, 0.10, 0.20),
        noise(0.03, 0.01, 0.08, lowpass=2),
    ), 0.02))


def marimba(freq: float, amp: float) -> np.ndarray:
    return mix(
        sine(freq, 0.55, 0.16, amp, attack=0.003),
        sine(freq * 2.0, 0.30, 0.07, amp * 0.35, attack=0.002),
        noise(0.025, 0.008, amp * 0.18, lowpass=2),
    )


def pad_note(freq: float, amp: float = 0.035) -> np.ndarray:
    return sine(freq, 2.7, 2.8, amp, attack=0.35)


def bass_note(freq: float, amp: float = 0.10) -> np.ndarray:
    return sine(freq, 0.9, 0.5, amp, attack=0.01)


def shaker(amp: float = 0.025) -> np.ndarray:
    return noise(0.06, 0.02, amp, lowpass=1)


def woodblock(amp: float = 0.05) -> np.ndarray:
    return mix(
        sine(880.0, 0.06, 0.018, amp),
        noise(0.02, 0.008, amp * 0.5, lowpass=2),
    )


def make_bgm() -> None:
    """A warm 8-bar canteen loop: marimba melody, soft pad, light shaker."""
    beat = 0.6  # 100 BPM
    bar = beat * 4.0
    bars = 8
    out = np.zeros(int(SR * bar * bars), dtype=np.float64)

    chords = [
        ((261.63, 329.63, 392.00), 130.81),  # C
        ((220.00, 261.63, 329.63), 110.00),  # Am
        ((174.61, 220.00, 261.63), 87.31),   # F
        ((196.00, 246.94, 293.66), 98.00),   # G
    ]
    melodies = [
        [(0, 659.25, 0.15), (1, 783.99, 0.13), (2, 659.25, 0.13), (3, 587.33, 0.11)],
        [(0, 523.25, 0.14), (1, 659.25, 0.13), (2, 440.00, 0.12), (3, 523.25, 0.11)],
        [(0, 698.46, 0.14), (1, 880.00, 0.13), (2, 698.46, 0.12), (3, 659.25, 0.11)],
        [(0, 587.33, 0.14), (1, 783.99, 0.13), (2, 493.88, 0.12), (3, 587.33, 0.11)],
        [(0, 783.99, 0.14), (1, 659.25, 0.12), (2, 783.99, 0.13), (3, 1046.50, 0.10)],
        [(0, 659.25, 0.13), (1, 523.25, 0.12), (2, 659.25, 0.13), (3, 440.00, 0.11)],
        [(0, 880.00, 0.14), (1, 698.46, 0.12), (2, 880.00, 0.13), (3, 659.25, 0.11)],
        [(0, 783.99, 0.14), (1, 587.33, 0.12), (2, 783.99, 0.13), (3, 987.77, 0.10)],
    ]

    for i in range(bars):
        start = i * bar
        notes, root = chords[i % len(chords)]
        for freq in notes:
            out = place(out, pad_note(freq), start)
        out = place(out, bass_note(root), start)
        out = place(out, bass_note(root), start + 2.0 * beat)
        out = place(out, woodblock(), start)
        out = place(out, woodblock(0.04), start + 2.0 * beat)
        for b in (0.5, 1.5, 2.5, 3.5):
            out = place(out, shaker(), start + b * beat)
        for b, freq, amp in melodies[i]:
            out = place(out, marimba(freq, amp), start + b * beat)

    peak = float(np.max(np.abs(out)))
    if peak > 0:
        out = out / peak * 0.78
    write("bgm_canteen.wav", fade_edges(out, 0.05))


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for old in list(OUT.glob("*.wav")) + list(OUT.glob("*.ogg")):
        old.unlink()
    make_ui_click()
    make_pickup()
    make_place()
    make_plate()
    make_chop()
    make_chop_loop()
    make_chop_done()
    make_sizzle_start()
    make_sizzle_loop()
    make_cook_done()
    make_burn()
    make_serve()
    make_mission()
    make_trash()
    make_error()
    make_pause()
    make_resume()
    make_start()
    make_finish()
    make_timeout()
    make_bgm()
    print(f"Wrote {len(list(OUT.glob('*.ogg')))} audio files to {OUT}")


if __name__ == "__main__":
    main()
