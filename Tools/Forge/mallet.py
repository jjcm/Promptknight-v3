"""Calibrated two-view reference and Sabin H3 directions for Tidebreaker.

The blue-green practice head has the dimensions of the game mesh. Two
light gold endcaps make the head easy to follow when the wrist is hidden.
"""
from pathlib import Path
import argparse
import functools
import hashlib
import json
import cv2
import numpy as np
import arsenal
import camera
import direct
import pose
from pose import rx,ry,rz


@functools.lru_cache(1)
def prop():
    hull=arsenal.Hull()
    b=hull.barrel
    teal=(23,207,175,.45,.11,0)
    ocean=(14,92,136,.49,.18,0)
    sun=(255,188,66,.25,.7,0)
    h=ry(-np.pi*.5)
    b((0,0,22),70,2.45,arsenal.grip,rot=h)
    b((0,0,36),33,2.68,teal,rot=h)
    for z in (-12.,9.,18.,48.):b((0,0,z),3,3.04,sun,rot=h)
    b((0,0,65),33,12.,teal,sides=10)
    for s in (-1,1):
        b((14*s,0,65),3,12.7,ocean,sides=10)
        b((18*s,0,65),5.,12.,sun,sides=10)
        b((20.6*s,0,65),1.,10.5,ocean,sides=10)
        b((0,11*s,65),3.1,7.4,arsenal.brass,rot=rz(np.pi*.5),sides=8)
        b((0,12*s,65),2.8,5.7,ocean,rot=rz(np.pi*.5),sides=8)
    return hull.data()


def setup(a):
    p=pose.sample(a,.03,g=0,aim=.38)
    if a.kind=='biped':
        # Keep the main hand at the same wrap as the short prop.
        p.weaponR=rz(-.065)@ry(.28)@rx(-.18)
        import grip
        grip.human(p,0,p.weapon,p.weaponR,p.weaponS,aiming=True)
    elif a.kind=='radial':
        p.weaponR=rz(-.11)@ry(.55)@rx(-.69)
        import grip
        grip.octopus(p,0,p.weapon,p.weaponR,p.weaponS)
    elif 'sockets' in a.aux.get('claws',{}):
        # The handle pivots in the cradle a little ahead of both pincers.
        p.weaponR=ry(.792)
    else:
        p.weaponR=ry({'ray':1.44,'crawler':.81,'quadruped':-.21,'serpent':.03}.get(a.kind,.66))
        p.weaponS=np.clip(p.weaponS,.65,1.13)
    return p


def equipment(p):
    return [arsenal.transform(prop(),p.weapon,p.weaponR,p.weaponS)]+[
        dict(m,v=(m["v"]*s)@r.T+c,n=m["n"]@r.T) for m,c,r,s in arsenal.mounts(p)]


