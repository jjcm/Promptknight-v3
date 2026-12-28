"""Time collection of an already completed Sabin job in a warm Unreal lobby.

No new request, prompt, training or render is sent. Work only with a completed
local receipt from the same installation. Never touch the player's locker.
"""
import argparse
from datetime import datetime,timezone
import fcntl
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import statistics
import subprocess
import time
from check_delivery import ROOT,exercise


def elapsed(t0):
    return round(time.perf_counter()-t0,4)


def measure(client,receipt,run,lag):
    def play(box,log,args):
        assert box.name==receipt['id']
        job={'id':box.name}
        # Hold the production client's lock exactly as if it had survived
        # closing the game. A reconnect attempt sees the existing client.
        # There is intentionally no request.json in the scratch folder.
        with (box/'client.lock').open('a') as lock,log.open('w') as output:
            fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            client.put(box,'export','Packing the character',fraction=.985)
            proc=subprocess.Popen(args,stdout=output,stderr=subprocess.STDOUT)
            try:
                timeout=time.monotonic()+76
                while 'Night exercise forge 3s' not in log.read_text(errors='replace'):
                    if time.monotonic()>timeout or proc.poll() is not None:
                        raise RuntimeError(f'{log} did not reach the live lobby')
                    time.sleep(.015)
                time.sleep(lag)
                # Compare the external wall clock with actual UE log stamps
                # on this same Mac. Use monotonic time for the file stages.
                wall=time.time()
                start=time.perf_counter()
                def transfer(query,op):
                    assert op in ('status','portrait','preview','result') and query==job
                    t=time.perf_counter()
                    result=client.rpc(query,op)
                    run['ops'].append(dict(op=op,seconds=elapsed(t),bytes=len(result) if op!='status' else None))
                    return result
                info=transfer(job,'status')
                assert info['stage']=='ready' and info['result']==receipt['result']
                assert info['portrait']==receipt['portrait']
                assert client.collect(box,job,info,transfer)
                run['receipt_s']=elapsed(start)
                assert proc.wait(timeout=60)==0
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:proc.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()
        text=log.read_text(errors='replace')
        def at(pattern):
            event=re.search(r'^\[([0-9.:\-]+)\].*?'+pattern,text,re.M)
            assert event,(log,pattern)
            return round(datetime.strptime(event[1],'%Y.%m.%d-%H.%M.%S:%f').replace(tzinfo=timezone.utc).timestamp()-wall,4)
        run['profile_s']=at('Shot profile '+box.name+' ')
        run['dressed_s']=at('Dressed '+box.name+' with ')
        run['post_download_s']=round(run['dressed_s']-run['receipt_s'],4)
        assert run['dressed_s']>=run['profile_s']>=run['receipt_s']-.004
        assert 'Night submitted ' not in text
    return play


def load_client(path):
    spec=importlib.util.spec_from_file_location('night_client',path.resolve())
    client=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(client)
    return client


def packaged(app):
    return app/'Contents/UE/PromptsNight/Content/Forge/client.py'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def trial(args):
    data=json.loads((args.request/'status.json').read_text())
    assert data['stage']=='ready' and re.fullmatch('p[0-9a-f]{32}',data['id'])
    bundle=args.request/'result.pns'
    assert digest(bundle)==data['result']
    paired=args.paired_app is not None
    if paired and args.client:raise ValueError('Compare the exact clients in each archive')
    if args.publish:
        assert paired and args.count>=5
        expected=json.loads((ROOT/'Proof/Validation/Timing/Travel/Run.json').read_text())
        assert expected['bundle']==data['result'] and expected['title']==data['title']
        assert digest(packaged(args.app))==digest(ROOT/'Content/Forge/client.py')
    candidates={'new':(args.app,args.client or packaged(args.app))}
    if paired:candidates['old']=(args.paired_app,packaged(args.paired_app))
    kinds=list(reversed(candidates))
    clients={k:load_client(path) for k,(_,path) in candidates.items()}
    trials={k:[] for k in kinds}
    for n in range(args.count):
        for key in kinds if n%2==0 else reversed(kinds):
            tag=args.tag+(key[0] if paired else '')+str(n)
            entry=dict(test=tag,ops=[])
            exercise(tag,args.request,candidates[key][0],False,measure(clients[key],data,entry,(.383*n)%1.))
            trials[key].append(entry)
            print(tag,entry['receipt_s'],'ready,',entry['dressed_s'],'equipped',flush=True)
    report=dict(method='Measured from the first status call for a finished job to the dressed model in a running Unreal Development client on the same Mac. Includes real Sabin transfers, file and profile checks and lobby polling. Each test has an empty locker, no staged portrait or package. Excludes render, discovery of job completion, distribution to match peers and game launch.',
        order='Alternating client order at matched offsets from the third second in the lobby.' if paired else 'One version.',
        title=data['title'],bundle=data['result'],bytes=bundle.stat().st_size)
    for key in kinds:
        runs=trials[key]
        report[key]=dict(runs=runs,client=digest(candidates[key][1]),
            receipt_median_s=round(statistics.median(r['receipt_s'] for r in runs),4),
            median_s=round(statistics.median(r['dressed_s'] for r in runs),4),
            slowest_s=max(r['dressed_s'] for r in runs))
    output=ROOT/'Saved/Tests/Delivery'/(args.tag+'.json')
    output.write_text(json.dumps(report,indent=2)+'\n')
    print(output,[(k,report[k]['median_s'],report[k]['slowest_s']) for k in kinds])
    if args.publish:
        for version in kinds:
            expected=['status','portrait','result']
            if version=='old':expected.append('preview')
            for run in report[version]['runs']:
                assert sorted(q['op'] for q in run['ops'])==sorted(expected)
        dest=ROOT/'Proof/Validation/Timing/Travel/Delivery.json'
        dest.write_text(output.read_text())


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag')
    p.add_argument('request',type=Path)
    p.add_argument('--client',type=Path)
    p.add_argument('--paired-app',type=Path)
    p.add_argument('--publish',action='store_true')
    p.add_argument('--app',type=Path,default=ROOT/'Builds/Development/PromptKnight.app')
    p.add_argument('--count',type=int,choices=range(1,21),default=3)
    args=p.parse_args()
    assert re.fullmatch('[a-z][a-z0-9_]{0,18}',args.tag)
    trial(args)
