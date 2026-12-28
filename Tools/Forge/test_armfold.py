"""Check joint turn, arm bends and floor clearance on measured wrist paths."""
from pathlib import Path
import argparse,json
import numpy as np
import armfold
from pose import axis

def inspect(key,folder,replace=True,rate=1):
    b=json.loads(next((folder/'Binds').glob('*/'+key.removesuffix('_meshy')+'/rig.json')).read_text())
    if key.endswith('_meshy'):b=json.loads((folder/'Binds/Meshy'/key.removesuffix('_meshy')/'rig.json').read_text())
    side=b['aux']['gripArms'][0]
    names=b['names']
    ids=[names.index(f't{side}_{j}') for j in range(10)]
    rest=np.array(b['rest'])[ids]
    lengths=np.linalg.norm(np.diff(rest,axis=0),axis=-1)
    maximum=[]
    for f in sorted((folder/'runs'/key/'cut').glob('*.npz')):
        d=np.load(f)
        if d['gun']<0:continue
        p=d['positions'][::rate,ids].astype(float)
        expected=p[:,7].copy()
        h=b['size'][2]
        floors=d['positions'][::rate,0,2]-b['rest'][0][2]
        if replace:
            for frame,floor in zip(p,floors):
                links=armfold.chain(lengths[1:7],frame[7]-frame[1],frame,frame[1]-np.array([0,0,floor]),h)
                frame[2:8]=frame[1]+np.cumsum(links,0)
        vec=np.diff(p,axis=1)
        vec=vec/np.linalg.norm(vec,axis=-1)[:,:,None]
        bend=np.degrees(np.arccos(np.clip((vec[:,:-1]*vec[:,1:]).sum(axis=-1),-1,1)))
        shift=np.linalg.norm(p[:,7]-expected,axis=1)
        turn=np.degrees(np.arccos(np.clip((vec[:-1,:7]*vec[1:,:7]).sum(axis=-1),-1,1)))
        miss=p[:,2:6,:2]
        gap=(p[:,2:6,2]-floors[:,None]).min()
        radial=np.linalg.norm(miss,axis=-1).min()
        maximum.append([bend[:,:6].max(),bend[:,6].max(),shift.max(),turn.max(),-gap,-radial])
        if f.stem=='ready_pistol':
            print(key[:7],np.round(p[6],1).tolist())
    metrics=np.max(maximum,axis=0)
    print(key[:7],'old' if not replace else 'new','bend, wrist, error, step, -gap, -radius',metrics.round(3),flush=True)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('key')
    parser.add_argument('--rate',type=int,default=1)
    args=parser.parse_args()
    for version in (False,True):
        inspect(args.key,Path('.'),version,args.rate)
