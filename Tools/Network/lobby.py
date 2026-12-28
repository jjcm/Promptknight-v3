"""Measure the lobby from real Unreal logs for identical offline LAN rehearsals.

The cap, the link parameters and all eight files must match. No clock starts
at the beginning of a later transfer. The cold figure includes the staggered
arrival of seven clients. Every UTC time comes from the same test Mac.
"""
from argparse import ArgumentParser
from datetime import datetime
from pathlib import Path
from statistics import mean
import csv
import json
import re

ROOT=Path(__file__).resolve().parents[2]
DATA=ROOT/'Saved'
SEATS=8
TICKS=re.compile(r'^\[([0-9.:\-]+)\]\[\s*(\d+)\].*?Night exercise (?:guest|host) (\d+)s phase (\d+) dt ',re.M)
SENT=re.compile(r'Night synced (\d+) bytes in ([0-9.]+) s \((\d+) parts, (\d+) repeats\)')
LAUNCH=re.compile(r'^\[([0-9.:\-]+)\].*?Night launch 8 humans on seed (\d+)',re.M)


def timestamp(text):
    return datetime.strptime(text,'%Y.%m.%d-%H.%M.%S:%f')


def seconds(a,b):
    return round((timestamp(b)-timestamp(a)).total_seconds(),3)


def rates(samples):
    # The frame label in the Unreal log wraps at 1,000.
    result=[]
    for start,end in [(5,28),(40,70)]:
        block=[row for row in samples if start<=int(row[2])<=end and row[3]=='1']
        assert len(block)>=12
        duration=seconds(block[0][0],block[-1][0])
        frames=sum((int(b[1])-int(a[1]))%1000 for a,b in zip(block,block[1:]))
        result.append(round(frames/duration,2))
    return result


def measure(tag):
    assert re.fullmatch('[a-z][a-z0-9_]+',tag)
    logs=[(DATA/(tag+str(i)+'.log')).read_text(errors='replace') for i in range(SEATS)]
    host=logs[0]
    starts=LAUNCH.findall(host)
    assert starts
    debut=seconds(TICKS.search(host)[1],starts[0][0])
    pulse=list(csv.DictReader((DATA/(tag+'-ticks.csv')).open()))
    seats=[]
    all_sizes=[]
    sent_parts=0
    for i,log in enumerate(logs):
        actor=TICKS.findall(log)
        wire=SENT.findall(log)
        assert len(wire)==(49 if not i else 1),(i,len(wire))
        sizes=[int(row[0]) for row in wire]
        all_sizes+=sizes
        sent_parts+=sum((v+879)//880 for v in sizes)
        onset,limit=rates(actor)
        board=[q for q in pulse if int(q['seat'])==i]
        assert board
        seats.append(dict(seat=i,early_hz=onset,late_hz=limit,
                          active=log.count('Night multiplayer timers active 1'),
                          released=log.count('Night multiplayer timers released'),
                          live_mib=max(int(q['resident_MiB']) for q in board),
                          megabytes=round(sum(sizes)/1e6,2),
                          repeated=sum(int(r[-1]) for r in wire)))
    rematch=None
    if len(starts)>1:
        selection=re.search(r'^\[([0-9.:\-]+)\].*?Night encore ',host,re.M)
        rematch=seconds(selection[1],starts[1][0])
    detail=dict(source=tag,seeds=[int(s[1]) for s in starts],cold_seconds=debut,rematch_seconds=rematch,
                sizes=sorted(all_sizes),bytes=sum(all_sizes),uploads=len(all_sizes),
                excess_packets=sum(s['repeated'] for s in seats),parts=sent_parts,
                repeat_percent=round(100*sum(s['repeated'] for s in seats)/sent_parts,3),
                early_hz=round(mean(s['early_hz'] for s in seats),2),
                late_hz=round(mean(s['late_hz'] for s in seats),2),seats=seats)
    print(tag,'cold',debut,'warm',rematch,'frame rate',detail['early_hz'],detail['late_hz'],
          'activity',sum(s['active'] for s in seats),sum(s['released'] for s in seats))
    return detail


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('before')
    parser.add_argument('after',nargs='?')
    parser.add_argument('--control',help='Normal priority before the room transfer change')
    parser.add_argument('--paced',help='Normal priority after the room transfer change')
    parser.add_argument('--publish',action='store_true')
    args=parser.parse_args()
    if bool(args.control)!=bool(args.paced) or (args.control and not args.after):
        parser.error('a matched transfer test needs both --control and --paced and the scheduling pair')
    first=measure(args.before)
    if not args.after:
        assert not args.publish
        return
    second=measure(args.after)
    assert first['sizes']==second['sizes']
    assert all(row['active']==0 for row in first['seats'])
    assert all(row['active']>=1 for row in second['seats'])
    report=dict(method='Eight separate headless Unreal Development games on a single Mac. Staggered arrivals, 55 fps cap, simulated outbound lag of 55 ms with 15 ms variation and 2% loss per game. The host relays seven uploads and its own character. This measures local scheduling under load. Actual network times depend on each connection.',
                clock='Cold runs from the first host status to countdown. Rematch runs from the host choosing a second skin to the next countdown. Frame rate uses differences in the Unreal frame counter per elapsed second during seconds 5 to 28 and 40 to 70 of each lobby.',
                before=first,after=second,saved_seconds=round(first['cold_seconds']-second['cold_seconds'],3))
    trials=[first,second]
    if args.control:
        baseline=measure(args.control)
        candidate=measure(args.paced)
        assert baseline['sizes']==candidate['sizes']==first['sizes']
        assert not any(seat['active'] for run in (baseline,candidate) for seat in run['seats'])
        trials.extend([baseline,candidate])
        report['stream']=dict(control=baseline,paced=candidate,
            method='Normal priority. Compare actual elapsed time per transfer tick with a fixed 62-part cap and a larger allowance confined to the lobby. One run each, measuring transfers only. Each test uses the same files and arrival schedule. The remainder of each match has separate validation.',
            saved_seconds=round(baseline['cold_seconds']-candidate['cold_seconds'],3))
    if args.publish:
        for run in trials:
            assert run['seeds']==[1323,9231] and run['rematch_seconds'] is not None
            for i in range(SEATS):
                log=(DATA/(run['source']+str(i)+'-ue.log')).read_text(errors='replace')
                assert 'Night exercise settled' in log
                for flag in ('PktLag set to 55','PktLagVariance set to 15','PktLoss set to 2','t.MaxFPS 55'):
                    assert flag in log,flag
        dst=ROOT/'Proof/Validation/Lobby.json'
        dst.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
