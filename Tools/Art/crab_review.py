"""Build the private crawler study from actual camera takes and UE back buffers.

The authored 60 Hz cue lists match across cuts. An H3 take and a
postprocessed motion clip have different clocks. Pair by take identity only.
"""
import argparse
import csv
import json
from pathlib import Path
import re
import shutil
import subprocess

import numpy as np

from pincers import QA, ROOT, SAVED, read, save, sha, stage

DEST=ROOT/'Proof/Studio/Crab'
REPORT=ROOT/'Proof/Validation/Crab.json'
GUNS=['pistol','smg','rifle','shotgun','sniper']
LABELS=['Original','New sculpt','Front grips']


def put(src,dest):
    if not dest.exists() or sha(src)!=sha(dest):
        tmp=dest.with_suffix(dest.suffix+'.part')
        shutil.copyfile(src,tmp)
        tmp.replace(dest)
    return sha(dest)


def probe(path):
    info=json.loads(subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0',
        '-show_entries','stream=codec_name,width,height,nb_frames,avg_frame_rate','-of','json',str(path)]))['streams'][0]
    return info['codec_name'],info['width'],info['height'],int(info['nb_frames']),info['avg_frame_rate']


def right_left(raw,sockets,names):
    with np.load(raw,allow_pickle=False) as fit:
        points=fit['positions']
        rotations=fit['rotations']
    assert len(names) in (28,34,40)
    assert points.shape==(124,len(names),3) and rotations.shape==(124,len(names),3,3)
    def center(side):
        j=names.index('claw'+side)
        return points[:,j]-points[:,0]+rotations[:,j]@np.asarray(sockets[side][:3])
    return center('R'),center('L')


def motion(right,left):
    mid=.5*(right+left)
    travel=np.ptp(mid,axis=0)
    distances=np.linalg.norm(right-left,axis=1)
    assert np.isfinite(mid).all() and distances.min()>0.
    return dict(samples=len(mid),extentCm=np.round(travel,3).tolist(),
                separationCm=np.round([distances.min(),np.median(distances),distances.max()],3).tolist(),
                zCm=mid[:,2].round(3).tolist())


def measure(tags,work,info):
    path=SAVED/'Plates'/tags
    counts=info['frames']
    log=(path/'take.log').read_text(errors='replace')
    key=read(work/'Sabin/spec.json')['id']
    assert f'Dressed {key} with {info["joints"]} bones, 51 tracks' in log
    assert f'Night film complete {counts} frames' in log
    report=path/'contacts.csv'
    with report.open() as f: rows=list(csv.DictReader(f))
    assert len(rows)==counts and [int(x['frame']) for x in rows]==list(range(counts))
    assert all(bool(int(x['paired']))==bool(info['grips']) for x in rows)
    def xyz(label):
        a=np.asarray([[float(x[label+c])for c in 'XYZ']for x in rows])
        assert np.isfinite(a).all()
        return a
    root=xyz('root')
    right,left,gear=(xyz(k)-root for k in ('right','left','prop'))
    table=[]
    names=read(work/'Sabin/Binds/Local'/key/'rig.json')['names']
    source=work/'Sabin/runs'/key/'clips'
    for c in info['chapters']:
        idx=c['fromFrame']
        area=slice(idx,idx+c['count'])
        assert all(r['clip']==c['clip'] for r in rows[area])
        row=dict(equipped=sorted(set(int(r['equipped'])for r in rows[area])))
        if c['clip']in GUNS and c['title']!='Both grips':
            assert row['equipped']==[GUNS.index(c['clip'])]
            assert c['count']==297 and c['clip']==c['take']
            np.testing.assert_allclose([float(r['time']) for r in rows[area]],np.arange(297)/60.,atol=.000005)
            row['weaponCm']=np.ptp(gear[area],axis=0).round(3).tolist()
        if info['grips']:
            raw=source/c['take']/'fit.npz'
            row['fit']=motion(*right_left(raw,info['grips'],names))
            row['fit']['sha256']=sha(raw)
            row['display']=motion(right[area],left[area])
        table.append(row)
    assert sum('weaponCm'in row for row in table)==len(GUNS)
    return table,report

