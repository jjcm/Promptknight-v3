"""Render and verify PromptKnight's event, mechanism and environmental sounds.

.venv/bin/python Tools/Sound/nightmix.py
NIGHT_ART=sounds.py bash Tools/ue.sh assets -NightMixAudio

Only --catalog writes source code. The checked-in SoundWaves are all the game needs.
"""
from argparse import ArgumentParser
from dataclasses import dataclass
import hashlib
from pathlib import Path
from zlib import crc32

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

from accents import Reel, bend, ease, runs
from timbre import AUDIO, RATE, ROOT


@dataclass(frozen=True)
class Take:
    name: str
    seconds: float
    draw: object
    level: float
    ceiling: float = -3.4
    wide: bool = False
    loop: bool = False


def render(take):
    # Every cue has a separate random stream. Adding a sound cannot change a
    # byte of any existing cue, which also keeps binary updates small.
    reel = Reel(crc32(take.name.encode()), take.seconds, take.loop, take.wide)
    take.draw(reel)
    dry = reel.tint(reel.mix, lambda hz: hz**2/(hz**2 + 34.**2))
    if not take.loop:
        dry *= ease(reel.t/.0006)*ease((reel.seconds-reel.t)/min(.078, reel.seconds*.18))
    assert np.isfinite(dry).all() and np.abs(dry).max() > 1e-6, take.name
    # Set the loudest 80 ms of a transient. Continuous beds use integrated
    # power, so their balance holds even when a gust moves between channels.
    if take.loop:
        strength = np.mean(dry**2)
    else:
        strength = runs(dry, .08, False).max()
    limit = 10**(take.ceiling/20)
    signal = dry*(10**(take.level/20)/np.sqrt(strength))
    # Oversample the soft edge. Wrap the kernel over the join on a loop.
    edge = 'wrap' if take.loop else 'constant'
    high = resample_poly(signal, 3, 1, axis=-1, padtype=edge)
    high = limit*bend(high/limit)
    mix = resample_poly(high, 1, 3, axis=-1, padtype=edge)
    if not take.loop:
        mix[..., :32] *= ease(np.arange(32)/32)
        mix[..., -48:] *= ease(np.arange(48)[::-1]/48)
    # Half-LSB TPDF on the 16-bit delivery file.
    jitter = .5*(reel.rng.random(mix.shape)-reel.rng.random(mix.shape))
    pcm = np.rint(mix*32767+jitter)
    assert np.max(abs(pcm)) < 32767, take.name
    return pcm.astype('<i2').T


def check(path, take):
    sr, pcm = wavfile.read(path)
    assert sr == RATE and pcm.dtype == np.int16
    assert pcm.shape == ((round(take.seconds*RATE), 2) if take.wide else (round(take.seconds*RATE),))
    y = pcm.T/32768.
    power = np.mean(y**2) if take.loop else runs(y, .08, False).max()
    peak = 20*np.log10(np.max(abs(resample_poly(y, 4, 1, axis=-1, padtype='wrap' if take.loop else 'constant'))))
    level = 10*np.log10(power)
    assert np.isfinite(peak) and peak < -1., (take.name, peak)
    assert abs(level-take.level) < 1.75, (take.name, level, take.level)
    if take.wide:
        mono = 10*np.log10(np.mean(y.mean(axis=0)**2)/np.mean(y**2))
        assert mono > -5.5, (take.name, mono)
    seam = 0.
    if take.loop:
        # Check the discontinuity of the waveform AND its first two slopes.
        for order in (1, 2, 3):
            join = np.diff(np.hstack((y[..., -order:], y[..., :order])), order, axis=-1)
            limit = np.quantile(abs(np.diff(y, order, axis=-1)), .999)
            seam = max(seam, abs(join).max()/max(1e-6, limit))
        assert seam < 3.5, (take.name, seam)
    else:
        assert abs(y[..., (0, -1)]).max() < 2./32768.
    print(f'{take.name:17s} {take.seconds:5.2f} s  {level:5.1f} dB   {peak:5.1f} dBTP  join {seam:4.2f}')


def sheet():
    from field_foley import guns, actions
    from motor_foley import motors
    from sky_foley import skies
    takes = [cue for block in (guns, actions, motors, skies) for cue in block(Take)]
    assert len({t.name for t in takes}) == len(takes)
    return takes


def catalog(takes):
    body = ['// Generated with Tools/Sound/nightmix.py --catalog. Used for import and warmup.']
    for cue in sorted(takes, key=lambda c: c.name):
        assert cue.name.isalnum() and cue.name[0].isalpha()
        fmt = 'Stereo' if cue.wide else 'Mono'
        length = 'Loop' if cue.loop else 'Once'
        body.append(f'NIGHT_CUE({cue.name}, {fmt}, {length})')
    return '\n'.join(body)+'\n'


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=AUDIO)
    parser.add_argument('--check', action='store_true', help='Check the existing WAVs without rendering')
    parser.add_argument('--packages', action='store_true', help='Check each WAV against the editor package import stamp')
    parser.add_argument('--catalog', action='store_true', help='Update the in-game cue manifest')
    parser.add_argument('--only', nargs='+', help='Only these named cues')
    args = parser.parse_args()
    takes = sheet()
    target = ROOT/'Source/PromptsNight/NightSoundBank.inl'
    if args.catalog:
        target.write_text(catalog(takes))
    elif target.read_text() != catalog(takes):
        parser.error('Sound catalog is stale. Run with --catalog')
    if args.only:
        takes = [t for t in takes if t.name in args.only]
        assert {t.name for t in takes} == set(args.only)
    args.output.mkdir(parents=True, exist_ok=True)
    for cue in takes:
        path = args.output/(cue.name+'.wav')
        if not (args.check or args.packages):
            wavfile.write(path, RATE, render(cue))
        check(path, cue)
        if args.packages:
            # Match Unreal's FileMD5 metadata. No editor process is required.
            package = ROOT/'Content/Sound'/(cue.name+'.uasset')
            stamp = hashlib.md5(path.read_bytes(), usedforsecurity=False).hexdigest().encode()
            if stamp not in package.read_bytes():
                raise ValueError(f'Reimport {cue.name} before packaging')
    print('Verified', len(takes), 'cues')
