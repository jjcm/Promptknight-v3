"""An optional third portrait lens for the jaw, eyebrows or ears.

Locate motion in coordinates of an orthographic photo of the rig, with
extra space for ear tips. Store the projection and the actual focal scale.
"""
from pathlib import Path
import argparse,hashlib,json
import numpy as np
import cv2
import faceview,eyeview

def read(path):return json.loads(path.read_text())
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def photo(key,root=Path('Expressions'),*,preview=None):
    home=root/key
    socket=read(home/'socket.json')
    if not socket.get('enabled') or socket['type'] not in ('human','animal'):return []
    model=faceview.actor(key)
    tag=model.index['head']
    m=model.surface()
    head=[tag]+[model.index[name] for name in ('earR','earL') if name in model.index]
    pts=m['v'][np.isin(m['joints'][:,0],head)&(m['weights'][:,0]>.45)]
    axes=np.array(read(home/'portrait.json')['axes'])
    q=pts@axes
    lo,hi=q.min(0),q.max(0)
    center=(hi+lo)*.5
    span=hi-lo
    with np.load(home/'sockets.npz') as eyes:
        anchors=np.stack([eyes['pts'+k].mean((0,1))+model.at('head') for k in ('0','1')])
    spacing=np.linalg.norm(anchors[1]-anchors[0])
    if not .068<spacing/span.max()<.747:return []
    if not np.isfinite(spacing) or spacing<.05:return []
    height=576
    if socket['type']=='animal':
        scale=max(span[0]/885.,span[1]/510.)
    else:
        # Human ears and hair are not the controls. Give the visible brow
        # and chin more pixels while leaving room for cheek movement.
        scale=max(span[0]/888.,min(span[1]/502.,spacing/149.))
        center[1]=(anchors@axes).mean(0)[1]+spacing*.199
    center=center@axes.T
    img,bboxes=eyeview.photo(model,home,1024,height,axes,scale,center)
    if preview is not None:
        # This early view is disposable. Only the regular acting pass
        # can commit the final camera, its reference or any take.
        if not cv2.imwrite(str(preview),img[:,:,::-1]):raise OSError(str(preview))
        return [key]
    ref=home/'acting.png'
    data=home/'acting.json'
    if ref.is_file() and data.is_file() and read(data)['ref']==digest(ref):
        if not np.array_equal(cv2.imread(str(ref)),img[:,:,::-1]):raise ValueError('Acting reference changed')
    else:
        if not cv2.imwrite(str(ref),img[:,:,::-1]):raise OSError(str(ref))
    faceview.write(data,dict(axes=axes.tolist(),center=center.tolist(),step=float(scale),regions=bboxes.tolist(),
         style=socket['type'],ref=digest(ref),width=1024,height=height))
    return [key]

ANIMAL={'breath':"It pants very lightly, the soft lower jaw dipping and rising twice. The two ears briefly perk up toward a sound, gently rotate outward and relax back to their original position. The nose and skull stay still.",
        'cheer':"Both pointed ears stand up a little, then splay outward cheerfully. The mouth opens into a wider happy pant with visible tongue and then closes to its initial shape. The upright ears relax back to their original position. The nose and skull stay still."}
HUMAN={'breath':"The face relaxes from this grin into a softer smile, the lower lip rises gently. The brows lift very slightly. The lips part again into the original smile, like a quiet breath.",
       'cheer':"The eyebrows rise in delight. The cheeks rise and the smile breaks into a brief laugh with the jaw visibly dropping, then the mouth returns to the exact original smile and the brows relax."}
def shoot(key,shared=False):
    home=Path('Expressions')/key
    if not (home/'acting.json').is_file():return []
    record=read(home/'acting.json')
    if record['ref']!=digest(home/'acting.png'):raise ValueError('Portrait mismatch')
    batch=Path('.') if shared else Path('Expressions')
    role='eyes_'+key if shared else key
    folder=batch/'runs'/role
    for part in ('ref','cues','films'):(folder/part).mkdir(parents=True,exist_ok=True)
    file=folder/'ref/acting.png'
    if not file.is_file():file.write_bytes((home/'acting.png').read_bytes())
    if digest(file)!=record['ref']:raise ValueError('Different reference')
    actions=ANIMAL if record['style']=='animal' else HUMAN
    cues=[]
    for label,action in actions.items():
        prompt=("A single continuous locked front portrait of this exact stylized 3D game character against a solid slate backdrop. "
            +action+" Keep the head completely still and facing straight at the camera. Only soft facial movements. "
            "Keep the exact design, fur, clothing, colors and lighting. No camera movement, no cuts, no talking, no text, no effects. "
            "Start and end with the same expression.")
        seed=int(hashlib.sha256((key+'Lantern'+label).encode()).hexdigest()[:7],16)
        path=folder/'cues'/(label+'.json')
        spec=dict(role=role,action=label,name=label,seed=seed,ref='acting.png',prompt=prompt,loop_pose=True,frames=124,width=1024,height=576)
        if path.is_file() and read(path)!=spec:raise ValueError('Cue already used')
        faceview.write(path,spec)
        cues.append(str(path.relative_to(batch)))
    return cues

if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('keys',nargs='+')
    cli.add_argument('--shared',action='store_true')
    args=cli.parse_args()
    cues=[]
    for key in args.keys:
        if photo(key):cues+=shoot(key,args.shared)
    print(len(cues),'portrait takes',flush=True)
    (Path('Expressions')/'acting.list').write_text(''.join(k+'\n' for k in cues))
