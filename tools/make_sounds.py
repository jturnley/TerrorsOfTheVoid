"""Makes the creatures' sounds from the game's own: each one played backwards in a huge, bass-heavy space.

    python tools/make_sounds.py <folder with the extracted sounds>

The folder holds sound/fx/npc/{draugr,wisp,witchlight} and sound/fx/fx/melee/draugr from "Skyrim - Sounds.bsa". Needs numpy. The same input
always gives the same output, in data/Sound/FX/TerrorsOfTheVoid.
"""
from pathlib import Path
import sys
import wave
import zlib

import numpy as np

OUT = Path(__file__).resolve().parent.parent / "data" / "Sound" / "FX" / "TerrorsOfTheVoid"

# Folder in the game -> creature
SOURCES = {
    "sound/fx/npc/draugr": "Husk",
    "sound/fx/fx/melee/draugr": "Husk/Melee",
    "sound/fx/npc/wisp": "Maiden",
    "sound/fx/npc/witchlight": "Mote",
}

# (part of the path, seconds until the bass has died away, loudness of the reverb relative to the sound, longest run-up in seconds). The first
# match counts. A sound played backwards is loudest late; the run-up is cut where it has to land with a movement.
PROFILES = (
    ("foot", 1.2, 0.7, 0.08),   # Steps come fast: a long tail would turn into a drone
    ("melee", 1.8, 0.9, 0.1),
    ("attack", 2.6, 1.0, 0.45),
    ("injured", 2.6, 1.0, 0.3),
    ("_lp", 4.0, 1.0, None),
    ("", 4.0, 1.1, None),
)

# (upper edge in Hz, share of the decay time, level). The bass rings longest and loudest.
BANDS = ((30, 0.0, 0.0), (120, 1.0, 2.2), (300, 0.8, 1.5), (900, 0.45, 0.7), (3000, 0.25, 0.35), (1e9, 0.12, 0.15))
PRE_DELAY = 0.02
PEAK = 0.89           # -1 dB
LOOP_CROSSFADE = 0.15
MAX_DRIVE = 1.7       # How far above the peak a loud sound may be pushed into the soft limiter
THIN = 0.2            # A loop with less of its energy below 300 Hz than this gets low octaves of itself


def read(path):
    with wave.open(str(path)) as file:
        if file.getsampwidth() != 2:
            raise ValueError(f"{path}: only 16-bit sounds are supported")
        samples = np.frombuffer(file.readframes(file.getnframes()), "<i2").reshape(-1, file.getnchannels())
        return samples.astype(np.float64) / 32768, file.getframerate()


def write(path, samples, rate):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as file:
        file.setnchannels(samples.shape[1])
        file.setsampwidth(2)
        file.setframerate(rate)
        file.writeframes(np.round(np.clip(samples, -1, 1) * 32767).astype("<i2").tobytes())


def loudness(samples, rate):
    """RMS of the parts that are not silence."""
    size = max(1, int(rate * 0.05))
    power = (samples ** 2).mean(axis=1)
    blocks = np.add.reduceat(power, np.arange(0, len(power), size)) / size
    return np.sqrt(blocks[blocks > blocks.max() * 1e-3].mean()) if blocks.max() > 0 else 0.0


def trim(samples):
    """Without the silence at the end, which would come first when played backwards."""
    loud = np.flatnonzero(np.abs(samples).max(axis=1) > np.abs(samples).max() * 0.01)
    return samples[: loud[-1] + 1] if len(loud) else samples


def shorten_run_up(samples, rate, longest):
    size = max(1, int(rate * 0.05))
    blocks = np.add.reduceat((samples ** 2).sum(axis=1), np.arange(0, len(samples), size))
    start = int(blocks.argmax()) * size + size // 2 - int(longest * rate)
    if start <= 0:
        return samples
    samples = samples[start:].copy()
    fade = max(1, int(longest * rate * 0.5))
    samples[:fade] *= (np.linspace(0, 1, fade) ** 2)[:, None]
    return samples


