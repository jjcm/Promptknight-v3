"""Make an explicit H3 shot list per rig. Films are entirely local, including the props."""
import argparse,hashlib,json,os
import stage_lines
from pathlib import Path

GUNS=['pistol','smg','rifle','shotgun','sniper']
PROPS=['coral sport pistol','turquoise compact SMG','amber carbine','pink wide barreled pump shotgun','purple long scoped rifle']
BODY={
'hover':('floating object mascot',
         'Keep the actual colors, outline and hard panels in the picture. No extra arms, legs, or added appendages.',
         'This shape propels itself effortlessly above the floor. The body tips and recovers as a unit when accelerating.',
         'The small blaster is held on a hinged bracket attached to its right flank. Track and keep the same bracket.'),
'serpent':('long legless serpent',
          'Same head, raised neck and continuous tapering tail. Always one body. No legs.',
          'The neck and chest can bend, rise and dip. The long tail follows the turns down its length, sliding on the floor.',
          'The small blaster is on a gimbal fastened just below the head, on the right side. Keep it attached.'),
'biped':('two-legged game hero',
          'Right sleeve cobalt blue, left pink, right leg cyan, left yellow, same costume throughout.',
          'Boots flat at rest. Firm alternating heel-to-toe contacts and subtle opposing shoulder and hip rotation. Elbows naturally bent, the fingers softly curled.',
          'The blue right hand holds the rear grip. The pink left hand supports the fore-end. Both hands hold it continuously and the stock follows the shoulder.'),
'quadruped':('four-legged companion',
              'Near front paw blue and hind paw cyan, far front paw pink and hind paw yellow. Keep the tail, ears and harness.',
              'Stay on four paws. Show natural shoulder roll, spine flex, head stabilization, alert ears and a soft lag through the tail.',
              'The prop is firmly clamped to a gimbal on the right shoulder harness. The animal aims it by shifting head and shoulders. Four paws are free.'),
'radial':('eight armed octopus',
          'Same eight long individually colored tentacles, blue and pink nearest the viewer. The bulbous head stays over the arms.',
          'Real flexible tentacles roll off the ground from base to tip, planting in staggered waves. The soft mantle gently follows the leading eyes. No legs or feet.',
          'One blue muscular front tentacle is wrapped around the rear grip. The other pink front tentacle curls around the barrel support. They hold the same prop throughout. The other six tentacles stay free.'),
'crawler':('low many-legged game companion',
           'Keep all colored pairs of bent legs distinct, blue and pink front feet, no changes to the shell or markings.',
           'Feet roll smoothly from toe to tip. Neighboring legs alternate while the curved knees stay up and out. The hard shell rides on the legs and points forward.',
           'A small fixed swivel on top of the back holds the prop above the shell. All feet are free.'),
'ray':('sky manta ray',
       'The right wing is blue and the left is pink. Identical markings throughout.',
       'It floats above the floor. Broad flexible pectoral fins rise and fall in smooth synchronized undulating waves from root to tip and front to back, with a flexible trailing tail.',
       'A compact gimbal underneath its belly carries the prop. Its forward body tips with the prop. Both wings remain free.')}
