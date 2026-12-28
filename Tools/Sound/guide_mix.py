"""Cut short field guide samples from the checked mixdowns in Docs/Sound.md."""
from argparse import ArgumentParser
from pathlib import Path
import json
import re
import subprocess

import numpy as np
from check_mix import Mixer, SAVED, TEST, read

ROOT = SAVED.parent
OUT = ROOT / 'Proof/Excursion'
RATE = 48000


def frame(mixer, text):
    # Unreal's frame prefix rolls over at 1000. Count the wraps using the
    # once-a-second exercise lines, including slow island loads.
    first = re.search(r'\[\s*(\d+)\].*?Night mixer recording ', mixer.log)
    if not first:
        raise ValueError('Use a 30 Hz exercise and preserve the log timestamps')
    start = int(first[1])
    last = start
    cycles = 0
    for match in re.finditer(r'^\[[^\]]+\]\[\s*(\d+)\](.*)$', mixer.log[first.start(1):], re.M):
        current = int(match[1])
        if current < last - 500:
            cycles += 1
        if text in match[2]:
            return (1000 * cycles + current - start) / 30.
        last = current
    raise ValueError('Missing exercise event ' + text)


def main():
    cli = ArgumentParser(description=__doc__)
    cli.add_argument('--ride', required=True)
    cli.add_argument('--duel', required=True)
    cli.add_argument('--cues', required=True)
    args = cli.parse_args()
    ride, duel, cues = (Mixer(t) for t in (args.ride, args.duel, args.cues))
    if ('Excursion finished, failures 0' not in ride.log or
            'Combat check passed.' not in duel.log or 'Night audio proof passed' not in cues.log):
        raise ValueError('Re-record the failed route first')
    out = {}

    def save(key, label, source, start, length, motor=False):
        sample = source[round(start*RATE):round((start+length)*RATE)].copy()
        if abs(len(sample)/RATE-length) > .003 or not np.all(np.isfinite(sample)):
            raise ValueError(f'Incomplete {key}. Adjust -NightListen for the level load time.')
        if np.max(abs(sample)) < .001:
            raise ValueError(f'Silent recording for {key}')
        # A single gain across all six motors preserves their relative levels.
        # For stereo, always apply the same gain to both channels.
        if motor:
            sample *= .68
        else:
            sample *= min(.65/np.max(abs(sample)), .078/np.sqrt(np.mean(sample**2)))
        sample[:2400] *= np.linspace(0., 1., 2400).reshape((-1,) + (1,)*(sample.ndim-1))
        sample[-5800:] *= np.linspace(1., 0., 5800).reshape((-1,) + (1,)*(sample.ndim-1))
        channels = 1 if sample.ndim == 1 else sample.shape[1]
        subprocess.run(['ffmpeg', '-nostdin', '-hide_banner', '-loglevel', 'error', '-y',
                        '-f', 'f32le', '-ar', str(RATE), '-ac', str(channels), '-i', 'pipe:0',
                        '-map_metadata', '-1', '-c:a', 'libmp3lame', '-b:a',
                        '160k' if motor else '192k', str(OUT / (key+'.mp3'))],
                       input=sample.astype('<f4').tobytes(), check=True)
        peaks = np.array([np.max(abs(b)) for b in np.array_split(sample, 40)])
        out[key] = dict(title=label, duration=round(length, 2),
                        bars=np.rint(3+21*np.sqrt(peaks/peaks.max())).astype(int).tolist())
        print(key, label, f'{length:.2f}s')

    train = read(SAVED / 'BouncedWavFiles' / (args.ride + '.wav'))
    board = frame(ride, 'riding train frame 369')
    # The locomotive sounds a horn when it starts moving. Use the measured
    # attack, so a silent or late recording can't slip into the guide.
    horn = ride.find('RailHorn', board, speed=1.03, seconds=.135, tolerance=.65)
    if horn.score < .54:
        raise ValueError('Missing departure horn')
    save('express', 'Departure horn', train, horn.t-.34, 6.9)
    save('cable', 'Ride the cable', train, frame(ride, 'pass board cable')-.17, 3.92)
    save('service', 'Engine and repair', train, frame(ride, 'enter damaged runner')-.18, 1.84)

    effects = read(SAVED / 'BouncedWavFiles' / (args.cues + '.wav'))
    marks = {int(i): float(t) for i,t in re.findall(r'Night audio proof cue (\d+) at ([0-9.]+)', cues.log)}
    save('spring', 'Launch and chute', effects, marks[15]-.12, 1.46)
    save('carriage', 'Door and latch', effects, marks[11]-.14, 1.51)
    save('shot', 'Right pass, left pass', effects, marks[0]-.17, 2.48)
    save('flatcar', 'Cover, then open air', effects, marks[4]-.16, 2.27)
    save('loot', 'Shot and reload', effects, marks[7]-.16, 2.78)
    save('blender', 'Blender spin', effects, marks[20]-.23, 2.62)
    save('blossom', 'Birds taking flight', effects, marks[19]-.14, 1.13)

    hits = read(SAVED / 'BouncedWavFiles' / (args.duel + '.wav'))
    start = frame(duel, 'Combat check. sol versus')
    save('shield', 'Shield hit and break', hits, start+.80, 1.77)
    save('break', 'Shield to health', hits, start+1.54, 1.96)
    save('scatter', 'Final hit', hits, start+5.52, 2.44)

    motors = read(TEST / 'DrivePreview.wav')
    for i, key in enumerate(('dune','devil','runner','sunset','rover','hauler')):
        save(key, 'Isolated engine mix', motors, 8*i, 7., motor=True)
    (OUT / 'Mixes.js').write_text('const mixes = ' + json.dumps(out, separators=(',', ':')) + ';\n')


if __name__ == '__main__':
    main()
