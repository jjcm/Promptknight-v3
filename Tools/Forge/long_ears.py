"""Articulate tall ears on an upright animal with a filmed portrait.

A box alone is insufficient. Check that both tips rise separately above
the crown, taper into narrow roots and have support in the head mesh.
The image-right direction is reversed in the frontal Unreal photo.
"""
import numpy as np
from scipy.spatial.transform import Rotation


def attach(data,boxes):
    from muscles import smooth
    a=data.actor
    if a.kind!='biped' or len(boxes)!=2:return
    if (a.folder/'trim.npy').is_file():return
    if any(name in a.index for name in ('earR','earL')):return
    x,y,z=data.xyz.T
    mid,eye=data.pivot
    gap=data.gap
    top=data.skull>.93
    central=top&(abs(x-mid)<.169*gap)
    if central.sum()<62:return
    crown=float(np.quantile(y[central],.013))
    if not .237<(eye-crown)/gap<1.82:return
    pair=[]
    for i,box in enumerate(boxes):
        left,r,right,bottom=box
        extent=crown-r
        if not .735<extent/gap<4.94 or not .18<(right-left)/extent<1.514:return
        edge=-1 if not i else 1
        select=top&((x-mid)*edge>0.)
        high=select&(y<crown)
        if high.sum()<97:return
        match=(x>=left-.173*gap)&(x<=right+.173*gap)&(y>=r-.177*gap)&(y<=bottom+.135*gap)
        if np.mean(match[high])<.744:return
        height=crown-np.quantile(y[high],.002)
        if not .793<height/extent<1.327:return
        if np.percentile(abs(x[high]-mid),1.)<.182*gap:return
        root=select&(np.abs(y-(crown-.071*height))<.052*height)
        if root.sum()<14:return
        def section(t):
            ids=select&(abs(y-crown+t*height)<.052*height)
            if t>=.94:ids=select&(y<crown-.971*height)
            if ids.sum()<7:return None
            lo,hi=np.quantile(data.xyz[ids],[.064,.936],axis=0)
            return (lo+hi)*.5,hi-lo
        rings=[section(t) for t in (.07,.306,.677,.975)]
        if any(q is None for q in rings):return
        base=rings[0][0].copy()
        base[1]=crown+.011*height
        if (base[0]-mid)*edge<.242*gap:return
        thickness=rings[0][1]
        if not .046<max(thickness[0],thickness[2])/height<.48:return
        nodes=np.array([data.unproject(p) for p in [base]+[q[0] for q in rings[1:]]])
        length=np.linalg.norm(np.diff(nodes,axis=0),axis=1).sum()
        if length<.087*a.h or length>.391*a.h:return
        if np.min(np.diff(nodes[:,2]))<.011*a.h:return
        t=(crown-y)/height
        edge_weight=smooth(((x-mid)*edge-.104*gap)/(.177*gap))
        weight=smooth((t+.033)/.159)*edge_weight
        if (weight*data.skull>.51).sum()<60:return
        pair.append((nodes,weight,base,height,length))
    if max(p[3] for p in pair)>1.53*min(p[3] for p in pair):return
    for i,(nodes,weight,center,height,length) in enumerate(pair):
        data.add(('earR','earL')[i],boxes[i],nodes[0],data.axes[:,2],weight,.221,
                 pivot_px=center[:2].tolist(),lever=float(height),external=True,
                 joints=nodes[:3].tolist(),tip=nodes[3].tolist(),length=float(length))


def distribute(a,feature,flexible=False):
    """Split the soft moving region without changing skull contribution."""
    import pinna_fit
    m=a.surface()
    root=a.index[feature['name']]
    n=len(a.names)
    knots=pinna_fit.shape(feature) if flexible else np.array(feature['joints'])
    count=len(knots)
    total=n+count-1
    if total>128:raise ValueError('Ear rig exceeds skin limit')
    names=['pinna'+feature['name'][-1]+str(i) for i in range(1,count)]
    assert not set(names)&set(a.names)
    a.names=list(a.names)+names
    a.index={s:i for i,s in enumerate(a.names)}
    a.parent=np.r_[a.parent,root,np.arange(n,total-1)]
    a.p=np.vstack([a.p,knots[1:]])
    a.rel=a.p-a.p[a.parent]
    a.rel[0]=a.p[0]
    js,w=m['joints'],m['weights']
    heights=knots[:,2]
    if np.min(np.diff(heights))<.02:raise ValueError('Inverted ear')
    ids=np.flatnonzero(((js==root)*w).sum(1)>.00001)
    t=(pinna_fit.station(m['v'][ids],feature) if flexible else
          np.interp(m['v'][ids,2],heights,[0.,1.,2.]))
    place=np.abs(t[:,None]-np.arange(count))
    # Preserve all original weight outside the ear, including head/neck.
    row=np.arange(len(ids))[:,None]
    table=np.zeros((len(ids),total))
    np.add.at(table,(row,js[ids]),w[ids])
    parts=np.maximum(0.,1.-place)
    if flexible:
        # Round the neutral line across the small concavity of the front fur.
        soft=pinna_fit.weights(t)
        # A vertex shared with the head retains its original skull weight.
        alone=np.count_nonzero(table,axis=1)==1
        parts[alone]=soft[alone]
    full=np.count_nonzero(table,axis=1)==4
    if full.any():parts[full]=np.eye(count)[parts[full].argmax(1)]
    table[:,np.r_[root,n:total]]=parts*table[:,root,None]
    order=np.argsort(-table,axis=1)[:,:4]
    kept=np.take_along_axis(table,order,axis=1)
    js[ids]=order
    w[ids]=kept/kept.sum(1,keepdims=True)
    return names


