"""Compare the same two rounds in the rendered Mac host and seven clients."""
from argparse import ArgumentParser
from pathlib import Path
import json
import re

from lobby import DATA, ROOT, SEATS, measure, seconds

EVENTS=re.compile(r'^\[([0-9.:\-]+)\].*?Night (multiplayer timers (?:active \d|released)|'
                  r'launch \d+ humans|drop\.|champion .*|exercise settled .*|'
                  r'crew size \d+ to \d+\. \d+ bots expected\.|field has \d+ players and \d+ bots)',re.M)


def observe(tag,scoped=False):
    assert re.fullmatch('[a-z][a-z0-9_]+',tag)
    host=None
    windows=[]
    seats=sorted(DATA.glob(tag+'[0-9].log'))
    status=(DATA/(tag+'run.log')).read_text()
    assert len(seats)>1 and 'checks passed.' in status,tag
    for i,path in enumerate(seats):
        s=path.read_text(errors='replace')
        log=(DATA/(path.stem+'-ue.log')).read_text(errors='replace')
        assert 'NightTimerProbe' not in log or not scoped
        assert '-RenderOffscreen' in log and (('-nullrhi' in log)==bool(i))
        start=None
        intervals=[]
        if i==0:host=s
        count=0
        for t,kind in EVENTS.findall(s):
            if kind.startswith('multiplayer timers active'):
                assert kind.endswith(' 1') and start is None,(i,t,kind)
                start=t
            elif kind=='multiplayer timers released':
                assert start is not None,(i,t)
                intervals.append((start,t))
                start=None
            elif kind=='drop.':
                assert start or not scoped,(tag,i,t,'idle during drop')
                count+=1
            elif kind.startswith('champion '):
                assert start or not scoped,(tag,i,t,'idle during match')
        assert start is None,(tag,i,'unreleased')
        if scoped:
            assert len(intervals)>=1,(i,intervals)
            if i==0:assert len(intervals)>=count,(i,intervals,count)
        windows.append(dict(index=i,seconds=[seconds(begin,end) for begin,end in intervals]))
    changes=[tuple(map(int,p)) for p in re.findall(r'Night crew size (\d+) to (\d+)\. (\d+) bots expected\.',host)]
    fields=[tuple(map(int,p)) for p in re.findall(r'Night field has (\d+) players and (\d+) bots',host)]
    drops=[tuple(map(int,p)) for p in re.findall(
        r'Night drop\. (\d+) contestants, (\d+) sealed chests, (\d+) loose pickups\.',host)]
    announced=[int(n) for n in re.findall(r'Night launch (\d+) humans',host)]
    if scoped:
        assert changes and changes[0][0]==0 and all(a[1]==b[0] for a,b in zip(changes,changes[1:]))
        assert all(n+b==32 for _,n,b in changes)
        assert len(fields)==len(drops)>0 and all(field==changes[-1][1:] for field in fields)
        assert all(n+b==total and chests>=259 and loose==0
                   for (n,b),(total,chests,loose) in zip(fields,drops))
        assert announced[-1]==changes[-1][1]
    return dict(source=tag,checks=int(re.search(r'(\d+) checks passed\.',status)[1]),
                timers=windows,launches=announced,
                joins=[dict(prior=prior,humans=n,bots=b) for prior,n,b in changes],
                spawns=[dict(humans=n,bots=b) for n,b in fields],
                drops=[dict(total=n,chests=k,loose=loose) for n,k,loose in drops])


def compare(control,experiment,application):
    data={}
    for key,tag in [('control',control),('experiment',experiment),('scoped',application)]:
        value=measure(tag)
        assert value['seeds']==[1323,9231] and value['rematch_seconds']
        check=observe(tag,key=='scoped')
        for i in range(SEATS):
            log=(DATA/(tag+str(i)+'-ue.log')).read_text(errors='replace')
            for flag in ('PktLag set to 55','PktLagVariance set to 15','PktLoss set to 2','t.MaxFPS 55'):
                assert flag in log,(i,flag)
        if key!='control':
            assert value['sizes']==data['control']['sizes']
            assert check['drops']==data['control']['run']['drops']
            assert all(seat['active']==seat['released']>0 for seat in value['seats'])
        else:assert all(seat['active']==0 for seat in value['seats'])
        data[key]=dict(**value,run=check)
    start=data['control']['cold_seconds']
    finish=data['scoped']['cold_seconds']
    data.update(saved_seconds=round(start-finish,3),saved_percent=round((start-finish)*100/start,1))
    return data


def main():
    p=ArgumentParser(description=__doc__)
    p.add_argument('baseline')
    p.add_argument('probe')
    p.add_argument('game')
    p.add_argument('--departure',help='A player leaves during boarding and their seat becomes a bot')
    p.add_argument('--publish',action='store_true')
    a=p.parse_args()
    report=dict(method='One Mac runs a rendered Unreal listen server and seven independent clients with separate profiles. Each brings a different custom skin. A 55 Hz cap, 55 ms of lag with 15 ms variation per direction and 2 percent packet loss apply to every seat in all three tests. No public server is involved.',
                timing='Cold timing begins at the first host status line and includes the staggered arrival of all guests. Rematch timing begins at the new skin choice. Both end when the countdown begins. The earlier and later update rates cover seconds 5 through 28 and 40 through 70 of the lobby.',
                limits='One pair of rounds per setting. Running eight games on one computer can slow the background instances. Results on separate machines can differ. The experiment holds the timing request for the entire test. The game requests precise timing only during multiplayer loading and play.',
                **compare(a.baseline,a.probe,a.game))
    if a.departure:
        other=observe(a.departure,True)
        assert other['launches']==[3,2] and other['spawns']==[dict(humans=2,bots=30)]
        report['departure']=other
    print('Difference in seconds',report['saved_seconds'],'percent',report['saved_percent'])
    if a.publish:
        assert a.departure
        (ROOT/'Proof/Validation/Island/Crew.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
