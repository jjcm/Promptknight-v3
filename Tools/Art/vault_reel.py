"""Render two in-engine recordings of the same shield pickup and rail vault."""
import argparse
import csv
from pathlib import Path

from PIL import Image, ImageDraw
from ledge_reel import FOG, WHITE, PROOF, ROOT, ground, label
from outcrop_reel import TINTS, LEFT, SIZE, make


def take(path, name):
    with (path / 'travel.csv').open() as source:
        rows = list(csv.DictReader(source))
    assert len(list(path.glob("f??????.png"))) == len(rows) - 1
    assert abs(float(rows[-1]['seconds']) * 60 - len(rows) + 1) < .0001
    return path, name, rows


def reel(before, after):
    a, b = before[-1], after[-1]
    assert len(a) == len(b)
    assert all(l[k] == r[k] for l, r in zip(a, b) for k in ('x', 'y', 'z', 'pull', 'pitch'))
    assert any(int(r['hidden']) for r in a) and not any(int(r['hidden']) for r in b)
    assert sum(float(r['pull']) >= 0 for r in b) > 20
    n = len(b) - 1
    plate = Image.new('RGB', SIZE, '#0b1227')
    plate.paste(ground('Kiko   /   The shield and the rail'), (0, 0))
    draw = ImageDraw.Draw(plate)
    label(draw, 1883, 48, 'HALF SPEED', 24, FOG, 'bold', 'rm')
    for (path, name, rows), x, ink in zip((before, after), LEFT, TINTS):
        draw.rounded_rectangle((x, 94, x+912, 782), 20, '#18294b')
        draw.ellipse((x+24, 119, x+37, 132), fill=ink)
        label(draw, x+51, 126, name, 28, ink)
        label(draw, x+888, 126, 'UNREAL ENGINE', 21, FOG, 'regular', 'rm')
        label(draw, x+25, 726, 'Camera requests to hide Kiko', 24, WHITE, 'regular')
        label(draw, x+886, 724, f"{sum(int(r['hidden']) for r in rows)} frames", 40, ink, 'heavy', 'rm')
    label(draw, 37, 884, 'Same movement and camera input in both runs. The previous camera kept Kiko hidden for an extra 0.13 seconds.', 23, FOG, 'regular')
    marks = [(86, 'On the shield'), (226, 'Landing behind the rail')]
    for i in range(n):
        page = plate.copy()
        pen = ImageDraw.Draw(page)
        for (path, name, rows), x in zip((before, after), LEFT):
            with Image.open(path / f'f{i:06d}.png') as shot:
                assert shot.size == (1280,720)
                page.paste(shot.convert('RGB').resize((912,513),Image.Resampling.LANCZOS), (x,158))
        for k, title in marks:
            x = 38 + 1843*k/n
            label(pen, x, 810, title, 21, WHITE if abs(i-k)<28 else FOG, 'bold', 'mm')
            pen.line((x,827,x,846),fill=WHITE,width=2)
        pen.line((38,839,1881,839), fill='#384864', width=5)
        x=38+1843*i/n
        pen.line((38,839,x,839), fill=TINTS[1], width=5)
        pen.ellipse((x-7,832,x+7,846),fill=TINTS[1])
        if i in (86,226):
            page.save(PROOF/'Motors'/('Shield.jpg' if i==86 else 'Vault.jpg'),quality=94)
        yield page, 26 if i in (86,226) else 1


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--previous', default='vlold86')
    parser.add_argument('--current', default='vlnew86')
    args=parser.parse_args()
    old=take(ROOT/'Saved/QA/Look316/Saved/Shots'/args.previous, '0.3.16')
    new=take(ROOT/'Saved/Shots'/args.current, '0.3.17')
    make(PROOF/'Motors'/'Kiko.mp4', lambda _:reel(old,new), 1)
