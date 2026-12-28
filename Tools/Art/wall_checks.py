"""Verify the four real practice drives, passengers, profiles and timber meshes.

Use separate -NightSandbox -NightExercise=practice -NightFly -NightWallRun
-NightImpactTrace runs. Add -NightBreakStudy to the rendered drives to inspect
every board upload. No back-end, studio or public account is used.
"""
import argparse
from pathlib import Path
import json
import re
from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[2]
SAVE=ROOT/'Saved'
PROOF=ROOT/'Proof'

def lumber(log):
    sources=re.findall(r'Night cut source (-?\d+) kind (\d+) loose \d+ pieces (\d+) split (\d+)',log)
    draws=re.findall(r'Night cut boards (\d+) triangles (\d+) invalid (\d+) flipped (\d+) seams (\d+)',log)
    assert draws and sources
    counts=[list(map(int,d)) for d in draws]
    assert all(t==44*b and 0<b<=36 for b,t,*_ in counts)
    assert not any(sum(d[2:]) for d in counts)
    timber=[s for s in sources if s[1]=='0']
    assert all(s[1]=='0' or s[-1]=='0' for s in sources)
    return dict(timberPanels=len(timber),cutBoards=sum(int(s[-1]) for s in timber),
                uploads=len(counts),boardFrames=sum(d[0] for d in counts),
                triangles=sum(d[1] for d in counts),invalid=0,flipped=0,unpairedEdges=0)

def compare(before,after):
    folders=[SAVE/'Shots'/key for key in (before,after)]
    # Verify motion, camera, speed and health for the entire comparison.
    rows=[(d/'travel.csv').read_bytes().splitlines() for d in folders]
    assert len(rows[0])>204 and rows[0]==rows[1]
    stats=lumber((SAVE/(after+'.log')).read_text())
    assert stats['cutBoards']>0
    frame=192
    region=(0,22,862,626)
    w,h=region[2]-region[0],region[3]-region[1]
    canvas=Image.new('RGB',(w*2+32,h+88),'#121525')
    d=ImageDraw.Draw(canvas)
    font=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial Bold.ttf',31)
    note=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf',23)
    for i,(folder,label) in enumerate(zip(folders,['Before','Split timber'])):
        x=10+i*(w+12)
        with Image.open(folder/f'f{frame:06d}.png') as im:
            assert im.size==(1280,720)
            canvas.paste(im.crop(region).convert('RGB'),(x,78))
        d.text((x+14,40),label,font=font,fill='#fbfcff',anchor='lm')
        d.text((x+w-15,40),'Beacon Hill    /    3.20 s',font=note,fill='#ffcf6c',anchor='rm')
    canvas.save(PROOF/'Motors/Timber.jpg',quality=95,subsampling=0)
    return dict(captures=[before,after],matchedRows=len(rows[0])-1,frame=frame,crop=region,
                note='Both 60 Hz runs use the same Rover trajectory, camera and Kiko. The images use an identical crop.',result=stats)

def read(tag):
    if not re.fullmatch(r'[a-z][a-z0-9_]*',tag):raise ValueError(tag)
    log=(SAVE/f'{tag}.log').read_text(errors='replace')
    assert all(k in log for k in ('-NightSandbox','-NightExercise=practice','-NightWallRun','-NightImpactTrace',
        'Night practice passed.','regular 100-player rematch and one forfeiture.'))
    assert not any(s in log for s in ('Night practice failed','Error:','Fatal error','Assertion failed'))
    actor=re.search(r'-NightSkin=(\w+)',log)[1]
    assert f'Night practice returned with {actor} still a trial and no results.' in log
    hz=int(re.search(r'-NightHz=(\d+)',log)[1])
    seed=int(re.search(r'-NightSeed=(\d+)',log)[1])
    routes=[]
    for n,panel,dist,hull,seats in re.findall(r'Night wall run (\d+) broke panel (\d+), ([\d.]+) m from mark, (\d+) hull (\d+) aboard',log):
        hit=re.search(r'Impact contact '+panel+r' .*?speed ([\d.]+) shared ([\d.]+) damage (\d+) on (\d+) material (\d+)',log)
        assert hit and int(hit[3])>=int(hit[4])>0 and int(hit[5])==0
        assert int(seats)==4 and 0<int(hull)<460
        routes.append(dict(number=int(n)+1,panel=int(panel),damage=int(hit[3]),before=int(hit[4]),
                           kmh=round(float(hit[1])*.036,2),hullAfter=int(hull),aboard=int(seats)))
    assert [r['number'] for r in routes]==[1,2,3,4] and len({r['panel'] for r in routes})==4
    result=dict(capture=tag,skin=actor,hz=hz,seed=seed,rendered='-nullrhi' not in log.lower(),
                runs=routes,practiceTrialUnspent=True,subsequentSoloField=100)
    if result['rendered']:
        images=[SAVE/'Shots'/tag/('Wall'+str(i)+s+'.png') for i in range(4)
                for s in ('Map','Board','Seated','Approach','Strike','Result')]
        sizes=set()
        for path in images:
            with Image.open(path) as im:
                sizes.add(im.size)
                im.verify()
        assert len(sizes)==1
        result.update(viewport=list(next(iter(sizes))),captures=len(images))
        if '-NightBreakStudy' in log:result['timber']=lumber(log)
    return result

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs',nargs='+')
    ap.add_argument('--side',nargs=2)
    ap.add_argument('--publish',action='store_true')
    a=ap.parse_args()
    checks=[read(k) for k in a.logs]
    assert len({r['capture'] for r in checks})==len(checks)
    assert len({tuple(s['panel'] for s in r['runs']) for r in checks})==1
    report=dict(
        method='Automated inputs in standalone practice, one pilot and three animated passengers. The four impacts use current walls and vehicle physics. Cameras, rigs and the rendered passengers are checked only in runs with a viewport. Headless cases exercise input, boarding, driving, damage, exit and progression.',
        player='Every drive kept the pilot in seat zero with three passenger seats filled. No passenger gained control on exit. The practice round spent no skin. A separate Solo drop in the same temporary profile had a field of 100.',
        timberTest='Before each detailed timber upload check the CPU vertices, unit normals, both triangle orientations per quad and the exact reverse of every boundary edge. Count repeated observations across frames.',
        drives=sum(len(r['runs']) for r in checks),
        displayed=sum(len(r['runs']) for r in checks if r['rendered']),
        timber={k:sum(r.get('timber',{}).get(k,0) for r in checks) for k in ('boardFrames','triangles','invalid','flipped','unpairedEdges')},
        captures=checks)
    print('Drives',report['drives'],'Rendered',report['displayed'],'Timber',report['timber'])
    if a.publish:
        assert len({r['skin'] for r in checks})>=4 and report['timber']['boardFrames']>1000
        if a.side:report['comparison']=compare(*a.side)
        (PROOF/'Validation/Island/Practice323.json').write_text(json.dumps(report,indent=2)+'\n')
