"""Encode an offscreen Unreal workshop shot with its real in-engine mix.

For a route to an upper floor use -NightVisit=<walk> -NightListen=52
with the same audio flags and no -NightBreach or -NightLoft.
Use NIGHT_MIXDOWN=1, -NightBreach -NightLoft -NightFly -NightHz=48 and
-NightBounce=<label> -NightListen=13. Bounces begin on controller tick one,
so discard the warm-up. Verify attacks against both the rendered and audible
end of each swing instead of assuming the hardware mixer begins in sync.
"""
import argparse, csv, json, subprocess, wave
from pathlib import Path
import numpy as np
from scipy.signal import correlate

def pcm(f):
    with wave.open(str(f),'rb') as w:
        assert w.getframerate()==48000 and w.getsampwidth()==2
        return np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,w.getnchannels())/32768.

def cue_time(mix,pattern,speed,center):
    source=pattern.mean(1)[:7200]
    source=np.interp(np.arange(0,len(source),speed),np.arange(len(source)),source)
    start=max(0,round((center-.128)*48000))
    interval=mix.mean(1)[start:start+len(source)+12288]
    scores=correlate(interval,source,'valid')/np.dot(source,source)
    gain=float(scores.max())
    assert gain>.035,('Missing impact in the Unreal mix',gain)
    return (start+scores.argmax())/48000.,gain

def walk_stats(rows):
    def numbers(k): return np.array([float(r[k]) for r in rows])
    def point(tag): return np.column_stack([numbers(tag+k) for k in 'xyz'])
    eyes=point('eye_')
    feet=point('')
    gap=np.linalg.norm(eyes-feet,axis=1)
    stride=np.linalg.norm(np.diff(eyes,axis=0),axis=1)
    pace=np.linalg.norm(np.diff(feet,axis=0),axis=1)
    start=np.where(numbers('open')>0)[0][0]
    return dict(elapsed=round(numbers('seconds')[start],3),
                rise_cm=round(float(np.max(feet[:,2])-feet[0,2]),2),
                travel_m=round(float(pace.sum()/100),2),
                hidden_percent=round(float(100*numbers('hidden').mean()),2),
                median_distance_cm=round(float(np.median(gap)),1),
                peak_step_cm=round(float(stride.max()),2),
                p99_step_cm=round(float(np.quantile(stride,.99)),2),
                max_jump=int(np.argmax(stride)+1))

def fall_stats(rows,frames,rate):
    """Check both trajectories against an actual hole in the upper floor."""
    down=frames[-1]
    result={'break_frame':down-1,'hp':[int(rows[i]['hit_points']) for i in [0,*frames]]}
    for key,stem in [('chest_z','chest'),('foot_z','player')]:
        height=np.array([float(r[key]) for r in rows])
        steps=np.diff(height)
        assert np.ptp(height[:down])<.1 and abs(height[down]-height[0])<.1
        assert 310<height[0]-height[-1]<322 and np.max(steps[down:])<.15
        landing=int(np.flatnonzero(height<height[-1]+.2)[0])
        assert .55<(landing-down)/rate<.97
        assert np.sum(steps<-.2)>.54*rate and np.min(steps)>-1590./rate
        z=height[down:landing]
        clock=np.arange(len(z))/rate
        gravity=np.polyfit(clock,z,2)[0]*-2.
        fit=np.polyval(np.polyfit(clock,z,2),clock)
        assert 800<gravity<1450 and np.max(np.abs(z-fit))<1.
        result[stem]=dict(height_cm=round(float(height[0]-height[-1]),2),
                          duration=round((landing-down)/rate,3),landing_frame=landing-1,
                          gravity_cm_s2=round(float(gravity),2))
    return result

def cut(root,name,out,gain_db=None):
    saved=root/'Saved'
    frames=saved/'Shots'/name
    mix=saved/'BouncedWavFiles'/(name+'.wav')
    visit=(frames/'walk.csv').exists()
    with (frames/('walk.csv' if visit else 'impact.csv')).open() as f: rows=list(csv.DictReader(f))
    rate=round((len(rows)-1)/float(rows[-1]['seconds' if visit else 't']))
    count=len(rows)-1  # The final row records end state after the last frame.
    assert count==len(list(frames.glob('f??????.png')))
    assert all((frames/('f%06d.png'%j)).is_file() for j in range(count))
    length=count/rate
    x=pcm(mix)
    peak=np.max(abs(x))
    assert .014<peak<.998,peak
    trim=len(x)/48000-length
    info=dict(frames=count,hz=rate,peak=float(peak),attacks=[])
    times=[]
    def sync(frame,key,speed):
        t=frame/rate
        when,level=cue_time(x,pcm(saved/'AudioSource'/(key+'.wav')),speed,t+trim)
        info['attacks'].append(dict(cue=key,frame=frame,sound=when,level=level))
        times.append(when-t)
    opened=[i for i,r in enumerate(rows) if int(r['open' if visit else 'chest_open'])]
    if visit:
        assert opened and opened==list(range(opened[0],len(rows))), 'Chest did not stay open'
        info['visit']=walk_stats(rows)
    if opened:
        sync(opened[0],'Coffer',.998)
    else:
        changes=[i for i in range(1,count) if rows[i]['hit_points']!=rows[i-1]['hit_points']]
        deck='chest_z' in rows[0]
        expected=[100,10,0] if deck else [70,0]
        assert [int(rows[i]['hit_points']) for i in changes]==expected
        info['hp']=int(rows[0]['hit_points'])
        if deck:info['fall']=fall_stats(rows,changes,rate)
        for n,i in enumerate(changes):
            # The CSV samples HP before the fighter ticks. Its newly exposed
            # wall and contact pose are rendered on the preceding media frame.
            contact=i-1
            gap=float(rows[contact]['face_gap_cm'])
            assert abs(gap)<.5,(contact,gap)
            sync(contact,'Anvil',.938+.041*((n+1)%3))
            info['attacks'][-1].update(gap_cm=gap,remaining_hp=expected[n])
    start=float(np.median(times))
    info.update(trim=start,sync_error_ms=1000*max(abs(t-start) for t in times))
    assert info['sync_error_ms']<1000/rate and abs(trim-start)<.116
    gain=min(4.65,.864/peak) if gain_db is None else min(10**(gain_db/20.),.8/peak)
    info.update(gain_db=round(float(20*np.log10(gain)),3),output_peak_db=round(float(20*np.log10(gain*peak)),3))
    out.parent.mkdir(exist_ok=True,parents=True)
    subprocess.run(['ffmpeg','-v','error','-y','-framerate',str(rate),'-i',str(frames/'f%06d.png'),
        '-ss','%.7f'%start,'-i',str(mix),'-af',f'volume={gain},afade=t=in:d=0.03,afade=t=out:st={length-.064}:d=0.064,apad',
        '-t',str(length),'-c:v','libx264','-threads','6','-preset','fast','-pix_fmt','yuv420p','-crf','16',
        '-c:a','aac','-b:a','192k','-movflags','+faststart',str(out)],check=True)
    out.with_suffix('.json').write_text(json.dumps(info,indent=2)+'\n')
    print(json.dumps(info))

if __name__=='__main__':
    a=argparse.ArgumentParser()
    a.add_argument('label')
    a.add_argument('--root',type=Path,default=Path('.'))
    a.add_argument('--out',type=Path)
    a.add_argument('--gain-db',type=float,help='Preview gain, limited to leave two dB of peak headroom')
    opts=a.parse_args()
    cut(opts.root,opts.label,opts.out or Path('Saved/Reach/Film')/(opts.label+'.mp4'),opts.gain_db)
