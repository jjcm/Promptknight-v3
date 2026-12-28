"""Publish a local, synchronized map of real UE playtests from -NightFieldTrace."""
import argparse
import json
from pathlib import Path
import re
import statistics
from flight_checks import study, compare, METRICS, CONTACTS, ROOT
from shoreline import HALF

PROOF=ROOT/'Proof'
OUTPUT=PROOF/'Flights'
WIDTH=round(HALF*200)
VALIDATION=PROOF/'Validation'/'Island'
DIR=Path(__file__).parent


def pack(trace):
    # Quantize to 0.1 m with Y to the right and X pointing north.
    def axis(value):return round((WIDTH/2+value)/10)
    def frame(item):
        t,stage,x,y,r,nx,ny,nr,roster=item
        return [round(t,2),stage,axis(y),axis(-x),round(r/10),axis(ny),axis(-nx),round(nr/10),
                [[p[0],axis(p[2]),axis(-p[1]),p[6],p[7],p[8]] for p in roster]]
    return [frame(a) for a in trace]


def compact(obj):
    return json.dumps(obj,ensure_ascii=False,separators=(',',':'))


def write(prefix,counts,letters,primary,report):
    assert primary in counts and counts[0]==5 and len(set(counts))==len(counts)
    assert letters and len(set(letters))==len(letters)
    assert re.fullmatch('[a-z0-9_]+',prefix) and re.fullmatch('[a-z]+',letters)
    OUTPUT.mkdir(exist_ok=True)
    VALIDATION.mkdir(parents=True,exist_ok=True)
    series={}
    groups={}
    for count in counts:
        samples=[]
        for letter in letters:
            name=f'{prefix}{count}{letter}'
            run,trace=study(name)
            assert run['route']==count and trace and trace[0][0]<1.2 and len(trace[0][-1])==32
            assert trace[-1][0]<run['duration']+1
            seed=run['seed']
            assert count not in series.setdefault(seed,{})
            series[seed][count]=dict(end=run['duration'],frames=pack(trace))
            samples.append(run)
        stats=METRICS+CONTACTS
        groups[str(count)]=dict(
            median={k:round(statistics.median(r[k] for r in samples),3) for k in stats},
            mean={k:round(statistics.mean(r[k] for r in samples),3) for k in stats},
            runs=samples)
    data=compare(groups)
    data['terms']['trace']='Local server observations at 1 Hz in otherwise unscripted Unreal rounds. The bright yellow player is the test pilot. Lines connect measured positions. Time and distance on the maps are approximate.'
    data['sampleCount']=len(letters)
    data['primary']=primary
    details=VALIDATION/(report+'.json')
    details.write_text(json.dumps(data,indent=1)+'\n')
    for seed,runs in series.items():
        assert sorted(runs)==sorted(counts)
        a=runs[counts[0]]['frames'][0]
        # The same test pilot should start in the same district in each round.
        assert all(abs(v['frames'][0][-1][0][1]-a[-1][0][1])<300 and
                   abs(v['frames'][0][-1][0][2]-a[-1][0][2])<300 for v in runs.values()),seed
        path=OUTPUT/f'{seed}.js'
        path.write_text(f"window.loadFlights({seed},{compact(runs)})\n")
    meta=dict(seeds=list(series),routes=counts,selected=primary,size=round(WIDTH/10),
              metrics={n:g['median'] for n,g in groups.items()})
    page=(DIR/'flights.html').read_text().replace('__META__',compact(meta)).replace('__REPORT__',report)
    (OUTPUT/'viewer.js').write_text((DIR/'flights.js').read_text())
    (PROOF/'Flights.html').write_text(page)
    print(len(series),'pairs on',counts,'districts')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prefix',default='breeze')
    parser.add_argument('--counts',nargs='+',type=int,default=[5,12,16])
    parser.add_argument('--letters',default='abcdefgh')
    parser.add_argument('--primary',type=int,default=12)
    parser.add_argument('--report',default='LandingPace')
    args=parser.parse_args()
    write(args.prefix,args.counts,args.letters,args.primary,args.report)
