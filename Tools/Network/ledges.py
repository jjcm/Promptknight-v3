"""Compare the server movement step and the client correction with the same timestamp.

Use check_crew.py --relay --relay-trace --relay-delay 170 --link remote.
The client trace is taken after the engine consumes its adjustment but BEFORE
saved moves are replayed. "step" is what the actor uses after replay.
"""
import argparse
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[2]
DATA=ROOT/'Saved'
NUM=r'(-?[\d.]+)'
MOVE=re.compile(r'Relay move (server|forced|saved|correction|replay) (\d+) stamp '+NUM+
    ' dt '+NUM+' x '+NUM+' z '+NUM+' mode '+NUM+' reach '+NUM+' age '+NUM+' duration '+NUM)
POSE=re.compile(r'Relay step owner (\d+) dt '+NUM+' x '+NUM+' z '+NUM+
    ' vx '+NUM+' vz '+NUM+' mode '+NUM+' reach '+NUM+' age '+NUM+' duration '+NUM)
END=re.compile(r'Relay (authority|owner) (PASS|FAIL) lane (\d+) slide '+NUM+' climb '+NUM+' deck '+NUM)

VIEW=re.compile(r'Relay view (\d+) body '+NUM+' shown '+NUM+' time '+NUM+' pose '+NUM+'(?: x '+NUM+')?')
COAST=re.compile(r'Relay coast (authority|owner) (\d+) x '+NUM+' prev '+NUM+' dt '+NUM+' timer '+NUM+' active ([01])')


def runout(block,side,lane):
    values=[(float(x),float(prev),float(dt),float(timer),int(active))
        for who,i,x,prev,dt,timer,active in COAST.findall(block) if (who,i)==(side,lane)]
    if not values:return None
    ends=[(a,b) for a,b in zip(values,values[1:]) if a[-1] and not b[-1]]
    # Positions bracket the exit rather than estimating a client timestamp
    # between two presentation frames. A replicated move may cover both.
    if not ends:return dict(count=0)
    a,b=ends[0]
    return dict(count=len(ends),last_cm=a[0],first_off_cm=b[0],last_timer_ms=round(1000*a[3],2),
                gap_ms=round(1000*b[2],2),still_ms=round(1000*sum(q[2] for q in values if q[0]==q[1] and q[-1]),1))


def shown(block,lane):
    samples=[tuple(map(float,item[1:5]))+(float(item[5]) if item[5] else None,) for item in VIEW.findall(block) if item[0]==lane]
    if not samples:return None
    return dict(frames=len(samples),
                max_offset_cm=round(max(abs(b-a) for a,b,t,p,x in samples),3),
                back_cm=round(max([0.]+[a[4]-b[4] for a,b in zip(samples,samples[1:])]),3) if samples[0][4] is not None else None,
                lift_drop_cm=round(max([0.]+[a[1]-b[1] for a,b in zip(samples,samples[1:]) if b[3]<.815]),3),
                drop_cm=round(max([0.]+[a[1]-b[1] for a,b in zip(samples,samples[1:])]),3),
                phase_rewind=round(max([0.]+[a[3]-b[3] for a,b in zip(samples,samples[1:])]),6))


