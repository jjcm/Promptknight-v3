"""Generate an offline-only contact sheet for the synthetic QA set."""
import html
import json
from pathlib import Path

from production_checkpoint import pending
import study


def stages(row):
    """Show observed work on this pass separately from joined estimates."""
    seconds=row.get('clock',{}).get('seconds',{})
    labels=dict(concept='Drawing',mesh='Sculpting',rig='Rigging',samples='Views',reader='Reader',
                video='Filming',track='Tracking',finish='Review',export='Export')
    values=[(label,seconds.get(k,0)) for k,label in labels.items() if seconds.get(k,0)>0]
    if not values:return ''
    longest=max(v for _,v in values)
    lines=''.join(f'<label>{label}<meter max="{longest}" value="{v}"></meter>{v:.1f} s</label>'
                  for label,v in values)
    return f'<details class="durations"><summary>Time on this pass</summary>{lines}</details>'


def card(root,row,item):
    run=row['run']
    case=root/'cases'/run
    caption=lambda text:html.escape(str(text),quote=True)
    status=row['status']
    key=study.request(item)['id']
    receipt=case/'binding.json'
    concept=json.loads(receipt.read_bytes()).get('index',1) if receipt.is_file() else 1
    if type(concept) is not int:raise ValueError('Bad concept number')

    def asset(path,label,base=case):
        file=base/path
        if not file.is_file():return '<div class="empty">'+label+'</div>'
        url=caption(file.relative_to(root).as_posix())
        return (f'<a href="{url}"><img loading="lazy" src="{url}" alt="{label}"></a>')

    details=[]
    if 'fit' in row:
        fit=row['fit']
        count=fit.get('walking_pairs')
        form=fit['rig']+(f' · {count*2} pads' if count else '')
        details.extend([form+' → '+item['expected'] if not fit['match'] else form,
                        f"{fit['planned']} planned takes · sculpt {fit['candidate']}"])
    if status=='damaged_eyes':details.append('Torn geometry over a visible eye pair')
    if row.get('visual_issue'):details.append('Held for '+row['visual_issue'].replace('_',' '))
    if row.get('resumed_from'):details.append('Resumed after '+', '.join(row['resumed_from']))
    if row.get('recut'):details.append('Offline recut of '+row['recut']['source']+' · no new films')
    if 'clock' in row:
        t=row['clock']
        elapsed=round(t['active_s'])
        details.append(f'{elapsed//60}m {elapsed%60:02d}s active')
        delays={k:v for k,v in t['seconds'].items() if k!='queue'}
        if delays:
            major=max(delays,key=delays.get)
            details.append(f'Longest stage {major} · {delays[major]:.1f}s')
        if t.get('repair_pause_s'):
            details.append(f"Operator pauses excluded · {round(t['repair_pause_s']/60.)} min")
        estimate=row.get('replay_estimate') or row.get('recut') or t
        if 'paired_camera20_s' in estimate:
            value=round(estimate['paired_camera20_s'])
            waves=1+estimate.get('retry_waves',t.get('retry_waves',0))
            label='Joined estimate' if estimate is not t else 'Estimate'
            camera='one 20 s camera wave' if waves==1 else f'{waves} × 20 s camera waves'
            details.append(f"{label} · {value//60}m {value%60:02d}s with {camera}")
    if row.get('budget'):
        plan=row['budget']
        saved=plan['required_savings_s']
        speed=plan['all_nonfilm_x']
        if speed>1:
            details.append(f"To finish under 10 min · {saved:.1f} s to save · {speed:.2f}× on non-camera work")
        if plan['reader_only_x'] is None:
            floor=plan['reader_only_floor_s']
            details.append(f"Without reader training · {floor:.1f} s would remain")
    audit=row.get('audit',{})
    pair=''
    if audit:
        peak=audit['peaks']['joint_step_deg']
        details.append(f"{audit['tracks']} tracks · {audit['frames']:,} frames")
        details.append(f"Peak joint step {peak['value']:.1f}° · {peak['track']} {peak['point']}")
        if audit['eye_controls']:
            eyes=row['package']['eyes']
            details.append(f"Minimum visible eye area {100*eyes['minimum']:.1f}% across five poses")
            if eyes['hidden']:details.append('Check the hidden eye in the idle pose')
            if eyes['detached']:details.append('Check the detached eye in the idle pose')
            pair='<div class="pair">'+asset(Path('eyes')/(run+'.png'),'Eye depth check',root)+'</div>'
        else:details.append('No eye controls · check the portrait')
        shell=row['package'].get('shell')
        if shell:
            details.append(f"Packed shell · {shell['samples']:,} poses · {shell['edges']:,} edges · {shell['warnings']} warnings")
        if 'foot_slide_cm' in audit['peaks']:
            slip=audit['peaks']['foot_slide_cm']
            details.append(f"Peak planted slip {slip['value']:.2f} cm · {slip['track']}")
        claws=row['package'].get('forearms')
        if claws:
            details.append(f"Claws · {claws['arm_frames']:,} poses · {claws['under_floor']} below ground · {claws['crossed']} crossed")
        if 'unreal' in row:
            check=row['unreal']
            details.append(f"Traversal · {check['frames']:,} frames · {check['failures']} failures")
        if 'drive' in row:
            d=row['drive']
            details.append(f"Five guns · {d['combinations']} sequences · {d['failures']} failures")
        if 'hammer' in row:
            d=row['hammer']
            details.append(f"Melee · {d['contacts']['swings']} impacts · {d['failures']} failures")
            details.append(f"Tool intersections · {d['surface']['core']} solid · {d['surface']['edge']} rim")
        review=Path('poses')/(run+'.jpg')
        if (root/review).is_file():
            pair+='<p><a href="'+caption(review.as_posix())+'">Review motion and weapon frames</a></p>'
    landmarks=case/'Binds/Local'/key/'landmarks.jpg'
    if landmarks.is_file():
        pair+='<p><a href="'+caption(landmarks.relative_to(root).as_posix())+'">Check joint placement</a></p>'
    for flag in row.get('blockers',audit.get('blockers',[]))+audit.get('warnings',[]):
        details.append(f"Check {flag['track']} {flag['metric']} · {flag['value']}")
    gallery=asset(Path('Concepts')/f'{concept}.png','Drawing')+asset(Path('Portraits')/(key+'.png'),'Package')
    label=run if run==item['name'] else item['name']+' · '+run[len(item['name']):]
    lines=''.join('<li>'+caption(line)+'</li>' for line in details)
    return f'''<article class="{status}"><header><h2>{caption(label)}</h2><b>{status.replace('_',' ')}</b></header>
    <div class="gallery">{gallery}</div>{pair}<p>{caption(item['prompt'])}</p><ul>{lines}</ul>{stages(row)}</article>'''


