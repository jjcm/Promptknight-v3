"""Collect original take delivery times while testing the concurrent reader."""
import json,hashlib,statistics,sys,math
from pathlib import Path


def read(path):return json.loads(path.read_bytes())


def collect(job):
    path=job/'solve.json'
    report=read(path)
    assert not report['recut'] and not report['reused'] and report['overlay']
    assert report['takes']==len(report['rows'])==36
    # The reader saves its summary atomically immediately after recording
    # elapsed time. Subtract elapsed from the mtime of that file. All events
    # are measured on the same filesystem and workstation.
    base=path.stat().st_mtime-report['elapsed']
    events=read(job/'timeline.json')
    start=events[0]['at']
    folder=job/'runs'/job.name/'films'
    takes=[]
    for row in report['rows']:
        name=row['take']
        if not name.replace('_','').isalnum():raise ValueError('Unexpected name')
        video=folder/(name+'.mp4')
        logged=video.with_suffix('.json')
        with video.open('rb') as stream:
            if hashlib.file_digest(stream,'sha256').hexdigest()!=row['film']:
                raise ValueError('Take already replaced. Use original delivery report.')
        arrival=round(logged.stat().st_mtime-base,3)
        observed=row['observed']
        done=row['complete']
        if not 0.<arrival<observed<done<=report['elapsed']:raise ValueError('Clock or file changed')
        takes.append(dict(row,delivery=arrival,read=round(observed-arrival,3),latency=round(done-arrival,3)))
    takes.sort(key=lambda r:r['delivery'])
    assert len({v['film'] for v in takes})==36
    assert sum(r['tracks'] for r in takes)==51
    next_take=sum(a['complete']<b['delivery'] for a,b in zip(takes,takes[1:]))
    return dict(skin=events[-1]['title'],rig=events[-1]['rig'],revision=events[-1]['revision'],
                start=round(base-start,3),reader=report['reader'],workers=report['workers'],
                elapsed=report['elapsed'],beforeNext=next_take,
                median=round(statistics.median(v['latency'] for v in takes),3),
                maximum=max(v['latency'] for v in takes),
                sumRead=round(sum(v['read'] for v in takes),3),
                sumFit=round(sum(v['fit'] for v in takes),3),
                sumCut=round(sum(v['cut'] for v in takes),3),rows=takes)


if __name__=='__main__':print(json.dumps(collect(Path.cwd()),indent=2))
