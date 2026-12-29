"""H3 direction for paired wings and fins. No generated keyframes here."""
import re


def subject(spec):
    stem=spec.get('prompt','').lower()
    if re.search(r'\bmoth\b',stem):return 'flying moth'
    if re.search(r'\bbutterfly\b',stem):return 'flying butterfly'
    if 'bat' in stem.split():return 'airborne fruit bat'
    if 'dragon' in stem or 'wyvern' in stem:return 'flying winged dragon'
    if 'bird' in stem or 'feather' in stem or 'beak' in stem or 'bill' in stem:return 'flying bird'
    return 'flying animal'


def direction(spec,name,base,prop):
    feathered=spec.get('winged',False)
    if feathered:
        part='wings'
        style=('Each wing bends at the shoulder, elbow and wrist together. Extend the wings on the downstroke. '
               'Fold the wrists slightly on the recovery stroke. Outer tips flex and follow slightly behind. '
               'The head stays steady. Legs tucked close. Keep the natural animal anatomy.')
        if subject(spec) in ('flying moth','flying butterfly'):
            style=('Flap the two broad wing fans together at the thorax. Keep each fan intact with its '
                   'surface pattern fixed. Tuck the little legs close under the short body. Keep the head steady.')
        slow='Make four complete, shallow synchronized wingbeats. The body rises gently after each downstroke. Keep station in the air.'
        fast='Drive both wings down together with strength, pull the wrists inward to recover, extend both wings fully and repeat six times. Steady head, body bobbing lightly.'
        if subject(spec) in ('flying moth','flying butterfly'):
            fast='Make six strong paired wingbeats from the thorax. Keep the head steady and the wing pattern intact.'
    else:
        part='fins'
        style='Broad pectoral fins undulate in unison from root to tip. The long tail follows in a smooth trailing curve.'
        slow='Four long gentle swimming waves. Rise on each downward fin sweep, then settle.'
        fast='Surge forward with five faster swimming waves passing down the fins to their tips.'
    if name.startswith('carry_'):
        act=f'Fly in place, keeping the {prop} level on its gimbal underneath the body and pointed forward. '+fast
    elif name in ('left','right','reverse'):
        where='backwards' if name=='reverse' else 'toward its '+name
        act=f'Drift {where} in a gentle bank, facing forward. Remain centered at a constant size. '+slow
    else:
        act={
            'idle':f'Float in place. Two slow shallow sweeps of both {part}, a small turn of the head and a gentle recovery.',
            'walk':slow,
            'run':fast,
            'sprint':'Lean into a fast dash in midair. '+fast,
            'crouch':f'Lower to a still hover just above the floor. Tuck the {part} in a little, lower the head and spread them out again, lifting back up.',
            'crouch_walk':f'Fly low over the floor, keeping the {part} just clear of the ground. '+slow,
            'start':f'Dip in anticipation. Drive the {part} downwards. Accelerate into smooth forward flight on the spot. '+fast,
            'stop':f'Brake in midair by pitching upwards and spreading the {part}. Settle to a steady level hover with a slight overshoot.',
            'turn':f'Tilt a little left, lead with the eyes, bank smoothly toward the other side and return to level flight. Keep both {part} wide.',
            'jump':f'Dip first, then push both {part} down together to lift the body. Rise a little, level off and descend gently to the original height.',
            'landing':f'Come down in a shallow arc, both {part} rise to brake. Dip just above the floor, rebound once and settle to a calm hover.',
            'fall':f'Tip the nose down into a slow, controlled descent, {part} trailing out to each side, then pitch up and slow down.',
            'glide':f'Ride a smooth updraft with both {part} extended to the sides. Bank left a little, level off and bank gently right.',
            'down':f'A playful game defeat. Float down, lower the {part} softly onto the floor on either side. Settle and rest with head bowed.',
            'win':f'Celebrate with an exuberant double sweep of both {part}, bob up with a proud lift of the head, then ease back to a relaxed hover.',
            'swap':f'Lower the training blaster on its swivel under the belly, glance down, then tilt it back to face forward. Both {part} continue to balance the body.',
        }.get(name,base)
    return act+' '+style+' Keep the full wingspan in both views throughout, centered above the original floor mark.'


def radial(name,base,prop,take=0):
    if name in ('left','right'):
        # Actor left is screen right in the frontal camera. The second
        # camera sees the arm curl, never a turn onto a new heading.
        pane='right' if name=='left' else 'left'
        return (f'Slide sideways to its {name} on an invisible moving floor. In the front view the arms on screen {pane} '
                'reach sideways and pull underneath. The opposite arms push away. Repeat three smooth side strokes. '
                'The mantle tilts slightly into the stroke. Keep the eyes facing straight ahead and stay centered on the floor.')
    if name=='reload' or name.startswith('reload_'):
        action=('Roll the muzzle a little inward, pause for the automatic recharge, press it straight forward and settle.'
                if take in (21,23) else
                'Draw the prop a short distance back. Tilt the muzzle slightly down as the cell clicks in. Ease it back into aim.')
        return (f'Hold the {prop} in front at the same height under the eyes. '+action+
                ' The eyes follow the prop and lift again. Only the two gripping arms move. Six relaxed arms stay planted on the floor. '
                'Keep the head upright and the prop below the eyes throughout.')
    if name.startswith('carry_'):
        return (f'Glide quickly forward in place with the {prop} gripped steadily in the two front tentacles. '
                'Six free tentacles take turns pulling the mantle forward along the floor. Keep the prop level.')
    if name=='stop':
        return ('Slow a forward glide, spread the free tentacles gently on the floor to brake, rock the head back and then '
                'settle upright. A last soft ripple runs along the tentacles and the tips curl.')
    if name=='reverse':
        return ('Use the back tentacles to pull the body backwards on an invisible treadmill. The front ones curl up and '
                'then reach backwards, all eight tentacles moving in overlapping waves. Four cycles. Stay centered.')
    if name=='landing':
        return ('A quick small hop, then come down onto the tentacles. Each tentacle spreads across the ground, '
                'the mantle compresses then springs up softly once. Eight tentacles remain attached.')
    return base

def bow(take=0):
    lead=('The two wings stay stretched out sideways like a glider. Drift straight down a little. '
          'The head bows slowly. The two wing tips sag far below the shoulders together. The whole body hangs loosely.'
          if take%2 else
          'While gliding in place, slowly sink lower with both wings outstretched. Dip the head and neck in a deep tired bow. '
          'Hold the head low as the wings drape down to the sides, with tail and feet relaxed.')
    return (lead+' Pause in this low pose at the middle of the clip. Then rise to the original wing pose. '
            'Remain airborne. The whole silhouette stays small. Exactly the same movement and scale in both cameras.')