IDLE={
'hover':'Gently float up, dip, bank slightly to one side, then balance and come back up. Two relaxed suspension cycles. Curious and alive.',
'serpent':'Lift the head a little, look to one side, settle. Relaxed breathing. The tail tip gently sweeps left and right.',
'biped':'Rest in a relaxed ready stance. Take one deep breath, let the chest rise and settle, casually shift weight to one hip, look just a little to the right then back ahead. Neither foot moves.',
'quadruped':'Stand attentive, pant gently, lift the nose and sniff. Both ears prick forward. Tilt the head a touch, wag the tail twice, then relax. Paws stay planted.',
'radial':'Rest alert, slowly swell the mantle with a breath and ripple the skirt. Curl and release the tips one after another in a gentle wave. Lift the eyes curiously then relax.',
'crawler':'Stand alert, gently expand and settle. Tilt the face to the right, look up, lower a little to sniff, then return to rest. Feet stay still.',
'ray':'Hover calmly in place, riding two long shallow waves in the air. The fin tips flex gracefully and lazily lag behind, with a subtle bob of the nose.'}
SLOW={
'hover':'Glide forward on an invisible treadmill. Tip forward a little, bob and bank. Four slow smooth heaves and return to level. Stay centered.',
'serpent':'Slither forward slowly on a treadmill. Four gentle broad lateral waves travel from the neck down towards the tail. Face straight ahead, body in the center.',
'biped':'Walk briskly in place on an invisible treadmill. By half a second settle into an even continuous walk. Clear heel strikes and rear toe push-offs. Hands swing easily opposite the legs. Four complete walking cycles.',
'quadruped':'Walk forward on an invisible treadmill with a clear four beat gait. The front paw steps then the opposite back paw follows. Face forward, nose bobbing, ears bouncing slightly. Five walking cycles.',
'radial':'Glide forward on an invisible treadmill. Alternately reach the left and right front tentacles forward, attach them then pull the body forward. The back arms push and release. Rolling, slithering movement in four complete cycles.',
'crawler':'Walk forward on a treadmill. Show four clear cycles of the feet reaching forward under lifted knees, pressing backward and lifting again. Stagger the steps in opposite pairs. Belly clear of the ground.',
'ray':'Swim slowly forward through the air at a steady pace. Four undulating cycles, rising then dipping on each stroke. The tail curls and follows.'}
FAST={
'hover':'Dash forward fast, leaning into the rush. Rapid bobbing, dipping and rising. Bank right and left through six smooth surges. Stay centered.',
'serpent':'Slither forward rapidly on an invisible treadmill, head up and leaning into the motion. Six strong alternating curves flow from the raised neck to the tail tip. Stay centered.',
'biped':'Run quickly on an invisible treadmill. Lean into it with high knee drive, single-foot strikes, heels folding up behind the hips, and short airborne phases. Arms pump opposite the legs with bent elbows and relaxed fists. Show six strong even strides.',
'quadruped':'Gallop forward fast on an invisible treadmill. Bounding, with both forelegs reaching forward and both hind legs kicking back, then paws gather under the belly as the spine flexes and the sequence repeats. Five complete galloping cycles.',
'radial':'Rapidly scuttle forward on an invisible treadmill. Two arms reach, hook down and pull, then flick back. Lateral arms roll forward with the gait, rear tentacles trail then push off the floor. The mantle leans forward into the rush. Six clear rapid pulses.',
'crawler':'Scuttle briskly forward on a treadmill. Rapidly alternate the left and right front feet with a short wave of motion to the rear. Six fast cycles. Forward tilt, springy footwork, low steady shell.',
'ray':'Dash forward, sweeping both fins down hard to surge forward then bending them back up. The fin tips whip behind the rising shoulders. Five fast rhythmic flight strokes.'}
ACTIONS=['idle','walk','run',*GUNS,'jump','crouch','left','right','reverse','sprint','start','stop','turn','hit','fall','landing','down','win','reload','swap',
         'crouch_walk','glide','heal']+['reload_'+g for g in GUNS if g!='rifle']+['carry_'+g for g in GUNS]
