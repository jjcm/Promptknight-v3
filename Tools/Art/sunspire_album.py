"""Matched Grand Sunspire comparisons. Requires built Mac editors and cwebp.

    python3 Tools/Art/sunspire_album.py shoot first --project /path/to/earlier/checkout --label 757948e
    python3 Tools/Art/sunspire_album.py shoot final --label latest
    python3 Tools/Art/sunspire_album.py bind first final

The two builds use identical camera positions, chest seed and frame numbers.
The result is one offline HTML file containing the views, fonts and credits.
Keep the camera harness in NightExercise.cpp in sync across the two builds.
"""
import argparse
import base64
import html
import json
import os
from pathlib import Path
import re
import struct
import subprocess

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parents[1]
HOME = ROOT / 'Saved/Tests/Sunspire/Album'
VIEWS = TOOLS / 'sunspire_views.json'
NAME = re.compile(r'[A-Za-z][A-Za-z0-9]{0,31}')
LABEL = re.compile(r'[a-zA-Z0-9._-]{1,40}')
SHEET = 'sunspire.csv'


def scenes():
    shots = json.loads(VIEWS.read_text(encoding='utf8'))
    used = set()
    for section, title, cue, note in shots:
        view, *camera, kind = cue.split(',')
        if (not NAME.fullmatch(view) or view in used or len(camera) != 6
                or kind != 'water' or not all([section, title, note])):
            raise ValueError(f'Invalid or repeated cue {cue}')
        used.add(view)
    return shots


def folder(name):
    if not NAME.fullmatch(name):
        raise ValueError('Use letters and digits for the shoot name.')
    return HOME / name


def cues(shots):
    return ''.join(shot[2]+'\n' for shot in shots)


def photo(directory, cue):
    return directory / 'Saved/Shots/album' / (cue.split(',')[0]+'.png')


def verify(directory, shots):
    if (directory/'Saved/Views'/SHEET).read_text() != cues(shots):
        raise ValueError(f'Cameras have changed since capturing {directory.name}')
    for _, _, cue, _ in shots:
        filename = photo(directory, cue)
        with filename.open('rb') as image:
            magic, width, height = struct.unpack('>8s8xII', image.read(24))
        if magic != b'\x89PNG\r\n\x1a\n' or (width,height) != (1600,900):
            raise ValueError(f'Expected a 1600 by 900 frame at {filename}')


def shoot(args, shots, *, floors=False):
    if not LABEL.fullmatch(args.label):
        raise ValueError('Use a short revision name.')
    directory = folder(args.name)
    directory.mkdir(parents=True, exist_ok=False)
    plan = directory / 'Saved/Views'
    plan.mkdir(parents=True)
    (plan/SHEET).write_text(cues(shots))
    env = dict(os.environ, NIGHT_WIDTH='1600', NIGHT_HEIGHT='900')
    for key in ['NIGHT_MIXDOWN','NIGHT_LEVEL']:
        env.pop(key, None)
    command = [
        'bash', 'Tools/ue.sh', 'exercise', '-port=24932', '-NightSandbox', '-NoVSync', '-NoSound',
        '-NightProfile=album', '-NightCache=album', f'-UserDir={directory}/', '-NightOut=album',
        '-NightExercise=survey', '-NightViews=sunspire', '-NightStillFrames=40', '-NightHz=30',
        '-NightLimit=300', '-NightSeed=8179', '-NightStocked=8179', '-NightQuality=0'
    ]
    if floors:
        # The survey hides panels belonging to higher levels. Loose pickups
        # would remain suspended above the room in some views.
        command.remove('-NightStocked=8179')
        command.extend(['-NightFullTrim', '-NightFloorPlan'])
    subprocess.run(command, cwd=args.project.resolve(), env=env, check=True)
    verify(directory, shots)
    (directory/'revision.txt').write_text(args.label)
    print('Verified', len(shots), 'frames in', directory.name)


def data(kind, content):
    return 'data:'+kind+';base64,'+base64.b64encode(content).decode('ascii')


def encode(path):
    payload = subprocess.check_output(['cwebp', '-quiet', '-q', '85', '-m', '4',
                                       '-metadata', 'none', str(path), '-o', '-'])
    return data('image/webp', payload)


def bind(args, shots):
    earlier, later = folder(args.before), folder(args.after)
    if earlier == later:
        raise ValueError('Choose two different shoots.')
    for directory in [earlier, later]:
        verify(directory, shots)
    template = (TOOLS/'sunspire_album.html').read_text(encoding='utf8')
    for key, directory in [('__FROM__',earlier), ('__TO__',later)]:
        template = template.replace(key, html.escape((directory/'revision.txt').read_text()))
    for key, filename in [('__HEAD__','BarlowCondensed-ExtraBold.ttf'), ('__COPY__','Reef-Medium.ttf')]:
        template = template.replace(key, data('font/ttf', (ROOT/'Content/Type'/filename).read_bytes()))
    template = template.replace('__OFL__',html.escape((ROOT/'Content/Credits/Type.txt').read_text()))
    pairs = []
    for section, title, cue, note in shots:
        frame = photo(later, cue)
        pairs.append(dict(section=section, title=title, note=note, name=frame.stem,
                          left=encode(photo(earlier, cue)), right=encode(frame)))
    payload = json.dumps(pairs, ensure_ascii=False, indent=1).replace('<', r'\u003c')
    out = later/'Sunspire.html'
    out.write_text(template.replace('__PAIRS__',payload),encoding='utf8')
    print(len(pairs), 'matched views in', out, f'({out.stat().st_size/1e6:.2f} MB)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(required=True)
    capture = actions.add_parser('shoot')
    capture.add_argument('name')
    capture.add_argument('--project', type=Path, default=ROOT)
    capture.add_argument('--label', required=True)
    capture.set_defaults(run=shoot)
    build = actions.add_parser('bind')
    build.add_argument('before')
    build.add_argument('after')
    build.set_defaults(run=bind)
    options = parser.parse_args()
    options.run(options, scenes())
