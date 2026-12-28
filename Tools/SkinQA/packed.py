"""Private QA on a cooked package, including vertices and quantized joints."""
from pathlib import Path
import sys

import numpy as np

sys.path.append(str(Path(__file__).resolve().parents[1]/'Art'))
import beats
from night_bundle import bundle


def inspect(pns,key,manifest,motion,quality,*,aux=None,preview=None):
    if not __debug__:raise ValueError('QA needs decoder assertions turned on')
    mesh,hammer,travel,portrait={},{},{},{}
    swing=bytearray()
    name,count,bones,tracks,_,gaze,drives=bundle(pns,mesh=mesh,hammer=hammer,swing=swing,travel=travel,portrait=portrait)
    if name!=key or not count or not len(bones) or set(tracks)!=set(motion):
        raise ValueError('The package does not match the motion study')
    if (hammer['performance']!=manifest['mallet']['performance'] or
            travel['sha256']!=manifest['travel']['sha256'] or
            set(manifest['travel']['takes'])!={'skid','clamber','steer'} or
            set(drives)!={a for a in tracks if a.startswith(('fire_','reload'))}):
        raise ValueError('Missing or mismatched action channels')
    if quality['eye_controls']!=bool(len(gaze)):
        raise ValueError('Eye controls differ from the fitted portrait')
    triangles=mesh['triangles']
    if (not np.isfinite(mesh['points']).all() or not len(triangles) or
            not all(np.isfinite(portrait['surface'][k]).all() for k in ('n','uv')) or
            triangles.max()>=count or mesh['joints'].max()>=len(bones) or
            not np.allclose(mesh['weights'].sum(1),1.)):
        raise ValueError('Invalid vertex, triangle or skin weight')
    joint_names=[row[0] for row in bones]
    head=joint_names.index('head') if 'head' in joint_names else 0
    peaks={}
    for clip,track in sorted(tracks.items()):
        n=len(track[3])
        if n!=motion[clip]['frames'] or n!=manifest['tracks'][clip]['frames']:
            raise ValueError('Packed frame count differs from the measured clip')
        hz,samples=beats.changes(bones,track)
        if not np.isfinite(hz) or hz<=0:raise ValueError('Invalid frame rate')
        for metric,series in samples.items():
            if not np.isfinite(series).all():raise ValueError('Invalid cooked joint')
            for label,part in (('all',series),('head',series[:,head:head+1])):
                t,j=np.unravel_index(np.argmax(part),part.shape)
                value=round(float(part[t,j]),4)
                tag=label+'_'+metric
                if tag not in peaks or value>peaks[tag]['value']:
                    peaks[tag]=dict(value=value,track=clip,frame=int(t)+(2 if metric.endswith('2') else 1),
                        joint=joint_names[j if label=='all' else head])
    import corneas
    import standing
    eyes=corneas.check(portrait,bones,tracks,aux,preview=preview)
    claws=None
    if aux and aux.get('pairs')==2 and 'claws' in aux:
        import forearms
        claws=forearms.summarize(forearms.measure(bones,tracks,mesh))
    detached=standing.separated(mesh['points'],triangles.reshape(-1,3))
    if preview is not None:
        import poses,study
        target=study.private(preview.parent.parent/'poses')/(preview.stem+'.jpg')
        poses.sheet(target,manifest['sha256'],portrait,bones,tracks,aux,peaks['all_deg'],swing)
    return dict(vertices=count,triangles=len(triangles),bones=len(bones),gaze_samples=len(gaze),eyes=eyes,
                detached=detached,forearms=claws,
                travel_samples=travel['samples'],strikes=hammer['reps'],peaks_at_60hz=peaks)
