"""Return to the west approach and survey the ridges above Maple Quarry."""
from math import cos, sin, radians
from commissions import plot
from subjects import camera, root


def views():
    lot = plot(53, 0)
    for i, heading in enumerate((41, 49, 56, 63, 71)):
        a = radians(heading) - lot[4]
        for name, distance, height, target, fov in [
            ('Approach', 7200, 216, 1160, 82), ('Face', 4350, 166, 1090, 77),
            ('Spire', 5100, 1750, 1800, 53), ('Crest', 3150, 2970, 2110, 68)
        ]:
            eye = (-distance*cos(a), -distance*sin(a), height)
            yield camera(name + str(i), lot, eye, (0, 0, target), fov)
    for i in range(16):
        a = radians(i*22.5)
        for name, dist, height, target, fov in [
            ('Apron', 3660, 190, 880, 86), ('Crown', 5280, 3110, 1210, 72),
            ('Pass', 4590, 720, 610, 67)
        ]:
            yield camera(f'{name}{i:02}', lot, (dist*cos(a), dist*sin(a), height), (0, 0, target), fov)
    yield camera('Top', lot, (10, 0, 6700), (0, 0, 930), 75)


if __name__ == '__main__':
    target = root/'Saved'/'Views'
    target.mkdir(parents=True, exist_ok=True)
    rows = list(views())
    assert len({row.split(',')[0] for row in rows}) == len(rows)
    (target/'maple.csv').write_text('\n'.join(rows)+'\n')
    print(f'Wrote {len(rows)} Maple Quarry cameras')
