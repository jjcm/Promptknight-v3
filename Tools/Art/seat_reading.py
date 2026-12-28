"""Read matched Unreal pixels in a locked view from seat_meter.py."""
import argparse,hashlib,json,os,re,subprocess
from pathlib import Path
import numpy as np
from PIL import Image
from seat_meter import QA,NAMES,ROOT
from concurrent.futures import ThreadPoolExecutor

PROOF=ROOT/'Proof'
STEPS=['Foot','Early','Driver','Leave','Back']
LABELS=['On foot','Just seated','Seated','Just outside','On foot again']
SITES=['Snowcap Pass','Dune Buggy','Tide Runner','Reef Rover']
# Whole strips on both sides, below the minimap and above the status bars.
# Neither car paint nor the player should occupy these strips.
STRIPS=[[.07,.36,.25,.72],[.75,.36,.93,.72]]

def code(array):
    return array.astype(np.float32)@np.array([.2126,.7152,.0722],dtype=np.float32)

def read(src):
    with Image.open(src) as im:
        assert im.size==(1600,900)
        return np.asarray(im.convert('RGB'))

def measure(paths):
    foot=read(paths[0])
    h,w=foot.shape[:2]
    all_pixels=np.zeros((h,w),bool)
    for x,y,r,b in STRIPS:
        all_pixels[round(y*h):round(b*h),round(x*w):round(r*w)]=True
    values=[code(foot)[all_pixels]]
    values.extend(code(read(p))[all_pixels] for p in paths[1:])
    metrics=[]
    base=values[0]
    for x in values:
        delta=x-base
        entry=dict(mean=round(float(np.mean(x)),3),meanDelta=round(float(delta.mean()),3),
              medianDelta=round(float(np.median(delta)),3),p90Absolute=round(float(np.quantile(abs(delta),.90)),3),
              withinFive=round(float(np.mean(abs(delta)<=5)),5))
        metrics.append(entry)
    return int(base.size),metrics

def dataset(version,key,jobs):
    src=QA/('Light'+version)
    tag='meter'+version+key
    log=(src/'Saved'/(tag+'.frames')).read_text()
    assert 'Night light study passed' in log and '-NightSeatMeter' in log
    labels={name:(int(mounted),float(t)) for name,mounted,t in re.findall(r'Night exposure frame (\w+) mounted ([01]) time ([\d.]+)',log)}
    result=[]
    for i,name in enumerate(NAMES[:2] if version=='316' else NAMES):
        tokens=[name+'_'+step for step in STEPS]
        assert [labels[p][0] for p in tokens]==[0,1,1,0,0]
        times=[labels[p][1] for p in tokens]
        paths=[src/'Saved/Shots'/tag/(token+'.png') for token in tokens]
        n,values=measure(paths)
        row=dict(site=SITES[i],version='0.3.'+version[1:],source=tag,pixels=n,
                 times=[round(v-times[0],3) for v in times],readings=values,
                 hashes=[hashlib.sha256(p.read_bytes()).hexdigest() for p in paths])
        result.append(row)
        for step,p in enumerate(paths):jobs.append((p,f'{tag}-{i}-{step}'))
        print(row['version'],row['site'],[r['meanDelta'] for r in values],[r['medianDelta'] for r in values])
    return dict(inputs=json.loads((src/'input.json').read_text()),scenes=result)

def export(data,jobs):
    out=PROOF/'Boarding'
    out.mkdir(exist_ok=True)
    def image(args):
        source,stem=args
        dest=out/(stem+'.webp')
        if dest.exists() and dest.stat().st_mtime_ns>source.stat().st_mtime_ns:return
        tmp=dest.with_suffix('.part.webp')
        subprocess.run(['magick',source,'-alpha','off','-strip','-define','webp:lossless=true',tmp],
                       check=True,env=dict(os.environ,MAGICK_THREAD_LIMIT='1'))
        assert np.array_equal(read(tmp),read(source))
        tmp.replace(dest)
    with ThreadPoolExecutor(4) as pool:list(pool.map(image,jobs))
    page=Path(__file__).with_name('boarding.html').read_text().replace('__DATA__',
             json.dumps(data,ensure_ascii=False,separators=(',',':')))
    (PROOF/'Boarding.html').write_text(page)
    (PROOF/'Validation/Island/Boarding.json').write_text(json.dumps(data,indent=1)+'\n')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--older',default='b')
    p.add_argument('--current',default='b')
    p.add_argument('--publish',action='store_true')
    args=p.parse_args()
    jobs=[]
    data=dict(method='Two fixed strips of screen space. All pixels included. Difference from the first on-foot frame in 0–255 luma, using 0.2126 R + 0.7152 G + 0.0722 B on the saved RGB values. Early and Leave are the first captures requested 0.1s after E. The other two captures follow 1.1s later. The meter holds the view transform and FOV fixed through a real boarding and exit. It leaves exposure, weather, player pose, shadows, ambient movement and lighting settings untouched.',
              strips=STRIPS,steps=STEPS,labels=LABELS,
              earlier=dataset('316',args.older,jobs),current=dataset('319',args.current,jobs))
    if args.publish:export(data,jobs)
