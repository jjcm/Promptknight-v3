"""Link a fitted, repeatable Tidebreaker performance to the finished surface.

The reader may overlap with filming. Only this step selects a take and
the selection must survive a second check after final skin weighting.
"""
from pathlib import Path
import argparse
import math
import struct

import courier
import footage
from footage import digest

TAKES=('swing','swing_v1','swing_v2',*footage.LOCAL_SWINGS)


# Stored on a failed job after the raw clips expire. Keep a bounded code
# rather than an exception, stage pathname, bone name or piece of footage.
CHECKS=('samples','wraps','finite','head_clearance','shaft_clearance','floor',
        'slip','step','loop','travel','impact','arc','measurement')


# Only these bounded fields enter the long-lived summary. Unrecognized
# parts (including generated bone names) collapse to a single bucket.
ZONES=('head','neck','chest','waist','pelvis','shoulderR','shoulderL','elbowR',
       'elbowL','wristR','wristL','palmR','palmL','other')
HOLDS=('two','right','wide','snug')
FAULTS=('shaft_clearance','head_clearance','slip')


def snapshot(info,history):
    """Retain the first obstruction, even when a subsequent hold fixes it."""
    if history is None or info.get('rig')!='biped':return
    reason=obstruction(info)
    if reason not in FAULTS:return
    label='bell' if reason=='head_clearance' else 'handle'
    hold=info.get('one_hand','two')
    if hold not in HOLDS:return
    note=dict(check=reason,hold=hold)
    if reason!='slip':
        # Store one worst surface point across both strikes, in centimetres.
        points=[]
        for strike,row in enumerate(info['strikes']):
            detail=row.get(label,[])
            if len(detail)!=3:continue
            gap,part,frame=detail
            if (type(frame) is int and 0<=frame<=60 and type(gap) in (int,float)
                    and math.isfinite(gap) and -100<=gap<=100):
                points.append((gap,strike,frame,part if part in ZONES else 'other'))
        if points:
            gap,at,frame,zone=min(points)
            note.update(gap_cm=round(gap,3),strike=at+1,frame=frame,zone=zone)
    if info.get('quantized_failure')==reason:note['quantized']=True
    if len(history)<8 and (not history or history[-1]!=note):history.append(note)


def measured(result):
    # Preserve the three original slots. Additional rows must correspond
    # to one of the two dedicated, explicitly numbered local retakes.
    return [a for i,a in enumerate(result.get('attempts',[])[:len(TAKES)])
            if i<3 or a.get('take') in footage.LOCAL_SWINGS]


def diagnostics(result):
    """Small public-safe facts only, even when resuming an older worker."""
    notes=[]
    for number,attempt in enumerate(measured(result),1):
        if not isinstance(attempt,dict):continue
        history=attempt.get('conflicts')
        if not isinstance(history,list):continue
        # Keep both the initial finding and the last attempted correction.
        for raw in history[:1]+(history[-1:] if len(history)>1 else []):
            if (not isinstance(raw,dict) or raw.get('check') not in FAULTS
                    or raw.get('hold') not in HOLDS):continue
            note=dict(take=number,check=raw['check'],hold=raw['hold'])
            frame,at,gap=raw.get('frame'),raw.get('strike'),raw.get('gap_cm')
            if (raw.get('zone') in ZONES and type(frame) is int and 0<=frame<=60
                    and type(at) is int and at in (1,2) and type(gap) in (float,int)
                    and math.isfinite(gap) and -100<=gap<=100):
                note.update(zone=raw['zone'],strike=at,frame=frame,gap_cm=round(gap,3))
            if raw.get('quantized') is True:note['quantized']=True
            if not notes or note!=notes[-1]:notes.append(note)
    return notes


def snug_contact(audit):
    """A closer grip must wrap the shaft without burying it in the palm.

    Measure the actual hand after rounding the game joints and weights.
    Twelve angular bins cover the haft. Require at least two at all times
    and four on average. Limit very deep contacts as well as separation.
    """
    keys=('minimum_cm','worst_cm','sectors','mean_sectors','peak_overlap_fraction')
    if not all(type(audit.get(k)) in (int,float) and math.isfinite(audit[k]) for k in keys):
        return False
    return (-1.45<=audit['minimum_cm']<=audit['worst_cm']<=.25 and
            2<=audit['sectors']<=audit['mean_sectors']<=12 and audit['mean_sectors']>=4 and
            0<=audit['peak_overlap_fraction']<=.04)


