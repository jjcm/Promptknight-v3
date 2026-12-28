"""Check identical source geometry and footage before pairing Unreal captures."""
from pathlib import Path
import argparse
import hashlib
import json

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from night_bundle import bundle
from hand_replay import ROOT

def describe(v):
    return hashlib.sha256(v).hexdigest()


def study(cache,plates,stem):
    actors=json.loads((cache/'pair.json').read_text())
    assert len(actors)==2 and len({r['film'] for r in actors})==1
    plan=json.loads((cache/'plan.json').read_text())
    assert len(plan)==28
    checked=[]
    for k,a in enumerate(actors):
        geo={}
        key,n,bones,tracks,*_=bundle(cache/'Skins'/(a['actor']+'.pns'),mesh=geo)
        assert key==a['actor'] and (n,len(bones),len(tracks))==(a['vertices'],a['joints'],a['tracks'])
        checked.append({f:describe(geo[f].tobytes()) for f in ('points','triangles')})
    assert checked[0]==checked[1]
    record=dict(geometry=checked[0],match=actors[0]['film'],views=[])
    sheet=Image.new('RGB',(1472,1594),'#0a192c')
    pen=ImageDraw.Draw(sheet)
    def label(x,y,s,size=22,c='#e4ecfc',face='Reef-Bold',anchor='ls'):
        font=ImageFont.truetype(str(ROOT/'Content/Type'/(face+'.ttf')),size)
        pen.text((x,y),s,font=font,fill=c,anchor=anchor)
    mint,blue,gold='#74e0cc','#abc6e2','#ffcb86'
    label(48,53,'PROMPTKNIGHT    /    MOTION STUDIES      •      03',19,mint)
    label(1424,53,'TRELLIS.2     /     UNREAL ENGINE',19,blue,anchor='rs')
    label(45,138,'TANGERINE TAIL',84,'white','BarlowCondensed-ExtraBold')
    label(1424,132,f"{actors[0]['vertices']:,} vertices    /    {actors[0]['tracks']} tracks",25,blue,anchor='rs')
    for k,a in enumerate(actors):
        x=48+698*k
        label(x,202,f"{a['joints']} JOINTS",32,gold if k==0 else mint,'BarlowCondensed-ExtraBold')
        label(x+137,202,'Original rig' if not k else 'Articulated fingers',22)
    for j,(frame,caption) in enumerate([(0,'Hammer strike   /   contact'),(1,'Hammer strike   /   wind-up'),(7,'Rifle   /   support hand')]):
        y=226+j*423
        entry=dict(view=caption,hashes=[])
        for k in range(2):
            index=14*k+frame
            p=plan[index]
            note={i:p[i]for i in ('angle','clip','at','gun','pitch','view','zoom')}
            if k==0:entry['settings']=note
            assert entry['settings']==note
            src=plates/('%06d.png'%index)
            entry['hashes'].append(describe(src.read_bytes()))
            with Image.open(src)as im:
                assert im.width*9==im.height*16
                shot=im.convert('RGB').resize((678,381),Image.Resampling.LANCZOS)
                sheet.paste(shot,(48+698*k,y))
        label(48,y+409,caption,19,blue)
        label(1424,y+409,'0'+str(j+1),19,blue,anchor='rs')
        record['views'].append(entry)
    label(48,1540,'Both rigs use the same mesh and source footage. Each pair shows the same camera and action time.',21,blue,'Reef-Medium')
    stem.parent.mkdir(exist_ok=True,parents=True)
    sheet.save(stem.with_suffix('.jpg'),quality=96,subsampling=0)
    record['actors']=actors
    stem.with_suffix('.json').write_text(json.dumps(record,indent=2)+'\n')
    print(stem.with_suffix('.jpg'))

if __name__=='__main__':
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument('cache')
    args.add_argument('plates')
    args.add_argument('--target',type=Path,default=ROOT/'Proof/Validation/Rigs/Tangerine')
    opt=args.parse_args()
    study(ROOT/'Saved/QA'/opt.cache,ROOT/'Saved/Plates'/opt.plates,opt.target)
