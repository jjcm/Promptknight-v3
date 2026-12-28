"""Re-run optical calibration and 3D fitting, preserving all camera and reader inputs.

Run in an isolated studies/<study>/<key> copy, made before shot selection.
Only the optional framing array may change inside the detection files.
"""
import json,sys,subprocess,os
from pathlib import Path
import cv2
import numpy as np
import camera_check, dailies, direct, lenspair


def observations(movie,calib,wf):
    cap=cv2.VideoCapture(str(movie))
    rows=[]
    i=0
    while cap.isOpened():
        ok,img=cap.read()
        if not ok:break
        if i%4==0 or i==123:
            bgr=cv2.warpAffine(img,calib,(1280,720),flags=cv2.INTER_AREA)
            rows.append(lenspair.observe(bgr,wf))
        i+=1
    cap.release()
    assert i==124
    return np.array(rows)

def summary(rows):
    return {**{field:round(float(np.mean([x[field] for x in rows])),4) for field in
        ('front_px','side_px','weighted','score')},'flagged':sum(x['suspect'] for x in rows)}

def review(key,output):
    assert Path.cwd().name==key and Path.cwd().parent.parent.name=="studies"
    folder=Path('runs')/key
    cfg=json.loads((Path('assets')/key/'creature.json').read_text())
    assert json.loads((Path(cfg['bind'])/'rig.json').read_text())['spec']['rig']=='serpent'
    wf,ground=cfg['layout']['W_FRONT'],cfg['layout']['GROUND_V']
    old=dailies.read(folder/'coverage.json')
    assert len(old)==36 and {x['take'] for x in old}==set(direct.ACTIONS)
    shots={}
    for row in old:
        name=row['take']
        source=folder/'films'/(name+'.mp4')
        assert dailies.digest(source)==row['film']
        clip=folder/'clips'/name
        with np.load(clip/'det.npz') as src:
            d={k:src[k] for k in src if k!='framing'}
        assert str(d['film'])==row['film'] and str(d['reader'])==row['reader']
        raw=observations(source,d['calib'],wf)
        curve=lenspair.from_samples(raw,np.r_[np.arange(0,124,4),123],124,ground)
        if curve[:,0].max()>1.001:d['framing']=curve
        shots[name]=round(float(curve[:,0].max()),5)
        np.savez_compressed(clip/'det.npz',**d)
        print('Measured',name,shots[name],flush=True)
    subprocess.run([sys.executable,Path(__file__).with_name("fit.py"),key,
                  "--actions",*direct.ACTIONS,"--force","--steps","470","--workers","3"],check=True)
    new=camera_check.inspect(key)
    pairs=[]
    for a,b in zip(old,new,strict=True):
        for k in ('take','film','reader','seed'):assert a[k]==b[k]
        pairs.append(dict(original=a,refitted=b,front_peak=shots[a['take']]))
    report=dict(method="Native 1024×576 videos, unchanged detections, identical weights and seeds. Measure the two silhouettes every four frames before fitting. Compare the reprojected skeleton on the original movie timebase. No new takes in this comparison.",
                before=summary(old),after=summary(new),takes=pairs)
    output.write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n')
    print(report['before'],report['after'])
    assert report['after']['flagged']<report['before']['flagged']
    for p in pairs:
        if p['front_peak']==1.:assert abs(p['refitted']['weighted']-p['original']['weighted'])<.005
        else:assert p['refitted']['score']<p['original']['score']

if __name__=="__main__":
    cv2.setNumThreads(1)
    review(sys.argv[1],Path(sys.argv[2]))
