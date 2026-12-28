"""Test a clear helmet for a false, opaque face before filming.

A transparent shell has no special meaning in the opaque game material.
Require two separate sources of evidence. The original design must show
a centred pair of eyes, and the 3D reconstruction must put a dark translucent
surface well in front of a pair of actual buried sockets. Uncertain cases
keep the usual fit and inspection path. No extra drawing or motion pass.
"""
from dataclasses import dataclass
from pathlib import Path
import numpy as np
import cv2


@dataclass
class Drawing:
    rgb: np.ndarray
    cx: float
    floor: float
    pitch: float
    eyes: np.ndarray
    bill: np.ndarray
    crown: float
    widths: np.ndarray
    bright: np.ndarray


def eligible(spec, referenced):
    if referenced or spec.get("rig") != "biped":
        return False
    from brief import beaked_visor
    prompt = spec.get("original", "")
    design = spec.get("prompt", "")
    if not prompt or not design or not beaked_visor(prompt,design):
        return False
    # Reject custom trim even on an otherwise white shell. Avoid changing
    # an explicit colour in the prompt or a player-specified decoration.
    import re
    if re.search(r'\b(?:stripes?|striped|plumes?|decals?|trim|letters?|writing|'
                 r'signature|insignia|painted|drawings?|runes?|glitter|spikes?|'
                 r'antenna\w*|headphones?|ears?|embellished|decorations?|patches)\b',
                 prompt,re.I):
        return False
    hue=(r'(?:red|orange|yellow|green|blue|violet|purple|lavender|pink|cyan|'
         r'brown|black|brass|silver|gold|golden|colou?red|rainbow|teal|tinted)')
    return not re.search(r'\b'+hue+r'(?:[ -]+\w+){0,4}[ -]+(?:visor|helmet)\b|'
                         r'\b(?:visor|helmet)[ -]+(?:in|is|of|with|painted)[ -]+'
                         r'(?:a[ -]+)?'+hue+r'\b',prompt,re.I)


def parts(mask, count):
    _, _, bounds, centers = cv2.connectedComponentsWithStats(mask.astype("u1"), 8)
    return [(bounds[k], centers[k]) for k in np.argsort(-bounds[:, 4])[:count+1] if k]


def inspect_image(image, height):
    if image.ndim != 3 or image.shape[2] != 4 or min(image.shape[:2]) < 512:
        return
    inside = image[:, :, 3] > 128
    y, x = np.nonzero(inside)
    if len(y) < inside.size*.04 or np.ptp(y) < 465:
        return
    cx, top, floor = float(x.min()+x.max())*.5, int(y.min()), int(y.max())
    span = floor-top
    pitch = height/span
    rgb = np.ascontiguousarray(image[:, :, :3])
    grayscale = cv2.cvtColor(rgb, cv2.COLOR_RGB2GRAY)
    r, g, b = rgb.astype("f").transpose(2, 0, 1)
    y, x = np.ogrid[:len(image), :image.shape[1]]
    window = (np.abs(x-cx)<.15*span) & (y<top+.23*span) & inside
    # A bright continuous bill on a dark head gives a second, independent
    # landmark. Leave multicoloured markings and side profiles alone.
    gold = window & (r>125) & (g>62) & (r>1.8*b) & (r>1.1*g)
    parts_bill = parts(gold, 2)
    if not parts_bill:
        return
    (u,v,w,h,area), center = parts_bill[0]
    if (not .043 < w/span < .13 or not .24 < h/w < .82 or
            area < w*h*.33 or abs(center[0]-cx) > w*.12 or
            not .065 < (v-top)/span < .185):
        return
    near = window & (y>v-.81*w) & (y<v+.08*w) & (np.abs(x-cx)<1.1*w)
    found = []
    for (left, high, dx, dy, mass), point in parts(near & (grayscale<26), 14):
        if not (.18*w<dx<.55*w and .13*w<dy<.46*w and mass>.14*dx*dy):
            continue
        if not (.37*w < abs(point[0]-cx) < .93*w and v-.48*w < point[1] < v):
            continue
        region = grayscale[high:high+dy, left:left+dx]
        if np.count_nonzero(region>92) < max(2, .005*dx*dy):
            continue
        found.append([*point,dx,dy])
    if len(found)!=2:
        return
    pair = np.array(sorted(found))
    if (abs(pair[:,0].mean()-cx)>.08*w or np.ptp(pair[:,1])>.08*w or
            (pair[:,2:4].min(0)<.67*pair[:,2:4].max(0)).any()):
        return
    # Walk the dark outline outwards from the centre, filling the eyes and
    # beak. The collar and helmet rim stay separate from the feather contour.
    from scipy.ndimage import gaussian_filter1d
    black = window & ((grayscale<128) | gold)
    lengths = []
    middle = round(cx)
    for row in black[top:v+h+1]:
        gap = np.flatnonzero(~row[middle:])
        back = np.flatnonzero(~row[:middle][::-1])
        lengths.append(.5*((gap[0] if gap.size else 0)+(back[0] if back.size else 0)))
    lengths = np.asarray(lengths)
    valid = np.flatnonzero(lengths>.18*w)
    if not valid.size:
        return
    first = int(valid[0])
    # Small white highlights make gaps. Use a smooth widening silhouette
    # only when crown, eye line and bill agree on the same head.
    if not .65*w < v-top-first < 1.7*w:
        return
    radii = lengths[first:]
    if not .83*w < np.median(radii[-int(.24*w):]) < 1.58*w:
        return
    if (radii<.25*w).sum()>.08*len(radii):
        return
    radii = gaussian_filter1d(np.maximum.accumulate(radii),1.7)
    radii = np.r_[0.,.57*radii[0],radii]
    return Drawing(rgb,cx,floor,pitch,pair,np.array([u,v,w,h]),top+first-2,radii,
                   np.median(rgb[gold],axis=0))


