"""Exercise downloaded synthetic characters on actual low and high island rails.

The controlled input looks down at a shield pickup, raises the weapon, then
runs over a climbable panel. The four normal aim views should keep the actor
visible. A sniper intentionally hides its wearer while scoped.
"""
import argparse
import csv
import json
import os
from pathlib import Path
import subprocess
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from actor_reel import prepare, directory, ROOT
from rail_audit import LOW, HIGH

WEAPONS=('pistol','smg','rifle','shotgun','sniper')


def capture(args):
    app,home,checked=prepare(args)
    roles={name.partition('+')[0]:role for name,role in zip(args.actors,checked.values(),strict=True)}
    if len(roles)!=len(checked):
        raise ValueError('Use distinct synthetic prompts')

    def guest(name, *flags):
        cmd=[app,'-LLM','-RenderOffscreen','-NoSound','-NoFocus','-NoSplash','-NoScreenMessages',
             '-NoCrashReports','-unattended','-windowed','-NoVSync','-stdout','-NoSaveConfig','-NoUserSettings',
             f'-UserDir={home}/','-NightSandbox','-NightCache=stage',f'-abslog={home}/{name}.ue.log',
             f'-NightOut={name}',*flags]
        log=home/(name+'.log')
        with log.open('xb') as stream:
            subprocess.run(cmd,cwd=ROOT,stdin=subprocess.DEVNULL,stdout=stream,stderr=subprocess.STDOUT,
                           timeout=2400,check=True)
        text=log.read_text(errors='ignore')
        if any(token in text for token in ('Fatal error:', 'Ensure condition failed', 'LogTemp: Error:',
                                             'Wardrobe rejected','Cannot dress')):
            raise RuntimeError('A camera course failed. Check private log '+name)
        return text

    plan=[]
    views=home/'Saved/Views'
    views.mkdir(exist_ok=True)
    for level, selection, flags in [('low',LOW,[]),('high',HIGH,['-NightHighVault'])]:
        text=guest(level,'-NightCheck','-NightGarage','-NightVaultScan','-nullrhi',*flags)
        if 'Night check completed OK' not in text:
            raise RuntimeError('Missing rail survey')
        entries=(home/'Saved'/(level+'.csv')).read_text().splitlines()
        if args.spots:
            # Long falling turns, blocked diagonal retreats, and steep
            # looks down at a shield next to the railing.
            selection=([21,33,60,63,87,125,190] if level=='low' else
                       [37,55,56,91,119,121,122])
        for index in (range(len(entries)) if args.all else selection):
            for name,role in roles.items():
                key=level[0]+str(index)+name
                plan.append(key+','+entries[index].split(',',1)[1]+','+role['actor'])
    (views/'test.csv').write_text('\n'.join(plan)+'\n')
    for weapon in args.weapons:
        index=WEAPONS.index(weapon)
        text=guest(f'run{index}','-NightExercise=survey','-NightFly','-NightSkin=sol','-NightLimit=55000',
                   '-NoLoadingScreen','-NightTravel=all','-NightTravelPlan=test','-NightAimOver',
                   f'-NightVaultGun={index}','-NightVault','-NightFrameAudit','-NightHz=60',
                   '-nullrhi','-NightNoFrames')
        if text.count('Night crossing ')!=len(plan):
            raise RuntimeError('Incomplete sweep')
        print(weapon,'ran',len(plan),'courses',flush=True)
    return home


def scene(folder,weapon):
    slot=WEAPONS.index(weapon)
    d=folder/'Saved'
    rows={}
    log=(folder/f'run{slot}.log').read_text(errors='replace')
    if f'-NightVaultGun={slot}' not in log or '-NightAimOver' not in log:
        raise ValueError('Wrong equipment')
    with (d/'Views/test.csv').open() as stream:
        plans=list(csv.reader(stream))
    files=d/'Shots'/f'run{slot}'
    for key,*_ in plans:
        p=np.loadtxt(files/(key+'.csv'),skiprows=1,delimiter=',')
        v=np.loadtxt(files/'Sight'/(key+'.csv'),skiprows=1,delimiter=',')
        if (len(p)!=len(v) or p.shape[1]!=28 or v.shape[1]!=11 or
                not np.isfinite(p).all() or not np.isfinite(v).all() or
                not np.allclose(np.diff(p[:,1]),1/60,atol=.000002) or
                not np.array_equal(p[:,0],np.arange(len(p))) or
                not np.array_equal(p[:,9],v[:,2]) or not (v[:,5]==1024).all()):
            raise ValueError('Bad coverage data')
        rows[key]=(p,v)
    if len(rows)!=len(plans) or len(rows)!=len(list(files.glob('*.csv'))):
        raise ValueError('Incomplete course list')
    return rows