def wrap_ok(contact):
    # A raised sucker may compress against the metal. Keep a continuous
    # grasp without burying a tentacle in the shaft.
    return (-1.55<=contact['nearest']<=contact['farthest']<=.50 and
            0<=contact['deep']<.005)


def obstruction(info):
    """Return the first failed quality check. None means every strike passed."""
    rows=info['strikes']
    if len(rows) not in (1,2) or info['samples']!=61:return 'samples'
    if 'recorded_one_hand' in info and 'one_hand' not in info:return 'measurement'
    if 'one_hand' in info and (info.get('rig')!='biped' or info['one_hand'] not in HOLDS[1:]
            or info.get('windup_pitch_rad')!=.7 or type(info.get('recorded_one_hand'))!=bool
            or any(k in info for k in ('compact_grip','adjusted_cuffs','shoulder_reach','support_roll_rad','opposed_grip'))):
        return 'measurement'
    if 'quantized_failure' in info:
        return info['quantized_failure'] if info['quantized_failure'] in FAULTS else 'measurement'
    for row in rows:
        if 'one_hand' in info:
            if row.get('grasp_frames')!=61:return 'samples'
            gap,contact=row.get('free_gap'),row.get('palm_contact')
            if not all(type(x) in (float,int) and math.isfinite(x) for x in (gap,contact)):return 'finite'
            # Leave a small positive margin for the final quantized forearm.
            if gap<=1. or row['handle'][0]<.08:return 'shaft_clearance'
            if contact>.48:return 'slip'
        if info.get('rig')=='radial':
            wraps=row.get('wraps',[])
            if len(wraps)!=2 or len({contact['arm'] for contact in wraps})!=2:return 'wraps'
            if not all(map(wrap_ok,wraps)):return 'wraps'
            if 'wrap_shift_cm' in info:
                encoded=info.get('packed_wraps',[])
                if (len(encoded)!=2 or {r['arm'] for r in encoded}!={r['arm'] for r in wraps}
                        or not all(map(wrap_ok,encoded))):return 'wraps'
        measured=(row['bell'][0],row['handle'][0],row['minFloor'],row['maxSlip'],
                  row['maxJointStep'],row['loopDelta'],row['travel'],row['impact'])
        if not all(math.isfinite(x) for x in measured):return 'finite'
        if row['bell'][0]<=0:return 'head_clearance'
        if row['handle'][0]<-.3 or row['badGrip']!=0:return 'shaft_clearance'
        if row['minFloor']<=1:return 'floor'
        if row['maxSlip']>=1:return 'slip'
        if row['maxJointStep']>=42:return 'step'
        if row['loopDelta']>=.01:return 'loop'
        if row['travel']<=130:return 'travel'
        if row['impact']<=3:return 'impact'
    return None


def quality(info):
    return obstruction(info) is None


def cuff_sides(info):
    """Is the only objection a shallow forearm contact on a sound film?"""
    if info.get('rig')!='biped':return ()
    arms=set()
    strikes=[]
    for row in info['strikes']:
        if row['handle'][0]<-.3:
            shaft,bone,_=row['handle']
            if not -2.1<=shaft or bone not in ('elbowL','elbowR'):return ()
            arms.add(bone[-1])
            # Isolate the cause of rejection. The saved take still has
            # to pass every threshold on a new full-surface measurement.
            row=dict(row,handle=[0.],badGrip=0)
        strikes.append(row)
    return tuple(sorted(arms)) if arms and quality(dict(info,strikes=strikes)) else ()


def head_obstruction(info):
    """Require a backswing impact on the head on each recorded strike."""
    if info.get('rig')!='biped':return False
    rows=[]
    for row in info['strikes']:
        if len(row['bell'])!=3:return False
        depth,part,frame=row['bell']
        if not (-7.<=depth<=0. and part=='head' and 11<=frame<=19):return False
        if row['handle'][0]<-.3:
            if len(row['handle'])!=3:return False
            shaft,bone,at=row['handle']
            if not (-2.1<=shaft and (bone in ('elbowL','elbowR') or
                                    (bone=='head' and 11<=at<=19))):return False
            row=dict(row,handle=[0.],badGrip=0)
        rows.append(dict(row,bell=[1.]))
    return quality(dict(info,strikes=rows))


