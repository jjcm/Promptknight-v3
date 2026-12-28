"""Compare Unreal cameras with and without panel grouping. Work on uncompressed pixels."""
import argparse
import csv
import io
import json
import math
from pathlib import Path
import re

import numpy as np
from PIL import Image
from island import SAVE,EVIDENCE


def evidence(tag,split):
    log=(SAVE/(tag+'.log')).read_text()
    m=re.search(r'Night walls\. (\d+) components, (\d+) sections, (\d+) material ranges before culling\. Split switch (\d+)',log)
    if not m or int(m[4])!=int(split) or re.search(r'Assertion failed|Fatal error|: Error:|Metal command buffer failed',log):
        raise RuntimeError('Check renderer capture '+tag)
    records=re.findall(r'Night wall sample (\w+)\. (\d+) hidden of (\d+) including (\d+) cloth',log)
    masks={key:dict(hidden=int(off),total=int(total),fabric=int(cloth))for key,off,total,cloth in records}
    if len(masks)!=len(records):raise ValueError('Repeated camera in the capture log')
    return dict(components=int(m[1]),sections=int(m[2]),ranges=int(m[3]),split=split),masks


def compare(first,second):
    left,masks=evidence(first,False)
    right,other=evidence(second,True)
    if masks!=other or dict(left,split=True)!=right:
        raise ValueError('Different scenes or masks')
    a,b=[(SAVE/'Views'/(x+'.csv')).read_bytes() for x in (first,second)]
    if a!=b:raise ValueError('Cameras changed')
    rows=[]
    sums=np.zeros(5)
    seen=set()
    prefix=''
    baseline=None
    for line in csv.reader(io.StringIO(a.decode())):
        if not line:continue
        name=line[0]
        if name in seen:raise ValueError('Duplicate camera')
        seen.add(name)
        def grab(tag):
            with Image.open(SAVE/'Shots'/tag/(name+'.png'))as f:
                return np.array(f.convert('RGB'),dtype=np.int16)
        im,ref=grab(first),grab(second)
        if im.shape!=ref.shape or ref.std()<12 or im.std()<12:raise ValueError(name+' is empty or malformed')
        delta=np.abs(im-ref)
        pixel=delta.max(axis=2)
        mse=np.square(delta.astype(np.float32)).mean(dtype=np.float64)
        npix=pixel.size
        counts=np.array([npix,np.count_nonzero(pixel),np.count_nonzero(pixel>10),np.count_nonzero(pixel>40),mse*npix])
        sums+=counts
        power=round(10*math.log10(255**2/mse),3) if mse else None
        # A missing trim or fixture could be lost in a frame-wide average.
        # Check neighbourhoods as small as 16x16 as well.
        h,w=pixel.shape
        # Cover partial tiles along the bottom and right edges with a
        # shifted grid, including the last row and last column of pixels.
        yy=np.arange(0,h,16).clip(max=h-16)
        xx=np.arange(0,w,16).clip(max=w-16)
        flat=pixel[(yy[:,None]+np.arange(16)).ravel()][:,(xx[:,None]+np.arange(16)).ravel()]
        tiles=flat.reshape(len(yy),16,len(xx),16).mean(axis=(1,3))
        iy,ix=np.unravel_index(tiles.argmax(),tiles.shape)
        rows.append(dict(view=name,width=int(im.shape[1]),height=int(im.shape[0]),psnr=power,peak=int(pixel.max()),
                         mean=round(float(delta.mean()),5),pixels=int(counts[1]),over10=int(counts[2]),over40=int(counts[3]),
                         block_peak=round(float(tiles[iy,ix]),2),x=int(xx[ix]),y=int(yy[iy])))
        if masks:
            row=masks[name]
            if row['total']!=left['sections']:raise ValueError('Partial assembly')
            rows[-1].update(row)
            test=re.fullmatch(r'(\w+)(Intact|Holes|Gaps|Return)',name)
            if test:
                group,phase=test.groups()
                if phase=='Intact':
                    baseline=im.copy()
                    prefix=group
                if group!=prefix:raise ValueError('Wrong sequence '+name)
                expected=phase in ('Holes','Gaps')
                if expected!=(row['hidden']>0) or expected!=(row['fabric']>0):raise ValueError('Invalid mask '+name)
                moved=float((np.abs(im-baseline).max(axis=2)>40).mean())
                rows[-1]['difference_from_intact']=round(moved,6)
                if expected and moved<.02:raise ValueError('No visible holes '+name)
                if not expected and moved>.04:raise ValueError('Restoration '+name)
            else:
                if row['hidden']:raise ValueError('Stuck mask '+name)
                rows[-1]['difference_from_intact']=None
    if not rows or (masks and masks.keys()!=seen):raise ValueError('Missing shots')
    power=round(10*math.log10(255**2*sums[0]/sums[4]),3) if sums[4] else None
    results=dict(grouped=left,original=right,cameras=len(rows),pixels=int(sums[0]),changed=int(sums[1]),
                 over10=int(sums[2]),over40=int(sums[3]),psnr=power,block_peak=max(row['block_peak']for row in rows))
    if masks:
        changed=[r for r in rows if r['hidden']]
        results.update(removed_views=len(changed),restored_views=sum(r['view'].endswith('Return') for r in rows),
                       hidden_counts=sorted({r['hidden'] for r in changed}),
                       maximum_cloth_removed=max(r['fabric']for r in changed))
    return rows,results


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('grouped')
    p.add_argument('original')
    p.add_argument('--publish',action='store_true')
    args=p.parse_args()
    rows,results=compare(args.grouped,args.original)
    dest=EVIDENCE if args.publish else SAVE/'QA'
    dest.mkdir(exist_ok=True,parents=True)
    print(results)
    print(*[r['view']+' '+str(r['block_peak']) for r in sorted(rows,key=lambda r:-r['block_peak'])[:6]])
    if args.publish and (not results.get('restored_views') or results['block_peak']>6.0 or results['over40']>results['pixels']*.0001):
        raise ValueError('Review changing pixels before publishing')
    (dest/'Facade.json').write_text(json.dumps(results,indent=2)+'\n')
    with (dest/'Facade.csv').open('w') as f:
        writer=csv.DictWriter(f,fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
