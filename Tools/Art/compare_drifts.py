"""Build a portable, offline before/after view from two Unreal surveys."""
import argparse
import base64
import csv
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SHOTS = (("PaintLowDrifts", "Temple road"), ("PaintLowRemnants", "Last patches"),
         ("Paintsnow01", "Overhead"))


def embed(path, mime):
    return 'data:' + mime + ';base64,' + base64.b64encode(path.read_bytes()).decode()


def shots(folder):
    [survey] = (folder / 'Saved/Views').glob('*.csv')
    with survey.open() as stream:
        settings = {k: tuple(map(float, v[:6])) for k, *v in csv.reader(stream)
                    if k in dict(SHOTS)}
    root = folder / 'Saved/Shots' / folder.name
    return settings, root


def render(before, after):
    old, left = shots(before)
    fresh, right = shots(after)
    frames, buttons = [], []
    for index, (shot, title) in enumerate(SHOTS):
        if old[shot] != fresh[shot]:
            raise ValueError('Survey cameras must match')
        a, b = (embed(p / (shot + '.png'), 'image/png') for p in (left, right))
        frames.append(f'<div class="view" id="v{index}"{"" if index == 0 else " hidden"}>'
                      f'<img alt="{title} with raised banks" src="{b}">'
                      f'<img class="old" alt="{title} with flat snow" src="{a}"></div>')
        buttons.append(f'<button type="button" aria-pressed="{"true" if index == 0 else "false"}" '
                       f'aria-controls="v{index}">{title}</button>')
    template = Path(__file__).with_suffix('.html').read_text()
    return (template.replace('BARLOW_FILE', embed(ROOT / 'Content/Type/BarlowCondensed-ExtraBold.ttf', 'font/ttf'))
            .replace('REEF_FILE', embed(ROOT / 'Content/Type/Reef-Medium.ttf', 'font/ttf'))
            .replace('BADGE_FILE', embed(ROOT / 'Server/site/assets/Brand.png', 'image/png'))
            .replace('VIEWS_HERE', ''.join(frames)).replace('BUTTONS_HERE', ''.join(buttons)))


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('before', type=Path)
    cli.add_argument('after', type=Path)
    cli.add_argument('--output', type=Path, default=ROOT / 'Proof/Drifts.html')
    job = cli.parse_args()
    page = render(job.before, job.after)
    job.output.parent.mkdir(parents=True, exist_ok=True)
    job.output.write_text(page)