def action(kind,name):
    if kind in ('hover','serpent'):
        travel='glide' if kind=='hover' else 'slither'
        if name in ('left','right','reverse'):
            towards='backwards' if name=='reverse' else 'sideways to its '+name
            return f'Bank slightly and {travel} {towards} on an invisible treadmill. Keep facing forward, repeating four cycles. Remain centered.'
        # Momentum and braking need to match the means of propulsion.
        # Giving a finned or coiled actor strides can change its anatomy.
        if kind=='hover':
            if name=='start':return 'Float upright, dip in anticipation and pitch the top of the body forward a little. Accelerate in place on an invisible moving track. A small upward bob and a second softer bob carry the momentum. Stay centered.'
            if name=='stop':
                return 'Floating in place, tip the top forward slightly. Brake by leaning back one small angle, dipping down just a little, then gently rock forwards and recover to the original level hover. One small suspended motion. The center stays above the original floor mark, the outline never grows or shrinks.'
            if name=='landing':return 'Float down a short distance, bank slightly and slow the descent over the floor. Dip very low, bob up again, then recover to a steady level hover.'
            if name=='fall':return 'Sway in the air in a gentle updraft. Tip down a little, then bank to one side and settle into a steady hover. Never touch the floor.'
            if name=='down':return 'Drift down slowly. Come to rest on the floor after a tiny bounce, lean slightly to one side and hold.'
        else:
            if name=='start':return 'Tighten the coil on the floor and raise the head slightly. Reach forward and begin a quick slither, with a wave passing from the neck to the tip of the tail. Move in place.'
            if name=='stop':return 'Slow the slithering wave. Raise the neck to brake then draw the head back gently while a last ripple runs down the tail. Relax the coil and face forward, keeping the entire lower coil on the floor.'
            if name=='landing':return 'Lower the coiled body straight down and let the bottom loop settle flat on the floor. Gently dip the neck in compression and lift back upright.'
            if name=='fall':return 'Float down gently as a single coil. Tip the head down a little. The tail trails behind, waving in the airflow.'
            if name=='down':return 'The lower coil stays flat on the floor, the neck bends forward and the head slowly rests on the coil. Settle and hold.'
        if name=='glide':return 'Lift into a smooth updraft. Waver left then right, moving with the wind like a parachute descent. No additional props in view.'
        if name.startswith('carry_'):return 'Maintain the prop attached to its bracket, leveled straight forward. '+FAST[kind]
        if name=='jump':return 'Dip to gather energy and spring straight up, then settle gently back down. One complete smooth arc.'
    if name=='idle':return IDLE[kind]
    if name=='crouch_walk':
        return 'Move in a low compact stealthy crouch, body lowered and head looking ahead, small careful movements. Keep the body low until the end. '+SLOW[kind]
    if name=='glide':
        return 'The body is supported from above and floating in an updraft like a parachute descent. Spread and extend the limbs to balance, lean in a shallow left turn then a shallow right turn, keep eyes fixed ahead and down. Relaxed, continuous free fall without landing. Only the character is visible, no props or equipment.'
    if name=='heal':
        return 'Pause for a restorative deep breath. Brace and curl inwards, drop the head, settle low, then stretch joyfully up, open expansively and recover to an alert posture. A single small expressive gesture. Nothing appears, no effects.'
    if name.startswith('carry_'):
        gun=name.split('_')[-1]
        return ('The character runs while holding the '+PROPS[GUNS.index(gun)]+' from the reference. Keep the prop pointing forward in a relaxed ready position with light up-and-down motion. Do not let go. ' +FAST[kind])
    if name=='walk':return SLOW[kind]
    if name=='run':return FAST[kind]
    if name in GUNS:
        return (f'The character is practising with the {PROPS[GUNS.index(name)]} shown. Raise it from a ready hold, take careful aim straight forward. Hold that line. '
                'At second two, two short simulated pulses give a quick backward kick. Absorb the small recoil in the body and recover smoothly. Then let it lower slightly. Maintain a stable stance. The prop never changes size, shape or colour.')
    if name.startswith('reload'):
        return ('Reload the same training blaster from the ready stance. Tilt it up and inward, release the depleted cell, snap a new cell into place then settle smoothly back into forward aim. '
                +('The right hand keeps its grip. The left briefly moves from underneath to exchange the energy cell.' if kind=='biped' else 'The automatic mechanism ejects the cell. The character counterbalances the movement and looks down at the prop then up again.'))
    if name=='swap':return 'Lower the blaster toward the side, glance down and regrip. Bring it up with a quick upward sweep, then settle in the ready posture facing forward. Keep it in frame.'
    if name=='jump':
        return 'Gather low, pause, spring up once vertically about a fifth of body height. Suspend briefly near the top with the limbs tucked, open to prepare for contact, compress on landing and recover to the starting height.'
    if name=='crouch':return 'Sink smoothly into a low compact crouch to take cover. Lower the whole body by a third of its height. Shift slightly left and right at that low height, look forward, rise slowly to normal stance.'
    if name in ('left','right'):
        return 'Quickly strafe to the character’s '+name+' on an invisible moving treadmill. Face straight forward, lean into the sideways motion, alternating spread and gather. Never turn around. Stay centered.'
    if name=='reverse':return 'Move backwards with quick controlled steps as if on a reversed treadmill. Keep facing forward. Lean slightly forward for balance and repeat four times.'
    if name=='sprint':return 'Accelerate at once into the fastest possible sprint, strong forward lean. '+FAST[kind]
    if name=='start':return 'From rest, gather weight to one side, then push off on the other and accelerate smoothly. '+FAST[kind]
    if name=='stop':return 'Take three fast forward strides on a treadmill, brake with a low counter-lean. Absorb the momentum and settle back to rest with a subtle overshoot.'
    if name=='turn':return 'Glance to one side with the head leading, pivot the body thirty degrees left, shift weight and pivot right thirty degrees. Recover facing straight forward. Keep your position.'
    if name=='hit':return 'React once to an invisible puff of wind from the front. A quick surprised flinch back, brace low, then regain balance. Show anticipation and soft follow-through, never fall over.'
    if name=='fall':return 'Catch a sudden updraft. Rise a little and spread the limbs outward to balance as if in a gentle free fall. Look down. Suspend with limbs trailing slightly then settle down fully.'
    if name=='landing':return 'A strong hop straight up, then descend quickly. Land heavily. Show a deep compression at contact, a small rebound, residual settling and return to standing.'
    if name=='down':return 'Act out a playful game defeat. Stagger briefly then fold down onto the floor with a final small bounce. Settle fully resting on the ground. Hold that final pose.'
    if name=='win':return 'Celebrate a win with one big joyful hop and a triumphant flourish of the limbs. Look up, give two exuberant bounces and then a proud pose for the camera. Finish at rest.'
    raise ValueError(name)

