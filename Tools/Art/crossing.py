"""Offline survey dolly on the same island the match reads. No scene edits."""
import argparse
import json
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter1d, map_coordinates
from scipy.spatial import cKDTree

from shoreline import atlas, CELL, HALF, ROOT, speeds, TITLES


def survey(dest,selection,mode,hz,seconds):
    atlas_dir=ROOT/'Content/Archipelago'
    _,land=atlas(atlas_dir/'Lantern.pni')
    def at(field,xy):
        return map_coordinates(field.astype(float),((xy+HALF)/CELL)[...,::-1].reshape(-1,2).T,
                               order=1,mode='nearest').reshape(xy.shape[:-1])
    trees=np.fromfile(atlas_dir/'Copse.pnf',offset=12,dtype=[('p','<f4',2),('prop','<f4',3),('key','u1',4)])
    field=cKDTree(trees['p']*.01)
    path=ROOT/'Saved/Reach/Shore/shore.json'
    data=json.loads(path.read_text())
    n=round(hz*seconds)
    frames=[]
    record=[]
    for seam in data['transitions']:
        label=seam['edge']
        if selection and label not in selection:continue
        ia,ib=[i for i,t in enumerate(TITLES) if t in label]
        center=np.array(seam['worldM'])
        yaw=np.radians(seam['yaw'])
        axis=np.array([np.cos(yaw),np.sin(yaw)])
        flank=axis[::-1]*[-1,1]
        if mode=='walk':
            run=speeds()[0]
            # Avoid near clipping through trees or structures. Choose from
            # real ground corridors instead of hiding dense patches on film.
            stride=seconds*run
            t=np.arange(n)/hz*run-stride*.5
            cross=center+np.linspace(-72.,72.,110)[:,None]*flank
            lines=cross[:,None,:]+axis*t[None,::3,None]
            clearance=field.query(lines)[0].min(axis=1)
            room=at(land['clear'],lines).min(1)*.01
            z=at(land['z'],lines)*.01
            cover=at(land['w'][:,:,ia],lines).mean(1)/255.
            var=np.abs(np.gradient(z,axis=1)/(3*run/hz))
            merits=np.minimum(np.minimum(clearance,room),5.)-.046*np.linalg.norm(cross-center,axis=1)
            merits-=np.abs(cover-.5)*3.2+12*var.max(1)+np.where(z.min(1)<1,50,0.)
            pos=cross[np.argmax(merits)]+t[:,None]*axis
            elevation=gaussian_filter1d(at(land['z'],pos)*.01,hz*.085)+1.74
            angles=np.arctan2(at(land['z'],pos+axis*11.)*.01-elevation,11.)
            pitch=np.degrees(gaussian_filter1d(angles,hz*.43))-3.
            heading=np.full(n,np.degrees(yaw))
        else:
            distance=np.clip((seam['width10to90M'] or 218.)+108.,242.,395.)
            t=np.arange(n)/n
            along=(t-.5)*distance-44.
            offset=-np.sin((t-.5)*np.pi)*.076*distance
            pos=center+along[:,None]*axis+offset[:,None]*flank
            look=pos+44.*axis-.2*offset[:,None]*flank
            if mode=='high':
                pos=pos+40.*axis
                look=pos+7*axis
            z=at(land['z'],pos)*.01
            eye=86. if mode=='high' else 26.
            elevation=gaussian_filter1d(z,hz*.33)+eye
            target=at(land['z'],look)*.01
            angles=np.arctan2(gaussian_filter1d(target,hz*.6)-elevation,np.linalg.norm(look-pos,axis=1))
            pitch=np.degrees(angles)
            heading=np.degrees(np.arctan2(*(look-pos).T[::-1]))
        lead=len(frames)
        for (x,y),z,p,a in zip(pos,elevation,pitch,heading):
            frames.append(f'f{len(frames):06},{100*x:.2f},{100*y:.2f},{100*z:.2f},{p:.4f},{a:.4f},73,water')
        w=np.array([at(land['w'][:,:,i],pos) for i in [ia,ib]])/255.
        record.append(dict(start=lead,end=len(frames),edge=label,mode=mode,hz=hz,
             metres=round(np.linalg.norm(pos[1:]-pos[:-1],axis=1).sum(),1),
             weights=w[:,[0,n//2,-1]].round(3).tolist(),nearestTree=round(field.query(pos)[0].min(),2)))
        print(label,mode,len(frames),record[-1]['metres'],'m')
    if not frames:raise ValueError('No sites for this selection')
    dest.parent.mkdir(exist_ok=True,parents=True)
    dest.write_text('\n'.join(frames)+'\n')
    dest.with_suffix('.json').write_text(json.dumps(record,indent=2,default=float))


if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('file',type=Path)
    cli.add_argument('sites',nargs='*')
    cli.add_argument('--mode',choices=('walk','cross','high'),default='cross')
    cli.add_argument('--hz',type=int,default=30)
    cli.add_argument('--seconds',type=float,default=7.)
    a=cli.parse_args()
    survey(a.file,a.sites,a.mode,a.hz,a.seconds)
