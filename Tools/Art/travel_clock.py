"""Verify the first 44-take test and its isolated reader replays."""
import argparse, hashlib, json, math, shutil
from pathlib import Path
from statistics import median

from shot_clock import details, ensure, read

ROOT=Path(__file__).resolve().parents[2]
DEST=ROOT/'Proof/Validation/Timing/Travel'
MOVES={'skid','clamber','steer'}


def digest(f):
    return hashlib.sha256(f.read_bytes()).hexdigest()


def dump(f,doc):
    f.write_text(json.dumps(doc,allow_nan=False,indent=2)+'\n')


def collect(folder,tag='HoneyHare01'):
    record=read(folder/'measured.json')
    job=record['key']
    status=read(folder/'ForgeRequests'/job/'status.json')
    manifest=read(folder/'Skins'/(job+'.json'))
    timing=read(folder/'timeline.json')
    assert status['result']==record['bundle']==digest(folder/'Skins'/(job+'.pns'))==manifest['sha256']
    assert status['stage']=='ready' and status['films']==44 and not manifest['fallback']
    assert len(manifest['tracks'])==51 and set(manifest['travel']['takes'])==MOVES
    assert len(record['shots'])==44 and not record['cuts'] and record['choice']==1
    assert timing[-1]['result']==status['result'] and timing[-1]['revision']==record['revision']
    shots=read(folder/'cameras.json')['films']
    assert len(shots)==len(record['shots'])
    for a,b in zip(shots,record['shots']):
        assert (a['id'],a['face'],a['seconds'],a['peak_gib'])==(b['take'],b['face'],b['seconds'],b['peakGiB'])
        assert a['frames']==124
        b['sha256']=a['sha256']
    films={x['id']:x['sha256']for x in shots if not x['face']}
    assert all(films[r['take']]==r['digest'] for r in manifest['tracks'].values())
    assert all(films[k]==r['film']for k,r in manifest['travel']['takes'].items())
    replays=[]
    for file in sorted(folder.glob('batch??.json')):
        r=read(file)
        assert r['key']==job and r['bundle']==status['result'] and r['rig']==record['rig']
        assert r['reader']==record['solver']['reader'] and len(r['rows'])==r['takes']==40
        assert {x['take']:x['film']for x in r['rows']}==films and not r['reused']
        tests=r['tests']
        assert all(x['exact'] for x in tests.values())
        assert tests['poses']['count']==tests['observations']['count']==40 and tests['animation']['count']==51
        assert tests['swing']['strikes']==2 and tests['travel']['performance']==manifest['travel']['sha256']
        assert tests['swing']['film']==films['swing'] and set(tests['travel']['takes'])==MOVES
        assert sorted(n for group in r['lanes']for n in group)==sorted(films)
        assert r['streams']==len(r['lanes']) and r['workers']==12 and r['steps']==470 and not r['overlay']
        assert r['elapsed']>=max(v['complete'] for v in r['rows'])-.01
        replays.append(dict(streams=r['streams'],elapsed=r['elapsed'],sha256=digest(file),
                            last_observation=max(v['observed']for v in r['rows']),tests=tests,
                            gpu=r['system']['gpu'],workers=r['workers']))
    portrait=folder/'ForgeRequests'/job/'portrait.png'
    assert digest(portrait)==status['portrait']
    clock=details(timing,record,body=40)
    doc=dict(record,clock=clock,bytes=manifest['bytes'],media='HoneyHare.mp4',portrait=status['portrait'],
             replays=replays,travel=manifest['travel']['sha256'],timeline=timing)
    check(doc)
    DEST.mkdir(parents=True,exist_ok=True)
    demo=folder.parent/(tag+'.mp4')
    doc['demo']=digest(demo)
    shutil.copyfile(portrait,DEST/'HoneyHare.png')
    shutil.copyfile(demo,DEST/'HoneyHare.mp4')
    dump(DEST/'Run.json',doc)