def edition(name,tag,order,*,dest=DEST,label=None):
    assert re.fullmatch('[a-z0-9_]+',tag)
    data=stage(name)
    src=QA/name
    validate=read(src/'Sabin/playback.json')
    assert validate['clips']==51 and validate['errors']==validate['warnings']==0
    assert validate['package']==data['bundle'] and validate['max_cm']<.034
    assert bool(data['grips'])==(order==2 or label is not None)
    assert bool(validate.get('handles'))==bool(data['grips'])
    cues=json.loads((src/'angles.json').read_bytes())
    assert len(cues)==len(data['chapters'])==16
    count=len(data['films'])
    assert data['filmCount']>=count and (count in (37,39) if label else count==39)
    readings,path=measure(tag,src,data)
    reel=src/(tag+'.mp4')
    assert probe(reel)==('h264',1920,1080,data['frames'],'60/1')
    cache='Edition'+str(order+1)
    filenames={k:cache+v for k,v in [('film','.mp4'),('contacts','.csv'),('portrait','.png')]}
    files={key:put(path,dest/filenames[key]) for key,path in (
        ('film',reel),('contacts',path),('portrait',src/'Sabin/preview.png'))}
    data.update(playback=validate,readings=readings,media=filenames,mediaHash=files,label=label or LABELS[order])
    data['cueHash']=sha(SAVED/'Plates'/tag/'cues.txt')
    print(name,'replay confirmed',validate['max_cm'],'cm')
    for c,row in zip(data['chapters'],readings):
        if 'weaponCm' in row:
            print(' ',c['clip'],'weapon',row['weaponCm'],
                  'raw / UE vertical range' if 'fit' in row else '',
                  *(row[t]['extentCm'][-1] for t in ('fit','display') if t in row))
    return data


def cameras(data,*,dest=DEST,prefix=''):
    src=QA/data['cache']/'Sabin'
    key=data['playback']['id']
    shoot=src/'runs'/key
    shots=read(src/'Export'/(key+'.sources.json'))
    takes={}
    for c in data['chapters']:
        take=c['take']
        if take in takes:continue
        assert re.fullmatch('[a-z_]+|swing_v[1-9][0-9]*',take)
        path=shoot/'films'/(take+'.mp4')
        overlay=shoot/'clips'/take/'overlay.mp4'
        solve=read(overlay.parent/'fit.json')
        assert solve['frames']==124 and solve['hz']==24
        assert probe(path)==('h264',1024,576,124,'24/1')
        assert probe(overlay)[1:]==(1280,720,124,'24/1')
        camera,track=prefix+take+'.mp4',prefix+take+'-fit.mp4'
        digest=put(path,dest/camera)
        assert digest==data['films'][take]==solve['film']
        target=dest/track
        if not target.exists() or target.stat().st_mtime_ns<overlay.stat().st_mtime_ns:
            temp=target.with_suffix('.partial.mp4')
            subprocess.run(['ffmpeg','-loglevel','error','-threads','2','-y','-i',str(overlay),'-an',
                '-vcodec','libx264','-crf','15','-preset','fast','-threads','4','-pix_fmt','yuv420p','-g','24',
                '-movflags','+faststart',str(temp)],check=True)
            temp.replace(target)
        assert probe(target)==('h264',1280,720,124,'24/1')
        takes[take]=dict(camera=camera,cameraSHA=digest,track=track,originalSHA=sha(overlay),
                         trackSHA=sha(target),frames=124,rate=24,
                         errorPx=shots['films'].get(take,{}).get('weighted_projection_error_px'))
    print(len(takes),'source/overlay pairs')
    return takes



def thumbnails(edition,tag,*,dest=DEST,prefix=''):
    name=QA/edition['cache']/(tag+'.mp4')
    frames=[c['fromFrame']+int(c['count']*.52) for c in edition['chapters']]
    expr='+'.join('eq(n\\,%d)'%x for x in frames)
    mask=dest/(prefix+'View%02d.jpg')
    subprocess.run(['ffmpeg','-v','error','-y','-threads','3','-i',str(name),
                     '-vf',f'select={expr},scale=448:252:flags=lanczos','-fps_mode','vfr',
                     '-q:v','2','-start_number','1',str(mask)],check=True)
    for i in range(len(frames)):assert (dest/f'{prefix}View{i+1:02d}.jpg').stat().st_size>1024


