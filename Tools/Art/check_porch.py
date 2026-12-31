"""Check the rail below the balcony with Monolith after building the Unreal editor."""
import argparse
import csv
import math
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SAVE = ROOT / 'Saved'
ACTORS = ('sumi', 'sol', 'kiko')
DISTANCE = 1270


def check(log, folder, hz):
    # A batch can exit successfully even when one or more lanes were blocked.
    text = log.read_text(errors='replace')
    if 'LogTemp: Error:' in text or 'Ensure condition failed' in text:
        raise RuntimeError(f'Unreal reported an error in {log}')
    if text.count('Night rail weapon Monolith,') != len(ACTORS):
        raise RuntimeError(f'Expected Monolith on every run in {log}')
    results = re.findall(r'Night crossing (\w+) (ran|blocked) .*? actor (\w+)', text)
    for actor in ACTORS:
        key = 'porch' + actor
        with (folder / (key + '.csv')).open() as stream:
            rows = list(csv.DictReader(stream))
        if len(rows) < 2 or not math.isclose(float(rows[1]['seconds']), 1/hz, abs_tol=.000002):
            raise RuntimeError(f'{key} has missing frames or the wrong rate in {folder}')
        station = float(rows[-1]['station'])
        if not math.isfinite(station) or station < DISTANCE:
            raise RuntimeError(f'{actor} at {hz} Hz stopped at {station/100:.2f} m of {DISTANCE/100:.2f} m. See {log}')
        if [(result, skin) for lane, result, skin in results if lane == key] != [('ran', actor)]:
            raise RuntimeError(f'Expected one successful crossing for {actor} at {hz} Hz in {log}')
        # The low rail at 8.55 m can be jumped without entering the pull-up state.
        crossing = (r for r in rows if 810 <= float(r['station']) <= 900)
        if not any(int(r['fall']) or float(r['pull']) >= 0 for r in crossing):
            raise RuntimeError(f'{actor} at {hz} Hz never jumped or climbed at the rail. Check the route')
        print(f'{actor} at {hz} Hz cleared the rail and reached {station/100:.2f} m')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tag', help='Fresh lowercase tag, for example porch1')
    tag = parser.parse_args().tag
    if not re.fullmatch('[a-z][a-z0-9]{0,15}', tag):
        parser.error('Use up to 16 lowercase letters and digits, starting with a letter')
    plan = SAVE / 'Views' / (tag + '.csv')
    plan.parent.mkdir(parents=True, exist_ok=True)
    # Pin the actual approach. Survey indices can move as the island changes.
    with plan.open('x') as stream:
        for actor in ACTORS:
            stream.write(f'porch{actor},87955,39296,0,{DISTANCE},{actor}\n')
    for hz in (30, 60, 120):
        name = f'{tag}hz{hz}'
        log = SAVE / (name + '.log')
        folder = SAVE / 'Shots' / name
        if folder.exists():
            raise FileExistsError(f'Use a fresh tag. Found {folder}')
        with log.open('x') as stream:
            subprocess.run([
                'bash', 'Tools/ue.sh', 'exercise', '-NightSandbox', '-NightExercise=survey',
                '-NightSkin=sumi', '-NightSeed=1324', '-NightFly', '-NoLoadingScreen',
                f'-NightOut={name}', f'-NightCache={name}', f'-NightTravelPlan={tag}',
                '-NightTravel=all', '-NightVault', '-NightAimOver', '-NightVaultGun=4',
                '-NightRailModel=1', f'-NightHz={hz}', '-NightLimit=26000', '-NoVSync',
                '-nullrhi', '-NightNoFrames',
            ], cwd=ROOT, stdout=stream, stderr=subprocess.STDOUT, check=True)
        check(log, folder, hz)


if __name__ == '__main__':
    main()
