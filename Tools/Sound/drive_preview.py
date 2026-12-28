"""Audition the production mix controls from drive_check --csv for all six cars."""
from argparse import ArgumentParser
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

from check_mix import TEST, SAVED, db, read


RATE = 48000
LAYOUTS = {"10": "Dune Buggy", "11": "Dust Devil", "20": "Tide Runner",
           "21": "Sunset GT", "40": "Reef Rover", "41": "Ridge Hauler"}


def wave(key):
    return read(SAVED / "AudioSource" / (key + ".wav"))


def render(controls, profile):
    # Rendering at sample rate isolates motor pitch and gain changes from
    # Unreal's device compression and spatial panning. Keep one gain across cars.
    motor = ("MotorLow", "MotorHigh") if profile == "10" else (
        f"Motor{profile}Idle", f"Motor{profile}Drive")
    times = np.arange(8*RATE) / RATE
    out = np.zeros_like(times)
    for layer, name in enumerate((*motor, "TyreRush", "RoadRush", "TyreSkid", "BoostWind")):
        volume = np.interp(times, controls[:, 0], controls[:, 4 + layer*2])
        speed = np.interp(times, controls[:, 0], controls[:, 5 + layer*2])
        src = wave(name)
        # A stopped voice restarts at the head when the motor engages again.
        active = volume > .001
        phase = np.cumsum(active * speed)
        phase -= np.maximum.accumulate(np.where(active, 0., phase))
        out += np.interp(phase % len(src), np.arange(len(src)+1), np.r_[src, src[0]]) * volume * active

    def add(start, key, scale, speed):
        src = wave(key)
        u = np.arange(len(src))
        samples = np.interp(np.arange(0., len(src), speed), u, src)
        first = round(start*RATE)
        out[first:first+len(samples)] += scale * samples

    for sec, gear, change, vent in controls[:, :4]:
        if change:
            add(sec, "GearShift", .226, .81 + .061*gear)
        if vent:
            add(sec, "BoostVent", .193, .85)
    return .78*out


if __name__ == "__main__":
    args = ArgumentParser(description=__doc__)
    args.add_argument("--control", type=Path, default=TEST / "drive.csv")
    args.add_argument("--output", type=Path, default=TEST / "DrivePreview.wav")
    cfg = args.parse_args()
    desk = np.loadtxt(cfg.control, delimiter=",")
    assert desk.shape == (960*len(LAYOUTS), 17) and np.isfinite(desk).all()
    reel = []
    for slot, (key, model) in enumerate(LAYOUTS.items()):
        y = render(desk[desk[:,0] == slot, 1:], key)
        rms = db(np.sqrt(np.mean(y[:RATE*6]**2)))
        peak = db(np.max(abs(resample_poly(y, 3, 1))))
        assert -34 < rms < -14 and peak < -1. and not np.any(y[7*RATE:])
        assert all(abs(np.corrcoef(y[:RATE], z[:RATE])[0,1]) < .7 for z in reel)
        print(f"{8*len(reel):2d}s  {model:16s}  {rms:5.1f} dB RMS  {peak:5.1f} dBTP")
        reel.append(y)
    full = np.concatenate(reel)
    # Listening copy only. Retain relative gains and allow 1 dB peak margin.
    cfg.output.parent.mkdir(parents=True, exist_ok=True)
    scaled = .88*full/np.max(np.abs(resample_poly(full, 3, 1)))
    wavfile.write(cfg.output, RATE, np.rint(32767*scaled).astype("<i2"))
