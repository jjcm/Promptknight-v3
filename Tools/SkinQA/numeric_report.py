"""Anonymous numbers for reviewing the 15 fixed challenges.

Only aliases in the committed study, enumerated outcomes and a small
set of numeric measurements cross this boundary. No source path, prompt,
user input, package, timestamp, hash or freeform message is copied.
"""
import math


METRICS=frozenset("""
    fk_error_cm compressed_edge_p01 stretched_edge_p99 joint_step_deg joint_speed_deg_s
    joint_accel_deg_per_60hz_step2 loop_join_deg lowest_cm foot_slide_cm foot_step_cm
    foot_gap_cm gun_face_cm gun_floor_cm gun_accel_cm_per_60hz_step2 rear_grip_cm
    front_grip_cm skin_clearance_cm gaze_offset_deg palm_gap_cm palm_depth_cm
    eye_coverage eye_contrast eye_repaired
""".split())


def counts(values,allowed):
    tally={}
    for value in values:
        if value not in allowed:raise ValueError('Unrecognized study category')
        tally[value]=tally.get(value,0)+1
    return tally


def numbers(row,keys):
    values={}
    for key in keys:
        if key not in row:continue
        value=row[key]
        if value is not None and (type(value) not in (float,int,bool) or not math.isfinite(value)):
            raise ValueError('Expected a finite numeric measurement')
        values[key]=value
    return values