def free_steps():
    # Called by the worker's shot-list entry point. Offline research can
    # still request the historic baseline, and fal has a different recipe.
    if (os.environ.get('NIGHT_FREE_WORKER')=='1' and os.environ.get('NIGHT_RAPID')!='1'
            and not os.environ.get('NIGHT_FAL_OPERATOR')):
        import filmwire
        return filmwire.steps()
    return None


def cue(role,cfg,name,take,*,local_steps=None):
    kind=cfg['spec']['rig']
    prompt=cfg['spec']['prompt'].split('.')[0][:120]
    who,color,kin,hold=BODY[kind]
    if kind=='crawler':
        from crawler_brief import COUNTS
        count=COUNTS[cfg['aux']['pairs']][0]
        who=count+'-legged '+who.replace('many-legged ','')
        kin='Exactly '+count+' legs. '+kin
        if 'claws' in cfg['aux']:
            kin=('Keep both bright front pincers off the ground. Raise them together, swing them inward, '
                 'then relax them at chest height. Keep both pincers visible. '+kin)
        if cfg['aux']['pairs']==2:
            who='praying mantis with four walking legs and two raised forearms'
            kin='Exactly four walking feet, staggered diagonal steps. Keep both folded forearms off the floor.'
    gun=name if name in GUNS else ('rifle' if name in ['reload','swap'] else name.split('_')[-1] if name.startswith(('reload_','carry_')) else '')
    if gun and kind=='crawler' and 'sockets' in cfg['aux'].get('claws',{}):
        kin=(f'The {count} feet stay separate. Both colored pincers pinch the gold handles of the same horizontal bar '
             'in front of the face. Lift both claws with the prop, then settle them together.')
        hold=('One prop held in front between the two raised claws. Both pincers stay closed around the handles. '
              'The bar and the prop move together with the claws. Keep the shell and hat clear.')
    content=action(kind,name)+' '+kin
    if kind=='biped':
        aux=cfg.get('aux',{})
        if 'rear_mount' in aux:
            # The source brief may still describe riding the bike. Match
            # the approved on-foot reference, including on alternative takes.
            prompt='On foot with the folded bike secured high on the back'
            color+=' Keep the equipment fixed to the upper back in both views.'
        if 'crouch_space' in aux and name in ('crouch','crouch_walk'):
            level=aux['crouch_space']['still' if name=='crouch' else 'walking']
            depth='a small dip' if level<.071 else 'about a tenth of the standing height'
            stance=('Bend the knees for '+depth+', tilt the shoulders forward, and keep looking ahead. '
                    'Leave clear space between the belly and the stage. ')
            if name=='crouch_walk':
                content=stance+'Stay crouched and take four careful alternating steps in place. '+kin
            else:
                content=stance+'Hold the crouch with both feet planted. Shift weight gently, then rise smoothly. '+kin
    if kind in ('radial','ray'):
        import flight_cues
        prop=PROPS[GUNS.index(gun)] if gun else ''
        if kind=='ray':
            if cfg['spec'].get("winged"):who=flight_cues.subject(cfg['spec'])
            content=flight_cues.direction(cfg['spec'],name,action(kind,name),prop)
        else:content=flight_cues.radial(name,content,prop,take)
    if kind=='radial' and name in ['run','sprint','start'] and take:
        content=('Very fast, low, horizontal crawling forward on a treadmill. The broad mantle stays almost level over the floor, never bobs or hops. Each arm rolls independently like a thick ribbon, pushing backward with suction cups flat on the floor, curling the tip in the air, gliding forward and planting again. Stagger the movement in alternating waves from the front to the back. Six scuttling cycles. The head tilts forward. '+kin)
    if gun:content+=' '+hold
    loop=name in ['idle','jump','hit','landing','turn','win','crouch','reload','swap','heal'] or name.startswith('reload_')
    if name in GUNS:
        # Constrain the end framing in both panes. A single unconstrained
        # weapon sightline can trigger a close-up in just one camera.
        loop=True
        content+=' Ease the prop back down to the original neutral position.'
    if kind=='serpent':
        # On a low, long body constrain both ends of the take. Otherwise
        # the front view can travel towards us while the profile stays put.
        loop=name not in ('down','fall','glide')
        content+=' Each movement stays in place over the original mark. Keep the snake small and fully visible, with the complete tail visible continuously.'
    if kind in ('hover','ray','radial') and name not in ('fall','glide','down'):
        # A floating actor has no contact patch. A radial footprint changes
        # under load. Anchor the framing at both ends in each case.
        loop=True
    if kind=='ray' and cfg['spec'].get('winged') and name=='down':
        # A flight-to-perch instruction can make the two cameras zoom to
        # different scales. Ask for a held bow in the middle and use the
        # return frame only to keep both cameras fixed to the opening image.
        loop=True
        content=flight_cues.bow(take)
    caption=('Two synchronized orthographic views of exactly the same '+who+' in one frame. '+prompt+'. Fixed split screen animation study. On the left the full character faces the viewer. On the right a full side profile facing screen right. Both views perform exactly the same action at the same time. '+content+' '+color+' Full body in both panels at all times. Each camera tracks the center horizontally. Fixed scale, fixed grey floor and background, static black dividing line. No zoom, pan, motion blur, cuts, text, effects or extra characters.')
    if kind=='radial':
        # Wide actors are prone to a rising, top-down camera. Avoid asking
        # the operator to follow the actor, even horizontally.
        caption=('Two fixed eye-level cameras on a flat gray stage. The entire floor line stays level below each octopus. '
                 'Keep both horizons and both camera heights unchanged. '+caption.replace(
                 'Each camera tracks the center horizontally.', 'Each actor stays on its original mark.'))
    if take in (22,24,26):
        caption=('Unmoving distant tripod cameras. Two small actors remain the same size and centered above the same floor marks. '
                 'Leave wide empty borders on all four sides. Both panels keep showing a wide view. '+caption)
    elif name in GUNS or kind in ('hover','serpent'):
        caption='Locked two-camera motion capture in a static wide shot on a studio stage. The floor and overhead space are visible throughout. '+caption
    reference=(gun or 'ref')+'.png'
    if stage_lines.paired(cfg,name):
        # The primary film uses the same subject and seed with a static
        # stage. Interleave the floor rulers on alternate recovery takes.
        caption=stage_lines.direction(cfg,name)
        if take in (22,24):reference='ruled.png'
    elif local_steps==4 and not take and name=='sprint' and kind=='crawler':
        caption=stage_lines.sprint(cfg) or caption
    label=name+('_v'+str(take) if take else '')
    seed=int(hashlib.sha256((role+label+'NightReef').encode()).hexdigest()[:7],16)
    return dict(role=role,name=label,action=name,ref=reference,seed=seed,prompt=caption,loop_pose=loop,frames=124,width=1024,height=576)
def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--actions',nargs='+',default=ACTIONS)
    ap.add_argument('--take',default=0,type=int)
    ap.add_argument('--list',type=Path)
    args=ap.parse_args()
    jobs=[]
    for key in args.actions:
        for role in args.roles:
            cfg=json.loads((Path('assets')/role/'creature.json').read_text())
            bind=json.loads((Path(cfg['bind'])/'rig.json').read_text())
            c=cue(role,bind,key,args.take,local_steps=free_steps())
            root=Path('runs')/role
            if c['ref']=='ruled.png':stage_lines.ensure_plate(root/'ref',cfg)
            assert (root/'ref'/c['ref']).exists()
            path=root/'cues'/(c['name']+'.json')
            path.parent.mkdir(exist_ok=True)
            if not (root/'films'/(c['name']+'.mp4')).is_file():
                path.write_text(json.dumps(c,indent=2))
                jobs.append(str(path))
    if args.list:args.list.write_text('\n'.join(jobs)+'\n')
    print('Ready to film',len(jobs),'takes')
if __name__=='__main__':main()
