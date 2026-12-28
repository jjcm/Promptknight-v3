"""Check each completed synthetic rig against the two native coverage grids.

Read a Mac Development -NightBalance -NightFocusTrials log and its cast.
Keep the resulting study private. No player files or account data are used.
"""
import argparse
import csv
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
from actor_reel import ROOT, directory, study, ready, digest

LABELS = dict(fridge='Refrigerator', grandma='Grandma', mantis='Praying mantis')
INK, LINE, PAPER = '#10162f', '#344369', '#fffcef'
SOFT, BODY, CRIT = '#adbfdd', '#62e1f9', '#ddfd42'
S = 2


def read_csv(path):
    with path.open(encoding='utf8') as f:
        return list(csv.DictReader(f))


def record(study_dir, slot, path, table, subject):
    candidates = [name for name in study.cases() if slot.startswith(name)]
    if len(candidates) != 1:
        raise ValueError('Unrecognized test character')
    name = candidates[0]
    selected, key, _, sha = ready(study_dir, name + '+' + slot[len(name):])
    if (selected != slot or subject != dict(actor=key, sha256=sha) or
            digest(path / 'QA/stage/Skins' / (key + '.pns')) != sha):
        raise ValueError('Rebuild the audit with the current movement package')
    row = table[key]
    base = path / 'FocusSamples' / key
    raw = read_csv(base.with_suffix('.csv'))
    p = [v for v in raw if v['aim'] == 'anchor' and v['sigma_cm'] == '12']
    if len(raw) != 24*12*15 or len(p) != 288 or len({(v['pose'], v['yaw_deg']) for v in p}) != 288:
        raise ValueError('Missing or duplicate coverage tests')
    masks = np.fromfile(base.with_suffix('.masks'), dtype='u1').reshape(288,176,176)
    px = np.array([float(v['cm_per_pixel']) for v in p])
    if np.max(masks) > 2 or not np.all(px > 0):
        raise ValueError('Invalid projection')
    result = dict(name=name, anchor_misses=sum(v['axis']=='miss' for v in p), views=len(p))
    for side, field, factor, label, tolerance in (
        ('body', 'body_cm2', 'body_mult', 1, 2.5), ('critical','head_cm2','crit_mult', 2, 5.)):
        from_pixels = (masks == label).sum(axis=(1,2))*px**2
        recorded = np.asarray([float(v[field]) for v in p])
        dense = float(row['dense_'+field])
        average = float(row[field])
        error = 100*abs(average/dense-1.)
        if (not np.allclose(from_pixels, recorded, rtol=0, atol=.008) or
                abs(from_pixels.mean()-average) > .012 or not 0 < average or not error <= tolerance):
            raise ValueError(name + ' coverage differs between grids or pixel counts')
        result[side] = dict(cm2=average, multiplier=float(row[factor]), dense_cm2=dense,
                            error_pct=round(error,4), hidden_views=int(np.count_nonzero(from_pixels == 0)))
    if result['critical']['multiplier'] + 1.e-6 < 1.05*result['body']['multiplier']:
        raise ValueError('Critical must carry a premium')
    # A three-quarter view. Use the physical pixel sizes for a common scale.
    i = 8
    if int(p[i]['pose']) != 0 or float(p[i]['yaw_deg']) != 240:
        raise ValueError('Unexpected layout in the idle view')
    return result, masks[i,::-1], float(px[i])


def subjects(study_dir, inputs):
    seen = set()
    for source in inputs:
        test, cast = source.split('+')
        path = directory(test)
        log = (path / 'areas.log').read_text(errors='replace')
        if ('Damage checks. Physical units 1, 9409 combinations 1.' not in log or
                'Damage checks completed' not in log or 'Night check completed OK' not in log):
            raise ValueError('Missing native calibration or failed tests')
        table = {r['skin']:r for r in read_csv(path / 'Saved/areas.csv')}
        bench = json.loads((directory(cast)/'cut.json').read_bytes())
        for slot, actor in bench['actors'].items():
            row = record(study_dir, slot, path / 'Saved', table, actor)
            if row[0]['name'] in seen:
                raise ValueError('Repeated character')
            seen.add(row[0]['name'])
            yield row


