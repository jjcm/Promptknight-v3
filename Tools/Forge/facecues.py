"""A separate close camera for lid motion. Never mix this footage with body reads."""
from pathlib import Path
import argparse,json,hashlib,sys
import numpy as np
import cv2
import faceview,studio

def boxes(detection):
    if detection.get('type','') in ('robot','hidden','unknown'):return
    array=np.asarray(detection.get('eyes',[]),float)
    if array.shape!=(2,4) or not np.isfinite(array).all():return
    array=np.array(sorted(array,key=lambda b:b[0]))/1000.
    if array.min()<.006 or array.max()>.994:return
    mid=(array[:,:2]+array[:,2:])*.5
    gap=mid[1]-mid[0]
    sz=array[:,2:]-array[:,:2]
    if gap[0]<.084 or gap[0]>.782 or abs(gap[1])>gap[0]*.145:return
    if sz.min()<.019 or sz.max()>.314 or np.any(sz.max(0)>1.82*sz.min(0)):return
    if abs(mid[:,0].mean()-.5)>.173 or min(sz[:,0])/gap[0]<.112 or sz[:,0].max()/gap[0]>.818:return
    # Foreshortened on a creature with side-facing eyes. This is only
    # a seed for the side cameras. Both must confirm the entire rim.
    narrow=detection.get('type') in ('animal','creature') and gap[0]>.21 and sz[:,0].max()<gap[0]*.345
    if np.any(sz[:,0]/sz[:,1]>3.1) or np.any(sz[:,0]/sz[:,1]<(.305 if narrow else .6)):return
    return array

def shoot(a,key,root=Path('Expressions'),alternates=False,shared=False,wide=False):
    home=root/key
    if not (home/'boxes.json').is_file():return []
    cam=json.loads((home/'portrait.json').read_text())
    det=json.loads((home/'boxes.json').read_text())
    pair=boxes(det)
    if pair is None:
        print(key,'no paired visible eyes',flush=True)
        return []
    w,h=1024,576
    mid=((pair[:,2:]+pair[:,:2])*.5).mean(0)
    span=pair[1,2]-pair[0,0]
    width=max(span*1.49,(pair[0,3]-pair[0,1])*6.7)
    if wide:width=max(width*1.64,1.18)
    pix=width*cam['size']/w
    offset=mid*cam['size']-pix*np.array([.5*w,h*.482])
    axes=np.array(cam['axes'])
    aim=(offset+pix*np.array([w,h])*.5)-cam['size']*.5
    center=np.array(cam['mid'])+(axes[:,:2]@aim)*cam['step']
    import eyeview
    image,bounds=eyeview.photo(a,home,w,h,axes,cam['step']*pix,center)
    role='eyes_'+key if shared else key
    batch=Path('.') if shared else root
    out=batch/'runs'/role
    for d in ('ref','cues','films'):(out/d).mkdir(parents=True,exist_ok=True)
    f=out/'ref'/('portrait.png' if wide else 'eyes.png')
    films=['watch'] if wide else ['blink','glance']
    if any((out/'films'/(name+'.mp4')).exists() for name in films):
        # Reconnecting must not change the first frame of an existing take.
        prev=cv2.imread(str(f))
        if prev is None or not np.array_equal(prev,image[:,:,2::-1]):raise ValueError('Eye reference changed during capture')
    elif not cv2.imwrite(str(f),image[:,:,2::-1]):raise OSError(str(f))
    regions=((pair.reshape(-1,2)*cam['size']-offset)/pix).reshape(2,4)
    if len(bounds)==2:regions=bounds
    faceview.write(home/('wide.json' if wide else 'crop.json'),dict(step=float(pix),offset=offset.tolist(),regions=regions.tolist(),
                          ref=hashlib.sha256(f.read_bytes()).hexdigest(),width=w,height=h))
    cue='A single continuous locked extreme close-up of the eyes of this exact stylized 3D game character. '
    steady=(' Keep both eyes fully inside the static frame. Head absolutely still, mouth still, only the eyelids and pupils move. '
            'Keep the shape, structure, colors, skin, spot pattern, and number of eyes exactly as shown. Maintain the exact sculpt and lighting. '
            'No camera movement, no transitions, no cuts, no text, no effects.')
    moves=dict(blink=('The character stares calmly. Then both upper eyelids sweep completely closed for one natural quick blink and reopen. '
                    'Pause a moment, then blink once more, closing both eyes together and opening again. Finally look straight ahead. '
                    'The eye openings disappear under their lids with every blink.'))
    if alternates:
        moves['glance']=('After a beat, the gaze darts subtly to the left then to the right. The head stays still. '
                    'Both eyelids blink shut and open again. The gaze returns to the center.')
    if wide:
        cue='A single medium close portrait of this exact game character against a flat backdrop. Fixed webcam. '
        moves=dict(watch=('The head is still like a statue. Both black pupils distinctly flick to screen left, hold, '
                    'then both pupils look to screen right. The head stays facing us. The character blinks briefly, '
                    'both upper lids closing in unison, then opens both eyes looking forward.'))
    import led
    if led.panel(a):
        cue='Locked extreme close up of an electronic screen on the same game character. Flat illuminated eyes on a glass display. '
        steady=(' The rest of the machine is still. Preserve the original eye color, shape and lighting. '
                'No human anatomy, no camera movement, no transition, no cuts, no text.')
        if 'blink' in moves:
            moves['blink']=('Both luminous eyes compress vertically down to a horizontal line, disappear and quickly reopen like a blink. '
                            'Repeat the blink once more. Keep the same pair of digital eyes.')
        if 'glance' in moves:
            moves['glance']=('The glow in both eyes moves gently to the left then the right. '
                             'The eyes blink off briefly and reopen, looking forward.')
    result=[]
    for label,description in moves.items():
        seed=int(hashlib.sha256((key+'NightLook'+label).encode()).hexdigest()[:7],16)
        spec=dict(role=role,action=label,name=label,ref=f.name,seed=seed,prompt=cue+description+steady,
                  loop_pose=True,frames=124,width=w,height=h)
        path=out/'cues'/(label+'.json')
        if path.exists():
            if spec!=json.loads(path.read_text()):raise ValueError('Reusing a different cue')
        else:faceview.write(path,spec)
        result.append(str(path.relative_to(batch)))
    print(key,' '.join(moves),flush=True)
    return result

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--alternates',action='store_true')
    ap.add_argument('--list',default='eyes.list')
    ap.add_argument('--shared',action='store_true')
    ap.add_argument('--wide',action='store_true')
    args=ap.parse_args()
    paths=[]
    for key in args.roles:
        paths+=shoot(faceview.actor(key),key,alternates=args.alternates,shared=args.shared,wide=args.wide)
    (Path('Expressions')/args.list).write_text(''.join(name+'\n' for name in paths))
