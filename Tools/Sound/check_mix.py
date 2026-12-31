"""Measure arrivals in the offscreen Unreal mixer, with the actual ambience.

Run the two isolated practice checks documented in Docs/Sound.md. Supply the
-NightBounce values to this script. Errors return a nonzero process status.
"""
from argparse import ArgumentParser
from csv import DictReader
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path
import re
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, correlate, resample_poly, sosfilt

SAVED = Path(__file__).resolve().parents[2] / "Saved"
TEST = SAVED / "QA" / "Acoustics"
RATE = 12000


def db(gain):
    return 20 * np.log10(np.maximum(np.abs(gain), 1e-10))


def pitch(seed, amount=.073, base=.966):
    # FRandomStream::FRandRange uses the top 23 bits of the first draw.
    bits = ((seed * 196314165 + 907633515) & 0xffffffff) >> 9
    return base + bits * amount / (1 << 23)


def read(path):
    rate, samples = wavfile.read(path)
    if samples.dtype != np.int16 or rate != 48000:
        raise ValueError(f"Expected 48 kHz signed PCM from {path}")
    return samples.astype(float) / 32768.


def filter_band(signal, low=68, high=4000):
    return sosfilt(butter(2, (low, high), btype="bandpass", output="sos", fs=RATE), signal, axis=0)


@lru_cache(maxsize=48)
def template(name, speed, seconds, high, offset):
    x = read(SAVED / "AudioSource" / f"{name}.wav")
    if x.ndim == 2:
        x = x.mean(axis=1)
    first = round(offset * 48000)
    size = min(round(seconds * 48000), int((len(x) - first) / speed))
    timed = np.interp(first + np.arange(size) * speed, np.arange(len(x)), x)
    return filter_band(resample_poly(timed, 1, 4), high=high)


@dataclass
class Match:
    t: float
    score: float
    left: float
    right: float

    @property
    def level(self):
        return db(np.hypot(self.left, self.right))

    @property
    def bias(self):
        return db(self.right) - db(self.left)


