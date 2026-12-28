"""Retain observed facial motion in the same clips as the body performance."""
import copy,hashlib,json
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.interpolate import PchipInterpolator
import muscles,acting,expression_rig,portrait_act

def edited(home,key,track,names):
    folder=home/'actions'
    path=folder/(key+'.json')
    if not path.is_file():return None,None
    info=acting.read(path)
    edit=track.get('edit',{})
    if not edit or edit.get('source')!=key:return None,None
    assert edit['film']==info['source']
    if info['names']!=names:raise ValueError('Wrong expressive rig in action take')
    with np.load(folder/(key+'.npz')) as data:
        positions=data['curve']
        quality=data['quality']
        timeline=data['timeline']
    when=np.asarray(edit['clock']['frames'])
    sample=np.interp(when,np.arange(len(timeline)),timeline)
    if len(sample)!=len(track['poses']):raise ValueError('Changed skeletal edit')
    motion=PchipInterpolator(np.arange(len(positions)),positions,axis=0)(sample.clip(0.,123.))
    cert=gaussian_filter1d(quality,1.66,axis=0)
    availability=np.stack([np.interp(sample,np.arange(len(row)),row) for row in cert.T],1)
    return motion,availability

def listen(samples,count,duration,loop):
    # Preserve the recorded tempo in a long clip and choose an actual
    # excerpt in a short action. The first and final samples of a loop
    # must meet without an impulse at the transition.
    rate=(count-(not loop))/duration
    span=min(duration*24.,len(samples)-1)
    power=gaussian_filter1d(np.sum(samples*samples,1),1.5)
    pick=np.argmax(np.convolve(power,np.ones(int(max(1.,span))),mode='valid'))
    start=min(float(pick),len(samples)-1-span)
    sample=start+span*np.arange(count)/max(1,count-(not loop))
    curve=PchipInterpolator(np.arange(len(samples)),samples,axis=0)(sample)
    edge=np.minimum(np.arange(count),np.arange(count)[::-1]+int(loop))
    pad=max(2.,min(.19*rate,count*.245))
    curve*=muscles.smooth(edge/pad)[:,None]
    return curve

def project(track,home,key,curves,names):
    loop=bool(track['loop'])
    n=len(track['poses'])
    span=track['length']
    rate=(n-(not loop))/span
    energy=1.0 if key=='idle' else .86 if key=='win' else .47 if key in ('crouch','heal') else .13
    label='cheer' if key=='win' else 'breath'
    if span<1.64 or key=='down':energy=0.
    move=np.zeros((n,len(names)))
    checks={}
    extras={}
    if energy and label in curves:
        time=portrait_act.clock(curves,label,track)
        if time is None:move=listen(curves[label],n,span,loop)*energy
        else:
            move=portrait_act.evaluate(curves[label],time,span,loop)*energy
            checks['window']=time[[0,-1]].round(3).tolist()
            for channel in ('fold','smile'):
                curve=curves.get(channel+'_'+label)
                if curve is not None:
                    gain=energy
                    if channel=='smile' and curve.shape[1]==6:
                        # The portrait lens often captures a grin even in
                        # a quiet hold. Keep a small inward breath on idle.
                        gain=1. if key=='win' else energy*.22
                    extras[channel]=portrait_act.evaluate(curve,time,span,loop)*gain
        checks['portrait']=label
    own,available=edited(home,key,track,names)
    if own is not None:
        # A turn can obscure a single ear. Keep the independently filmed
        # gesture there, and use the direct read for visible regions.
        influence=muscles.smooth((available-.104)/.272)
        if label=='cheer':influence*=.71
        if 'fold' in extras:
            influence*=1.-muscles.smooth(np.linalg.norm(extras['fold'][:,:,1:],axis=2)/.517)
        influence*=muscles.smooth(np.max(abs(own),0)/.007)[None,:]
        move=move+influence*(own-move)
        checks['observed_fraction']=influence.mean(0).round(4).tolist()
        checks['from_action']=track['edit']['film']
    edge=np.minimum(np.arange(n),np.arange(n)[::-1]+int(loop))
    move*=muscles.smooth(edge/max(2.,min(.067*rate,n*.18)))[:,None]
    move=gaussian_filter1d(move,max(.51,.029*rate),axis=0,mode='wrap' if loop else 'nearest')
    if not np.isfinite(move).all():raise ValueError('Invalid facial control')
    checks.update(max_degrees=np.round(np.degrees(np.max(abs(move),0)),4).tolist(),
                  frames=n,length=span,loop=loop)
    return move,checks,extras