def chest_obstruction(info):
    """Only shallow handle contact with the chest, possibly with a clipped lift."""
    if info.get('rig')!='biped':return False
    affected=False
    rows=[]
    for row in info['strikes']:
        if len(row['bell'])!=3 or len(row['handle'])!=3:return False
        bell,bone,frame=row['bell']
        if bell<=0:
            if not (-7.<=bell and bone=='head' and 11<=frame<=19):return False
            row=dict(row,bell=[1.])
        gap,bone,frame=row['handle']
        if gap<-.3:
            if not (-2.1<=gap and bone=='chest' and 9<=frame<=44):return False
            # A nearly straight arm can also leave the grip short. Use
            # this bound solely to decide if a new IK solve is worth it.
            # The measured packet still needs <1 cm slip on both hits.
            if not 0<=row['maxSlip']<=2.:return False
            affected=True
            row=dict(row,handle=[1.],badGrip=0,maxSlip=0.)
        rows.append(row)
    return affected and quality(dict(info,strikes=rows))


def evidence(role,take):
    if take not in TAKES:raise ValueError('Invalid mallet take')
    src=Path('runs')/role
    cue=src/'cues'/(take+'.json')
    if footage.take_name(cue)['action']!='swing' or not footage.delivered(cue):
        raise ValueError('Missing hammer rehearsal')
    root=src/'clips'/take
    cfg=courier.read(Path('assets')/role/'creature.json')
    fit=courier.read(root/'fit.json')
    tracking=courier.read(Path('tracking.json'))
    film=digest(src/'films'/(take+'.mp4'))
    if (fit['role']!=role or tracking['actor']!=role or fit['take']!=take or fit['action']!='swing'
        or fit['film']!=film or fit['reader']!=tracking['model'] or fit['frames']!=124
        or tracking['generator']!='TRELLIS.2'):
        raise ValueError('Mismatched mallet actor, reader, or take')
    return dict(role=role,take=take,film=film,motion=digest(root/'fit.npz'),
                reader=fit['reader'],detections=digest(root/'det.npz'),cue=digest(cue),
                reference=digest(src/'ref'/(footage.calibration(take)+'.npz')),
                photo=digest(src/'ref'/(footage.calibration(take)+'.png')),
                surface=digest(Path(cfg['bind'])/'surface.npz'))


def playable_grip(audit,frames):
    """Reject a missing hand or detached tool even on a private trial."""
    if not all(type(audit.get(k)) in (int,float) and math.isfinite(audit[k])
               for k in ('minimum_cm','worst_cm','peak_overlap_fraction')):return False
    if any(type(audit.get(k)) is not int or audit[k]<0 for k in ('contact','empty','vertices')):return False
    return (audit['vertices']>0 and audit['contact']+audit['empty']==frames and
            -3.2<=audit['minimum_cm']<=audit['worst_cm']<=3.0 and 0<=audit['peak_overlap_fraction']<=.28)