def render(root,report):
    subjects=study.cases()
    groups={name:[] for name in subjects}
    for row in report['trials']:groups[row['case']].append(row)
    cards=''.join(card(root,group[-1],subjects[name]) for name,group in groups.items() if group)
    history=[]
    for name,group in groups.items():
        if len(group)<=1:continue
        past=''.join(card(root,r,subjects[name]) for r in group[:-1])
        noun='pass' if len(group)==2 else 'passes'
        heading=f"{html.escape(name.capitalize())} · {len(group)-1} earlier {noun}"
        history.append(f'<details class="previous"><summary>{heading}</summary><div class="cards">{past}</div></details>')
    earlier='<section><h2>Earlier attempts</h2>'+''.join(history)+'</section>' if history else ''
    done=report['latest'].get('ready',0)
    tracks=report['completed'].get('tracks',0)
    matched=report['latest_quality']['fit_checked']-report['latest_quality']['fit_misses']
    forecast=report['fresh_timing']['camera20_s']
    subtitle=f'{matched} matching fits · {tracks:,} verified tracks'
    if forecast:subtitle+=f" · {forecast['n']} fresh complete runs"
    budget=report.get('selected_budget')
    comparison=''
    if budget:
        total=budget['seconds']
        comparison=(f"<p>Modeled 20 s camera waves · {budget['under_600_s']} of {total['n']} latest cases under 10 min"
                    f" · {total['median']:.0f} s median · {total['max']:.0f} s longest"
                    f"<br>{budget['fresh']} fresh timings, {budget['refit']} refits and {budget['recut']} recuts."
                    " Joined times include earlier drawing, mesh and film work.</p>")
    document=f'''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; img-src 'self' file:">
<title>PromptKnight • Private skin study</title><style>
*{{box-sizing:border-box}}body{{font:16px/1.45 system-ui,sans-serif;color:#ebecf3;background:#101726;margin:4vw}}
h1,h2{{line-height:1.1;margin:0}} h1{{font-size:clamp(2rem,4vw,3rem)}} h2{{font-size:1.3rem;text-transform:capitalize}}
main,.cards{{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,330px),1fr));gap:1rem;align-items:start}}
section{{margin-top:2rem}}.previous{{border-bottom:1px solid #334760;padding:1rem 0}}
summary{{cursor:pointer;color:#8de6fa}}details[open]>summary{{margin-bottom:.65rem}}
.durations{{margin-top:.8rem;font-size:.87rem}}.durations label{{display:flex;gap:.75rem;align-items:center;font-variant-numeric:tabular-nums}}
.durations meter{{flex:1;min-width:1.5rem}}
article{{padding:1.1rem;background:#1a243a;border-radius:14px}}
header{{display:flex;align-items:center;justify-content:space-between;gap:.5rem}}
b{{color:#8de6fa;font-size:.8rem;text-transform:uppercase}}.ready b{{color:#d1fc58}}
.wrong_fit b,.held b,.failed b,.damaged_eyes b,.visual_miss b{{color:#ff9a8c}}.pending{{opacity:.65}}
.gallery{{display:flex;margin-top:1rem;gap:.5rem}} .gallery>*{{aspect-ratio:1;flex:1;min-width:0;display:grid;place-items:center;background:#283550;border-radius:.4rem;overflow:hidden}}
img{{width:100%;height:100%;object-fit:contain}}ul{{list-style:none;padding:0;margin:0;color:#bdd4ed;font-size:.89rem}}
article p{{font-size:.94rem}} a{{color:#8de6fa}} small{{display:block;letter-spacing:.12em;color:#8de6fa;margin-bottom:.8rem}}
.pair img{{display:block;margin-top:.5rem;border-radius:.4rem}}
</style><small>PROMPTKNIGHT · INTERNAL QA</small><h1>{done} / {report['planned']} packages verified</h1>
<p>{subtitle} · <a href="review.json">Measurements</a></p>
{comparison}
<p>Compare the chosen drawing on the left with the 3D portrait on the right. Open either image to see its full resolution.</p>
<p>Movement sheets show the sharpest joint step, five actions, four holds per weapon class and recorded hammer swings. The highlighted hammer frame marks the impact cue before in-game contact adjustment. Eyes stay open for inspection.</p>
<main>{cards}</main>{earlier}</html>'''
    with pending(root/'index.html') as f:f.write(document.encode())
