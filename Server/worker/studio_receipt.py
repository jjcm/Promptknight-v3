"""Build the same private admin report from a running worker or a retained job."""
import json

STEPS="queue setup concept mesh rig samples reader camera video film face track finish review repair export ready".split()
CHECKS="frame_cut feet_fused split_subject no_subject head endpoint socket skeleton weights length floor surface seams stretch shaft_clearance head_clearance impact elbow grip hand tracking contact arc joint_step_deg joint_speed_deg_s rear_grip_cm skin_clearance_cm gun_face_cm slip torso travel loop wraps shoulder step free_hand clearance pose samples fk_error_cm compressed_edge_p01 stretched_edge_p99 loop_join_deg lowest_cm foot_slide_cm foot_step_cm foot_gap_cm gun_floor_cm gun_accel_cm_per_60hz_step2 front_grip_cm gaze_offset_deg palm_gap_cm palm_depth_cm eye_coverage".split()
ACTIONS="retry_saved wider_view spaced_view new_sculpt open_pose clear_face forward_hold low_hold fold_margin swing_side swing_arc texture_budget cannot_repair".split()
CLIPS="idle walk run sprint swing down reload jump".split()


def studio_report(work,info):
    """Send only fixed codes and counts. Logs, prompts and filenames stay local."""
    report={}
    def one(name,value,allowed):
        if isinstance(value,str) and value in allowed:report[name]=value
    def many(name,values,allowed):
        if not isinstance(values,list):return
        found=[v for v in values if type(v) is str and v in allowed]
        if found:report[name]=found[:10]
    step=info.get('stage')
    if info.get('policy_declined') is True:report['policy']=True
    one('step',info.get('failed_step') if step=='failed' else step,STEPS)
    one('rig',info.get('rig'),'biped radial ray quadruped crawler hover serpent'.split())
    one('failure',info.get('failure'),'rig eyes swing swing_arc motion concept size tool unknown'.split())
    for field,maximum in (('revision',99999),('attempt',32),('films',256),('planned',256),('tracked',256)):
        n=info.get(field)
        if type(n) is int and n>0:report['meshes' if field=='attempt' else field]=min(n,maximum)
    recorded=info.get('intervention')
    if isinstance(recorded,dict):
        one('phase',recorded.get('phase'),'assess running exhausted recovered'.split())
        many('local',recorded.get('local'),ACTIONS)
        many('astra',recorded.get('operations'),ACTIONS)
    if step in ('failed','repair'):
        journal=work/'interventions.json'
        if journal.is_file() and not journal.is_symlink() and journal.stat().st_size<512<<10:
            try:
                recent=json.loads(journal.read_bytes())['reports'][-1]
                # Motion failures record the instrumented gates per take.
                # Share unique metric codes, never track data or player text.
                codes=recent.get('checks') if isinstance(recent,dict) else None
                codes=list(codes) if isinstance(codes,list) else []
                if isinstance(recent,dict) and isinstance(recent.get('blockers'),list):
                    codes.extend(row.get('metric') for row in recent['blockers'] if isinstance(row,dict))
                many('checks',list(dict.fromkeys(x for x in codes if type(x) is str)),CHECKS)
            except (OSError,ValueError,KeyError,IndexError,TypeError):pass
        if 'checks' not in report:
            if info.get('failure')=='motion':
                many('checks',info.get('motion_checks'),CHECKS)
            elif info.get('failure')=='rig':
                checks=[]
                for attempt in (info.get('fit_diagnostics') or [])[-6:]:
                    if isinstance(attempt,dict):
                        issues=attempt.get('remaining') or attempt.get('issues')
                        if isinstance(issues,list):checks.extend(issues)
                many('checks',checks,CHECKS)
            elif info.get('failure') in ('swing','swing_arc'):
                many('checks',info.get('swing_checks'),CHECKS)
    return report

def selected_sketch(work, info):
    """Return the drawing used to build this model, even after a warm resume.

    Never guess from directory order or substitute a portrait for a drawing.
    Failed art runs can have a first draft but no selected mesh yet.
    """
    if work.is_symlink() or (work/'Concepts').is_symlink():
        return
    receipt=work/'binding.json'
    if receipt.is_symlink():return
    if receipt.exists():
        if not receipt.is_file() or receipt.stat().st_size>128*1024:return
        binding=json.loads(receipt.read_bytes())
        if not isinstance(binding,dict) or binding.get('verified') is not True or binding.get('id')!=work.name:return
        index=binding.get('index')
        # The base sketchbook and the two alternate pose books.
        if type(index)!=int or index//10 not in (0,1,2) or index%10 not in range(1,6):return
        art=work/'Concepts'/f'{index}.png'
    elif info.get('stage')=='failed':
        art=work/'preview.png' if info.get('art')=='concept' else work/'Concepts/1.png'
    else:
        return
    if art.is_symlink() or not art.is_file():return
    stat=art.stat()
    if stat.st_nlink!=1 or not 32<=stat.st_size<=12<<20:return
    with art.open('rb') as src:
        data=src.read(stat.st_size+1)
    if data.startswith(b'\x89PNG\r\n\x1a\n') and len(data)==stat.st_size:return data