class Mixer:
    def __init__(self, tag):
        log = TEST / f"{tag}.log"
        self.log = (log if log.is_file() else SAVED / f"{tag}.log").read_text(errors="replace")
        self.tag = tag
        self.errors = []
        wav = read(SAVED / "BouncedWavFiles" / f"{tag}.wav")
        self.require(wav.ndim == 2 and wav.shape[1] == 2, "Unreal should render in stereo")
        self.require(f"Night mixer finished {tag}" in self.log, "Recording did not finish")
        self.require("LogAudioMixer: Error" not in self.log, "Mixer logged errors")
        peak = db(np.abs(wav).max())
        self.require(peak < -.01, f"Audio has no peak headroom ({peak:.1f} dBFS)")
        self.wav = resample_poly(wav, 1, 4, axis=0)
        self.bands = {hz: filter_band(self.wav, high=hz) for hz in (1800, 4000)}
        print(f"{tag}  {len(wav)/48000:.2f}s, stereo peak {peak:.1f} dBFS")

    def require(self, ok, note):
        if not ok:
            self.errors.append(note)

    def find(self, name, time, speed=1., seconds=.16, tolerance=.072, high=4000, offset=0.):
        """Use the actual event waveform, not a peak that might be another sound."""
        ref = template(name, speed, seconds, high, offset)
        x = self.bands[high]
        start = max(0, round((time - tolerance) * RATE))
        y = x[start:round((time + tolerance) * RATE) + len(ref)]
        if len(y) < len(ref):
            raise ValueError(f"Recording ended early looking for {name} near {time:.2f}s")
        ysum = y.mean(axis=1)
        power = np.r_[0., np.cumsum(ysum**2)]
        mag = power[len(ref):] - power[:-len(ref)]
        coeff = correlate(ysum, ref, mode="valid", method="fft")
        score = coeff / np.sqrt(np.maximum(1e-16, mag * (ref @ ref)))
        i = np.argmax(score)
        gains = ref @ y[i:i+len(ref)] / (ref @ ref)
        return Match((i + start) / RATE, score[i], *gains)

    def contact(self, shoe, floor, t, speed):
        """Test both simultaneous layers after removing the other's contribution.

        A strong surface impact can mask a quieter heel. Both layers start
        in one mixer frame. Find their joint onset, then project the competing
        sample out of the observation and the reference for each check.
        """
        keys = (shoe, floor)
        refs = [template(k, speed, .108, 4000, 0.) for k in keys]
        size = min(map(len, refs))
        aligned = np.array([r[:size] for r in refs])
        center = round(t * RATE)
        start = max(0, center - round(.072 * RATE))
        chunk = self.bands[4000][start:center + round(.072 * RATE) + size].mean(axis=1)
        if len(chunk) < size:
            self.require(False, f"Short recording at {t:.3f}s")
            return
        # Fit one gain per sample, enforcing positive polarity for both.
        dots = np.array([correlate(chunk, r, mode="valid", method="fft") for r in aligned])
        gains = np.linalg.solve(aligned @ aligned.T, dots)
        power = np.r_[0., np.cumsum(chunk**2)]
        energy = np.maximum(power[size:] - power[:-size], 1e-16)
        explained = np.sum(dots * gains, axis=0) / energy
        index = np.argmax(np.where((gains > 0).all(axis=0), explained, 0.))
        data = chunk[index:index+size]
        for i, key in enumerate(keys):
            other = aligned[1-i]
            basis = other / max(np.linalg.norm(other), 1e-10)
            ref = aligned[i] - basis * (basis @ aligned[i])
            signal = data - basis * (basis @ data)
            dot = ref @ signal
            gain = dot / max(ref @ ref, 1e-16)
            score = dot / max(np.linalg.norm(ref) * np.linalg.norm(signal), 1e-16)
            self.require(score > .38 and gain > .005,
                         f"Missing {key} at {t:.3f}s (r={score:.3f}, gain={gain:.4f})")

    def color(self, match):
        # Isolate the probe shot before measuring the EQ. Rain carries a lot
        # of treble of its own. Allow 1 ms of group delay in each passband.
        i = round(match.t * RATE)
        ref = template("Shot2", pitch(99), .183, 4000, 0.)
        pad = RATE//1000
        clip = self.bands[4000][i-pad:i+len(ref)+pad].mean(axis=1)
        def gain(lo, hi):
            x, y = filter_band(ref, lo, hi), filter_band(clip, lo, hi)
            return db(np.max(np.abs(correlate(y, x, mode="valid"))) / (x @ x))
        return gain(2500, 4100) - gain(100, 700)

    def lobby(self):
        """Check the actual stereo output as well as the lobby voice list."""
        voice = re.search(r"Night mix at one second coast=0 shoreline=0\.0+ voice=0 music=([0-9.]+)", self.log)
        self.require(voice and float(voice[1]) > .1, "Expected music with no shoreline voice")
        self.require("Flagging SoundWave" not in self.log, "A failed stream can hide a live sound")
        # Fixed 30 Hz, default volumes, no user events. Fit the two sources
        # together since the music has a little correlation with the surf.
        start, end = round(.6*RATE), round(2.14*RATE)
        if len(self.wav) < end:
            raise ValueError("Record at least 2.5 seconds of lobby audio")
        def source(key):
            raw = read(SAVED / "AudioSource" / f"{key}.wav")
            return resample_poly(raw[:10*RATE], 1, 4, axis=0)[start:end].ravel()
        music, surf = source("HarborLights"), source("Shoreline")
        sample = self.wav[start:end].ravel()
        a, b = np.linalg.lstsq(np.column_stack((music, surf)), sample, rcond=None)[0]
        print(f"  HarborLights {a:.6f}  Shoreline {b:.6f}")
        self.require(a > .06, "Lobby music is missing or quiet")
        self.require(abs(b) < .001, "Wave sound in lobby output")

    def rotation(self):
        """Compare each incoming theme to the actual stereo signal across a complete wrap."""
        self.lobby()
        order = ("HarborLights", "Sailcloth", "LanternCircuit", "HarborLights", "Sailcloth")
        cues = re.findall(r"Lobby music (\w+) window ([0-9.]+) overlap ([0-9.]+)", self.log)
        self.require([c[0] for c in cues[:len(order)]] == list(order), "Wrong rotation order")
        elapsed = 0.
        for i, (name, window, cross) in enumerate(cues[:len(order)]):
            # At 30 Hz a transition may begin one tick after the threshold.
            self.require(float(window) == 7 and abs(float(cross) - (3 if i else 0)) < .04,
                         "Missing accelerated crossfade")
            if i:
                elapsed += float(cues[i-1][1]) - float(cross)
            # Sample one stretch while the outgoing track is fading and
            # a second with the incoming theme alone where time permits.
            for offset in (1.35, 3.26):
                when = elapsed+offset
                if when+.48 > len(self.wav)/RATE:
                    self.require(offset > 3 and i == len(order)-1, "Truncated rotation")
                    continue
                hit = self.find(name, when, seconds=.4, tolerance=.18, offset=offset)
                print(f"  {name} at {hit.t:.3f}s  score {hit.score:.3f}  gain {hit.left:.3f}/{hit.right:.3f}")
                self.require(hit.score > (.35 if offset < 3 else .90) and min(hit.left, hit.right) > .021,
                             f"Missing {name} at {when:.2f}s")
        self.require(17.9 <= len(self.wav)/RATE <= 18.1, "Record 18 seconds at fixed 30 Hz for the rotation test")

    def return_trip(self):
        """From the menu through eight districts and back, including the next queue."""
        self.lobby()
        stamps = [float(t) for t in re.findall(r"Night pasture ([0-9.]+)", self.log)]
        if (not stamps or "Night practice returned" not in self.log or
                "Night practice passed" not in self.log or len(self.wav)/RATE < stamps[-1]+1.6):
            raise ValueError("Record the whole practice tour through the return to Play")
        # The quiet in-game wash is under other sounds. Demand the same onset
        # in two disjoint stretches rather than trusting a single peak.
        starts = []
        for offset, duration in ((3., 5.), (11., 9.)):
            hit = self.find("Shoreline", stamps[0]+offset, seconds=duration, tolerance=.12, offset=offset)
            starts.append(hit.t-offset)
            self.require(min(hit.left, hit.right) > .001, "Missing in-game shoreline")
        self.require(abs(starts[1]-starts[0]) < .001, "Unstable shoreline match")
        # Playback resumes at the start of the theme. Check both channels
        # after the fade and before the next round's countdown sound.
        hit = self.find("Sailcloth", stamps[-1]+.7, seconds=.44, tolerance=.23, offset=.7)
        start = round((hit.t-.7)*RATE)
        sample = slice(round(.78*RATE), round(1.25*RATE))
        music = read(SAVED / "AudioSource" / "Sailcloth.wav")
        theme = filter_band(resample_poly(music[:5*RATE*4], 1, 4, axis=0))[sample].ravel()
        audio = self.bands[4000][start:][sample].ravel()
        gain = (audio @ theme)/(theme @ theme)
        residual = np.linalg.norm(audio-gain*theme)/max(1.e-12, np.linalg.norm(audio))
        print(f"  Shoreline onset {starts[0]:.3f}s  return music {gain:.6f}  residual {residual:.4f}")
        self.require(gain > .06, "Lobby music did not return")
        self.require(residual < .08, "Extra sound over the returning lobby music")

    def range(self):
        items = [(int(d), float(t)) for d, t in re.findall(r"Range shot (\d+) m at ([0-9.]+)", self.log)]
        if [d for d, _ in items] != [0, 6, 45, 75, 126, 274, 482, 565, 601]:
            raise ValueError("Missing or stale distance test. Run with -NightRange")
        self.require("Distance, filter and radar" in self.log, "Range test did not complete")
        # Correct for the non-realtime recorder's initial render quantum.
        speed = pitch(327)
        t0 = items[0][1]
        skew = self.find("Shot2", t0, speed, tolerance=.21).t - t0
        levels, overall = [], []
        for dist, now in items[:-1]:
            expected = now + skew + dist / 343.
            name = "Shot2" if dist <= 75 else "Distant2"
            sound = self.find(name, expected, speed, high=1800)
            error = sound.t - expected
            index = round(sound.t * RATE)
            rms = db(np.sqrt(np.mean(self.wav[index:index+round(.3*RATE)]**2)))
            print(f"  {dist:3d}m   delay {sound.t-now-skew:.3f}s   r={sound.score:.3f}   "
                  f"gain {sound.level:.1f}dB   total {rms:.1f}dB RMS")
            self.require(abs(error) <= .064 and sound.score > .42, f"Wrong arrival at {dist} m")
            levels.append(sound.level)
            overall.append(rms)
        # Compare all arrivals, including the dry and distant crossfade.
        self.require(max(np.diff(overall)) < .45, "Louder at distance in the seeded field test")
        # Distance filtering changes the source itself between 45 and 110 m.
        for previous, current in zip(levels[4:], levels[5:]):
            self.require(previous > current + .3, "Far gain did not decrease with distance")
        self.require(levels[4]-levels[-1] > 6., "Insufficient near to far contrast")
        sent = items[-1][1] + skew
        for t in (sent, sent + 601 / 343.):
            edge = self.find("Distant2", t, speed, high=1800, seconds=.096)
            self.require(edge.score < .42, "Out-of-bounds shot reached the mixer")

    def weather(self):
        codes = {3: "Nightfall", 4: "Squall", 5: "Blizzard", 6: "SandWind"}
        front = re.search(r"-NightFront=(\d+)", self.log)
        if not front or int(front[1]) not in codes:
            return
        expected = codes[int(front[1])]
        onset = float(re.search(r"Night pasture ([0-9.]+)", self.log)[1])
        trace = self.bands[4000].mean(axis=1)
        for key in codes.values():
            ref = read(SAVED / "AudioSource" / f"{key}.wav").mean(axis=1)
            loop = filter_band(resample_poly(ref, 1, 4))
            full = np.tile(loop, 1+len(trace)//len(loop))
            rows = []
            for sec in range(int(len(trace)/RATE - onset - .25)):
                source = full[sec*RATE:(sec+1)*RATE]
                start = round((onset + sec - .25) * RATE)
                y = trace[start:start+round(RATE*1.5)]
                result = correlate(y, source, mode="valid")
                i = result.argmax()
                window = y[i:i+RATE]
                score = result[i] / np.sqrt(max((source @ source)*(window @ window), 1e-14))
                rows.append((score, i))
            # Require the offset to agree within 2 ms over multiple seconds.
            score, lag = max(rows)
            count = sum(hit > .3 and abs(delta-lag) <= RATE*.002 for hit, delta in rows)
            print(f"  {key:15s}   r={score:.3f}   {count} seconds in sync")
            self.require(count >= 3 if key == expected else count == 0, f"Incorrect weather bed {key}")
        if "-NightSeed=8179" in self.log:
            # This seed places a strike within earshot during the test. A
            # coincidental thump can resemble its attack but never its roll.
            candidates = []
            for key in ("Thunder0", "Thunder1"):
                for j in range(15):
                    rate = .892 + .012*j
                    head = self.find(key, 17.6, rate, seconds=.38, tolerance=10., high=1800)
                    tail = self.find(key, head.t+.4/rate, rate, seconds=.39,
                                     tolerance=.003, high=1800, offset=.4)
                    candidates.append(min(head.score, tail.score))
            score = max(candidates)
            print(f"  Thunder          r={score:.3f}   matching attack and roll")
            self.require((score > .36) == (expected == "Squall"), "Thunder did not follow lightning")

    def ride(self):
        """Verify the actual movement contacts against the traversal recording."""
        with (SAVED / "Shots" / self.tag / "travel.csv").open() as f:
            rows = [{k: float(v) for k, v in r.items()} for r in DictReader(f)]
        self.require("Outing complete" in self.log and rows, "Traversal did not finish")
        end = float(re.search(r"Night mixer finished \w+ at ([0-9.]+)s", self.log)[1])
        start = end - (len(rows)+1)/30
        steps = re.findall(r"Night footstep ([0-9.]+) (\w+) ([0-9.]+) (\w+)", self.log)
        self.require(len(steps) >= 6, "Too few footfalls")
        for time, shoe, rate, floor in steps:
            self.contact(shoe, floor, float(time)-.04, float(rate))
        print(f"  {len(steps)} steps, checked both shoe and ground")

        def check(key, row, pitch=1., floor=.35):
            match = self.find(key, start+row["t"], pitch, .136, .092)
            print(f"  {key:15s}   at {match.t:.3f}s   r={match.score:.3f}")
            self.require(match.score > floor, f"Missing {key} at frame {int(row['frame'])}")

        skid = next(r for r in rows if r["skid"] >= 0.)
        slides = re.findall(r"Night slide ([0-9.]+) (Slide\w+) ([0-9.]+) ([0-9.]+)", self.log)
        self.require(bool(slides), "Missing slide surface")
        when, key, pitch, share = slides[0]
        self.require(float(share) >= .70 and abs(float(pitch)-np.clip(.82+skid["speed"]*.00027, .89, 1.12)) < .04,
                     f"Unexpected slide surface or pitch at {when}s")
        check(key, skid, float(pitch))
        check("Handhold", next(r for r in rows if r["pull"] >= 0.))
        check("VaultTop", next(r for r in rows if r["pull"] >= .78))
        car = [r for r in rows if r["drive"]]
        check("MotorOn", car[0])
        gear = 0
        up = (930., 1760., 2520., 3280.)
        for row in car:
            old = gear
            if gear < 4 and row["motor"] > up[gear]:
                gear += 1
            elif gear > 0 and row["motor"] < up[gear-1]*.83:
                gear -= 1
            if old != gear:
                check("GearShift", row, .81+gear*.061, .31)
        check("MotorOff", car[-1], floor=.31)

    def proof(self):
        cues = {int(i): float(t) for i, t in re.findall(r"Night audio proof cue (\d+) at ([0-9.]+)", self.log)}
        if set(cues) != set(range(22)) or "Night audio proof passed" not in self.log:
            raise ValueError("Missing or incomplete audio test. Run with -NightAudioProof")
        skew = self.find("Shot2", cues[7], pitch(112), tolerance=.21).t - cues[7]

        def hit(i, name, speed=1., after=0., minimum=.46, **kw):
            expected = cues[i] + skew + after
            sound = self.find(name, expected, speed, **kw)
            print(f"  {name:15s}   r={sound.score:.3f}   gain {sound.level:5.1f}dB   "
                  f"R/L {sound.bias:+5.1f}dB   error {(sound.t-expected)*1000:+.0f}ms")
            self.require(sound.score >= minimum and abs(sound.t-expected) <= .067,
                         f"Missing or mistimed {name} at cue {i}")
            return sound

        fast = hit(0, "Crack1", pitch(331), 160/650, seconds=.105)
        report = hit(0, "Distant2", pitch(331), 160/343, high=1800)
        thrust = hit(1, "Shot0", pitch(217), 78/343, .31, seconds=.092)
        slow = hit(1, "Whip1", pitch(217), 78/285, .30, seconds=.128)
        self.require(fast.bias > 2. and slow.bias < -2., "Passes should be on opposite sides")
        self.require(report.t > fast.t+.14 and slow.t > thrust.t, "Incorrect ballistic event order")
        absent = self.find("Crack1", cues[2]+skew+160/650, pitch(331), seconds=.105)
        self.require(absent.score < .34, "False pass behind cover")
        hit(2, "Distant2", pitch(331), 160/343, high=1800)
        closed = hit(4, "Shot2", pitch(99), 7.6/343, high=1800)
        opened = hit(6, "Shot2", pitch(99), 7.6/343, high=1800)
        duller = self.color(opened) - self.color(closed)
        print(f"  Wall treble reduction {duller:.2f} dB")
        self.require(duller > 4., "No low-pass behind obstruction")
        self.require(opened.level - closed.level > 2., "No level change behind obstruction")
        hit(7, "Shot2", pitch(112))
        for i, key in enumerate(("AmmoPull0", "AmmoSeat0", "AmmoRack0"), 8):
            hit(i, key)
        # Other events like supply drops may have advanced the event stream.
        variation = lambda j: pitch(j * 24973, .125, .937)
        first = max(range(1, 32), key=lambda j: self.find("DoorOpen", cues[11]+skew, variation(j)).score)
        for i, key in enumerate(("DoorOpen", "DoorClose", "ZipStart", "ZipStop", "LaunchPad",
                                 "Chute", "Barrel", "Repair", "Birds")):
            hit(11+i, key, variation(first+i), seconds=.233)
        for part in (.035, .89, 1.86):
            hit(20, "BlenderSpin", after=part, offset=part)
        self.weather()


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--lobby", help="Fixed 30 Hz menu recording with default volumes")
    parser.add_argument("--rotation", help="18 seconds of accelerated lobby crossfades")
    parser.add_argument("--return-trip", help="Fixed 30 Hz practice tour, default mix, 47 seconds")
    parser.add_argument("--proof", help="-NightBounce tag from -NightAudioProof")
    parser.add_argument("--range", help="-NightBounce tag from -NightRange")
    parser.add_argument("--ride", help="-NightBounce tag from the Sol -NightTrialRun at 30 Hz")
    args = parser.parse_args()
    if not any(vars(args).values()):
        parser.error("Provide a recording tag")
    issues = []
    for check, value in vars(args).items():
        if value:
            if not re.fullmatch("[a-zA-Z0-9]{1,32}", value):
                parser.error("Recording tag should be alphanumeric")
            test = Mixer(value)
            getattr(test, check)()
            issues.extend(f"{value} {error}" for error in test.errors)
    if issues:
        raise SystemExit("\n".join(issues))
    print("Mixer checks passed")