def get(tag):
    assert re.fullmatch('[a-z][a-z0-9_]+',tag)
    paths=sorted(DATA.glob(tag+'[0-9].log'))
    assert len(paths)>=2 and paths[0].stem==tag+'0'
    actors=[p.read_text(errors='replace') for p in paths]
    # Split on the published result for the lane. Network timestamps may
    # repeat after rematch and a new character has been assigned.
    server={}
    authority={}
    forced=0
    host_turns=re.split('Relay owner (?:PASS|FAIL)',actors[0])
    for turn,block in enumerate(host_turns):
        for what,lane,stamp,dt,x,z,mode,reach,age,total in MOVE.findall(block):
            if what not in ('server','forced','saved'):continue
            forced+=what=='forced'
            server[turn,lane,stamp]=tuple(map(float,[x,z,age,total]))
    for _,passed,lane,slide,climb,deck in END.findall(actors[0]):
        if _=='authority':authority.setdefault(lane,[]).append((float(slide),float(climb)))
    rows=[]
    missing=0
    vault=0
    corrections=0
    wrong=[]
    maxdiff=0.
    for log in actors[1:]:
        turns=re.split('Relay owner (?:PASS|FAIL)',log)
        for turn,block in enumerate(turns):
            for what,lane,stamp,dt,x,z,mode,reach,age,total in MOVE.findall(block):
                if what!='correction':continue
                corrections+=1
                if (turn,lane,stamp) not in server:
                    missing+=1
                    continue
                sx,sz,sa,st=server[turn,lane,stamp]
                if not st and not float(total):continue
                vault+=1
                error=max(abs(float(age)-sa),abs(float(total)-st))
                maxdiff=max(maxdiff,error)
                if error>.000015:
                    wrong.append(dict(turn=turn+1,lane=int(lane),stamp=stamp,
                        host_cm=[sx,sz],client_cm=[float(x),float(z)],host_age=sa,client_age=float(age)))
        for turn,(_,passed,lane,slide,climb,deck) in enumerate(END.findall(log)):
            assert _=='owner'
            block=turns[turn]
            poses=[tuple(map(float,p)) for p in POSE.findall(block)]
            assert poses and all(int(q[0])==int(lane) for q in poses)
            pull=[q for q in poses if q[-1]>0]
            assert pull
            back=max([0.]+[a[2]-b[2] for a,b in zip(pull,pull[1:])])
            drop=max([0.]+[a[3]-b[3] for a,b in zip(pull,pull[1:])])
            phase=max([0.]+[a[-2]/a[-1]-b[-2]/b[-1] for a,b in zip(pull,pull[1:])])
            jumps=[b[3]-a[3] for a,b in zip(poses,poses[1:]) if b[1]<.10 and b[-1]>0]
            remote=authority.get(lane,[])
            rows.append(dict(round=turn+1,lane=int(lane),success=passed=='PASS' and int(deck)==1,
                injected=block.count('Relay delay '),frames=len(pull),reported_seconds=float(climb),
                server_seconds=remote[turn][1] if turn<len(remote) else None,
                slide_seconds=float(slide),host_slide_seconds=remote[turn][0] if turn<len(remote) else None,
                owner_exit=runout(block,'owner',lane),host_exit=runout(host_turns[turn],'authority',lane),
                displayed=shown(block,lane),
                max_frame_ms=round(max(q[1] for q in poses)*1000,2),
                short_frame_rise_cm=round(max([0.]+jumps),2),
                back_cm=round(back,2),drop_cm=round(drop,2),phase_rewind=round(phase,4)))
    result=dict(test=tag,overrides=forced,corrections=corrections,unmatched=missing,vault_adjustments=vault,
                mismatch=len(wrong),largest_error_ms=round(maxdiff*1000,2),mismatched_moves=wrong,runs=rows)
    verdict=DATA/(tag+'run.log')
    result['passed_crew']=bool(verdict.exists() and re.search(r'^[0-9]+ checks passed\.',verdict.read_text(errors='replace'),re.M))
    override=re.search(r'MAXCLIENTUPDATEINTERVAL=([.\d]+)',actors[0])
    result['max_wait_override_ms']=float(override[1])*1000 if override else None
    print(tag,forced,'forced',corrections,'corrections',missing,'unmatched',vault,'on wall',
          len(wrong),'wrong',result['largest_error_ms'],'ms')
    for r in rows:
        print(r['round'],r['lane'],r['reported_seconds'],r['server_seconds'],r['back_cm'],r['drop_cm'],
              r['short_frame_rise_cm'],r['phase_rewind'],r['displayed'] or '')
        if r['owner_exit'] or r['host_exit']:
            print('slide',r['slide_seconds'],r['host_slide_seconds'],r['owner_exit'],r['host_exit'])
    return result


def certify(data,require_stalls):
    assert data['passed_crew'],data['test']
    assert not data['unmatched'] and not data['mismatch'],data
    assert len(data['runs'])>=4
    for r in data['runs']:
        assert r['success'] and (not require_stalls or r['injected']==4)
        for key,host in [('reported_seconds','server_seconds'),('slide_seconds','host_slide_seconds')]:
            assert abs(r[key]-r[host])<=.22
        view=r['displayed']
        assert view and view['frames']==r['frames']
        assert view['back_cm']<2 and view['lift_drop_cm']<.2 and view['phase_rewind']<=.001
        # A host may process several input moves in one frame. The last
        # displayed sliding position is not always the client's last one.
        for state in (r['owner_exit'],r['host_exit']):
            assert state['count']==1 and -970<state['last_cm']<state['first_off_cm']<-410


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('before',help='Reference trace before the correction snapshot')
    p.add_argument('after',nargs='+',help='Independent stress runs with four injected pauses per player')
    p.add_argument('--control',action='append',default=[],help='Normal play without injected pauses')
    p.add_argument('--experiment',action='append',default=[],help='Diagnostic-only runs including failed tests')
    p.add_argument('--publish',action='store_true')
    args=p.parse_args()
    before=get(args.before)
    runs=[get(name) for name in args.after]
    controls=[get(name) for name in args.control]
    experiments=[get(name) for name in args.experiment]
    if args.publish:
        assert before['mismatch']>0 and sum(q['vault_adjustments'] for q in runs)>0
        for data in runs:certify(data,True)
        for data in controls:certify(data,False)
        (ROOT/'Proof/Validation/Ledges.json').write_text(json.dumps(dict(
            method='Compare pose timers on corrections against server steps using the same player, round and network timestamp. Positions are centimetres relative to the wall. Each non-host process in the stress runs stalls four times for 170 ms before jumping. Slide and climb times are measured in the two viewports. They include waits for the next movement packet.',
            display='The raw position follows the collision capsule. Displayed values are sampled at the visible character after local smoothing. A drop during the final step down onto the deck is excluded from lift_drop_cm.',
            baseline='The reference predates the saved-state trace. A correction without a matching movement timestamp is counted separately from timing mismatches.',
            diagnostics='Only stress and control runs passed the release checks. The reference and other experiments are retained for comparison.',
            reference=before,stress=runs,controls=controls,experiments=experiments),indent=2)+'\n')
