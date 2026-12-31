"""Synthesize a short upward, glass-and-brass squad marker. Dry mono PCM."""
from pathlib import Path
import wave

import numpy as np
from scipy import signal


def mark():
    rate = 48000
    time = np.arange(int(rate * 1.46)) / rate
    rng = np.random.default_rng(713)
    out = np.zeros_like(time)
    tau = 2 * np.pi
    # A soft stick contact with a short round body under it.
    t = time
    out += .36 * (1 - np.exp(-t * 2400)) * np.exp(-t * 27) * np.sin(
        tau * (151 * t + 2.3 * (1 - np.exp(-t * 72))))
    noise = rng.normal(size=len(time))
    edge = signal.sosfilt(signal.butter(2, [750, 5100], fs=rate,
                         btype="bandpass", output="sos"), noise)
    out += .16 * edge * np.exp(-t * 93)
    # Two attacks with a perfect fifth between them. Each leaves a faint
    # sympathetic ring on the upper partials of the other.
    for when, hz, level, decay in [(0, 587.33, .42, .16), (.094, 880, .38, .29),
                                    (.168, 1174.66, .105, .192)]:
        t = np.maximum(0., time - when)
        struck = (1. - np.exp(-t * 420))
        for partial, gain, tail in [(1, 1, 1), (1.005, .29, .68), (2.008, .34, .57),
                                    (2.99, .16, .44), (4.19, .095, .24), (5.52, .03, .19)]:
            phase = hz * partial * (t - .00024 * (1. - np.exp(-t * 114)))
            out += level * gain * struck * np.exp(-t / (tail * decay)) * np.sin(tau * phase)
    # Rising wash underneath, followed by a small diffuse tail.
    air = signal.sosfilt(signal.butter(3, [2500, 6700], fs=rate,
                         btype="bandpass", output="sos"), noise)
    out += air * .067 * np.exp(-((time-.136) / .081)**2)
    dry = out.copy()
    for delay in rng.uniform(.024, .205, 33):
        n = round(delay * rate)
        out[n:] += dry[:-n] * rng.uniform(-.061, .061) * np.exp(-delay * 7)
    out = np.tanh(1.05 * out)
    out *= np.minimum(1., time * 1700) * np.minimum(1., (time[-1] - time) * 5)
    return rate, out * (.83 / np.max(np.abs(out)))


if __name__ == "__main__":
    hz, samples = mark()
    destination = Path(__file__).resolve().parents[2] / "Saved/AudioSource/Signal.wav"
    destination.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(destination), "wb") as handle:
        handle.setparams((1, 2, hz, 0, "NONE", "NONE"))
        handle.writeframes(np.rint(samples * 32767).astype("<i2").tobytes())
