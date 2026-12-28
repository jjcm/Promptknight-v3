"""Matched motion-lab close-ups of the moving weapon mounts."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from argparse import ArgumentParser
from PIL import Image
import json

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parents[1]
PROOF = ROOT/'Proof'
OUTPUT = PROOF/'Mounts'
PLATES = ROOT/'Saved/Plates'

ACTORS = (
    ('spike','Spike Cap','The green fin can hide the base of the arm. Switch to the rear angle to see the pivot on the skin and the cuff on the hammer.'),
    ('dash','Dash','The bearing follows the chest under the saddlebag. Follow the turquoise cuff as it turns with the weapon.'),
    ('pixel','Pixel Jet','The support comes out of the side of the arcade cabinet. Look under the grip for the end of the sliding steel rod.'),
    ('cobra','Viper Ring','Look inside the hood to see where the arm joins the neck. The two gold collars keep their shape as the arm extends.'),
    ('scarab','Glimmer Courier','This mount rises vertically from the shell. The shorter gun cuff leaves room for the magazine to slide free.'),
    ('dash2','Dash · Meshy','A second corgi mesh gives the same fitting code a different chest and saddle. Compare the position of the bearing with Dash.'),
)
STEPS = (('swing','Hammer',0,[.07,.27,.53,.85]),
         ('aim_rifle','Rifle',2,[.45,.56,.74,.95]),
         ('reload_smg','SMG',1,[.62,.77,1.,1.15]))
ANGLES = ((28,13,'front'),(86,4,'side'),(135,18,'rear'),(53,-9,'low'))
NAMES = ('pee55d0e59a78ef3a1c05214bcac2cbf3','dash','guest_cabinet','guest_viper',
         'guest_scarab','guest_mango','dash_meshy')


def plan():
    cuts=[]
    for key in NAMES:
        for clip,_,gun,times in STEPS:
            for (angle,pitch,_),at in zip(ANGLES,times,strict=True):
                cuts.append(dict(actor=key,clip=clip,at=at,gun=gun,angle=angle,pitch=pitch,
                                 zoom=.93,view="clean_grip",count=1,warmup=4 if cuts else 48))
    return cuts


def save(job):
    index, key, folders = job
    for side,folder in zip('ab',folders,strict=True):
        with Image.open(folder/f'{index:06d}.png') as pic:
            assert pic.size==(960,540)
            color=pic.convert('RGB')
            color.save(OUTPUT/f'{key}-{side}.webp',quality=96,method=5)
            if side=='b':
                color.resize((288,162),Image.Resampling.LANCZOS).save(OUTPUT/f'{key}.webp',quality=88)


def publish(names):
    folders=[PLATES/k for k in names]
    a,b=[(p/'cues.txt').read_text() for p in folders]
    assert a==b
    rows=[s.split() for s in a.splitlines() if s.split()[8]!='-1']
    for index,(row,cut) in enumerate(zip(rows,plan(),strict=True)):
        assert row[:3]==[cut['actor'],cut['clip'],cut['view']]
        assert float(row[3])==cut['at'] and float(row[4])==cut['angle']
        assert float(row[5])==cut['pitch'] and float(row[6])==cut['zoom']
        assert int(row[7])==cut['gun'] and int(row[8])==index
    for folder in folders:
        log=(folder/'take.log').read_text(errors='replace')
        assert all('Dressed '+actor+' with ' in log for actor in NAMES)
        assert 'LogTemp: Error:' not in log and 'Fatal error' not in log
    OUTPUT.mkdir(exist_ok=True)
    groups=[]
    jobs=[]
    # The human performer in the sixth block is a control with no saddle.
    for (code,title,caption),block in zip(ACTORS,(0,1,2,3,4,6),strict=True):
        views=[]
        for step,(_,name,_,times) in enumerate(STEPS):
            for i,(_,_,direction) in enumerate(ANGLES):
                key=f'{code}_{name.lower()}_{direction}'
                views.append([key,f"{name} · {direction} · {times[i]:.2f} s"])
                jobs.append((12*block+4*step+i,key,folders))
        groups.append(dict(name=title,notes=caption,views=views,geometry=[],kind=-3))
    with ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(save,jobs))
    html=(TOOLS/'carving.html').read_text()
    html=html[:html.index('<p>Paired Unreal')] + (
        '<p>Matched Unreal captures at 960 × 540. Each pair uses the same rig, pose, time and camera. '
        'The camera follows the attachment through the swing. Use the arrows to change views.</p>\n'
    ) + html[html.index('</footer>'):]
    html=(html.replace('Carving/','Mounts/').replace('Carving folder','Mounts folder')
          .replace('Island carvings','Weapon mounts').replace('Lookouts.html">Island guide',
          'Validation/Timing/SpikeCap/Runtime.mp4">Watch Spike Cap')
          .replace('Rooms.html">Floor plans','Capture.html">Motion library')
          .replace('location"','skin"').replace('"Location"','"Skin"'))
    js=(TOOLS/'carving.js').read_text().replace('Carving/','Mounts/').replace('Island carvings','Weapon mounts')
    js=js.replace("return 'Equipment'","return 'Choose a skin'")
    (OUTPUT/'viewer.js').write_text(js)
    (PROOF/'Mounts.html').write_text(html.replace('__WORKS__',json.dumps(groups,ensure_ascii=False)))
    (PROOF/'Validation/Island/Mounts.json').write_text(json.dumps(groups,ensure_ascii=False,indent=2)+'\n')
    print(len(jobs),'pairs',flush=True)


if __name__ == '__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--plan',type=Path)
    parser.add_argument('--sets',nargs=2,default=['cuff317a','cuff318a'])
    args=parser.parse_args()
    if args.plan:
        args.plan.write_text(json.dumps(plan(),indent=2)+'\n')
    else:
        publish(args.sets)
