"""Reproduce a scope-free edit of Spike Cap's second Solo 100 round."""
from journey import PROOF,SAVED,read,digest,put,export_short,check_media
import shutil
import argparse

REEL=[
    ('Glider and first chest',20.25,31.76),
    ('Passing the shield',52.3,58.7),
    ('Grassland approach',559.6,564.94),
    ('Orchard and pistol',705.35,725.95),
    ('Final duel',729.5,739.88),
]

def build(tag):
    folder=SAVED/'Plates'/tag
    movie=folder/'Show'/'Match.mp4'
    record=read(folder/'receipt.json')
    study=read(SAVED/'QA'/tag/'study.json')
    motion=read(PROOF/'Validation/Timing/SpikeCap/Motion.json')
    assert study['bundle']==motion['selected']['trial']['bundle']
    assert (record['rate'],record['tempo'],record['seed'],record['place'],record['score'])==(60,1,712,2,10)
    fps=record['rate']
    check_media(movie,record['frames'],fps)
    spans=[(round(a*fps),round(b*fps))for _,a,b in REEL]
    count=sum(b-a for a,b in spans)
    dest=folder/'Show'/'Roving.mp4'
    export_short(movie,dest,spans,fps)
    target=PROOF/'Play/Encore'
    target.mkdir(exist_ok=True,parents=True)
    shutil.copyfile(dest,target/dest.name)
    sha=digest(target/dest.name)
    assert sha==digest(dest)
    report=dict(round=tag,rate=fps,frames=count,originalFrames=record['frames'],sourceHash=digest(movie),
                chapters=[dict(label=label,start=a,end=b) for (label,_,_),(a,b) in zip(REEL,spans)],sha256=sha)
    put(PROOF/'Validation/Timing/SpikeCap/Roving.json',report)
    print(dest,count,round(count/fps,3),sha[:16])
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tag')
    build(parser.parse_args().tag)
