"""A portable cutaway and 60-room walkthrough of the actual playable hotel.

Run after building the editor from the same revision. Uses the same private
sandbox, 1600x900 cameras and WebP encoder as sunspire_album.py.
    python3 Tools/Art/sunspire_guide.py shoot guest01 --label test
    python3 Tools/Art/sunspire_guide.py bind guest01
"""
import argparse
import html
import json
import math
import re
from pathlib import Path

import sunspire_album as album


def camera(name, eye, aim, fov):
    x, y, z = eye
    dx, dy, dz = (a-b for a, b in zip(aim, eye))
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    return f'{name},{91500+x},{40125+y},{7859+z},{pitch:.4f},{yaw:.4f},{fov},water'


def guide():
    # Cross-reference GuestFloor, RoomType and SuiteDoor in NightSkyhotel.
    types = ['Bedroom', 'Library', 'Concierge', 'Kitchen', 'Café', 'Music salon', 'Bath', 'Study']
    shots, floors = [], []
    for level in range(12):
        number, base = level+1, 380*level
        deck = f'Deck{number:02}'
        title = {1:'Lobby', 12:'Roof'}.get(number, f'Floor {number}')
        stops = []
        floors.append(dict(number=number, deck=deck, title=title, stops=stops))

        def take(key, eye, aim, lens):
            shots.append((title, key, camera(key, eye, aim, lens), title))

        def stop(name, label, xy, eye, aim, lens, room=None):
            take(name, eye, aim, lens)
            # Plan camera looks straight down with game north (+X) at right and east (+Y) below.
            span = 2*11680*math.tan(math.radians(16))
            fraction = (50+100*xy[0]/span, 50+100*xy[1]/(span*9/16))
            stops.append(dict(key=name, label=label, room=room,
                              point=[round(n, 2) for n in fraction]))

        take(deck+'Plan', (0, 1, base+11680), (0, 0, base), 32)
        take(deck+'West', (-2532, 10442, base+8469), (0, 0, base+29), 30)
        if level == 11:
            stop('Pool', 'Pool', (0,-888), (-66,-489,4346), (24,-912,4258), 77)
            stop('Bar', 'Sky bar', (0,951), (-316,577,4344), (65,963,4306), 71)
            stop('Clock', 'Clock tower', (0,0), (970,-1001,4339), (0,0,4671), 77)
            stop('Meridian', 'Inlay', (1230,0), (1163,293,4439), (584,108,4180), 77)
            continue
        bays = 3 if level < 8 else 2
        for index in range(bays):
            x = (2*index+1-bays)*430
            mirror = 1 if index%2 == 0 else -1
            for side in (-1, 1):
                room = 100*number + 2*index + (2 if side>0 else 1)
                kind = (5*level+2*index+int(side>0))%len(types)
                stop(f'Suite{room}', types[kind], (x, side*790),
                     (x-20*mirror, side*331, base+164),
                     (x+55*mirror, side*945, base+120), 89, room)
        if 1 <= level <= 8:
            # Mirrored approaches frame the two times of day. The
            # picture on each backplate belongs to the outside sign.
            stop(f'Stairs{number}', 'South · Dusk', (-2100,0),
                 (-2080,61,base+346), (-2520,0,base+337), 82)
            stop(f'Landing{number}', 'North · Dawn', (2100,0),
                 (2080,-61,base+346), (2520,0,base+337), 82)
        else:
            stop(f'Stairs{number}', 'South stairs', (-2100,0),
                 (-1412,-190,base+159), (-2200,-180,base+246), 70)
            stop(f'Landing{number}', 'North turn', (2100,0),
                 (2167,-170,base+337), (2520,-50,base+228), 86)
        if level == 0:
            stop('Herons', 'Herons', (1990,-1090), (1660,-485,123), (1955,-1048,113), 74)
            stop('Desk', 'Check-in', (1960,855), (1460,649,149), (1516,1153,147), 68)
    # Always render plates first. The first interior must restore the full building.
    shots.sort(key=lambda shot: not shot[1].startswith('Deck'))
    if len({shot[1] for shot in shots}) != len(shots):
        raise ValueError('Repeated camera')
    return shots, floors


def check_cuts(directory, shots):
    # A conventional album and a cutaway have the same output dimensions.
    # Detect stale game modules or a missing offscreen flag before binding.
    log = (directory / 'Saved/Logs/PromptsNight.log').read_text(errors='replace')
    pattern = r'Sunspire section (\w+)\. (\d+) visible, (\d+) hidden'
    sections = {key:(int(on),int(off)) for key, on, off in re.findall(pattern, log)}
    if set(sections) != {view[1] for view in shots}:
        raise ValueError('Expected the floor survey to run on every view')
    totals = {a+b for a, b in sections.values()}
    if len(totals) != 1:
        raise ValueError('The panel count changed during the shoot')
    previous = 0
    for number in range(1, 13):
        prefix = f'Deck{number:02}'
        on, off = sections[prefix+'Plan']
        if on <= previous or sections[prefix+'West'] != (on, off):
            raise ValueError(f'Invalid section on {prefix}')
        previous = on
    if any(off for key, (_, off) in sections.items() if not key.startswith('Deck') or key.startswith('Deck12')):
        raise ValueError('Some upper floors did not reappear for the interior or roof')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['shoot', 'bind'])
    parser.add_argument('name')
    parser.add_argument('--label', default='local')
    args = parser.parse_args()
    shots, floors = guide()
    if args.action == 'shoot':
        args.project = album.ROOT
        album.shoot(args, shots, floors=True)
        check_cuts(album.folder(args.name), shots)
        return

    directory = album.folder(args.name)
    album.verify(directory, shots)
    check_cuts(directory, shots)
    template = Path(__file__).with_suffix('.html').read_text(encoding='utf8')
    for key, filename in [('__HEAD__','BarlowCondensed-ExtraBold.ttf'), ('__COPY__','Reef-Medium.ttf')]:
        template = template.replace(key, album.data('font/ttf', (album.ROOT/'Content/Type'/filename).read_bytes()))
    template = template.replace('__OFL__', html.escape((album.ROOT/'Content/Credits/Type.txt').read_text()))
    template = template.replace('__REV__', html.escape((directory/'revision.txt').read_text()))
    images = {name: album.encode(album.photo(directory, cue)) for _, name, cue, _ in shots}
    out = directory/'GrandSunspire.html'
    out.write_text(template.replace('__FLOORS__', json.dumps(floors)).replace('__VIEWS__', json.dumps(images)),
                   encoding='utf8')
    print(len(images), 'cameras in', out, f'({out.stat().st_size/1e6:.2f} MB)')


if __name__ == '__main__':
    main()