def action(actor,role,number=0):
    kind=actor.kind
    who,paint,_,_=direct.BODY[kind]
    if kind=='ray' and actor.spec.get('winged'):
        import flight_cues
        who=flight_cues.subject(actor.spec)
    grip={
        'biped':"Keep feet planted. The right hand holds the shaft tight. Both arms and shoulders lift, the chest twists, hips load and unwind, knees bend. Both hands stay close together.",
        'radial':"A pair of front tentacles curls tightly around the handle. These two arms lift and whip the hammer down together. The head leans back then surges forward. The other six limbs stay low and brace on the floor.",
        'quadruped':"The hammer is firmly clamped on a pivot at the right shoulder. Four paws brace, head lifts, the dog rears a little then pounces down with a nod and its shoulder swings forward. Stay on four legs.",
        'crawler':"The pivot above its shell grips the shaft. All legs brace together. The shell lifts then leans forward and the joint rotates to swing the tool in front.",
        'serpent':"The neck folds back then lunges forward in a bow. The pivot below the head swings a hammer. The coiled tail remains on its mark.",
        'hover':"The hard body tips back then lunges forward into a bow. An attached mechanical pivot projects the hammer straight ahead. No limbs.",
        'ray':"The tool swings on the forward clamp under the floating belly. Bank back then pitch forward with one strong downbeat of the wings. Remain in the air."
    }[kind]
    if kind=='biped':
        import brief
        if brief.food_costume(actor.spec.get('original','')):
            who='person in a fitted hot dog costume'
            # Make both existing retakes meaningfully different. Keep the
            # exact same prop, grip, dual camera calibration and take count.
            grip+=(' Keep the elbows outside the bun. Both hands and the whole mallet stay in front of the suit.',
                   ' Angle the shaft forward at the top. Pause with the brass head in clear view above the forehead. Keep both elbows wide.',
                   ' Hold the hands forward at shoulder height. Leave daylight between the shaft and the chest. Finish each swing well out in front.')[min(2,max(0,number))]
    if kind=='crawler' and 'sockets' in actor.aux.get('claws',{}):
        grip=('Both colorful pincers hold the same horizontal brass bar. The mallet swings on the middle of this bar '
              'in front of the eyes. Lift both pincers together and punch them forward and down with the swing. '
              f'The hat stays clear. All {len(actor.aux["feet"])} walking legs brace against the floor.')
    title=role+'swing'+str(number)
    label='swing' if not number else 'swing_v'+str(number)
    prompt=('Two synchronized views of the SAME '+who+'. Both cameras stay fixed. Left front view, right profile facing right. '
            'Two big energetic forward swings of the teal and brass mallet in place. Lift it up, pause for a moment, then swing the heavy mallet hard forward and down in a clear fast arc, as if ringing a carnival bell, bounce back, recover. Repeat once. '+grip+' '
            +paint+' Keep the same single teal and gold mallet at all times, no other props. Full body centered in each view. Uniform gray background, no camera changes, zoom, text, objects, effects or cuts. End at the original pose.')
    return dict(role=role,name=label,action="swing",ref="mallet.png",
                seed=int(hashlib.sha256(title.encode()).hexdigest()[:7],16),prompt=prompt,
                loop_pose=True,frames=124,width=1024,height=576)


def prepare(role,number=0):
    cfg=json.loads((Path('assets')/role/'creature.json').read_bytes())
    a=pose.Actor(Path(cfg['bind']))
    path=Path('runs')/role
    p=setup(a)
    gear=equipment(p)
    cue=action(a,role,number)
    ref=path/'ref'
    ref.mkdir(exist_ok=True,parents=True)
    out=path/'cues'/(cue['name']+'.json')
    out.parent.mkdir(exist_ok=True,parents=True)
    # All alternates use the same calibrated pose and color card. Never
    # replace this reference under a previously exposed camera negative.
    has_ref=all((ref/('mallet.'+ext)).is_file() for ext in ('png','npz'))
    if out.is_file() and has_ref and json.loads(out.read_bytes())==cue:return out
    if (path/'films'/(cue['name']+'.mp4')).exists():raise FileExistsError('Preserve the original take')
    if has_ref and (path/'cues'/'swing.json').is_file():
        out.write_text(json.dumps(cue,indent=2))
        return out
    if any((path/'films').glob('swing*.mp4')):raise ValueError('Missing original calibration')
    im=camera.studio_ref(a,p,cfg,.68 if a.kind!='radial' else .78,gear=gear)
    if not cv2.imwrite(str(ref/'mallet.png'),im[:,:,::-1]):raise RuntimeError('Failed to render reference')
    np.savez_compressed(ref/'mallet.npz',positions=p.p[None],rotations=p.r[None],
                prop=p.weapon[None],q=p.weaponR[None],scale=np.array([p.weaponS]),gun=0)
    out.write_text(json.dumps(cue,indent=2))
    return out


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--number',type=int,default=0)
    ap.add_argument('--list',type=Path,default=Path('swing.list'))
    args=ap.parse_args()
    paths=[]
    for role in args.roles:
        paths.append(str(prepare(role,args.number)))
        print(paths[-1],flush=True)
    args.list.write_text('\n'.join(paths)+'\n')