@dataclass
class Shell:
    center: np.ndarray
    radius: float
    sockets: np.ndarray
    opacity: float
    contrast: float


def measure(mesh, alpha, height, drawing):
    """Find two buried eye globes by topology, without a face classifier."""
    from scipy.sparse import csr_matrix
    from scipy.sparse.csgraph import connected_components
    v, f = mesh["v"], mesh["f"]
    if alpha.shape != mesh["tex"].shape[:2] or v.shape[0]>180000:
        return
    # Weld position only, so UV splits cannot be mistaken for sockets.
    _, inv = np.unique(np.round(v/height, 5), axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    count = int(inv.max())+1
    edges = inv[np.concatenate([f[:,:2], f[:,1:]])]
    graph = csr_matrix((np.ones(len(edges),dtype="u1"),edges.T),shape=(count,count))
    _, labels = connected_components(graph,directed=False)
    component = labels[inv[f[:,0]]]
    sizes = np.bincount(component)
    mid = .5*(v[:,1].min()+v[:,1].max())
    eyes = []
    for k in np.flatnonzero((sizes>=96)&(sizes<=len(f)*.07)):
        pts = v[np.unique(f[component==k])]
        span = np.ptp(pts, axis=0)
        ctr = (pts.max(0)+pts.min(0))*.5
        if (.013*height < span.min() and span.max()<.068*height and
                span.min()>.57*span.max() and .81*height<ctr[2]<.96*height and
                .013*height<abs(ctr[1]-mid)<.084*height):
            eyes.append((ctr, span, int(sizes[k])))
    if len(eyes)!=2:
        return
    centers, sizes, mass = map(np.asarray,zip(*sorted(eyes,key=lambda part:part[0][1])))
    eye = centers.mean(0)
    separation = np.ptp(centers[:,1])
    expected = np.ptp(drawing.eyes[:,0])*drawing.pitch
    if (not .54*expected < separation < 1.37*expected or
            np.linalg.norm(centers[0,[0,2]]-centers[1,[0,2]])>.13*separation or
            abs(eye[1]-mid)>.12*separation or
            (sizes.min(0)<.80*sizes.max(0)).any() or mass.min()<.64*mass.max() or
            abs((drawing.floor-drawing.eyes[:,1].mean())*drawing.pitch-eye[2])>.22*separation):
        return
    # Fit the top spherical cross section with robust shell extents.
    up = v[(v[:,2]>eye[2]-.4*separation)&(v[:,2]<eye[2]+.3*separation)]
    if len(up)<96:
        return
    lo, hi = np.quantile(up,[.003,.997],axis=0)
    radius = (hi[1]-lo[1])*.5
    center = (lo+hi)*.5
    center[2]=height-radius
    if (not .102*height<radius<.19*height or
            not .71*radius<(hi[0]-lo[0])*.5<1.32*radius or
            not .44*radius<drawing.widths.max()*drawing.pitch<.89*radius or
            not -.14*radius<eye[2]-center[2]<.4*radius):
        return
    from studio import project,camera
    n=384
    scale=2.25*radius/n
    view=dict(mesh,tex=np.repeat(alpha[:,:,None],3,axis=2))
    op,depth=project(view,n,n,camera(),scale,n*.5,center,flat=True)
    img,_=project(mesh,n,n,camera(),scale,n*.5,center,flat=True)
    opacity=[]
    contrast=[]
    for point in centers:
        i,j=np.rint(n*.5-(point[1:]-center[1:])/scale).astype(int)
        r=round(.115*radius/scale)
        if min(i,j)<r or max(i,j)>=n-r:
            return
        patch=np.s_[j-r:j+r,i-r:i+r]
        depth_gap=np.median(depth[patch])+center[0]-point[0]
        if not .27*radius<depth_gap<.98*radius or np.mean(img[patch][:,:,3]>0)<.96:
            return
        opacity.append(np.median(op[patch][:,:,0])/255.)
        bright=img[patch][:,:,:3].mean(2)
        if np.median(bright)>43. or np.quantile(bright,.99)>73.:
            return
        contrast.append(np.ptp(np.quantile(bright,[.02,.98])))
    if max(opacity)>.62 or max(contrast)>24.:
        return
    return Shell(center,float(radius),centers,float(np.mean(opacity)),float(max(contrast)))


def safe_section(mesh, head, shell):
    """Cut only a rigid, isolated head with a collar entirely inside our rim."""
    v,f=mesh['v'],mesh['f']
    p=(v-shell.center)/shell.radius
    above=p[:,2]>-.866
    if not 300<above.sum()<.71*len(p):
        return False
    cut=above[f].any(axis=1)&~above[f].all(axis=1)
    if not cut.any():
        return False
    seam=p[f[cut].ravel()]
    dist=np.linalg.norm(seam[:,:2]+[.088,0.],axis=1)
    if (np.max(dist)>1.018 or seam[:,2].min()<-.973 or
            np.linalg.norm(p[above],axis=1).max()>1.38 or
            np.abs(p[above,1]).max()>1.12 or
            np.abs(p[above,0]).max()>1.26):
        return False
    weights=np.sum(mesh['weights'][above]*(mesh['joints'][above]==head),axis=1)
    return bool(weights.min()>.82 and weights.mean()>.993)


def white_shell(mesh, shell):
    """Don't replace custom paint or a patterned suit with a neutral collar."""
    from studio import project,camera
    image,_=project(mesh,512,512,camera(),2.3*shell.radius/512,256,shell.center,flat=True)
    for y,x in ((slice(438,465),slice(180,315)),(slice(34,55),slice(220,288))):
        patch=image[y,x]
        med=np.median(patch[:,:,:3],axis=(0,1))
        if (np.mean(patch[:,:,3]>128)<.95 or med.min()<135 or np.ptp(med)>30 or
                np.mean(np.ptp(patch[:,:,:3],axis=2)>58)>.09):
            return False
    return True


def see_both(mesh, d, shell):
    """Both sides must still show the original highlights after filtering."""
    from studio import project,camera
    pitch=2.3*shell.radius/512
    expected=[]
    for u,v,_,_ in d.eyes:
        target=np.array([shell.sockets[:,0].mean()+.106*shell.radius-shell.center[0],
                         (d.cx-u)*d.pitch,(d.floor-v)*d.pitch-shell.center[2]])
        expected.append(target)
    trials=[]
    for yaw in (0,-24,24):
        view=camera(yaw)
        img,_=project(mesh,512,512,view,pitch,256,shell.center,flat=True)
        pair=[]
        for coord in expected:
            x,y=np.rint((coord@view)[:2]/pitch+256).astype(int)
            if min(x,y)<20 or max(x,y)>491:
                return
            patch=img[y-20:y+20,x-20:x+20]
            value=patch[:,:,:3].mean(axis=2)
            bright=np.count_nonzero(value>126)
            if (np.min(patch[:,:,3])<128 or np.quantile(value,.35)>49 or
                    np.quantile(value,.98)<97 or not 16<=bright<440):
                return
            pair.append(int(bright))
        trials.append(dict(yaw=yaw,highlights=pair))
    return trials


def repair(folder, source, concept, *, referenced):
    """Only ever called between fitting and the first camera.

    No appearance guesses for opaque materials, reference photos, previously
    dressed materials or already animated actors. A rejected candidate never
    replaces the working surface. A hard stop retries from the cached sculpt
    because produce writes its fitted receipt after this step.
    """
    from pose import Actor,finish_tangents
    import json,shutil,tempfile
    import trimesh
    import pack,finish,fitcheck,visor_form
    actor=Actor(folder)
    if not eligible(actor.spec,referenced) or source.stem!=actor.key:
        return
    if any((folder/n).exists() for n in ('felt.npy','felt.json','anchors.npz','patches.json',
                                         'patches.npz','body.bin','visor.json')):
        return
    pic=cv2.imread(str(concept),cv2.IMREAD_UNCHANGED)
    if pic is None or pic.ndim!=3 or pic.shape[2]!=4 or pic.dtype!=np.uint8:
        return
    d=inspect_image(cv2.cvtColor(pic,cv2.COLOR_BGRA2RGBA),actor.h)
    if d is None:
        return
    glb=trimesh.load_scene(source,process=False).to_geometry()
    texture=getattr(glb.visual.material,'baseColorTexture',None)
    if texture is None or texture.mode!='RGBA' or texture.size!=(2048,2048):
        return
    pixels=np.asarray(texture)
    original=folder/'outer.npz'
    if not original.exists() and (folder/'undercoat.json').exists():
        return
    with np.load(original if original.exists() else folder/'surface.npz',allow_pickle=False) as raw:
        if not np.array_equal(pixels[:,:,:3],raw['tex']):
            return
        shell=measure(dict(raw),pixels[:,:,3],actor.h,d)
    if (shell is None or not safe_section(actor.surface(),actor.index['head'],shell) or
            not white_shell(actor.surface(),shell)):
        return
    rgb,surface=pack.textures(actor,source)
    if rgb.shape!=(2048,2048,3) or surface.shape!=(2048,2048,4):
        return
    candidate,finish_map=visor_form.build(d,shell,actor,rgb,surface)
    finish_tangents(candidate)
    if (candidate['uv'].min()<-.0001 or candidate['uv'].max()>1.0001 or
            not np.isfinite(candidate['v']).all() or len(candidate['v'])>=180000 or
            len(candidate['f'])>=150000):
        return
    with tempfile.TemporaryDirectory(dir=folder,prefix='.visor-') as root:
        work=Path(root)
        shutil.copyfile(folder/'rig.json',work/'rig.json')
        np.savez(work/'surface.npz',**candidate)
        np.save(work/'felt.npy',finish_map)
        if not fitcheck.probe(actor.key,work):
            return
        finished=Actor(work)
        finish.prepare(finished)
        output=dict(finished.surface(),tex=pack.textures(finished,source)[0])
        views=see_both(output,d,shell)
        if not views:
            return
        report=dict(format=1,opacity=round(shell.opacity,4),contrast=round(shell.contrast,2),
                    radius_cm=round(shell.radius,3),views=views,
                    vertices=len(candidate['v']),faces=len(candidate['f']))
        (work/'visor.json').write_text(json.dumps(report,indent=2)+'\n')
        for name in ('felt.npy','surface.npz','fitcheck.json'):
            (work/name).replace(folder/name)
        for old in ('undercoat.json','trim.npy'):
            (folder/old).unlink(missing_ok=True)
        (work/'visor.json').replace(folder/'visor.json')
        return report


if __name__=='__main__':
    import sys
    if len(sys.argv)!=4:
        raise SystemExit('Run with bind directory, model and original sketch')
    if repair(*map(Path,sys.argv[1:]),referenced=Path('reference.jpg').exists()):
        print('Recovered occluded eyes in clear helmet')
