"""Additional diagnostics for a sliding hound across equipment and form factors."""
import csv
from skin_motion import *


def inspect(tag,key):
    s=Skin(tag,key)
    hz=30
    data=np.load(SAVED/tag/(key+'-load.npz'))['areas']
    subset=np.flatnonzero((s.test<=5)&(s.rate==hz))
    held=np.flatnonzero((s.test<=5)&(s.rate==hz)&(s.phase>=.265)&(s.phase<=.62))
    counts=data[subset,-1]
    ratio=counts[:,3]/counts[:,0]
    peak=subset[ratio.argmax()]
    p=s.describe(peak)
    bad=counts[:,4]/counts[:,0]
    # Find the lower skin on each paw rather than the height of a joint.
    report={}
    max_turn=[]
    for pair in ('frontR','frontL','backR','backL'):
        bone=s.bones.index(pair)
        ids=np.flatnonzero(s.links[:,0]==bone)
        if not len(ids):continue
        floor=np.min(s.points(ids,held)[:,:,2],axis=1)
        report[pair]=(round(float(floor.mean()),2),round(float(floor.max()),2))
        chain=[bone,s.parent[bone],s.parent[s.parent[bone]],s.parent[s.parent[s.parent[bone]]]]
        q=s.spin[subset[:,None],np.array(chain)[None,:]]
        angle=Rotation.from_matrix((q[1:]@q[:-1].swapaxes(-1,-2)).reshape(-1,3,3)).magnitude().reshape(-1,4)
        angle[s.index[subset[1:]]==0]=0
        i,j=np.unravel_index(angle.argmax(),angle.shape)
        max_turn.append((round(float(np.degrees(angle[i,j])),2),s.bones[chain[j]],s.describe(subset[i+1])))
    return dict(key=key,mean=round(float(100*ratio.mean()),3),peak=round(float(100*ratio.max()),3),peak_pose=p,
        severe=round(float(100*bad.mean()),3),pads=report,turn=max(max_turn,key=lambda val:val[0]))


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('tags',nargs='+')
    p.add_argument('--out',type=Path)
    args=p.parse_args()
    result={}
    for tag in args.tags:
        result[tag]=[]
        for key in 'dash dash_meshy guest_ice guest_fox guest_mochi guest_biscuit'.split():
            if not (SAVED/tag/(key+'.nsb')).exists():continue
            v=inspect(tag,key)
            result[tag].append(v)
            print(tag,key,v['mean'],v['peak'],v['severe'],round(np.mean([x[0]for x in v['pads'].values()]),2),max(x[1]for x in v['pads'].values()),*v['turn'][:2])
    if args.out:args.out.write_text(json.dumps(result,indent=2)+'\n')
