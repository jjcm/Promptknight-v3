"""Replay local binding failures on disposable copies of fitted bipeds.

Each trial starts from the same rig. No model runs, player details or retained
fixtures. A control and an anatomically unsupported failure accompany each set.
"""
from contextlib import redirect_stdout
from pathlib import Path
import argparse,hashlib,io,json,os,shutil,sys,tempfile,time
import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'Forge'))
import fitcheck,fit_receipt
from pose import Actor


def corrupt(a,m,case):
    j,w,v=m['joints'],m['weights'],m['v']
    def collapse(child,to):
        j[j==a.index[child]]=a.index[to]
    if case=='control':return
    if case=='tip_pair':
        collapse('palmL','wristL')
        collapse('toeR','ankleR')
    elif case=='all_tips':
        for side in 'LR':
            collapse('palm'+side,'wrist'+side)
            collapse('toe'+side,'ankle'+side)
    elif case=='split':
        # A coherent UV copy of one leg has lost its assignment.
        _,anchor,inv=np.unique(np.round(v*500.),axis=0,return_index=True,return_inverse=True)
        copies=np.flatnonzero((anchor[inv.ravel()]!=np.arange(len(v)))&
                             ((w*(j==a.index['kneeR'])).sum(axis=1)>.65))
        if not len(copies):raise ValueError('No suitable split')
        j[copies[:8]]=a.index['hipR']
    elif case=='stretch':
        # Local spill from the upper arm onto the forearm. Scatter whole
        # groups to avoid introducing seam gaps in the same experiment.
        _,first,inv=np.unique(np.round(v*500.),axis=0,return_index=True,return_inverse=True)
        forearm=((j==a.index['elbowL'])*w).sum(axis=1)>.80
        eligible=np.flatnonzero(forearm[first])
        if len(eligible)<60:raise ValueError('No suitable forearm')
        idx=np.isin(inv.ravel(),eligible[::3])
        w[idx]=[.60,.40,0,0]
        j[idx]=[a.index['elbowL'],a.index['shoulderL'],0,0]
    elif case=='no_support':
        collapse('palmR','elbowR')
        collapse('wristR','elbowR')
    elif case=='missing_head':
        collapse('head','neck')
    else:raise ValueError('Unknown trial')


def trial(a,folder,case):
    filename=folder/'surface.npz'
    with np.load(a.folder/'surface.npz',allow_pickle=False) as original:
        asset=dict(original)
    corrupt(a,asset,case)
    np.savez(filename,**asset)
    digest=lambda:hashlib.sha256(filename.read_bytes()).digest()
    before=digest()
    t=time.monotonic()
    with redirect_stdout(io.StringIO()):
        ok=fitcheck.initial('fixture',folder)
    duration=time.monotonic()-t
    report=json.loads((folder/'fitcheck.json').read_bytes())
    receipt=fit_receipt.entry(folder/'fitcheck.json') or {}
    original=before==digest()
    if (not ok or case=='control') and not original:
        raise ValueError('Unexpected surface change')
    if case=='control' and (not ok or receipt):raise ValueError('Baseline failed')
    if case in ('missing_head','no_support') and ok:raise ValueError('Unsupported repair accepted')
    with np.load(filename,allow_pickle=False) as result:
        if set(result)!=set(asset):raise ValueError('Missing channel')
        for k in result:
            if k in ('weights','joints'):continue
            if not np.array_equal(asset[k],result[k]):raise ValueError('Non-rig channel changed')
    out=dict(case=case,accepted=ok,unchanged=original,**receipt,seconds=round(duration,3))
    if ok:
        rows=report['tests']+report.get('recovery',{}).get('holdout',[])
        if case=='stretch' and not receipt and original:
            out['result']='inside_envelope'
        elif case!='control' and (len(rows)!=16 or receipt.get('result')!='accepted'):
            raise ValueError('Expected an initial failure followed by a verified repair')
        out.update(poses=len(rows),maxP99=round(max(r['p99'] for r in rows),4),
                   maxP999=round(max(r['p999'] for r in rows),4),
                   maxSeamCm=round(max(r['crack_cm'] for r in rows),6))
    return out


def challenge(bind):
    a=Actor(bind)
    if a.kind!='biped':raise ValueError('Expected a biped')
    with tempfile.TemporaryDirectory() as tmp:
        folder=Path(tmp)
        shutil.copyfile(bind/'rig.json',folder/'rig.json')
        return [trial(a,folder,c) for c in
                ('control','tip_pair','all_tips','split','stretch','no_support','missing_head')]


if __name__=='__main__':
    os.umask(0o077)
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('bind',nargs='+',type=Path)
    print(json.dumps([challenge(p) for p in cli.parse_args().bind],indent=2))