def private_issue(info):
    """Name a measured cosmetic fault. An empty result grants no exception.

    Revisit *every* hit and every limit. The first objection in obstruction()
    can be a small slip followed by a structural fault on a different frame.
    """
    reason=obstruction(info)
    if reason is None and info.get('arc_source')=='partial':reason='arc'
    if reason not in ('arc','wraps','slip','shaft_clearance','head_clearance','floor','travel','impact'):
        return ''
    if info.get('quantized_failure') not in (None,'slip','shaft_clearance','head_clearance'):return ''
    for row in info['strikes']:
        if 'one_hand' in info:
            if (row.get('grasp_frames')!=61 or not (row.get('free_gap',-1)>1.
                    and row.get('palm_contact',math.inf)<=3.) or
                    not math.isfinite(row['free_gap']) or not math.isfinite(row['palm_contact'])):return ''
        if info.get('rig')=='radial':
            wraps=row.get('wraps',[])
            if len(wraps)!=2 or len({c['arm'] for c in wraps})!=2:return ''
            if any(not (-2.2<=c['nearest']<=c['farthest']<=2.5 and 0<=c['deep']<.03) for c in wraps):return ''
            if 'wrap_shift_cm' in info and (len(info.get('packed_wraps',[]))!=2 or
                    not all(map(wrap_ok,info['packed_wraps']))):return ''
        values=(row['bell'][0],row['handle'][0],row['minFloor'],row['maxSlip'],row['badGrip'],
                row['maxJointStep'],row['loopDelta'],row['travel'],row['impact'])
        if not all(type(x) in (int,float) and math.isfinite(x) for x in values):return ''
        if not (row['bell'][0]>-1. and row['handle'][0]>=-1.5 and row['minFloor']>-.5
                and 0<=row['maxSlip']<6. and 0<=row['badGrip']<=180 and
                0<=row['maxJointStep']<42. and 0<=row['loopDelta']<.01
                and row['travel']>85. and row['impact']>1.5):return ''
        beat=row.get('beat',{})
        if not (0<=beat.get('lift',-1)<beat.get('contact',-1)<beat.get('low',-1)<124
                and .135<=beat.get('coverage',0)<=1. and 0<beat.get('span',0)<math.inf):return ''
    return reason


def private_take(role,attempts):
    """One more CPU selection on verified takes. Never call either camera."""
    import hammer_clear
    choices=[]
    for item in attempts:
        take=item['take']
        if item.get('check') in ('samples','finite','loop','step','measurement'):continue
        # review() verified this film, detection and fitted reader before
        # recording an attempt. Re-evaluate from source without saving yet.
        for hold in (None,*HOLDS[1:]):
            try:
                info=hammer_clear.measure(role,take,180000,save=False,solo=hold,partial=True)
            except ValueError:continue
            issue=private_issue(info)
            if issue:
                rows=info['strikes']
                # Prefer a confirmed arc, then contact and clearance across
                # all samples, then the strongest observed movement.
                cost=max(max(r['maxSlip'],r.get('palm_contact',0),-r['handle'][0],-r['bell'][0]) for r in rows)
                score=(info.get('arc_source')!='partial',-cost,min(r['beat']['coverage'] for r in rows))
                choices.append((score,hold,info,issue))
            if info['rig']!='biped':break
    if not choices:return
    _,hold,original,issue=max(choices,key=lambda row:row[0])
    take=original['take']
    info=hammer_clear.measure(role,take,180000,save=True,solo=hold,partial=True)
    record=evidence(role,take)
    if (any(info[k]!=record[k] for k in ('role','take','motion','film')) or
            info['performance']!=original['performance'] or private_issue(info)!=issue):
        raise ValueError('Private hammer selection changed')
    info.update(record,imperfection=issue)
    return info


def selected(role,*,private=False):
    """Revalidate the chosen take without any numerical imports."""
    src=Path('runs')/role
    result=courier.read(src/'hammer.json')
    info=result.get('selected')
    if not info or not result.get('final'):raise ValueError('No approved mallet motion')
    if 'imperfection' in info:
        if not private or not info['imperfection'] or private_issue(info)!=info['imperfection']:
            raise ValueError('Invalid private mallet motion')
    elif info.get('arc_source')=='partial' or not quality(info):raise ValueError('No approved mallet motion')
    take=info['take']
    for key,value in evidence(role,take).items():
        if info.get(key)!=value:raise ValueError('Changed hammer source '+key)
    folder=src/'clips'/take
    pkt=folder/'swing.pnm'
    if digest(pkt)!=info['performance']:raise ValueError('Changed hammer performance')
    data=pkt.read_bytes()
    tag,bones,swings,samples,size=struct.unpack_from('<4sIIIf',data)
    if (tag!=b'MAL2' or not 1<=bones<=256 or swings!=len(info['strikes']) or samples!=info['samples']
        or not .28<=size<=2.75 or len(data)<swings*samples*24):
        raise ValueError('Malformed mallet channel')
    return data,info