def checks(data):
    import hammer_contacts
    import matrix

    key=data['playback']['id']
    cache=data['cache']
    result={}
    for suffix,flag in [('drive','Matrix'),('stress','Stress'),('tool','Hammers')]:
        tag=cache+suffix
        src=SAVED/(tag+'.csv')
        log=src.with_suffix('.log').read_text(errors='replace')
        command=next(t for t in log.splitlines() if 'commandline='in t.lower())
        assert '-NightCache='+cache in command and '-NightCast='+key in command
        assert '-Night'+flag in command and f'Dressed {key} with {data["joints"]} bones, 51 tracks' in log
        with src.open() as f:rows=list(csv.DictReader(f))
        assert all(r['skin']==key for r in rows)
        if suffix=='tool':
            readings,free=hammer_contacts.read(tag)
            assert len(readings)==160 and len(free)==2
            assert all(r['hz']=='60' and r['sockets']=='2' for r in rows)
            group=hammer_contacts.metrics(list(readings.values()))
            assert not any(group[x+'_over_5mm']for x in ('gap','through','floor'))
            result[suffix]=dict(sha256=sha(src),metrics=group)
        else:
            assert all(int(r['tracks'])==51 and int(r['frames'])==int(r['hz'])*12 for r in rows)
            profiles=range(8) if suffix=='drive' else range(8,12)
            rates=[24,30,45,60,90,120]
            expected={(p,w,h)for p in profiles for w in range(5) for h in rates}
            assert len(rows)==len(expected)
            assert {(int(r['profile']),int(r['weapon']),int(r['hz']))for r in rows}==expected
            metrics=matrix.stats(rows)
            assert all(not v['flags']for v in metrics.values())
            result[suffix]=dict(scenarios=len(rows),frames=sum(int(r['frames'])for r in rows),
                                metrics=metrics,sha256=sha(src))
    return result


def page():
    record=read(REPORT)
    script=json.dumps(record,separators=(',',':'),ensure_ascii=False).replace('<',r'\u003c')
    template=Path(__file__).with_name('pincers.html').read_text()
    assert template.count('/*CRAB*/')==1
    template=template.replace('<a href="Production.html#firstfit">','<a href="Starclaw.html#7/2">Compare two Starclaw rigs ↗</a><br><a href="Production.html#firstfit">')
    (ROOT/'Proof/Crab.html').write_text(template.replace('/*CRAB*/',script))


def main(args):
    if args.page:
        page()
        return
    DEST.mkdir(exist_ok=True,parents=True)
    items=[edition(name,tag,i)for i,(name,tag)in enumerate(zip(args.caches,args.captures))]
    for k in ('chapters','cueHash','frames','prompt','title'):
        assert all(d[k]==items[0][k] for d in items)
    assert len({d['bundle']for d in items})==3
    assert items[0]['mesh']!=items[1]['mesh']==items[2]['mesh']
    assert not items[0]['replay'] and all(d['replay'] for d in items[1:])
    assert all(d['joints']==28 for d in items[1:])
    assert items[0]['joints']==22
    thumbnails(items[-1],args.captures[-1])
    sources=cameras(items[-1])
    report=dict(editions=items,sources=sources,rate=60,checks=checks(items[-1]),
        method='Each build uses its own Sabin takes. The Unreal films use the same frame-by-frame camera cues. '
               'The grip point is the midpoint between fitted right and left jaw sockets, relative to the moving root. '
               'Source curves use the full 124-frame 24 Hz tracker fit. Display curves use the corresponding Unreal shot. '
               'For each of the five full ready loops, compare 297 output frames at 60 Hz. '
               'Cuts, retiming, constraints, stabilized aim and loop blending can change phase and travel.')
    save(REPORT,report)
    page()


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--caches',nargs=3,default=['reefa1','reefa2','reefa3'])
    parser.add_argument('--captures',nargs=3,default=['clawlab1','clawlab2','clawlab3'])
    parser.add_argument('--page',action='store_true')
    main(parser.parse_args())