def flex(a,clips,features,takes=None):
    import secondary,pinna_fit
    takes=takes or {}
    report={}
    for column,f in enumerate(features):
        if not f.get('external'):continue
        head=a.index['head']
        root=a.index[f['name']]
        n=len(a.names)
        flexible=any('fold' in take and abs(take['fold'][:,column,1:]).max()>.2 for take in takes.values())
        names=distribute(a,f,flexible)
        count=len(names)
        last=n+count-1
        spread=np.eye(3)
        if flexible:
            d=np.abs(pinna_fit.STATIONS[:,None]-[.018,.325,.704])
            spread=np.maximum(0.,1.-d/.33)
            spread/=spread.sum(0)
        end=np.asarray(f['tip'])
        stats={}
        for key,track in clips.items():
            poses=track['poses']
            loop=bool(track['loop'])
            hz=(len(poses)-(not loop))/track['length']
            response=secondary.local_motion(a,poses,f,hz,loop)
            # A short delay carries a filmed perk down the outer cartilage.
            axis=np.asarray(f['axis'])
            measured=np.stack([q.r[head].T@q.r[root] for q in poses])
            angle=Rotation.from_matrix(measured).as_rotvec()@axis
            frames=np.arange(len(poses))
            component=[]
            for j in range(3):
                lag=np.interp(frames-.042*j*hz,frames,angle,period=len(poses) if loop else None)
                follow=(lag-angle)*(.0,.244,.162)[j]
                spring=Rotation.from_matrix(response[:,j]).as_rotvec()
                component.append(spring*(.54,.667,.81)[j]+follow[:,None]*axis)
            angles=np.einsum('kj,jnt->knt',spread,np.stack(component))
            measured=0.
            if flexible and 'fold' in takes.get(key,{}):
                fold=takes[key]['fold'][:,column,1:]
                magnitude=np.linalg.norm(fold,axis=1)
                if not np.isfinite(magnitude).all() or magnitude.max()>3.24:
                    raise ValueError('Invalid filmed ear bend')
                # A full curl leaves little play for superimposed sway.
                angles*=1.-.86*np.clip(magnitude[None,:,None]/2.67,0.,1.)
                fold=fold*np.minimum(1.,2.703/np.maximum(1.e-7,magnitude[:,None]))
                angles+=pinna_fit.DELTA[:,None,None]*fold[None]
                measured=float(np.max(np.linalg.norm(fold,axis=1)))
            turns=Rotation.from_rotvec(angles.reshape(-1,3)).as_matrix().reshape(count+1,len(poses),3,3)
            displacement=[]
            for i,p in enumerate(poses):
                p.p=np.vstack([p.p,np.zeros((count,3))])
                p.r=np.concatenate([p.r,np.zeros((count,3,3))])
                p.a=a
                p.idx=a.index
                p.r[root]=p.r[root]@turns[0][i]
                for j in range(count):
                    child=n+j
                    parent=a.parent[child]
                    p.p[child]=p.p[parent]+p.r[parent]@a.rel[child]
                    p.r[child]=p.r[parent]@turns[j+1][i]
                tip=p.p[last]+p.r[last]@(end-a.p[last])
                displacement.append(p.r[head].T@(tip-p.p[head])-(end-a.p[head]))
            d=np.stack(displacement)
            size=np.linalg.norm(d,axis=1)
            step=np.linalg.norm(np.diff(d,axis=0),axis=1)
            stats[key]=dict(peak_cm=round(float(size.max()),5),p95_cm=round(float(np.quantile(size,.95)),5),
                step_cm=round(float(step.max()),5),portrait_deg=round(float(np.degrees(abs(angle).max())),4),
                fold_deg=round(float(np.degrees(measured)),3),
                seam_cm=round(float(np.linalg.norm(d[-1]-d[0])),5) if loop else 0.)
        report[f['name']]=dict(joints=[f['name']]+names,length_cm=f['length'],tracks=stats)
    return report
