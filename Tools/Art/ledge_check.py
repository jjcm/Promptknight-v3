"""Audit a full set of before and after ledge tests at the same sample rates.

Pass report stems produced by arm_sweep.py. Example
    --before original24 original30 ... --after update24 update30 ...
All inputs are under Saved/QA as <stem>-arms.json. The companion CSV and
binary dumps are checked against the actual frame numbers and mesh weights.
"""
from argparse import ArgumentParser
from pathlib import Path
import json

from arm_sweep import frames
from skin_motion import SAVED, ROOT, Skin, np

rates=(24,30,45,60,90,120)


def read(stems):
    by_rate={}
    for name in stems:
        path=ROOT/'Saved/QA'/f'{name}-arms.json'
        data=json.loads(path.read_text())['groups'][-1]
        assert data['source']==name
        hz={row['angular']['at']['hz'] for row in data['items']}
        assert len(hz)==1,name
        hz=hz.pop()
        assert hz not in by_rate
        by_rate[hz]=data
    return by_rate


def late_motion(s,indices):
    # Frame-to-frame jumps on the final descent onto the top. Use global
    # orientations so a turn of a parent counts in the motion of the hand.
    ids=[s.bones.index(k) for k in ('wristL','wristR','palmL','palmR')]
    take=indices[(s.phase[indices]>=.90)&(s.index[indices]>0)]
    rotation=s.spin[take][:,ids]@s.spin[take-1][:,ids].swapaxes(-1,-2)
    cosine=(np.trace(rotation,axis1=-2,axis2=-1)-1)/2
    angle=np.degrees(np.arccos(np.clip(cosine,-1,1)))
    i,j=np.unravel_index(angle.argmax(),angle.shape)
    return dict(key=s.key,bone=s.bones[ids[j]],at=s.describe(int(take[i])),degrees=angle[i,j])


def verify(before,after,hz):
    a,b=[g['source'] for g in (before,after)]
    raw_a,raw_b=frames(a),frames(b)
    left,right=[{it['key']:it for it in g['items']} for g in (before,after)]
    assert left.keys()==right.keys()==raw_a.keys()==raw_b.keys()
    notes=[[],[]]
    tilts=[[],[]]
    tips=[[],[]]
    for key in sorted(left):
        old,new=Skin(a,key),Skin(b,key)
        assert old.bones==new.bones and old.parent==new.parent
        assert all(np.array_equal(getattr(old,k),getattr(new,k))
                   for k in ('p','tri','links','weights','rest')),key
        selection=[]
        for i,(s,row,raw) in enumerate(((old,left[key],raw_a[key]),(new,right[key],raw_b[key]))):
            indices=np.where((s.test>=6)&(s.test<=8))[0]
            assert set(s.test[indices])=={6,7,8} and set(s.rate[indices])=={hz}
            assert len(indices)==len(raw)==row['frames']
            assert all(s.index[t]==int(r['frame']) and s.test[t]==int(r['test'])
                       for t,r in zip(indices,raw))
            selection.append(s.info[indices])
            notes[i].append(late_motion(s,indices))
            tilts[i].extend(tilt(s,indices))
            tips[i].extend(pads(s,indices))
        assert np.array_equal(*selection),key
    def sample(g,moves,angles,pad):
        out=dict(g['summary'])
        out['source']=g['source']
        out['tips']=digits(pad)
        out['palms']=dict(samples=len(angles),median=np.median(angles) if angles else None,
                          above_60=sum(1 for a in angles if a>60),p95=np.percentile(angles,95) if angles else None)
        out['max_landing_step']=max(moves,key=lambda r:r['degrees'])
        out['late_by_skin']=moves
        out['tightest']=[dict(key=row['key'],**row['section']) for row in g['items'] if row['section']]
        return out
    return dict(hz=hz,before=sample(before,notes[0],tilts[0],tips[0]),after=sample(after,notes[1],tilts[1],tips[1]))


def pads(s,indices):
    # Look for solid contact with the deck, wherever the finger is above
    # it. A finger over empty space must move to the edge as well as down.
    held=indices[(s.phase[indices]>=.22)&(s.phase[indices]<=.36)]
    by_hand=[]
    for side in 'LR':
        names=['finger'+side+str(j) for j in range(15)]
        if not set(names).issubset(s.bones):continue
        samples=[]
        for i in range(0,15,3):
            group=[s.bones.index(b) for b in names[i:i+3]]
            ids=np.flatnonzero(np.isin(s.links[:,0],group))
            if not len(ids):break
            p=s.points(ids,held)-s.lip[held,None]
            dist=np.hypot(np.minimum(0,p[:,:,0]+6.),p[:,:,2])
            samples.append(dist.min(1))
        if len(samples)==5:by_hand.extend(np.array(samples).T)
    return by_hand