def packed(role,folder,*,private=False):
    """Check the fitted channel against the original footage and the exact export."""
    import hashlib,json,zlib
    packet,original=selected(role,private=private)
    imperfect=bool(original.get('imperfection'))
    source=json.loads((Path('runs')/role/'hammer.json').read_bytes())
    shipped=courier.read(folder/(role+'.mallet.json'))
    record=shipped['selected']
    if dict(shipped,selected=original)!=source:
        raise ValueError("Hammer selection changed at export")
    base=dict(record)
    channel=base.pop('channel')
    raw=(folder/(role+'.pns')).read_bytes()
    payload=zlib.decompress(raw[8:])
    start,length=channel['offset'],channel['bytes']
    if start<0 or length<20 or start+length>len(payload) or len(payload)!=struct.unpack_from('<I',raw,4)[0]:
        raise ValueError("Invalid mallet channel range")
    performance=payload[start:start+length]
    if hashlib.sha256(performance).hexdigest()!=base['performance']:
        raise ValueError("Exported mallet channel does not match its receipt")
    if original.get('rig')=='biped':
        fit=base.pop('grip',{})
        if fit.get('source')!=original['performance'] or fit.get('performance')!=base['performance']:
            raise ValueError("Mallet refit has no matching recording")
        if performance[:4]!=packet[:4] or performance[8:20]!=packet[8:20]:
            raise ValueError("Mallet refit changed the take count, scale or samples")
        solo=original.get('one_hand')
        if fit.get('one_hand')!=solo:raise ValueError('Changed striking hand')
        for side in 'RL':
            audit=fit[side]['surface']
            if solo and side=='L':
                gap=audit.get('minimum_cm')
                if (type(gap) not in (float,int) or not math.isfinite(gap) or gap<=1. or audit['contact']
                        or audit['empty']!=len(base['strikes'])*base['samples']):
                    raise ValueError("Obstructed free hand")
                continue
            if imperfect:
                if not playable_grip(audit,len(base['strikes'])*base['samples']):
                    raise ValueError('Unplayable private hammer contact')
                continue
            if solo=='snug' and not snug_contact(audit):
                raise ValueError("Incomplete wrap around the mallet shaft")
            if audit['empty'] or audit['contact']!=len(base['strikes'])*base['samples']:
                raise ValueError("Incomplete mallet grip coverage")
        compact=original.get('compact_grip')
        if 'shoulder_reach' in original and (type(original['shoulder_reach'])!=int
                or original['shoulder_reach'] not in (1,2) or compact
                or original.get('windup_pitch_rad')!=.7 or original.get('adjusted_cuffs')):
            raise ValueError('Unverified shoulder adjustment')
        if compact or 'windup_pitch_rad' in original:
            proof=fit.get('compact' if compact else 'windup',{})
            limits=(proof.get('handle_cm'),proof.get('bell_cm'))
            same=performance==packet
            if solo:
                import hammer_digits
                same=hammer_digits.unchanged(packet,performance,fit['R']['surface'].get('digits'),
                                             fit['L']['surface'].get('digits'))
            if (not same or original.get('windup_pitch_rad',.70)!=.70
                    or proof.get('frames')!=len(base['strikes'])*base['samples']
                    or not all(type(v) in (int,float) and math.isfinite(v) for v in limits)
                    or limits[0]<(-1.5 if imperfect else -.3) or limits[1]<=(-1. if imperfect else 0)):
                raise ValueError("Missing or invalid corrected grip clearance")
        base['performance']=fit['source']
    if base!=original:raise ValueError("Mallet refit no longer matches the selected take")
    return record


