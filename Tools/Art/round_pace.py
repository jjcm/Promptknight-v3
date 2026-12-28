"""Time population changes over a round from the server's one-second log.
Use comparisons to diagnose periods without eliminations. Movement and fights
that do not end in a knockout can occur during any of these intervals.
"""
from pathlib import Path
from itertools import pairwise
import argparse,json,math,re,statistics
BASE=Path(__file__).resolve().parents[2]
def row(tag):
    path=BASE/'Saved/Plates'/tag/'take.log'
    if not path.exists():path=BASE/'Saved'/(tag+'.log')
    s=path.read_text(errors='replace')
    if s.count('Night champion ')!=1 or s.count('Night drop.')!=1:
        raise ValueError(f'{tag} needs exactly one complete round')
    setup=next(line for line in s.splitlines() if '-NightSeed=' in line and '-NightHz=' in line)
    hz=int(re.search(r'-NightHz=(\d+)',setup)[1])
    seed=int(re.search(r'-NightSeed=(\d+)',setup)[1])
    samples=[tuple(map(int,q)) for q in re.findall(r'Night exercise skipper (\d+)s phase 4 .*? alive (\d+) ',s)]
    travel=[tuple(map(float,line.split())) for line in re.findall(r'Night journey (.+)',s)]
    if not travel or not samples:raise ValueError(f'{tag} needs a single skipper exercise with -NightJourney')
    begin=travel[0][0]
    alive=[(0,round(travel[0][6]))]
    for t,n in samples:
        if n>alive[-1][1]:raise ValueError(f'{tag} has multiple rounds')
        if n!=alive[-1][1] and t>=begin:alive.append((round(t-begin),n))
    end=round(samples[-1][0]-begin)+1
    if alive[-1][1]>1:alive.append((end,1))
    def population(at):
        return next(n for t,n in reversed(alive) if t<=at)
    breaks=[(b-a,a,n) for (a,n),(b,_) in pairwise(alive) if a>15]
    gap,at,players=max(breaks)
    stand=sum(b[0]-a[0] for a,b in pairwise(travel) if math.hypot(b[1]-a[1],b[2]-a[2])<7)
    return dict(run=tag,hz=hz,seed=seed,roam='-NightExplore' in setup,duration=end,field=alive[0][1],peakQuiet=gap,quietStart=at,quietField=players,
                after60=population(60),after120=population(120),after240=population(240),after360=population(360),after540=population(540),
                sampledPilot=round(travel[-1][0]-begin),still=round(stand),knockouts=alive)
def report(tags):
    data=[row(tag) for tag in tags]
    fields=['duration','after60','after120','after240','after360','after540','peakQuiet','quietField','sampledPilot','still']
    median={k:round(statistics.median(r[k] for r in data),1) for k in fields}
    print('run',*fields)
    for r in data:print(r['run'],*[r[k] for k in fields])
    print('median',*median.values())
    return dict(coverage='Times in seconds since first recorded deployment. Population from one-second samples, assuming the final elimination at the end of battle. Quiet means no elimination recorded after the opening 15 seconds. It does not measure shots or contacts. Still is the automated pilot moving less than 7 cm between quarter-second samples while alive.',median=median,runs=data)
if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tags',nargs='+')
    cli.add_argument('--write',type=Path)
    args=cli.parse_args()
    result=report(args.tags)
    if args.write:args.write.write_text(json.dumps(result,indent=1)+'\n')
