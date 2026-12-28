"""Compare the selected synthetic packages with a fresh CPU-only replay."""
import argparse
import json
from pathlib import Path
import sys
from types import SimpleNamespace

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge'),str(HERE.parent/'Art')]
import beats
from inspect_motion import vertices
from night_bundle import bundle
from numeric_report import numbers
from repairs import read,verified
import report
import study


def reviewed(folder,name):
    actor,_=verified(folder,name)
    key=actor['id']
    state=read(folder/'state.json')
    rig=read(folder/'Binds/Local'/key/'rig.json')
    if state.get('stage')!='ready' or study.visual_hold(folder,study.cases()[name]):
        raise ValueError('Expected approved study and complete recordings')
    audit=report.review(folder,key,rig,state)['audit']
    if not audit['passed'] or audit['blockers']:raise ValueError('Held by current review')
    sources=read(folder/'Export'/(key+'.json'))['tracks']
    return state,{k:(row['take'],row['digest']) for k,row in sources.items()},len(audit['warnings'])


def decode(folder,key):
    portrait={}
    actor,_,bones,tracks,*_=bundle(folder/'Export'/(key+'.pns'),portrait=portrait)
    if key!=actor:raise ValueError('Unexpected skin')
    mesh=portrait['surface']
    mesh['weights']=mesh['weights'].astype('f4')
    return bones,mesh,tracks


def measure(left,right):
    """Compare every decoded vertex pose only when a package changed."""
    bones,a,original=left
    other,b,current=right
    if (not bones or bones!=other or set(original)!=set(current)
            or any(not np.array_equal(a[k],b[k]) for k in ('v','n','f','uv','tex'))):
        raise ValueError('Changed skeleton or source mesh')
    changed=((a['joints']!=b['joints'])|(a['weights']!=b['weights'])).any(1)
    result=dict(weights_changed=int(changed.sum()),vertices=len(changed),track_changes=0,
                peak_joint_cm=0.,peak_vertex_cm=0.,frames=0,vertex_frames=0,over_1mm=0,over_1cm=0)
    indices=np.arange(len(changed))
    def body(m):return SimpleNamespace(p=np.asarray([b[2] for b in bones]),surface=lambda:m)
    before,after=body(a),body(b)
    for key,src in sorted(original.items()):
        dst=current[key]
        n=len(src[3])
        if src[:3]!=dst[:3] or n!=len(dst[3]):
            raise ValueError('Incompatible clip')
        result['track_changes']+=int(src!=dst)
        result['frames']+=n
        result['vertex_frames']+=n*len(indices)
        if not changed.any() and src==dst:continue
        p,r,_=beats.unpack(bones,src)
        q,t,_=beats.unpack(bones,dst)
        joint=np.linalg.norm(p-q,axis=2)
        if not np.isfinite(joint).all():raise ValueError('Invalid joint')
        result['peak_joint_cm']=max(result['peak_joint_cm'],float(joint.max()))
        for start in range(0,n,24):
            s=slice(start,min(start+24,n))
            diff=vertices(before,p[s],r[s],indices)-vertices(after,q[s],t[s],indices)
            sq=np.einsum('...i,...i->...',diff,diff)
            if not np.isfinite(sq).all():raise ValueError('Invalid displacement')
            result['peak_vertex_cm']=max(result['peak_vertex_cm'],float(np.sqrt(sq.max())))
            result['over_1mm']+=int(np.count_nonzero(sq>.01))
            result['over_1cm']+=int(np.count_nonzero(sq>1.))
    for k in ('peak_vertex_cm','peak_joint_cm'):result[k]=round(result[k],5)
    return result


def trial(source,target,name,interruptions=0):
    old,cues,_=reviewed(source,name)
    new,current,warnings=reviewed(target,name)
    receipt=read(target/'sweep.json')
    package=old['result']==new['result']
    portrait=old['portrait']==new['portrait']
    stamped=(source/'surface-complete.json').exists()
    parent=not stamped and (source/'recut.json').exists()
    if (receipt['slot']!=source.name or target.name!=source.name or
            not (target/'surface-complete.json').is_file() or receipt['elapsed_s']<=0 or
            receipt['worker_revision']!=new['revision'] or receipt['warnings']!=warnings or
            receipt['source_revision']!=old['revision'] or
            receipt['surface_receipt']!=stamped or receipt['replayed_parent']!=parent or
            receipt['matched_package']!=package or receipt['matched_portrait']!=portrait or
            receipt['interruptions']!=interruptions or
            receipt['new_films']!=0 or receipt['matched_films']!=51 or
            receipt['tracks']!=len(cues) or cues!=current or
            (stamped and (not package or not portrait))):
        raise ValueError('Inconsistent or non-repeatable finish')
    row=numbers(receipt,('source_revision','worker_revision','surface_receipt','replayed_parent',
                          'elapsed_s','tracks','warnings','matched_films','new_films',
                          'matched_package','matched_portrait','interruptions'))
    if not package:
        key=study.request(study.cases()[name])['id']
        row['deformation']=measure(decode(source,key),decode(target,key))
    return row


def main():
    if not __debug__:raise ValueError('Enable decoder checks')
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('root',type=Path)
    cli.add_argument('compared',type=Path)
    cli.add_argument('--interrupted',type=Path)
    cli.add_argument('--partial',action='store_true')
    args=cli.parse_args()
    latest={name:name for name in study.cases()}
    for name,suffix in report.history():latest[name]=name+suffix
    actors={}
    for name,slot in latest.items():
        src=args.root/'cases'/slot
        dst=args.compared/'cases'/slot
        if args.partial and not dst.exists():continue
        actors[slot]=trial(src,dst,name)
    if not actors or (not args.partial and len(actors)!=15):
        raise ValueError('Expected the complete selected roster')
    aggregate=dict(actors=len(actors),selected=actors)
    aggregate['totals']={k:sum(row[k] for row in actors.values()) for k in
                         ('surface_receipt','replayed_parent','matched_package','matched_portrait',
                          'matched_films','new_films','tracks','warnings')}
    if args.interrupted:
        slot=latest['fridge']
        record=trial(args.root/'cases'/slot,args.interrupted/'cases'/slot,'fridge',interruptions=2)
        if not (record['matched_package'] and record['matched_portrait'] and
                actors[slot]['matched_package'] and actors[slot]['matched_portrait']):
            raise ValueError('Interrupted repair drifted')
        aggregate['interrupted_repair']=record
    print(json.dumps(aggregate,indent=2,allow_nan=False))


if __name__=='__main__':main()