def measure_grip(role,take,contact=None,history=None):
    """Keep all source frames. Retry a measured backswing or sleeve collision."""
    import hammer_clear
    def check(**options):
        if contact is not None:contact.clear()
        info=hammer_clear.measure(role,take,180000,save=True,conflicts=contact,**options)
        snapshot(info,history)
        return info
    info=check()
    if 'one_hand' in info:return info
    if chest_obstruction(info):
        # A broader suit can trap the end cap between the hands and the
        # collar. Prefer the smallest correction that passes a full sweep.
        info=check(windup=True,reach=1)
        if chest_obstruction(info):info=check(windup=True,reach=2)
        return info
    if head_obstruction(info):
        info=check(windup=True)
        if cuff_sides(info)==('L',):
            # A wider wind-up can expose a flared support sleeve against
            # the butt. Use the existing hold which preserves the solved
            # arc through export and checks every quantized surface again.
            info=check(windup=True,cuffs=('L',),compact=True,support_roll=.10)
        return info
    sides=cuff_sides(info)
    if not sides:return info
    # Reuse this exact film and reader fit before requesting another take.
    # No alterations to weights, reach or timing.
    info=check(cuffs=sides)
    if 'R' in sides and info.get('both_cuffs') is True and 'R' in cuff_sides(info):
        # Broad mitts or wing tips can straddle both sides of the haft.
        # Keep the measured arc and try the same fixed hold on both hits.
        return check(cuffs=('L','R'),compact=True)
    for roll in (.45,.10):
        if sides!=('L',) or cuff_sides(info)!=sides:break
        # A flared sleeve can touch the butt of the handle on every
        # retake. A rigid cuff may need less pronation. Keep the same
        # angle on both strikes. Stop at the first clean fit.
        info=check(cuffs=sides,compact=True,support_roll=roll)
    return info


def try_single(role,take,info,contact=None,history=None):
    """Retarget an observed strike before asking either camera to refilm."""
    import hammer_clear
    if info.get('rig')!='biped':return info
    # Only a measured loss of contact warrants closing the hand around
    # the tool. Never substitute a grip for missing swing evidence.
    missed=False
    for hold in HOLDS[1:]:
        reason=obstruction(info)
        if reason not in FAULTS:break
        if reason=='slip' and info.get('one_hand'):missed=True
        if hold=='snug' and not missed:break
        if info.get('one_hand')==hold:continue
        if contact is not None:contact.clear()
        info=hammer_clear.measure(role,take,180000,save=True,conflicts=contact,solo=hold)
        snapshot(info,history)
    return info


def review(role,final=False,*,allow_guard=True,private=False):
    import numpy as np
    src=Path('runs')/role
    good=[]
    attempts=[]
    collisions={}
    for take in TAKES:
        folder=src/'clips'/take
        if not (folder/'fit.json').exists():continue
        record=evidence(role,take)
        with np.load(folder/'det.npz',allow_pickle=False) as data:
            if any(str(data[k])!=record[k] for k in ('film','reader')):
                raise ValueError('Mismatched source detections')
        history=[]
        try:
            contact=set() if final and allow_guard else None
            info=measure_grip(role,take,contact,history)
            info=try_single(role,take,info,contact,history)
            if contact:collisions[take]=contact
        except ValueError as error:
            check='arc' if str(error)=='Refilm. No confirmed hammer lift and strike' else 'measurement'
            attempts.append(dict(take=take,reason=str(error),check=check,conflicts=history))
            continue
        if any(info[k]!=record[k] for k in ('role','take','motion','film')):
            raise ValueError('Sources changed while solving mallet')
        info.update(record)
        check=obstruction(info)
        attempt=dict(take=take,clean=check is None,count=len(info['strikes']),check=check,
                     source=info.get('arc_source','profile'))
        if history:attempt['conflicts']=history
        if info.get('one_hand'):attempt['one_hand']=info['one_hand']
        attempts.append(attempt)
        if check is None:good.append(info)
    best=max(good,default=None,key=lambda m:(len(m['strikes']),min(t['beat']['coverage'] for t in m['strikes'])))
    result=dict(selected=best,count=len(best['strikes']) if best else 0,attempts=attempts,final=final)
    courier.save(src/'hammer.json',result)
    if final and not best and collisions:
        import grip_guard
        repaired=grip_guard.protect(role,collisions,lambda: review(role,True,allow_guard=False))
        if repaired:
            selected(role)
            return repaired
        courier.save(src/'hammer.json',result)
    if private and not best and allow_guard:
        fallback=private_take(role,attempts)
        if fallback:
            result.update(selected=fallback,count=len(fallback['strikes']))
            courier.save(src/'hammer.json',result)
    if final and allow_guard:selected(role,private=private)
    return result


if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('role')
    cli.add_argument('--final',action='store_true')
    cli.add_argument('--private-trial',action='store_true')
    args=cli.parse_args()
    result=review(args.role,args.final,private=args.private_trial)
    print('Tidebreaker',result['count'],result['attempts'],flush=True)