def summary(data,study,report):
    cases=study.cases()
    slots={name:[] for name in cases}
    outcomes=report.FINAL+('pending','running','fitted')
    stages=report.PHASES+['queue','unknown']
    for trial in data['trials']:
        status=trial['status']
        if status not in outcomes:raise ValueError('Unknown outcome')
        slot=slots[trial['case']]
        entry=dict(attempt=len(slot)+1,status=status)
        issue=trial.get('visual_issue') or trial.get('motion_issue')
        if issue:
            if issue not in study.ISSUES:raise ValueError('Unexpected finding')
            entry['finding']=issue
        if trial.get('stage') in stages:entry['stage']=trial['stage']
        if trial.get('resumed_from'):
            entry['prior_failures']=len(trial['resumed_from'])
            entry['retry_stages']=counts(trial['resumed_from'],stages)
        for severity in ('warnings','blockers'):
            alerts=trial.get('audit',{}).get(severity) or trial.get(severity,[])
            if alerts:
                key=severity+'_by_metric' if 'audit' in trial else severity
                entry[key]=counts((v['metric'] for v in alerts),METRICS)
        entry.update(numbers(trial,('sculpts','revision','films')))
        groups={
            'fit':('match','candidate','walking_pairs','claws','planned','active_s'),
            'clock':('active_s','camera20_s','first_film_s','later_film_mean_s','first_retry_s','body_retakes',
                     'retry_waves','retry_camera_s','eye_retry_camera_s','paired_camera20_s'),
            'recut':('source_active_s','previous_finish_s','replacement_finish_s','combined_active_s',
                     'body_retakes','new_films','camera20_s','paired_camera20_s','retry_camera_s','eye_retry_camera_s','retry_waves'),
            'replay_estimate':('original_concept_s','original_mesh_s','sculpts','reused_sculpts',
                               'combined_active_s','camera20_s','paired_camera20_s'),
            'audit':('tracks','frames','armed','contacts','eye_controls','passed'),
            'package':('vertices','triangles','bones','gaze_samples','travel_samples','strikes'),
            'tracking':('steps','early_stop_goal','p95_px','held_out'),
            'budget':('before_camera_s','initial_wave_s','corrections_s','review_to_export_s',
                      'required_savings_s','reader_only_floor_s','reader_only_x',
                      'concept_mesh_reader_x','all_nonfilm_x'),
            'unreal':('frames','surface_samples','failures')}
        for category,keys in groups.items():
            if category in trial:entry[category]=numbers(trial[category],keys)
        if 'clock' in trial:entry['timing_s']=numbers(trial['clock']['seconds'],report.PHASES)
        if trial.get('package',{}).get('lining'):
            entry['lining']=numbers(trial['package']['lining'],(
                'vertices','triangles','edges','frames','front_views','edge_min','edge_max',
                'holes_before','holes_after','through_before','through_after','rear_support'))
        if trial.get('package',{}).get('drape'):
            entry['drape']=numbers(trial['package']['drape'],(
                'tracks','samples','edges','p01_min','p99_max','warnings','hem','before','after'))
        if trial.get('package',{}).get('shell'):
            entry['shell']=numbers(trial['package']['shell'],(
                'tracks','samples','edges','p01_min','p99_max','warnings'))
        if trial.get('package',{}).get('forearms'):
            entry['forearms']=numbers(trial['package']['forearms'],(
                'tracks','arm_frames','under_floor','crossed','lowest_cm','narrowest_cm'))
        if trial.get('package',{}).get('detached'):
            entry['detached']=[numbers(row,('surface_fraction','span_cm','gap_cm','relative_gap'))
                               for row in trial['package']['detached']]
        if trial.get('package',{}).get('eyes'):
            eyes=trial['package']['eyes']
            entry['eyes']=numbers(eyes,('controls','minimum'))
            if eyes['controls']:
                entry['eyes'].update(hidden=len(eyes['hidden']),detached=len(eyes['detached']),
                        max_separated=max(max(r['separated']) for r in eyes['checks']))
        if 'audit' in trial:
            entry['warnings']=len(trial['audit']['warnings'])
            entry['blockers']=len(trial['audit']['blockers'])
        if 'drive' in trial:
            drive=trial['drive']
            entry['weapons']=numbers(drive,('combinations','frames','failures'))
            entry['weapons'].update(numbers(drive['peaks'],
                ('grip_max_cm','joint_max_deg','plant_p95_cm','slide_max_cm_per_frame')))
        if 'hammer' in trial:
            hammer=trial['hammer']
            entry['melee']=numbers(hammer,('failures','ankle_cm'))
            entry['melee'].update(numbers(hammer['contacts'],
                ('swings','misses','through','slid','max_cue_gap_cm','max_tick_gap_cm')))
            hull=hammer['surface']
            entry['melee'].update(numbers(hull,('frames','vertices','core','edge')))
            entry['melee']['clearance_cm']=numbers(hull['minimum_cm'],('shaft','bell','trim','collar'))
            entry['melee']['impact']=numbers(hammer['impact'],('frames','vertices','core','edge'))
        slot.append(entry)
    if any(not group for group in slots.values()):raise ValueError('Omitted challenge')
    totals={}
    history=[row for rows in slots.values() for row in rows]
    totals['all_findings']=counts((r['finding'] for r in history if 'finding' in r),study.ISSUES)
    totals['failed_stages']=counts((r['stage'] for r in history if r['status']=='failed' and 'stage' in r),stages)
    totals['resumed_stages']=counts((stage for r in history for stage,n in r.get('retry_stages',{}).items()
                                    for _ in range(n)),stages)
    for name in ('first','latest'):totals[name]=numbers(data[name],outcomes)
    for name in ('first_quality','latest_quality'):
        totals[name]=numbers(data[name],('fit_checked','fit_misses','fit_miss_pct','full_attempts',
                'full_failures','full_miss_pct','resumed_after_failure'))
    totals['completed']=numbers(data['completed'],('tracks','frames','armed','contacts','animated_eyes',
                                                   'warnings','films','retakes'))
    totals['unreal']=numbers(data['unreal'],('packages','frames','surface_samples','failures',
        'drive_packages','drive_combinations','drive_frames','drive_failures','hammer_packages',
        'hammer_swings','hammer_failures','hammer_core','hammer_edge','hammer_vertices','hammer_frames',
        'impact_frames','impact_vertices','impact_core','impact_edge'))
    # Each fresh observation has measured drawing, sculpting and filming.
    # Repaired runs joined to their original sculpts are deliberately separate.
    columns=('n','min','median','p90','max')
    def durations(group):
        return {k:numbers(data[group][k],columns)
                for k in (*report.PHASES,'active_s','camera20_s','paired_camera20_s','first_film_s','later_film_mean_s','first_retry_s')
                if data[group].get(k)}
    selected=data.get('selected_budget',{})
    paired=numbers(selected,('fresh','refit','recut','under_600_s'))
    if selected:
        paired['seconds']=numbers(selected['seconds'],columns)
        for key in ('reader_only_x','concept_mesh_reader_x','all_nonfilm_x'):
            paired[key]=numbers(selected[key],('unreachable','required_for_all'))
    redo=numbers(data['replay_camera20_s'] or {},columns)
    recut=numbers(data['recut_camera20_s'] or {},columns)
    paired_join=numbers(data.get('paired_replay_camera20_s') or {},columns)
    paired_cut=numbers(data.get('paired_recut_camera20_s') or {},columns)
    return dict(study=study.STUDY,cases=len(cases),hardware='Sabin',camera='H3 local two-step',
            timing='Active seconds excluding queue and operator pauses. A 20 s wave overlapping training is hypothetical.',
            budget='Minimum modeled throughput factors for <600 s. A null means that stage alone cannot reach the target.',
            observations=totals,latest_paired_budget=paired,fresh_seconds=durations('fresh_timing'),
            all_complete_runs_seconds=durations('all_timing'),
            joined_replay_camera20_s=redo,joined_recut_camera20_s=recut,
            paired_replay_camera20_s=paired_join,paired_recut_camera20_s=paired_cut,trials=slots)