def lids(actor,layers,clips):
    """Combine body take and close-up before either runtime quantizes it."""
    if not hasattr(actor,'_smiles'):return layers
    _,tracks=actor._smiles
    for name,controls in tracks.items():
        motion=controls.get('smile')
        if name not in clips or motion is None or motion.shape[1]!=6:continue
        wink=motion[:,4]
        # Very short blinks are already taken from the body shot.
        # Supersede it for a sustained squint or blink covering the smile.
        if wink.max()<.68 or (wink>.55).mean()<.08:continue
        if len(wink)!=len(clips[name]['poses']) or not np.isfinite(wink).all():
            raise ValueError('Invalid portrait eyelids for '+name)
        layers[name]=np.maximum(layers.get(name,0.),np.clip(wink,0.,1.))
    return layers

def apply(actor,clips,home):
    if not (home/'marks.json').exists() or not (home/'acting.json').exists():return actor,clips,None
    if not (home/'actions').exists() and not (home/'acting.npz').exists():return actor,clips,None
    data=muscles.Portrait(actor,home)
    if (home/'controls.json').is_file():
        # An earlier camera study can be opened without changing its
        # channel order. Only consume ear curves actually recorded on it.
        labels={x['name'] for x in acting.read(home/'controls.json')['features']}
        data.features=[f for f in data.features if not f.get('external') or f['name'] in labels]
    if not data.features:return actor,clips,None
    curves={}
    labels=[f['name'] for f in data.features]
    report=dict(bones=labels,bind=acting.digest(home/'acting.png'),tracks={})
    if (home/'acting.npz').exists():
        meta=acting.read(home/'facial.json')
        if meta['marks']!=acting.digest(home/'marks.json') or meta['ref']!=report['bind']:raise ValueError('Changed facial geometry')
        report['closeups']=meta['records']
        with np.load(home/'acting.npz') as bank:
            if bank['names'].tolist()!=labels:raise ValueError('Portrait controls changed')
            for name in ('breath','cheer'):
                curves[name]=bank[name]
                assert curves[name].shape==(124,len(labels))
                for channel in ('fold','smile'):
                    k=channel+'_'+name
                    if k in bank:
                        c=bank[k]
                        if len(c)!=124 or not np.isfinite(c).all():raise ValueError('Invalid '+k+' performance')
                        curves[k]=c
    expression_rig.rig(data,data.features)
    prepared={}
    secondary={}
    for name,track in clips.items():
        signals,checks,secondary[name]=project(track,home,name,curves,labels)
        # A weighted screen-space perturbation can be out of proportion on
        # an animal with large ears. Respect the measured 3D excursion budget.
        limits=np.array([f['limit'] for f in data.features])
        if (abs(signals)>limits*1.002).any():raise ValueError('Unbounded face motion')
        poses=[]
        for p in track['poses']:
            q=copy.copy(p)
            q.r=p.r.copy()
            q.p=p.p.copy()
            poses.append(q)
        expression_rig.animate(data,data.features,poses,signals)
        prepared[name]=dict(track,poses=poses)
        report['tracks'][name]=checks
    import long_ears
    flex=long_ears.flex(actor,prepared,data.features,secondary)
    if flex:report['pinnae']=flex
    if any('smile' in x for x in secondary.values()):
        actor._smiles=(data,secondary)
    return actor,prepared,report
