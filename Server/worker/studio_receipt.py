"""Build the same private admin report from a running worker or a retained job."""
import json

STEPS="queue setup concept mesh rig samples reader camera video film face track finish review repair export ready".split()
CHECKS="frame_cut feet_fused split_subject no_subject head endpoint socket skeleton weights length floor surface seams stretch shaft_clearance head_clearance impact elbow grip hand tracking contact arc joint_step_deg joint_speed_deg_s rear_grip_cm skin_clearance_cm gun_face_cm".split()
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
                many('checks',recent['checks'],CHECKS)
            except (OSError,ValueError,KeyError,IndexError,TypeError):pass
        if 'checks' not in report:
            if info.get('failure')=='rig':
                checks=[]
                for attempt in (info.get('fit_diagnostics') or [])[-6:]:
                    if isinstance(attempt,dict):
                        issues=attempt.get('remaining') or attempt.get('issues')
                        if isinstance(issues,list):checks.extend(issues)
                many('checks',checks,CHECKS)
            elif info.get('failure') in ('swing','swing_arc'):
                many('checks',info.get('swing_checks'),CHECKS)
    return report
