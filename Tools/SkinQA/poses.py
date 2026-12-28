"""Operator-only stills from the quantized movement and gear channels."""
from types import SimpleNamespace
import struct

import numpy as np

import beats
import corneas
from production_checkpoint import pending


def picks(tracks,peak):
    """Five samples of the largest joint step, then body and weapon states."""
    focus=peak['track']
    frames=len(tracks[focus][3])
    loop=tracks[focus][2]
    index=peak['frame']%frames
    start=index-2 if loop else max(0,min(index-2,frames-5))
    for j in range(start,start+5):
        i=j%frames
        yield focus,i,50,6,(i==index)
    for clip,t,yaw in [('idle',0.,0),('run',.25,73),('jump',.48,-47),('turn',.56,0),('win',.46,25)]:
        yield clip,round((len(tracks[clip][3])-1)*t),yaw,7,False
    for phase,t,yaw in [('carry',.34,58),('aim',.54,-48),('fire',.24,78),('reload',.46,-28)]:
        for gear in ('pistol','smg','rifle','shotgun','sniper'):
            clip=phase+'_'+gear
            if clip=='reload_rifle':clip='reload'
            yield clip,round((len(tracks[clip][3])-1)*t),yaw,9,False


def frames(actor,bones,tracks,peak,swing):
    """Show the source movement on the final mesh before live contact IK."""
    import arsenal,pose
    from scipy.spatial.transform import Rotation
    previous=None
    for name,frame,yaw,pitch,highlight in picks(tracks,peak):
        track=tracks[name]
        if previous!=name:
            pos,rot,_=beats.unpack(bones,track)
            previous=name
        p=pose.Pose(actor)
        p.p=pos[frame]
        p.r=rot[frame]
        if track[1]>=0:
            values=struct.unpack('<3f4hf',track[3][frame][-24:])
            R=Rotation.from_quat(np.array(values[3:7])/32767.).as_matrix()
            p.mount(track[1],np.array(values[:3]),R,values[7])
        yield name,frame,yaw,pitch,highlight,p,arsenal.equip(p)
    if not swing.startswith(b'MAL2'):return
    import hammer_seat,mallet
    from hammer_motion import CONTACT
    mesh=actor.surface()
    surface=hammer_seat.Surface([b[0] for b in bones],[b[1] for b in bones],actor.p,
                          mesh['v'],mesh['joints'],mesh['weights'])
    clip=hammer_seat.Motion(surface,swing)
    pos,rot,tool,axis=clip.pose()
    for rep in range(clip.reps):
        for t in (.16,.27,CONTACT,.538,.865):
            frame=round(t*(clip.length-1))
            i=rep*clip.length+frame
            origin=actor.p[0]+clip.move[i]
            p=pose.Pose(actor)
            p.p=pos[i]+origin
            p.r=rot[i]
            p.mount(0,tool[i]+origin,axis[i],clip.scale)
            yield 'swing '+str(rep+1),frame,65 if not rep else -47,9,t==CONTACT,p,mallet.equipment(p)


def sheet(target,stamp,portrait,bones,tracks,aux,peak,swing):
    import cv2
    import eyeview,pose,studio
    receipt=target.with_suffix('.sha256')
    token='3 '+stamp
    if target.exists() and receipt.exists() and receipt.read_text()==token:return
    rest=np.asarray([b[2] for b in bones])
    body=portrait['surface']
    keys={b[0]:i for i,b in enumerate(bones)}
    actor=SimpleNamespace(p=rest,index=keys,aux=aux,kind=portrait['kind'],size=np.array(portrait['size']),
                          spec={},h=portrait['size'][2],surface=lambda:body,at=lambda key:rest[keys[key]])
    eyes=[]
    for i,eye in enumerate(portrait.get('eyes',[])):
        raw={'profile':portrait['profile'],'pts'+str(i):eye['lid'],'tb'+str(i):eye['tb']}
        lens=eyeview.surface(actor,raw,i,res=192)
        lens['joints']=np.column_stack([np.full(len(lens['v']),keys['head']),eye['joints'].ravel()])
        wt=eye['weights'].ravel()
        lens['weights']=np.column_stack([1.-wt,wt])
        eyes.append(lens)
    rows=[]
    for name,frame,yaw,pitch,highlight,pose_now,gear in frames(actor,bones,tracks,peak,swing):
        meshes=[pose.Actor.deform(actor,pose_now)]
        for patch in eyes:
            pts=corneas.positions(rest,pose_now.p,pose_now.r,patch['v'],patch['joints'],patch['weights'])
            meshes.append(dict(patch,v=pts,n=patch['n']@pose_now.rot('head').T))
        meshes.extend(gear)
        if gear and actor.kind in ('quadruped','hover','serpent'):
            # The flank mount is hidden from the left.
            yaw=abs(yaw)
        view=studio.camera(yaw,pitch)
        width,height=352,276
        box=np.vstack([m['v'] for m in meshes])@view
        center=((box.min(0)+box.max(0))*.5)@view.T
        step=max(np.ptp(box[:,:2],axis=0)/[width,height])*1.10
        buffer=None
        for mesh in meshes:
            buffer=studio.project(mesh,width,height,view,step,height*.5,center,buffer=buffer)
        image=buffer[0]
        tile=np.empty((height+35,width,3),dtype='u1')
        tile[:]=[29,40,63]
        tile[:height]=np.where(image[:,:,3,None]>0,image[:,:,:3],[44,60,89])
        label=name.replace('_',' ')+'  /  '+str(frame)
        cv2.putText(tile,label,(13,height+22),cv2.FONT_HERSHEY_SIMPLEX,.56,
                    (214,247,87) if highlight else (217,226,244),1,cv2.LINE_AA)
        if highlight:cv2.rectangle(tile,(1,1),(width-2,height+33),(214,247,87),2)
        tile[0,:]=tile[:,0]=[15,22,38]
        rows.append(tile)
    grid=np.vstack([np.hstack(rows[k:k+5]) for k in range(0,len(rows),5)])
    ok,data=cv2.imencode('.jpg',grid[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,94])
    if not ok:raise OSError('Could not encode movement samples')
    with pending(target) as out:out.write(data.tobytes())
    with pending(receipt) as out:out.write(token.encode())
