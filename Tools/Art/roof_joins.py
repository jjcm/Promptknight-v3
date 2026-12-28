"""Verify the two porch joins and six regular joins of each Mooncap.

Read the actual independent roof render sections in -NightModelTrace. Compare
the spring line, shell, rolled edge and crown, including surface normals
and the tint at each paired vertex. All measurements use centimetres and world space.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from edge_lighting import chunks
from overlooks import plots


def inspect(tag):
    houses=[site for site in plots() if site[5]==7]
    centers=np.array(houses)[:,:2]
    petals=[[] for _ in houses]
    for pid,cloth,material,base,p,f in chunks(tag):
        if cloth or material%256!=3:continue
        d=((centers-base[:2])**2).sum(1)
        idx=int(d.argmin())
        if d[idx]>910**2:continue
        if not 455<np.sqrt(d[idx])<535 or len(p)<117:continue
        # A thin eight-panel mushroom has eight or sixteen angular
        # intervals per petal depending on the sculpt. Find the end
        # of its first row by its 45-degree angular span.
        relative=p[:17,:2]+base[:2]-centers[idx]
        angles=np.unwrap(np.arctan2(relative[:,1],relative[:,0]))
        width=next((q+1 for q in (8,16) if abs(abs(angles[q]-angles[0])-np.pi/4)<1.e-5),0)
        if not width or len(p)<width*13:continue
        # The crown ring lands at 156 cm. Earlier sculpts use nine
        # knots on the cap, later ones thirteen, plus four for the hem.
        radius=lambda i: np.linalg.norm(p[i*width,:2]+base[:2]-centers[idx])
        rows=next((r for r in (13,17) if len(p)>=r*width and 150<radius(r-1)<162),None)
        if rows is None:continue
        grid=p[:rows*width].copy().reshape(rows,width,12)
        world=grid[:,:,:3].astype('f8')+base
        # The first row of a roof section is the underside at the wall.
        radii=np.linalg.norm(world[0,:,:2]-centers[idx],axis=1)
        if (radii<450).any() or (radii>530).any():continue
        # Both shared edges must be part of the rendered surface.
        live=set(f.ravel())
        assert all(i*width+j in live for i in range(rows) for j in [0,width-1])
        petals[idx].append((pid,world,grid[:,:,3:6],grid[:,:,6:9]))
    results=[]
    sample_count=0
    for h,panels in zip(houses,petals):
        assert len(panels)==8 and panels[-1][0]==panels[0][0]+7,(h,len(panels))
        for k,(pid,a,n,c) in enumerate(panels):
            nxt,b,m,d=panels[(k+1)%8]
            error=np.linalg.norm(a[:,-1]-b[:,0],axis=1)
            sample_count+=len(error)
            angle=np.degrees(np.arccos(np.clip((n[:,-1]*m[:,0]).sum(-1),-1,1)))
            shade=np.abs(c[:,-1]-d[:,0]).max(axis=1)
            results.append(dict(edition=h[6],panels=[pid,nxt],porch=k in [0,7],
                peakCm=round(float(error.max()),6),wallCm=round(float(error[-5 if len(error)==17 else -3]),6),
                peakDegrees=round(float(angle.max()),4),
                peakRGB=round(float(shade.max()),6)))
    return dict(capture=tag,houses=len(houses),joins=len(results),samples=sample_count,
                peakCm=max(r['peakCm'] for r in results),
                wallCm=max(r['wallCm'] for r in results),
                peakDegrees=max(r['peakDegrees'] for r in results),
                peakRGB=max(r['peakRGB'] for r in results),
                openOver1mm=sum(r['peakCm']>.1 for r in results),measurements=results)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base')
    parser.add_argument('result',nargs='?')
    parser.add_argument('--write',type=Path)
    a=parser.parse_args()
    data=[inspect(tag) for tag in (a.base,a.result) if tag]
    for report in data:print({k:v for k,v in report.items() if k!='measurements'})
    if a.result:
        before,after=data
        assert before['joins']==after['joins']==144
        assert [(q['edition'],q['panels']) for q in before['measurements']]==[(q['edition'],q['panels']) for q in after['measurements']]
        assert after['openOver1mm']==0 and after['peakDegrees']<.1 and after['peakRGB']<.002
    if a.write:
        a.write.write_text(json.dumps(dict(method=__doc__,renders=data),indent=1)+'\n')