def sheet(items, dest):
    rows = (len(items)+2)//3
    w, h = 1560, 232 + rows*347 + 140
    image = Image.new('RGB', (w*S,h*S), INK)
    draw = ImageDraw.Draw(image)
    typeface = ROOT/'Content/Type'
    fonts = {}
    def put(x, y, value, size=22, color=PAPER, bold=False, side='lm'):
        font = 'BarlowCondensed-ExtraBold.ttf' if bold else 'Reef-Medium.ttf'
        if (font,size) not in fonts:
            fonts[font,size] = ImageFont.truetype(str(typeface/font), size*S)
        draw.text((x*S, y*S), value, color, fonts[font,size], anchor=side)
    def line(x, y, xx, yy, shade=LINE):
        draw.line((x*S, y*S, xx*S, yy*S), shade, S)
    put(53, 51, 'PROMPTKNIGHT', 36, CRIT, True)
    put(w-55, 52, 'UNREAL   /   COMBAT TEST', 24, SOFT, True, 'rm')
    put(50, 124, 'HIT ZONES', 95, PAPER, True)
    put(54, 196, 'Larger targets take less damage. Each body and head is measured separately.', 24, SOFT)
    put(w-55, 118, '288 VIEWS PER SKIN', 40, PAPER, True, 'rm')
    put(w-55, 163, '24 poses × 12 camera angles', 20, SOFT, False, 'rm')
    line(54, 232, w-54, 232)
    cell_w, cell_h = 484, 347
    scale = min(1.27, 243/max(px*176 for _,_,px in items))
    for k, (row, pixels, px) in enumerate(items):
        y = 232 + cell_h * (k//3)
        x = 54 + cell_w * (k%3)
        if k%3:line(x,y+22,x,y+cell_h-22)
        if k%3 == 0:line(54,y+cell_h,w-54,y+cell_h)
        put(x+24, y+43, f'{k+1:02d}', 25, SOFT, True)
        put(x+68, y+41, LABELS.get(row['name'],row['name']).upper(), 38, PAPER, True)
        xo, yo = x+144, y+316
        width = int(176*px*scale*S)
        for gap in range(0,191,50):
            line(x+26,yo-scale*gap,x+261,yo-scale*gap,LINE if not gap else '#202a4a')
        # Position the feet on the same line. Keep holes in the mask clear.
        bottom = np.where(pixels != 0)[0].max()+1
        for group,color in ((1,BODY),(2,CRIT)):
            mask = Image.fromarray(((pixels==group)*255).astype('u1'))
            mask = mask.resize((width,width), Image.Resampling.NEAREST)
            image.paste(color,(round(xo*S-width/2),round(yo*S-bottom*width/176),
                               round(xo*S-width/2)+width,round(yo*S-bottom*width/176)+width),mask)
        for i,(part,color) in enumerate([('body',BODY),('critical',CRIT)]):
            point=row[part]
            left,top=x+287,y+99+i*124
            put(left,top,part.upper(),23,color,True)
            put(left-1,top+44,f"{point['multiplier']:.2f}×",52,PAPER,True)
            put(left,top+85,f"{point['cm2']:,.0f} cm²",19,SOFT)
    put(55,h-90,'Cyan shows body hits. Lime shows critical hits. Both multipliers apply to base weapon damage.',22)
    put(55,h-49,'Silhouettes use the same scale. The numbers include turns, jumps, crouches and weapon poses.',20,SOFT)
    image.resize((w,h),Image.Resampling.LANCZOS).save(dest)


if __name__ == '__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('study', type=Path)
    ap.add_argument('pairs', nargs='+', help='Area audit tag + podium tag joined by a plus')
    ap.add_argument('--out', type=Path, required=True)
    args=ap.parse_args()
    records=list(subjects(study.private(args.study.resolve(strict=True)), args.pairs))
    records.sort(key=lambda el:-el[0]['body']['cm2'])
    output=args.out
    if output.with_suffix('.png').exists() or output.with_suffix('.json').exists():
        raise ValueError('Choose a fresh output name')
    summary=dict(grid=176,dense_grid=352,poses=24,views=12,dense_views=24,skins=[r[0] for r in records])
    sheet(records,output.with_suffix('.png'))
    output.with_suffix('.json').write_text(json.dumps(summary, allow_nan=False, indent=2)+'\n')
    print('Total views',len(records)*288, 'body aim misses',sum(r[0]['anchor_misses'] for r in records))