def check(doc):
    sample=details(doc['timeline'],doc,body=40)
    ensure(sample==doc['clock'] and abs(sample['total']-sum(sample['stages'].values()))<.01,'Wrong timings')
    shots=doc['shots']
    films={s['take']:s['sha256'] for s in shots if not s['face']}
    ensure(len(shots)==44 and len(films)==40 and MOVES<=set(films),'Missing travel or portrait')
    ensure({r['take']:r['film'] for r in doc['solver']['rows']}==films,'Foreign footage')
    ensure(sample['concurrent']==40 and sample['streamTail']==0 and sample['lead']>0,'Unexpected overlap')
    groups={n:[]for n in (1,2,4,8)}
    for r in doc['replays']:
        tests=r['tests']
        ensure(r['workers']==12 and all(v['exact']for v in tests.values()),'Invalid reader comparison')
        ensure(tests['travel']['performance']==doc['travel'],'Wrong steering fit')
        ensure(0<r['last_observation']<=r['elapsed'] and math.isfinite(r['elapsed']),'Reader time')
        groups[r['streams']].append(r['elapsed'])
    ensure(all(len(v)==3 for v in groups.values()) and len({r['sha256']for r in doc['replays']})==12,'Missing reader run')
    plates=doc['designs']
    ensure(len(plates)==3 and 0<doc['sketched']<min(plates) and max(plates)<sample['stages']['design']+.5,'Unexpected design order')
    return groups


def trial_times(doc):
    # Match each warm measurement to the actual four-step take on this
    # exact actor. Scheduling is simulated, the per-film clocks are real.
    study=read(DEST.parent/'Steps'/'Study.json')
    batch,=[s for s in study['studies'] if s['id']=='course']
    rows={r['name']:r for r in batch['rows']}
    ensure(batch['source']==doc['bundle'] and batch['role']==doc['key'] and
           len(rows)==len(batch['rows'])==len(doc['shots'])==44,'Unexpected step study')
    times=[]
    for shot in doc['shots']:
        row=rows[shot['take']]
        baseline=row['original']
        ensure(baseline['movie']==shot['sha256'] and baseline['seconds']==shot['seconds']
               and baseline['steps']==4,'Reference movie changed')
        seconds=row['trial']['seconds']
        ensure(math.isfinite(seconds) and 0<seconds<120,'Invalid trial duration')
        times.append(seconds)
    ensure(round(sum(times),2)==study['course']['candidate']['seconds'],'Invalid take total')
    return times


def eye_cost():
    # This is one measured octopus retry, used as an optional stress test
    # on the hare's clock. Keep its CPU and two camera costs separate.
    base=DEST.parent/'Steps'
    trial,=[s for s in read(base/'Study.json')['studies'] if s['id']=='coral']
    wide=trial['wide']
    film=base/wide['file']
    cpu=read(film.parent/'Retry.json')
    take=read(film.parent/'Post.json')['wide']
    ensure(cpu['actor']==trial['role'] and digest(film)==wide['sha256']==cpu['movie']
           ==take['shots']['watch']['movie'] and take['accepted'], 'Wrong portrait for retry')
    ensure(0<wide['render']==take['shots']['watch']['seconds']<wide['elapsed']==take['elapsed'],
           'Wrong retry camera cost')
    ensure(len(cpu['samples'])==3 and median(r['total'] for r in cpu['samples'])==wide['cpu']>0,
           'Wrong retry processing cost')
    kept=read(film.parent/'Warm.json')
    ensure(kept['sameCurves'] and kept['records']['watch']['sha256']==wide['sha256'] and
           0<kept['times']['camera']<kept['times']['retry']==wide['retained'],'Wrong retained camera measurement')
    return dict(warm=wide['retained'],cold=wide['elapsed'],cpu=wide['cpu'])


