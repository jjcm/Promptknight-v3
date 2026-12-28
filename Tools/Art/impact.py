"""Publish the exact depth-labelled measurement rasters and their projected aim points.
The page is standalone and does not require an HTTP server.
"""
import base64,csv,io,json,re
from pathlib import Path
from PIL import Image
import numpy as np
from balance import HERE,samples
from measure import PROOF,ROOT,REPORTS,NOTES,digest,read
from focus import AIMS

def build():
    stage=ROOT/'Saved/FocusSamples'
    study=read(REPORTS/'Focus.json')
    guest=samples()
    cpp=(ROOT/'Source/PromptsNight/NightBalance.cpp').read_text()
    grid=int(re.search(r'Grid=(\d+)',(ROOT/'Source/PromptsNight/NightBalance.h').read_text()).group(1))
    poses=[(name,float(phase)) for name,phase in re.findall(r'\{"([a-z_]+)",(\.[0-9]+)f\}',cpp)]
    assert len(poses)==24
    table={r['skin']:r for r in csv.DictReader((REPORTS/'Balance.csv').open())}
    skaters=[]
    angles=[]
    for key,info in study['results'].items():
        source=stage/(key+'.csv')
        assert info['table']==digest(source)
        rows=list(csv.DictReader(source.open()))
        masks=np.fromfile(stage/(key+'.masks'),np.uint8).reshape(288,grid,grid)
        assert masks.max()==2
        head=(masks==2).sum(axis=(1,2))
        body=(masks==1).sum(axis=(1,2))
        sheet=masks.reshape(24,12,grid,grid).transpose(0,2,1,3).reshape(24*grid,12*grid)
        raw=io.BytesIO()
        # Keep a greyscale copy to sample from the red channel in JS.
        im=Image.fromarray(sheet*120)
        im.save(raw,format='PNG',optimize=True)
        frames=[]
        directions=[]
        for i in range(288):
            group=rows[i*15:(i+1)*15:3]
            assert [r['aim'] for r in group]==list(AIMS)
            sample=group[0]
            pix=float(sample['cm_per_pixel'])
            assert int(sample['pose'])==i//12
            directions.append([float(sample['yaw_deg']),float(sample['pitch_deg'])])
            assert max(abs(n*pix**2-float(sample[k])) for n,k in ((head[i],'head_cm2'),(body[i],'body_cm2')))<.01
            for r in group:
                x,y=[int(float(r[axis])+.5) for axis in 'xy']
                assert ('miss','body','head')[masks[i,y,x]]==r['axis']
            frames.append([pix]+[round(float(r[axis]),5) for r in group for axis in 'xy'])
        if not angles:angles=directions
        assert directions==angles
        rec=table[key]
        base=key.removesuffix('_meshy')
        title=guest[key]['name'] if key in guest else base.title()
        shape=guest[key]['kind'] if key in guest else NOTES[base][0]
        skaters.append(dict(key=key,name=title,kind=shape,lab=key.endswith('_meshy'),frames=frames,
            b=float(rec['body_mult']),h=float(rec['crit_mult']),body=float(rec['body_cm2']),head=float(rec['head_cm2']),
            axes=[info['aims'][q]['axis'] for q in AIMS],
            image=base64.b64encode(raw.getvalue()).decode()))
    skaters.sort(key=lambda x:x['lab'])
    bundle=dict(cast=skaters,grid=grid,poses=poses,angles=angles,cv=study['dispersion']['playable'])
    page=(HERE/'impact.html').read_text()
    shared=(HERE/'comparison.html').read_text().split('<style>')[1].split('a{text-decoration:none')[0]
    data=json.dumps(bundle,ensure_ascii=False,separators=(',',':')).replace('</','<\\/')
    out=PROOF/'Impact.html'
    out.write_text(page.replace('%%STYLE%%',shared).replace('%%DATA%%',data))
    print(len(skaters),'rigs',len(skaters)*288,'depth masks',out.stat().st_size,'bytes')

if __name__=='__main__':build()
