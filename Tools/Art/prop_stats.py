"""Compare registered equipment meshes from the development still life."""
from argparse import ArgumentParser
from pathlib import Path
import json
import numpy as np
from edge_lighting import chunks, norm, seams

root=Path(__file__).resolve().parents[2]
subjects=['buggy','maul','coffer','open']
goods=['ammo','tonic','armor']
roles={name:index for index,name in enumerate([*subjects,None,*goods]) if name}


def stats(tag,name):
    parts=[]
    for section,layer,kind,_,vertices,triangles in chunks(tag+'_'+name):
        assert layer==0 and kind==roles[name]
        lengths,_,_,_,_,crease,tint,twice_area=seams(vertices,triangles)
        normal=vertices[:,3:6]
        corners=vertices[triangles,:3]
        faces=np.cross(corners[:,2]-corners[:,0],corners[:,1]-corners[:,0])
        dots=(faces*normal[triangles].mean(axis=1)).sum(axis=1)
        valid=twice_area>1e-5
        behind=valid&(dots<-.1*twice_area)
        parts.append(dict(section=section,vertices=len(vertices),triangles=len(triangles),
            normal_errors=int((np.abs(norm(normal)-1.)>.01).sum()),
            collapsed=int((~valid).sum()),opposed=int(behind.sum()),
            normal_breaks=int(crease.sum()),color_breaks=int(tint.sum()),
            normal_cm=round(float(lengths[crease].sum()),3),color_cm=round(float(lengths[tint].sum()),3)))
    assert len(parts)>=(2 if name in goods else 3)
    total={k:round(sum(p[k] for p in parts),3) for k in parts[0] if k!='section'}
    total['sections']=len(parts)
    return dict(total=total,parts=parts)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('earlier')
    parser.add_argument('current',nargs='?')
    parser.add_argument('--goods',action='store_true',help='compare the three supply models with the light plinth')
    parser.add_argument('--publish',action='store_true')
    args=parser.parse_args()
    report={'method':'Registered, visible Unreal procedural mesh sections at the parked buggy, unextended hammer, closed and open chest. Lengths in local cm. Low angle normal breaks follow the island detector. Includes intentional creases where surfaces meet. Opposed counts triangles with average shading normal substantially against winding. It is diagnostic, especially on two-sided details.'}
    if args.goods:
        report['method']='Registered mesh sections of the three chest drops. Each one includes its ground light. Shape and shading are sampled at the same point in the hover cycle.'
    for label,key in [('before',args.earlier),('after',args.current)]:
        if not key:continue
        report[label]={}
        for name in (goods if args.goods else subjects):
            obj=report[label][name]=stats(key,name)
            t=obj['total']
            print(key,name,*[t[k] for k in ('sections','triangles','normal_errors','collapsed','opposed','normal_breaks','normal_cm')])
            if label=='after':
                old=report['before'][name]['total']
                assert t['normal_errors']==0
                assert t['sections']==old['sections'],(name,t['sections'])
                assert t['collapsed']<=old['collapsed'],(name,t['collapsed'])
    if args.publish:
        assert args.current
        report['source']=args.current
        dest='Goods.json' if args.goods else 'Equipment.json'
        (root/'Proof/Validation/Island'/dest).write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