def metrics(runs,scope):
    frames=finished=hidden=shields=shield_hidden=outside=vaulted=0
    low=1.
    bad_cycles=0
    shift=[]
    enters=[]
    exits=[]
    for p,v in runs.values():
        step=np.linalg.norm(np.diff(p[:,10:13],axis=0),axis=1)
        change=np.diff(p[:,9])
        frames+=len(p)
        finished+=int(p[-1,5]>=1270.)
        hidden+=int(p[:,9].sum())
        shields+=int((p[:,25]<40).sum())
        shield_hidden+=int(((p[:,25]<40)&(p[:,9]>0)).sum())
        # Ignore the silhouette only while the opaque scope is up.
        visible=v[p[:,9]==0]
        if not len(visible):
            raise ValueError("No third-person view")
        outside+=int((visible[:,4]==0).sum())
        low=min(low,float((visible[:,4]/visible[:,5]).min()))
        if scope:
            bad_cycles+=int(bool(p[0,9] or p[-1,9]) or
                            (change>0).sum()!=1 or (change<0).sum()!=1)
        vaulted+=int((p[:,26]>=0).any())
        shift.extend(step)
        if scope:
            enters.extend(step[change>0])
            exits.extend(step[change<0])
    def steps(values):
        a=np.asarray(values)
        return dict(count=len(a), peak_cm=round(float(a.max()),3),
                    p99_cm=round(float(np.percentile(a,99)),3),
                    over_60cm=int((a>=60).sum()), over_100cm=int((a>=100).sum()))
    out=dict(courses=len(runs),finished=finished,vaulted=vaulted,frames=frames,shield_frames=shields,
             camera=steps(shift),outside=outside,min_visible_percent=round(low*100,3))
    if scope:
        out.update(scope_hidden=hidden, irregular_view_changes=bad_cycles,
                   enter=steps(enters), leave=steps(exits))
    else:
        out.update(hidden=hidden,hidden_on_shield=shield_hidden)
    return out


def compare(current,reference,weapons):
    report=dict(hz=60,samples=1024,aspect='16:9',weapons={})
    if reference and (current/'Saved/Views/test.csv').read_bytes()!=(reference/'Saved/Views/test.csv').read_bytes():
        raise ValueError('Different actors or rails')
    for weapon in weapons:
        scope=weapon=='sniper'
        now=scene(current,weapon)
        entry=dict(result=metrics(now,scope))
        if reference:
            before=scene(reference,weapon)
            entry['before']=metrics(before,scope)
            for k in before:
                old,a=before[k]
                new,b=now[k]
                # Same input path, pitch, gear timing, climb, and visibility.
                if (not np.array_equal(old[:,:10],new[:,:10]) or
                        not np.array_equal(old[:,13:],new[:,13:])):
                    raise ValueError('Changed route or unexpected hiding')
                if not scope and (not np.array_equal(old,new) or not np.array_equal(a,b)):
                    raise ValueError('Non-scoped camera changed')
        report['weapons'][weapon]=entry
    return report


if __name__=='__main__':
    os.umask(0o077)
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag')
    cli.add_argument('--reference',help='Earlier tag with exactly the same survey')
    cli.add_argument('--study',type=Path)
    cli.add_argument('--actors',nargs='+')
    rails=cli.add_mutually_exclusive_group()
    rails.add_argument('--all',action='store_true',help='Include every surveyed ledge')
    rails.add_argument('--spots',action='store_true',help='Repeat tight sniper turns and landings')
    cli.add_argument('--app',type=Path)
    cli.add_argument('--weapons',choices=WEAPONS,nargs='+',default=WEAPONS)
    cli.add_argument('--out',type=Path,required=True)
    cli.set_defaults(shipping=False)
    args=cli.parse_args()
    if args.study and not args.actors:
        cli.error('Provide synthetic study roles')
    root=capture(args) if args.study else directory(args.tag)
    report=compare(root,directory(args.reference) if args.reference else None,args.weapons)
    with args.out.open('x') as dest:
        dest.write(json.dumps(report,indent=2)+'\n')
    for name, stats in report['weapons'].items():
        row=stats['result']
        print(name,row['finished'],row['frames'],row['camera'])
        if (row['finished']!=row['courses'] or row.get('hidden') or row['outside']
                or row.get('irregular_view_changes')):
            raise SystemExit('Inspect the failed course')
