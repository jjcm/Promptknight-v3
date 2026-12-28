"""Rebind archived wing and centaur rejections without regenerating a single pose."""
import argparse
import os
from pathlib import Path
import sys
import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import study
from production_checkpoint import write
import refit,pose,anatomy,fitcheck,faceview


def torso(actor,n,folder):
    faceview.look(actor,folder)
    m=actor.surface()
    _,y,z=(m['v'][:n]/actor.h).T
    def mean(mask,key):
        idx=m['joints'][:n][mask]
        amount=m['weights'][:n][mask]
        if len(idx)<60:raise ValueError('Missing anatomical control group')
        return round(float(np.sum((idx==actor.index[key])*amount)/len(idx)),5)
    wrists=(z>.5)&(abs(y)>.174)
    crown=z>.88
    return dict(head_height=round(float(actor.at('head')[2]/actor.h),5),
                skull_vertices=int(crown.sum()),arm_vertices=int(wrists.sum()),
                skull_to_head=mean(crown,'head'),arms_to_head=mean(wrists,'head'),
                arms_to_upper_trunk=mean(wrists,'neck'),**refit.summarize(actor.folder))


def upper(source,dest):
    import stitch
    data=refit.load(source/'request.json')
    if any(data.get(k)!=v for k,v in study.request(study.cases()['centaur']).items()):
        raise ValueError('Use the private synthetic centaur, first rejected fit')
    key=data['id']
    old=pose.Actor(source/'Binds/Local'/key)
    mesh=source/'Art/Local'/(key+'.glb')
    if old.kind!='quadruped' or 'centaur' in old.aux:
        raise ValueError('Use the original quadruped binding')
    target=dest/'fit'
    anatomy.prepare(old.spec.copy(),mesh,target)
    actor=pose.Actor(target)
    if 'centaur' not in actor.aux:raise ValueError('Expected the calibrated human torso')
    m=actor.surface()
    stitch.stitch(actor,target)
    fitcheck.probe(key,target)
    current=pose.Actor(target)
    n=len(m['v'])
    for model in (old,current):
        surface=model.surface()
        if (model.names!=actor.names or not np.array_equal(model.parent,actor.parent) or
                not np.array_equal(m['f'],surface['f'][:len(m['f'])]) or
                not np.allclose(m['v'],surface['v'][:n],atol=.0004,rtol=0.)):
            raise ValueError('Rest mesh or skeleton changed')
    before=torso(old,n,dest/'original')
    after=torso(current,n,dest/'rebound')
    return dict(vertices=n,triangles=len(m['f']),bones=len(actor.names),
                before=before,after=after)


def head_checks(source):
    """Control the head test against the held upper bodies and actual unpatched meshes."""
    import centaur,studio
    from repairs import verified
    from production_checkpoint import digest
    result={}
    for label,slot,issue in (('animal_face','centaurhooves','wrong_character'),
                              ('turn','centaurclassic','damaged_surface')):
        folder=source/slot
        spec,binding=verified(folder,'centaur')
        if study.visual_hold(folder,study.cases()['centaur'])!=issue:
            raise ValueError('Use the original held upper bodies')
        mesh=folder/'Art/Local'/(spec['id']+'.glb')
        if digest(mesh)!=binding['mesh_sha256']:raise ValueError('Held sculpt changed')
        rig=anatomy.Rig(spec,studio.load(str(mesh)),None)
        layout=rig.aux['centaur']
        h=rig.size[2]
        reject=centaur.wrong_head(spec,layout,rig.v,h,rig.surface['f'])
        result[label]=dict(height=round(float(layout['head'][2]/h),5),
                           offset=round(float(layout['head'][1]/h),5),wrong_head=reject)
    if (not result['animal_face']['wrong_head'] or result['turn']['wrong_head']
            or abs(result['turn']['offset'])<.021):
        raise ValueError('Expected one animal and one off-axis human head')
    return result


def compare(source,dest,*,raised=False):
    study.offline()
    if dest.exists():raise ValueError('Use an empty destination')
    out=study.private(dest)
    rows=[]
    for i in (1,2):
        snapshot=source/'chicken/Attempts'/str(i)
        row=refit.trial(snapshot,'chicken',out/('wing'+str(i)))
        rows.append({k:v for k,v in row.items() if k!='sha256'})
    subject=upper(source/'centaurclassic/Attempts/1',out/'upper')
    answer=dict(short_wings=rows,upper_torso=subject,heads=head_checks(source),new_films=0)
    if raised:
        extra=[]
        group=source/'chickenfeather'
        for i,snapshot in enumerate((group/'Attempts/1',group/'Attempts/2',group),1):
            row=refit.trial(snapshot,'chicken',out/('raised'+str(i)))
            extra.append({k:v for k,v in row.items() if k!='sha256'})
        answer['raised_wings']=extra
    write(out/'comparison.json',answer)
    for row in [*rows,*answer.get('raised_wings',[])]:
        trial=row['after']
        if (row['before']['accepted'] or not trial['accepted'] or trial['contacts']!=10 or
                trial['palm_max_cm']>.025 or trial['head_min_cm']<0):
            raise ValueError('Inspect calibrated wing contacts')
    current=subject['after']
    if (subject['before']['accepted'] or not current['accepted'] or current['skull_to_head']<.97 or
            current['arms_to_head']>.015 or current['arms_to_upper_trunk']<.97):
        raise ValueError('Inspect calibrated upper-body weights')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path,help='Private synthetic cases directory')
    parser.add_argument('destination',type=Path)
    parser.add_argument('--raised',action='store_true',help='Also check three raised-wing silhouettes from the revised brief')
    args=parser.parse_args()
    os.umask(0o077)
    compare(args.source.resolve(strict=True),args.destination.resolve(),raised=args.raised)