def digits(rows):
    if not len(rows):return None
    data=np.asarray(rows)
    return dict(hands=len(rows),digits=data.size,
                close_digits=int(np.count_nonzero(data<=1.)),
                close_hands=int(np.count_nonzero(np.sum(data<=1.,axis=1)>=3)),
                thumb_median_cm=np.median(data[:,0]),
                fingers_median_cm=np.median(data[:,1:]),
                fingers_p90_cm=np.percentile(data[:,1:],90),
                median_cm=np.median(data))


def tilt(s,indices):
    # Estimate an outward palm normal. Only the complete five-finger
    # convention tells us which knuckle is the index vs little finger.
    held=indices[(s.phase[indices]>=.22)&(s.phase[indices]<=.36)]
    v=s.at[held]
    result=[]
    for sign,side in ((1,'L'),(-1,'R')):
        if not all('finger'+side+str(j) in s.bones for j in range(15)):continue
        def knuckle(j):
            return v[:,s.bones.index('finger'+side+str(j))]
        across=knuckle(3)-knuckle(12)
        ahead=(knuckle(6)+knuckle(9))*.5-v[:,s.bones.index('wrist'+side)]
        normal=sign*np.cross(across,ahead)
        length=np.linalg.norm(normal,axis=-1)
        assert (length>1e-4).all()
        angle=np.degrees(np.arccos(np.clip(-normal[:,2]/length,-1,1)))
        result.extend(angle)
    return result


def aggregate(rows,version):
    data=[g[version] for g in rows]
    def total(name):return sum(row[name] for row in data)
    def peak(name):return max(row[name] for row in data)
    return dict(poses=total('poses'),paired_holds=total('plant_frames'),hand_error_cm=peak('worse_hand_cm'),
                holds_over_cm=total('over_cm'),wall_depth_cm=peak('wall_cm'),
                cross_sections_below_third=total('rings_below_third'),
                severe_arm=np.mean([row['arm']['severe'] for row in data]),
                severe_forearm=np.mean([row['forearm']['severe'] for row in data]),
                worst_angular_rate=peak('peak'),
                max_landing_step=max((row['max_landing_step'] for row in data),key=lambda v:v['degrees']),
                palm_degrees_median=np.mean([row['palms']['median'] for row in data]) if data[0]['palms']['samples'] else None,
                hands_with_digits=sum(row['tips']['hands'] for row in data if row['tips']),
                three_near_deck=sum(row['tips']['close_hands'] for row in data if row['tips']),
                digits_near_deck=sum(row['tips']['close_digits'] for row in data if row['tips']),
                palm_readings=sum(row['palms']['samples'] for row in data),
                palms_above_60=sum(row['palms']['above_60'] for row in data))


def main():
    cli=ArgumentParser(description=__doc__)
    cli.add_argument('--before',nargs='+',required=True)
    cli.add_argument('--after',nargs='+',required=True)
    cli.add_argument('--out',type=Path)
    cli.add_argument('--full',action='store_true',help='Require every biped and all six rates')
    args=cli.parse_args()
    earlier,later=map(read,(args.before,args.after))
    assert earlier.keys()==later.keys() and earlier
    if args.full:
        from practice_reel import roster
        assert sorted(earlier)==list(rates)
        cast={k for k,v in roster().items() if v['shape']=='Biped'}
        for group in later.values():assert {r['key'] for r in group['items']}==cast
    records=[verify(earlier[r],later[r],r) for r in sorted(earlier)]
    report=dict(method='Identical rest meshes, skinning weights, contact inputs and frame times. Real Unreal final poses at three ledge heights. Each skin and each frame rate has equal weight in the area means.',
        stretch='Severe reports percent of rest area experiencing principal stretch over three times or under one third, assigned by the main joint at each triangle corner. Cross sections use projected ring area and include possible folds.',
        contacts='Both hands must reach a patch from the lip to 23 cm beyond it, within 15 cm laterally of their intended contact points. Errors in cm during 22 to 36 percent of the climb. Wall depth over every recorded pose and vertex.',
        angles='At 90 to 100 percent of the motion, track the largest observed change between consecutive wrist or palm frames. Peak angular rates across each entire climb include arm and twist bones in radians per second.',
        digits='Distance from the nearest vertex primarily bound to each digit to the deck or its lip. The hand-level count requires at least three of five digits within 1 cm. Only fully articulated hands with measured vertices on each digit are included.',
        palms='Palm tilt is an estimate from four knuckles and the wrist, in degrees from facing down during the hold. Only hands with all five three-link digits are included. Overall median figure is the mean of the individual frame-rate medians.',
        before=aggregate(records,'before'),after=aggregate(records,'after'),rates=records)
    for side in ('before','after'):print(side,json.dumps(report[side],default=float))
    if args.out:args.out.write_text(json.dumps(report,indent=2,default=float,allow_nan=False)+'\n')


if __name__=='__main__':main()
