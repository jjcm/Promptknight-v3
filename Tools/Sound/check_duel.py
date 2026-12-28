"""Identify the actual cues in a pair of packaged --closing match recordings.

Run from the project root with the private source loops in Saved/AudioSource.
See Docs/Online.md for the two test matches. No service requests or uploads.
"""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

RATE = 6000
CUES = ("LastFerry", "LanternA", "LanternB")


def read(path):
    rate, pcm = wavfile.read(path)
    if rate != 48000 or pcm.dtype != np.int16 or pcm.ndim != 2 or pcm.shape[1] != 2:
        raise ValueError(f"Expected stereo 48 kHz PCM16 in {path.name}")
    mono = signal.resample_poly(pcm.mean(axis=1) / 32768., 1, 8)
    # Ignore sub-bass and rumble shared by unrelated audio.
    return signal.sosfilt(signal.butter(2, 120, fs=RATE, btype="highpass", output="sos"), mono)


def identify(mix, reference):
    # Search the first 24 s of the loop for each complete second of output.
    # A real cue maintains its offset as the recording advances. Reject a
    # coincidental peak or an isolated sound effect by requiring two in a row.
    x = reference[:24 * RATE]
    energy = np.r_[0., np.cumsum(x * x)]
    power = energy[RATE:] - energy[:-RATE]
    best = previous = None
    for t in range(len(mix) // RATE):
        y = mix[t * RATE:(t + 1) * RATE]
        corr = signal.correlate(x, y, mode="valid", method="fft")
        corr /= np.sqrt(np.maximum(power * (y @ y), 1e-15))
        i = int(np.argmax(corr))
        start, score = t * RATE - i, float(corr[i])
        if previous and abs(previous[0] - start) <= RATE * .005:
            pair = min(previous[1], score)
            if best is None or pair > best[0]:
                best = pair, start
        previous = start, score
    if best is None or best[0] < .5:
        return None
    return dict(offsetSeconds=round(best[1] / RATE, 3), correlation=round(best[0], 3))


def check(folder, refs):
    summary = json.loads((folder / 'verified.json').read_text())
    host = next(row for row in summary["clients"] if row["slot"] == 0)
    expected = CUES[1 + summary['seed'] % 2]
    paths = folder.glob('*/Saved/BouncedWavFiles/*mix.wav')
    matches = [p for p in paths if hashlib.sha256(p.read_bytes()).hexdigest() == host['mixHash']]
    if len(matches) != 1 or host['closingCue'] != expected:
        raise ValueError("Missing or ambiguous host recording, or wrong cue in host log")
    mix = read(matches[0])
    found = {name: hit for name, ref in refs.items() if (hit := identify(mix, ref))}
    if set(found) != {"LastFerry", expected}:
        raise ValueError(f"Expected LastFerry and {expected}, detected {found}")
    if not -.25 <= found["LastFerry"]["offsetSeconds"] <= .5 or found[expected]["offsetSeconds"] < 1:
        raise ValueError(f"Unexpected timing in recording: {found}")
    return dict(seed=summary['seed'], mixHash=host['mixHash'], recordedSeconds=host['recordedSeconds'], cues=found)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('matches', type=Path, nargs=2, help='Two verified, opposite-parity match folders')
    parser.add_argument('--source', type=Path, default=Path('Saved/AudioSource'))
    args = parser.parse_args()
    refs = {key: read(args.source / (key + '.wav')) for key in CUES}
    checks = [check(path, refs) for path in args.matches]
    if checks[0]['seed'] % 2 == checks[1]['seed'] % 2:
        parser.error('Run one even and one odd seed to exercise both alternate cues')
    print(json.dumps(dict(
        scope='Two isolated four-client final duels. Times are measured from the start of each host mixer recording.',
        method='Lower normalized correlation of two consecutive one-second windows at a consistent offset. Threshold 0.5. Each recording must contain LastFerry and only its expected alternate.',
        recordings=checks), indent=2))


if __name__ == '__main__':
    main()
