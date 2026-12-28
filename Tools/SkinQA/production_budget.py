"""Counterfactual targets on measured stages. A required speed is not a forecast."""
import math

WAVE=20.
LIMIT=600.
PHASES='concept mesh rig samples reader video track finish export'.split()


def required(serial,parallel,fixed,unchanged=0.):
    """Smallest throughput multiplier in hundredths to finish under 600 s.

    The accelerated serial time and camera-parallel work shrink by the
    same factor. The first camera wave still runs, even if training were
    instantaneous. None of the correction waves can start before review.
    """
    if not all(type(t) in (int,float) and math.isfinite(t) and t>=0
               for t in (serial,parallel,fixed,unchanged)):
        raise ValueError('Only nonnegative finite intervals are valid')
    room=LIMIT-fixed
    # The bound is strict. Even infinite speed cannot meet a wall that
    # is already consumed by the fixed work and the camera floor.
    if room<=max(WAVE,unchanged):return None
    ratio=max(serial/(room-WAVE),(serial+parallel)/(room-unchanged))
    return max(1.,(math.floor(ratio*100+1e-8)+1)/100)


def budget(run):
    """Account for a verified fresh run, a joined sculpt or a replaced recut."""
    if run.get('status')!='ready':return
    t=run['clock']
    record=run.get('replay_estimate') or run.get('recut') or t
    if 'paired_camera20_s' not in record:return
    phases={**record.get('prior_phases',{}),**t['seconds']}
    if 'replay_estimate' in run:
        phases['concept']=record['original_concept_s']
        phases['mesh']=record['original_mesh_s']+phases.get('mesh',0.)
    if any(type(phases.get(k)) not in (float,int) or not math.isfinite(phases[k]) or
           phases[k]<=0 for k in PHASES):raise ValueError('Incomplete stage intervals')
    retry=record if 'recut' in run else t
    waves=retry['retry_waves']
    retry_seconds=retry['retry_camera_s']
    eyes=retry.get('eye_retry_camera_s',0.)
    if (type(retry_seconds) not in (int,float) or
            type(eyes) not in (int,float) or not 0<=eyes<=retry_seconds or
            (eyes and (waves==1)!=(eyes==retry_seconds)) or
            type(waves)!=int or not int(bool(eyes))<=waves<=3+int(bool(eyes)) or
            not 0<=retry_seconds<=phases['track']
            or bool(retry_seconds)!=bool(waves)):
        raise ValueError('Invalid camera retry intervals')
    # Subtract only the measured camera part of tracking. All prior
    # inference, retake decisions and additional solves stay on the path.
    art=phases['concept']+phases['mesh']
    load=art+phases['rig']
    reader=phases['reader']
    samples=phases['samples']
    post=phases['track']-retry_seconds+phases['finish']+phases['export']
    correction=waves*WAVE
    total=load+max(WAVE,samples+reader)+post+correction
    if not math.isclose(total,record['paired_camera20_s'],abs_tol=.075):
        raise ValueError('Intervals do not reconstruct this timing estimate')
    return dict(before_camera_s=round(load,2),
                initial_wave_s=round(max(WAVE,samples+reader),2),
                corrections_s=correction,review_to_export_s=round(post,2),
                required_savings_s=round(max(0.,total-LIMIT),2),
                reader_only_floor_s=round(load+max(WAVE,samples)+post+correction,2),
                reader_only_x=required(0.,reader,load+post+correction,samples),
                concept_mesh_reader_x=required(art,reader,phases['rig']+post+correction,samples),
                all_nonfilm_x=required(load+post,samples+reader,correction))
