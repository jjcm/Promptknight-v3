"""Ground-level inspection passes for the rim, river slot and two sides of Wrung Arch."""
from collections.abc import Iterator
from math import cos, sin, radians
from commissions import plot, crew, details
from subjects import camera, root


def views() -> Iterator[str]:
    for shot in (*crew(), *details()):
        if shot.startswith(("strand_", "braid_")):
            yield shot

    site = plot(54)
    # Same heading as a player under the west rim, looking 67 degrees from north.
    for i, (x, edge) in enumerate([(180, 1650), (-230, 1840), (-640, 1870), (-940, 1870),
                                  (-1200, 1810), (-1440, 1700), (-1650, 1560), (-1860, 1430),
                                  (-2040, 1220), (-2190, 1060), (-2340, 900)]):
        for name, distance, pitch in [('Foot', 490, 29), ('Wall', 940, 25)]:
            line = camera(f'{name}{i:02}', site, (x, edge+distance, 175), (x, edge, 175), 78)
            key, u, v = line.split(',')[:3]
            yield f'{key},{u},{v},175,{pitch},67,78'
    for i, (x, y) in enumerate([(500, 0), (170, 0), (-290, 90), (-650, 200),
                                (-1120, 305), (-1660, 90), (-2100, -270)]):
        for side, name in [(-1, 'South'), (1, 'North')]:
            yield camera(f'{name}{i}', site, (x, y, 159), (x-135, y+405*side, 393), 84)
    for i in range(12):
        angle = radians(i*30+12)
        yield camera(f'Ridge{i:02}', site, (5360*cos(angle), 5360*sin(angle), 1880),
                     (-150, 0, 1220), 77)


if __name__ == '__main__':
    folder = root/'Saved'/'Views'
    folder.mkdir(parents=True, exist_ok=True)
    rows = list(views())
    assert len(rows) == len({line.split(',')[0] for line in rows})
    (folder/'wrung.csv').write_text('\n'.join(rows)+'\n')
    print(f'Wrote {len(rows)} Wrung Arch cameras')