def retry_schedule(trial, post, waves):
    """Replay a measured single-station correction pass with independent cameras.

    Charge every non-camera second once. Keep review, fitting, file checks,
    publication and shutdown on the critical path. Only simultaneous exposures
    in a known wave can overlap. There is no assumption of free retry tracking.
    """
    ensure(post['role']==trial['role'] and post['base']==trial['source']
           and post['steps']==2,'Incorrect correction study')
    old={x['name']:x for row in trial['retakes']['clips'].values() for x in row['attempts']}
    session,=post['passes']
    launch,=session['startup']
    ensure(session['stations']==1 and not session['errors'] and not session['reused']
           and 0<launch['ready_s']<=launch['at']<session['elapsed_s'],'Invalid startup')
    shots=session['shots']
    order=[take for wave in waves for take in wave]
    ensure(sorted(order)==sorted(old) and [Path(s['path']).stem for s in shots]==order,
           'Wrong exposure order')
    service={}
    times=launch['at']
    for s,take in zip(shots,order):
        span=s['return_s']+s['publish_s']
        ensure(s['sha256']==old[take]['movie']==post['films'][take]
               and s['pid']==launch['pid'] and s['worker']==launch['worker']
               and s['seconds']>0 and 0<span and s['at']>=times+span-.02,
               'Unverified retake or overlapping cameras')
        times=s['at']
        service[take]=round(span,4)
    total=post['stages']['review']
    fixed=total-launch['at']-sum(service.values())
    ensure(times<=session['elapsed_s']<=total and fixed>0,'Invalid clock')
    return dict(total=total,start=launch['at'],other=round(fixed,4),waves=waves,service=service)


def body_cost():
    folder=DEST.parent/'Steps'
    trial,=[a for a in read(folder/'Study.json')['studies'] if a['id']=='shell']
    direct=read(folder/trial['role']/'Post.json')
    combined=read(folder/trial['role']/'Paired.json')
    for item in ('role','base','steps','coverage','hammer','films','bundle','bytes'):
        ensure(direct[item]==combined[item],'Paired review differed in '+item)
    ensure(direct['hammer']['count']==1 and all(not m['suspect'] for m in direct['coverage'].values()),
           'Review missed a take')
    original=[['walk_v21','run_v21','left_v21','right_v21'],['right_v22'],['swing_v1']]
    paired=[original[0]+original[2],original[1]]
    ensure(combined['waves']==paired,'Incorrect dependencies')
    return dict(split=retry_schedule(trial,direct,original),
                paired=retry_schedule(trial,combined,paired))


def payload():
    doc=read(DEST/'Run.json')
    ensure(digest(DEST/'HoneyHare.png')==doc['portrait']and digest(DEST/doc['media'])==doc['demo'],'Media mismatch')
    elapsed=check(doc)
    scores=[dict(readers=n,mean=round(sum(t)/len(t),3),median=median(t),low=min(t),high=max(t))for n,t in elapsed.items()]
    delivery=read(DEST/'Delivery.json')
    ensure(delivery['bundle']==doc['bundle'] and delivery['bytes']==doc['bytes'],'Different skin in pickup test')
    for version in ('old','new'):
        series=delivery[version]
        samples=[trial['dressed_s'] for trial in series['runs']]
        ensure(len(samples)>=5 and round(median(samples),4)==series['median_s'] and
               max(samples)==series['slowest_s'],'Invalid delivery report')
        ensure(all(.01<r['receipt_s']<r['dressed_s'] for r in series['runs']),'Invalid pickup timing')
    points=[doc['sketched']]+doc['designs']
    return dict(title=doc['title'],delivery=delivery,actors=1,shotCount=len(doc['shots']),
                bodyCost=body_cost(),eyeCost=eye_cost(),trialTimes=trial_times(doc),clipTimes=[s['seconds']for s in doc['shots']],total=doc['clock']['total'],
                timing=doc['clock']['stages'],mesh=doc['clock']['models'][0],
                sketch=max(b-a for a,b in zip(points,points[1:])),
                rank=doc['clock']['stages']['design']-points[-1],teach=doc['lessons'][0]['sec'],
                original=doc['clock']['firstRender'],bursts=scores,lead=doc['clock']['lead'])


if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('--from-test',type=Path)
    args=cli.parse_args()
    if args.from_test:collect(args.from_test)
    print(payload()['bursts'])
