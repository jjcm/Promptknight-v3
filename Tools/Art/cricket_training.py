"""Audit the completed local training replays without touching a worker.

Use the saved training, selection, contact, film and final gameplay receipts.
Never count an interrupted run towards the cold replay timing.
"""
import argparse,hashlib,json
from cricket_sprint import compare,timing_for
from cricket_repeat import QA,DEST,assess,read,times

def entry(name):
    folder=QA/name
    _,_,data=assess(folder)
    receipt=read(folder/'tracking.json')
    training=read(folder/'Readers/legs6.json')
    path,=(folder/'Export').glob('*.sources.json')
    sources=read(path)
    body=[*sources['films'].values(),*sources['travel']['takes'].values(),sources['mallet']]
    portraits=list(sources['face']['cameras'].values())
    assert len(body)==40 and len(portraits)==2
    for clip in body:assert clip['reader']==receipt['model']
    films=sorted(c['film'] for c in body+portraits)
    assert len(films)==len(set(films))==42
    assert training['family']==receipt['family']=='legs6' and training['goal_met']
    after=training['after']
    cut=timing_for(name)
    clock=times(folder)
    result=dict(
        schedule=training['schedule']['name'],strict=bool(training.get('strict')),
        seed=training['seed'],familyWeights=receipt['initial'],reader=receipt['model'],
        passes=training['passes'],trainSeconds=after[-1]['elapsed'],
        heldOutFrames=training['validation'],
        heldOutP95px=round(after[training['selected']]['p95'],6),
        sprintCenter=round(float(cut['center']),5),**data)
    if name=='Cricket40':
        result['manualSeconds']=clock['ready']
        result['note']='Original full run with human inspection, one unused camera retake and re-solving.'
    elif name not in ('rehearsal50','rehearsal49'):
        result.update(replaySeconds=clock['ready'],
                combinedEstimateSeconds=round(times(QA/'Cricket40')['rig']+clock['ready'],3))
    else:
        result['restart']='Restarted from a partially completed job. Omitted from elapsed time estimates.'
    return films,result

def study(pairs):
    trials={}
    comparisons={}
    common=None
    for label,left,right in pairs:
        assert label not in comparisons
        for name in (left,right):
            if name in trials:continue
            filmset,record=entry(name)
            if common is None:common=filmset
            assert common==filmset
            trials[name]=record
        a,b=trials[left],trials[right]
        assert a['familyWeights']==b['familyWeights']
        c=compare(left,right)
        c.update(left=left,right=right,readerBytesEqual=a['reader']==b['reader'],
                 bundleBytesEqual=a['sha256']==b['sha256'])
        comparisons[label]=c
        print(label,left,right,'all',c['allCm'],'sprint',c['sprint']['cm'],
              'largest',c['peak']['clip'],c['peak']['joint'],'same model',c['readerBytesEqual'],
              'same skin',c['bundleBytesEqual'])
    return dict(subject='Flicker Fiddle',inputTakes=len(common),
        filmSetSHA256=hashlib.sha256('\n'.join(common).encode()).hexdigest(),
        method='One TRELLIS.2 sculpt, matching family weights, and 42 matching recorded camera inputs. No new paid footage. All solves and exports ran on Sabin. Strict trials keep the positional embeddings fixed and request deterministic CUDA operations. Distances compare corresponding joint centers at the same frame of the cooked animations. These are repeatability metrics. The true joint locations are unknown.',
        timing='Training time covers the reader fitting loop. Replay starts with an archived sculpt and includes a new character fit, ingest overlapped with training, the pose solve and export. Combined estimate adds the original sketch and sculpt to that replay. Excludes queue, file delivery and game loading.',
        trials=trials,comparisons=comparisons)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pair',nargs=3,action='append',required=True,metavar=('label','first','second'))
    parser.add_argument('--write',action='store_true')
    args=parser.parse_args()
    report=study(args.pair)
    if args.write:
        (DEST/'Training.json').write_text(json.dumps(report,indent=2,allow_nan=False)+'\n')
