"""Direct the extra three two-view motion studies in the same H3 session as the body.

The physics, moving vehicle, hand contacts and landing height are solved in Unreal.
Film one isolated performance against the two-camera plate, without the stage
geometry obscuring joints. In particular a wall would hide all the lead grips.
"""
import hashlib
import json
from pathlib import Path

TAKES=('skid','clamber','steer')

def directions(kind):
    return {
        'biped':(
            'Lower into a single dramatic knee slide. Bend both knees, one shin folded under the body, the other boot skimming forward. Lean back and balance with both hands. Glide smoothly with no stepping for a long beat, then rise.',
            'Spring once, reach both arms high, curl both hands over an imaginary ledge then press downward with both arms while bringing one knee high beside the chest. Rise over the ledge and plant the boot. Recover to standing.',
            'Lower onto an invisible stool. Both feet forward and flat, hips lowered behind knees. Lift both hands as if gripping a small steering wheel at chest height. Tilt the wheel first left then right and lean very slightly with each turn.'),
        'quadruped':(
            'Drop to a long, low playful skid with both front paws stretched out together, belly almost touching the floor. Hind legs fold behind. Ears lift, tail streams behind, then rise.',
            'Look up, leap and stretch both front paws high, curling them over an imaginary ledge. Raise the chest as the front paws press down. Tuck the hind legs close underneath, climb and settle on all fours.',
            'Sit back onto the hindquarters and raise both front paws together to chest level. Bob the head as if riding over a bumpy road. Shift weight to the left, then right. Tail wagging.'),
        'radial':(
            'Squash the mantle very low towards the floor. Two leading arms reach forward with tips curling up. Other arms stream out smoothly behind like water ribbons, then ripple and bunch again.',
            'Reach the two front arms high, hook the tips over an imaginary edge and haul the soft round mantle up and over it. Other arms trail below, coil and settle in a spreading wave.',
            'Settle into a compact coil with two front arms held up at shoulder level. Grip an imaginary circle with their curled tips. Roll side to side as if steering.'),
        'ray':(
            'Sweep the wing tips up. Glide low, nearly brushing the floor, with the tail streaming and the head pitched up slightly. Bank once, then level out.',
            'Lift the leading edge, beat the broad wings down powerfully and rise in an arc. Tip the head forward at the apex and settle into a glide, tail following the arc.',
            'Fold the wing tips close in around the body and hover steadily. Bank gently left then right in place. The tail sweeps to counterbalance.'),
        'crawler':(
            'Drop the chassis low and flatten the legs out to both sides. Glide forward in a low controlled skid, front feet reaching forward. Slowly tuck all the feet back under the body.',
            'Lift the front legs to hook an invisible ledge. Raise the shell up behind them. Back legs tuck and trail, then reach forward in pairs as the shell levels on the deck.',
            'Fold the walking legs neatly beside the body, then lift the leading pair and grip an invisible circle. Tip left, tip right, then center.'),
        'serpent':(
            'Stretch out the coil and slide fast and low. Sway and lower the neck so the chin skims the floor. Slowly raise the head again.',
            'Reach upward with the neck in a big S bend then pull the whole body up over an invisible rim. The tail trails then gathers into a new coil.',
            'Coil into a tight nest, holding the head upright. Lean the head and neck alternately left and right with a subtle bounce.'),
        'hover':(
            'Drop close to the floor and coast fast, leaning the body back. Squash gently, then recover to the original hover.',
            'Tip up, spring vertically, tip forward at the apex and rise over an invisible ledge, then settle with a soft bounce.',
            'Float in place, tilt left then right like a pilot steering, bobbing to the road and returning to level.'),
    }[kind]

def prepare(role):
    from direct import BODY
    root=Path('runs')/role
    body=json.loads((Path('assets')/role/'creature.json').read_text())
    rig=json.loads((Path(body['bind'])/'rig.json').read_text())
    kind=rig['spec']['rig']
    who,colors,_,_=BODY[kind]
    if not (root/'ref/ref.png').is_file():raise FileNotFoundError(role+' missing action plate')
    (root/'cues').mkdir(exist_ok=True,parents=True)
    cues=[]
    for name,motion in zip(TAKES,directions(kind)):
        path=root/'cues'/(name+'.json')
        title=rig['spec']['prompt'].split('.')[0][:120]
        caption=('Two simultaneous, stable orthographic cameras show the same '+who+'. '+title+
            '. Full body in both panels. Front view at left and profile facing screen right at right. '
            'One synchronized action in place. '+motion+' '+colors+
            ' Grey empty studio, wide shot locked on the original mark, fixed scale, fixed dividing line. '
            'Only this actor, no scenery or physical props. No cuts, trails, dust, zoom or camera movements.')
        seed=int(hashlib.sha256((role+name+'NightReach1').encode()).hexdigest()[:7],16)
        cue=dict(role=role,name=name,action=name,ref='ref.png',seed=seed,prompt=caption,
                 loop_pose=True,frames=124,width=1024,height=576)
        if (root/'films'/(name+'.mp4')).exists():
            if json.loads(path.read_text())!=cue:raise ValueError('Changed prompt for existing film '+str(path))
        else:path.write_text(json.dumps(cue,indent=2))
        cues.append(path)
    return cues

if __name__=='__main__':
    import sys
    for name in sys.argv[1:]:
        for cue in prepare(name):print(cue)
