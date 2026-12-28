"""Reproduce Flicker Fiddle's film, tracking, contact and runtime checks offline."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT/'Proof/Validation/Timing/Cricket'
STUDY = ROOT/'Saved/QA/Cricket40'
LIVE = ROOT/'Proof/Validation/Live/fiddle'


def read(p):
    return json.loads(p.read_bytes())


def probe(p):
    return json.loads(subprocess.check_output([
        'ffprobe','-v','error','-select_streams','v:0','-of','json',
        '-show_entries','stream=width,height,avg_frame_rate,nb_frames',p]))['streams'][0]


def main():
    job = read(STUDY/'submission.json')
    assert job['count']==42 and job['resolution']=='480P'
    finished = []
    for take in (STUDY/'raw').glob('*.mp4'):
        status = read(STUDY/'queue'/take.with_suffix('.json').name)
        assert hashlib.sha256(take.read_bytes()).hexdigest()==status['digest']
        clip = probe(take)
        assert (clip['width'],clip['height'],clip['avg_frame_rate'],clip['nb_frames'])==(832,480,'24/1','124')
        finished.append(status['downloaded'])
    assert len(finished)==job['count']
    retry = read(STUDY.parent/'CricketRetake1/submission.json')
    assert retry['count']==1
    rig = read(LIVE/'bundle.json')
    motion = read(LIVE/'motion.json')
    coverage = read(LIVE/'selected.json')
    mallet = read(LIVE/'mallet.json')
    timeline = read(LIVE/'timeline.json')
    assert len(coverage)==36 and all(not x['suspect'] for x in coverage)
    assert len(rig['tracks'])==51 and not rig['fallback']
    assert mallet['final'] and mallet['selected']['take']=='swing'
    strikes = mallet['selected']['strikes']
    minimum = min(min(x['bell'][0],x['handle'][0]) for x in strikes)
    assert minimum>0
    feet = {}
    for gait in ['walk','run','sprint']:
        pads = motion[gait]['footing']
        assert len(pads)==6
        feet[gait] = dict(contactFrames={k:v['frames'] for k,v in pads.items()},
                          maximumSlideCm=max(v['integrated_slide_cm'] for v in pads.values()))
        assert min(feet[gait]['contactFrames'].values())>0
    residual = np.quantile([x['weighted'] for x in coverage],[.5,.95])
    log = (ROOT/'Saved/verifycr41.log').read_text()
    ident = read(LIVE/'catalog.json')['source']
    joints, muzzle = re.search(r'CHECK '+ident+r' 51 actions 22 joints ([0-9.]+) ([0-9.]+)',log).groups()
    report = dict(title=rig['title'],key='guest_fiddle',bones=rig['bones'],body='TRELLIS.2',
        legs=timeline[-1]['walking_legs'],motionClips=len(rig['tracks']),
        travel=sorted(read(LIVE/'travel.json')['takes']),film=job['model'],input=clip,
        parallelTakes=len(finished),firstDownloadedSeconds=min(finished),
        lastDownloadedSeconds=max(finished),estimatedVideoUSD=job['nominalUsd'],
        unusedRetakeUSD=retry['nominalUsd'],manualStudySeconds=round(timeline[-1]['at']-timeline[0]['at'],2),
        tracker=dict(primaryEdits=len(coverage),flagged=0,normalizedTo=[1024,576],
                     medianWeightedPx=round(residual[0],6),p95WeightedPx=round(residual[-1],6)),
        groundContact=feet,minimumHammerClearanceCm=round(minimum,4),
        blenderMaximumDeviationMm=dict(joint=round(float(joints)*10,6),muzzle=round(float(muzzle)*10,6)),
        unrealPlayback=probe(OUT/'Runtime.mp4'),
        method='One new six-legged character. Residuals describe the image tracker fit, not ground-truth joint accuracy. Slide is measured at planted pads on flat ground. The runtime reel is rendered in Unreal from the solved rig. Manual elapsed time includes inspection, an unused hammer retake and a re-solve. Video costs exclude other GPU and hosting costs.')
    (OUT/'Comparison.json').write_text(json.dumps(report,indent=2,allow_nan=False)+'\n')
    print(report['title'],report['legs'],report['lastDownloadedSeconds'],report['manualStudySeconds'])


if __name__=='__main__':
    main()
