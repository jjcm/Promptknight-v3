"""Replay crawler concept ordering and shadow removal against a private study.

Inputs stay on disk. The output contains aggregate measurements and artist
ordinals, never prompts, player or job IDs, pictures, or filesystem paths.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from unittest.mock import patch

import cv2
import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import study
import crawler_layout
import silhouette


def read(path):return json.loads(path.read_bytes())


def digest(path):
    with path.open('rb') as src:
        return hashlib.file_digest(src,'sha256').hexdigest()


def checked(folder,case):
    original=study.request(study.cases()[case])
    spec=read(folder/'spec.json')
    if ((folder/'reference.jpg').exists() or read(folder/'request.json')!={**original,'rig':'auto'}
            or spec['id']!=original['id'] or spec['original']!=original['prompt'] or spec['rig']!='crawler'):
        raise ValueError('Use only the requested synthetic crawler')
    return spec


def ranking(folder,case):
    spec=checked(folder,case)
    choices=read(folder/'choices.json')
    plates={int(i):dict(info) for i,info in choices['plates'].items()}
    order=choices['order']
    if sorted(order)!=[1,2,3] or sorted(plates)!=sorted(order):raise ValueError('Expected three plates')
    revised=crawler_layout.rerank(spec,plates,order,folder/'Concepts')
    if any(any(row[k]!=v for k,v in choices['plates'][str(i)].items()) for i,row in plates.items()):
        raise ValueError('Changed the original ranking evidence')
    states=[row.get('supports',{}).get('state','skip') for _,row in sorted(plates.items())]
    return dict(initial=order,revised=revised,states=states)


def variants(folder):
    spec=checked(folder,'mantis')
    results=[]
    for i in range(1,4):
        original=cv2.imread(str(folder/'Concepts'/f'{i}.png'),cv2.IMREAD_UNCHANGED)
        row=crawler_layout.describe(spec,original)
        probes=0
        for factor in (.4,.5,.8,1.,1.5):
            plate=cv2.resize(original,None,fx=factor,fy=factor,interpolation=cv2.INTER_AREA)
            for view in (plate,plate[:,::-1]):
                verdict=crawler_layout.describe(spec,view)
                if verdict.get('state')!=row.get('state'):raise ValueError('Scale or reflection changed verdict')
                probes+=1
        results.append(dict(**row,probes=probes))
    return results


def fit(source,first,second,assets):
    import anatomy,studio
    from crawler_brief import requested
    spec=checked(source,'mantis')
    choice=read(source/'choices.json')
    if not requested(spec) or spec['pairs']!=2:raise ValueError('Private mantis opt-in missing')
    bound=read(source/'binding.json')
    if not bound['verified'] or bound['attempt']!=1:raise ValueError('Expected second candidate')
    results=[]
    for n,copy in enumerate((first,second)):
        item=read(source/f'build-{n}.json')
        if not re.fullmatch('[0-9a-f]{16}',item['id']):raise ValueError('Invalid receipt')
        result=read(assets/item['id']/'result/files.json')
        index=choice['order'][n]
        mesh=copy/'Art/Local'/(spec['id']+'.glb')
        sha=digest(mesh)
        picture=digest(source/'Concepts'/f'{index}.png')
        if (item['concept']['choice']!=index or item['name']!=spec['id'] or
                item['seed']!=choice['plates'][str(index)]['seed'] or
                item['inputs']['source.png']!=picture or
                result['Concepts/'+spec['id']+'.png']!=picture or
                result['Bake/'+mesh.name]!=sha or checked(copy,'mantis')!=spec):
            raise ValueError('Drawing or sculpt receipt mismatch')
        m=studio.load(mesh)
        try:rig=anatomy.Rig(spec,m)
        except ValueError as exc:
            if n or str(exc)!='Additional walking legs present at ground contact':raise
            results.append(dict(plate=index,fitted=False,extra_foot=True))
            continue
        if (not n or bound['job']!=item['id'] or bound['mesh_sha256']!=sha or len(rig.names)!=22
                or len(rig.aux['feet'])!=4 or 'claws' not in rig.aux):
            raise ValueError('Unexpected fit')
        results.append(dict(plate=index,fitted=True,feet=4,forearms=2,bones=len(rig.names)))
    rows=read(source/'timeline.json')
    points=[i for i,r in enumerate(rows) if r['stage']=='mesh']
    if (len(points)!=2 or [rows[i]['attempt'] for i in points]!=[1,2] or
            any(r['stage'] not in ('mesh','rig') for r in rows[points[0]:points[1]])):
        raise ValueError('Expected two contiguous attempts without a player pause')
    interval=rows[points[1]]['at']-rows[points[0]]['at']
    return dict(attempts=results,measured_rejected_s=round(interval,3),
                timing='Rejected mesh and fitting time. A different order is a replay estimate.')


def matte(folder):
    spec=checked(folder,'crab')
    summary=[]
    with tempfile.TemporaryDirectory() as temp:
        for i in range(1,4):
            name=str(i)+'.png'
            plate=folder/'Plates'/name
            old=folder/'Concepts'/name
            new=Path(temp)/name
            threshold=read(folder/'choices.json')['plates'][str(i)]['threshold']
            src=read(plate.with_suffix('.json'))
            if src['request']!=read(folder/'request.json'):raise ValueError('Wrong original drawing')
            b=cv2.imread(str(old),cv2.IMREAD_UNCHANGED)
            silhouette.cut(plate,new,threshold)
            if not np.array_equal(b,cv2.imread(str(new),cv2.IMREAD_UNCHANGED)):
                raise ValueError('Original silhouette not reproducible')
            info=silhouette.cut(plate,new,threshold,spec=spec)
            a=cv2.imread(str(new),cv2.IMREAD_UNCHANGED)
            changed=(b[:,:,3]>127)&(a[:,:,3]<=127)
            color=int(np.sum(np.any(b[:,:,:3]!=a[:,:,:3],axis=2)))
            lost=int(np.count_nonzero(changed&(np.ptp(b[:,:,:3],axis=2)>40)))
            if (color or lost or not info.get('exterior_shadow_pixels') or
                    np.any((a[:,:,3]>127)&(b[:,:,3]<=127))):
                raise ValueError('Invalid shadow removal')
            summary.append(dict(plate=i,original=int((b[:,:,3]>127).sum()),
                                excluded=int(changed.sum()),lost_saturated=lost,changed_colors=color))
    return summary


def sheet(folder,copy):
    import studio
    spec=checked(folder,'crab')
    receipt=read(folder/'binding.json')
    mesh=copy/'Art/Local'/(spec['id']+'.glb')
    if (not receipt['verified'] or receipt['id']!=spec['id'] or
            digest(mesh)!=receipt['mesh_sha256'] or
            study.visual_hold(folder,study.cases()['crab'])!='damaged_surface'):
        raise ValueError('Select the inspected crab with the sheet under its legs')
    m=studio.load(mesh)
    hit=crawler_layout.suspended_shadow(m,spec)
    if not hit or crawler_layout.suspended_shadow(m,dict(spec,reference=True)):
        raise ValueError('Expected a text-only suspended plate veto')
    return hit


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root',type=Path)
    ap.add_argument('--first',type=Path)
    ap.add_argument('--second',type=Path)
    ap.add_argument('--suited',type=Path)
    ap.add_argument('--assets',type=Path,default=Path.home()/'demoBuild/sabin-assets')
    ap.add_argument('--output',type=Path,required=True)
    args=ap.parse_args()
    os.umask(0o077)
    study.offline()
    root=args.root.resolve()/'cases'
    m=root/'mantisraised'
    cases=dict(mantisraised='mantis',crab='crab',crabshell='crab',crabtailored='crab',beetle='beetle')
    with patch.dict(os.environ,NIGHT_STUDY_FOREARMS=checked(m,'mantis')['id']):
        orders=[ranking(root/slot,case) for slot,case in cases.items()]
        if orders[0]['revised']!=[2,1,3] or any(r['initial']!=r['revised'] for r in orders[1:]):
            raise ValueError('Expected one order change')
        result=dict(subjects=len(orders),drawings=3*len(orders),orders=orders,
                    mantis_checks=variants(m),
                    anatomy=fit(m,args.first or m/'Attempts/1',args.second or m,args.assets),
                    crab_mattes=matte(root/'crabtailored'),
                    held_sheet=sheet(root/'crabtailored',args.suited or root/'crabtailored'))
    args.output.write_text(json.dumps(result,indent=2,allow_nan=False)+'\n')


if __name__=='__main__':main()