def reverb_response(seconds, rate, channels, seed):
    count = int(seconds * rate)
    time = np.arange(count) / rate
    noise = np.fft.rfft(np.random.default_rng(seed).standard_normal((count, channels)), axis=0)
    frequency = np.fft.rfftfreq(count, 1 / rate)
    response = np.zeros((count, channels))
    low = 0.0
    for high, share, level in BANDS:
        if level:
            band = np.fft.irfft(noise * ((frequency >= low) & (frequency < high))[:, None], count, axis=0)
            band /= np.sqrt((band ** 2).mean()) + 1e-12
            response += band * level * np.exp(-6.9 * time / (seconds * share))[:, None]  # -60 dB at the end
        low = high
    response *= np.minimum(1, (count - np.arange(count)) / (rate * 0.05))[:, None]
    return np.concatenate([np.zeros((int(PRE_DELAY * rate), channels)), response])


def convolve(samples, response, size):
    """With size = the sound's length the tail wraps around to the start."""
    folded = np.zeros((size, response.shape[1]))
    for start in range(0, len(response), size):
        part = response[start : start + size]
        folded[: len(part)] += part
    return np.fft.irfft(np.fft.rfft(samples, size, axis=0) * np.fft.rfft(folded, axis=0), size, axis=0)


def bass_share(samples, rate):
    power = (np.abs(np.fft.rfft(samples, axis=0)) ** 2).sum(axis=1)
    return power[np.fft.rfftfreq(len(samples), 1 / rate) < 300].sum() / (power.sum() + 1e-12)


def low_octaves(loop):
    """Two and three octaves below the loop, still seamless: the slowed copies are folded back onto its length."""
    count = len(loop)
    result = np.zeros_like(loop)
    wrapped = np.concatenate([loop, loop[:1]])
    for slower in (4, 8):
        position = np.arange(count * slower) / slower
        slowed = np.stack([np.interp(position, np.arange(count + 1), channel) for channel in wrapped.T], axis=1)
        result += slowed.reshape(slower, count, -1).sum(axis=0) / np.sqrt(slower)
    return result


def limit(samples):
    peak = np.abs(samples).max()
    if peak <= PEAK:
        return samples
    samples = samples * min(1.0, PEAK * MAX_DRIVE / peak)
    knee = PEAK * 0.6
    over = np.abs(samples) - knee
    return np.where(over > 0, np.sign(samples) * (knee + (PEAK - knee) * np.tanh(over / (PEAK - knee))), samples)


def make(samples, rate, seconds, wetness, run_up, loops, seed):
    target = loudness(samples, rate)
    if loops:
        dry = samples[::-1]
        fade = int(LOOP_CROSSFADE * rate)
        ramp = np.linspace(0, np.pi / 2, fade)[:, None]
        joined = dry[:fade] * np.sin(ramp) + dry[-fade:] * np.cos(ramp)
        dry = np.concatenate([joined, dry[fade:-fade]])
        size = len(dry)
    else:
        dry = trim(samples)[::-1].copy()
        if run_up is not None:
            dry = shorten_run_up(dry, rate, run_up)
        # Played backwards it ends at full level: a few milliseconds keep that from clicking.
        fade = min(len(dry), int(0.004 * rate))
        dry[-fade:] *= np.linspace(1, 0, fade)[:, None]
        size = len(dry) + int((seconds + PRE_DELAY) * rate)
    feed = dry
    if loops and bass_share(dry, rate) < THIN:
        low = low_octaves(dry)
        feed = dry + low * 1.5 * loudness(dry, rate) / (loudness(low, rate) + 1e-12)
    wet = convolve(feed, reverb_response(seconds, rate, samples.shape[1], seed), size)
    wet *= wetness * loudness(dry, rate) / (loudness(wet, rate) + 1e-12)
    result = wet
    result[: len(dry)] += dry
    result *= target / (loudness(result, rate) + 1e-12)
    return limit(result)


def main():
    source = Path(sys.argv[1])
    count = 0
    for folder, creature in SOURCES.items():
        files = sorted((source / folder).rglob("*.wav"))
        if not files:
            sys.exit(f"No sounds in {source / folder}")
        for path in files:
            relative = path.relative_to(source / folder)
            name = path.as_posix().lower()
            _, seconds, wetness, run_up = next(profile for profile in PROFILES if profile[0] in name[len(source.as_posix()) :])
            samples, rate = read(path)
            result = make(samples, rate, seconds, wetness, run_up, path.stem.lower().endswith("_lp"), zlib.crc32(relative.as_posix().lower().encode()))
            write(OUT / creature / relative.parent / f"totv_{path.name.lower()}", result, rate)
            count += 1
    print(f"{count} sounds in {OUT}")


if __name__ == "__main__":
    main()
