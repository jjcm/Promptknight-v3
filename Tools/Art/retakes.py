"""Verify scene identities and make frame-locked pairs from the isolated Unreal renders."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

from alternate_review import BASE, QA, RATE, read, schedule

PROOF=BASE/'Proof'
CHECK=PROOF/'Validation'
DEST=PROOF/'Studio/Retakes'
SCENES=[
    ('tailold','twine02','mango','Tangerine Tail',[1,0],['Original','Fitted hands'],
     'One sculpt, two skeletons',
     'Watch the fingers close on the rifle and settle around the shaft. The second build adds finger chains to the same TRELLIS.2 sculpt and fits the surface again. Both builds have their own video takes.'),
    ('biscuitagain','paws02','biscuit','Sunspot',[0,1,2],['First sculpt','Second sculpt','Third sculpt'],
     'Three builds of the same corgi',
     'Compare the front pads on the second run and the mount on the right shoulder. The three bodies came from the same prompt. Each has its own leg lengths, paw contacts and filming session.'),
    ('pearlset','pearl02','lagoon','Coral Pearl',[0,1],['Second sculpt','Fourth sculpt'],
     'Eight arms, two ways to grip',
     'Follow the two working arms as they wrap around the rifle and pass under the mallet. Six other arms support the body. Both sculpts use 83 joints and have separate motion takes.')]
LABELS=['Idle','Run','Footwork','Jump','Rifle','SMG reload','Mallet']
POSTER=[345,200,515]


def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def probe(p,count,w,h):
    data=json.loads(subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0',
        '-show_entries','stream=codec_name,width,height,nb_frames,avg_frame_rate','-of','json',str(p)]))['streams'][0]
    assert data==dict(codec_name='h264',width=w,height=h,nb_frames=str(count),avg_frame_rate=f'{RATE}/1'),data


def compile_movie(src,output,spec,idx,frames,poster):
    filters=[]
    inputs=[]
    views=len(idx)
    for i,which in enumerate(idx):
        inputs.extend(['-threads','2','-i',str(src)])
        filters.append(f'[{i}:v]trim=start_frame={which*frames}:end_frame={(which+1)*frames},setpts=PTS-STARTPTS,crop=1104:864[v{i}]')
    filters.append(''.join(f'[v{i}]'for i in range(views))+f'hstack=inputs={views}:shortest=1[screen]')
    pending=output.with_suffix('.partial.mp4')
    subprocess.run(['ffmpeg','-v','error','-y',*inputs,'-filter_complex_threads','2','-filter_complex',';'.join(filters),
        '-map','[screen]','-an','-c:v','libx264','-threads','5','-crf','15','-preset','fast','-pix_fmt','yuv420p',
        '-g','30','-keyint_min','15','-movflags','+faststart',str(pending)],check=True)
    probe(pending,frames,views*1104,864)
    pending.replace(output)
    subprocess.run(['ffmpeg','-v','error','-y','-threads','2','-i',str(output),'-filter_threads','1',
        '-vf',f'select=eq(n\\,{poster})','-frames:v','1','-q:v','2',str(output.with_suffix('.jpg'))],check=True)
    spec['inputSHA256']=digest(src)
    spec['outputSHA256']=digest(output)


def run(page=False):
    DEST.mkdir(parents=True,exist_ok=True)
    allfilms=set()
    items=[]
    for z,(cache,capture,slug,title,order,labels,caption,detail) in enumerate(SCENES):
        path=QA/cache
        actors=read(path/'actors.json')
        plan=read(path/'plan.json')
        assert plan==schedule(actors) and len(plan)==len(LABELS)*len(actors)
        log=(BASE/'Saved/Plates'/capture/'take.log').read_text()
        frames=sum(row['count']for row in plan[:len(LABELS)])
        assert frames==614
        original=path/'reel.mp4'
        probe(original,frames*len(actors),1536,864)
        take=read(CHECK/'Live'/slug/'catalog.json')
        live=dict(title=title,key=slug,caption=caption,detail=detail,rate=RATE,length=frames,actors=[],cues=[],poster=POSTER[z])
        at=0
        for n,(cue,label) in enumerate(zip(plan,LABELS)):
            for i in range(1,len(actors)):
                pair=plan[len(LABELS)*i+n]
                assert all(pair[k]==cue[k] for k in ['count','angle','arc','pitch','clip','view','gun'])
            live['cues'].append(dict(label=label,start=at,stop=at+cue['count']))
            at+=cue['count']
        assert len(set(r['mesh']for r in actors))==(len(actors)if slug!='mango' else 1)
        for k,i in enumerate(order):
            actor=actors[i]
            assert actor['tracked']==37 and actor['tracks']==51
            films=set(actor['filmsByTake'].values())
            assert len(films)==37 and allfilms.isdisjoint(films)
            allfilms.update(films)
            assert f"Dressed {actor['name']} with {actor['joints']} bones, 51 tracks" in log
            assert actor['source']==take['source']
            active=actor['result']==take['bundle']
            if active:
                assert digest(BASE/'Content/Wardrobe'/('guest_'+slug+'.pns'))==take['sha256']
            if 'playback' in actor:
                err=actor['playback']['max_cm']
            else:
                root=CHECK/'Blender'/(actor['source']+'.json') if active else QA/'Lineage'/slug/str(actor['revision'])/'technical/Blender.json'
                blender=read(root)
                assert blender['joints']==actor['joints'] and len(blender['tracks'])==51
                err=max(max(r['joint_error_cm'],r['muzzle_error_cm'])for r in blender['tracks'].values())
            assert err<=.034
            live['actors'].append(dict(label=labels[k],active=active,maxErrorCm=err,
                **{k:actor[k]for k in ['mesh','joints','vertices','result','attempt','tracks','revision','tracked','films','filmsByTake']}))
        assert sum(a['active']for a in live['actors'])==1
        out=DEST/(slug+'.mp4')
        path=out.with_suffix('.json')
        if not page:
            compile_movie(original,out,live,order,frames,POSTER[z])
            path.write_text(json.dumps(live,indent=2)+'\n')
        else:
            saved=read(path)
            assert live=={k:saved[k]for k in live}
            assert digest(out)==saved['outputSHA256'] and digest(original)==saved['inputSHA256']
        items.append(live)
        print(title,frames,len(order),len(allfilms),'distinct takes',flush=True)
    assert len(allfilms)==259
    template=Path(__file__).with_suffix('.html')
    if template.is_file():
        (PROOF/'Retakes.html').write_text(template.read_text().replace('/*STUDIES*/',json.dumps(items,separators=(',',':'))))


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--page',action='store_true')
    run(**vars(p.parse_args()))
