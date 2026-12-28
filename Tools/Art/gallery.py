"""Offline screening room. Derive jump points from verified exports and match events."""
import argparse,csv,json,subprocess
from roster import expected_cast
from pathlib import Path
from PIL import Image
from measure import ROOT,PROOF,REPORTS,read,digest

REELS=PROOF/'Studio'
INK=ROOT/'Content/Ink'
GEAR=ROOT/'Content/Wardrobe'
INDEX=PROOF/'index.html'
LEADS={'sol':'Knight','sumi':'Octopus','dash':'Corgi','kiko':'School kid','kite':'Manta ray'}
RIG={'biped':'Two legs','quadruped':'Four legs','radial':'Eight arms','ray':'Wings & fins',
     'crawler':'Six to ten legs','hover':'Hover','serpent':'Serpent'}
MATCHES=['Sol','Sumi','Dash','Kiko','Freckle']
TINT={'sol':'#516bd5','sumi':'#159cae','dash':'#197fbd','kiko':'#a64891','kite':'#134dbc',
      'guest_fox':'#7d58c9','guest_bulk':'#245d90','guest_pea':'#078775','guest_bolt':'#a94a62',
      'guest_tide':'#326bc2','guest_scarab':'#866028','guest_velvet':'#266e9c','guest_ice':'#5d57a1',
      'guest_mochi':'#2980bc','guest_cabinet':'#982980','guest_viper':'#3b4993','guest_moss':'#1e639b',
      'guest_boba':'#1b6997','guest_plum':'#228d9f','guest_swift':'#974483','guest_pluto':'#c15264',
      'guest_tango':'#4f56ad','guest_nova':'#007864','guest_iris':'#5662b4','guest_shellseek':'#0b8582'}

def stamp(value):
    m,s=divmod(round(value),60)
    return f'{m}:{s:02d}'

def check_stream(path,count,fps,sound=None):
    info=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(path)]))
    v=next(s for s in info['streams'] if s['codec_type']=='video')
    a=any(s['codec_type']=='audio' for s in info['streams'])
    assert v['codec_name']=='h264' and int(v['nb_frames'])==count and v['avg_frame_rate']==str(fps)+'/1',(path,v)
    assert v['width']>=1280 and v['height']*16==v['width']*9,path
    if sound is not None:assert a==sound,path
    return a

def cover(path,seconds,force=False):
    dest=PROOF/'Stills'/(path.stem+'.jpg')
    dest.parent.mkdir(exist_ok=True)
    if force or not dest.exists() or dest.stat().st_mtime<path.stat().st_mtime:
        subprocess.run(['ffmpeg','-loglevel','error','-y','-ss',str(seconds),'-i',str(path),
            '-frames:v','1','-vf','scale=848:477:flags=lanczos','-q:v','2',str(dest)],check=True)
    return dest.relative_to(PROOF).as_posix()

def players(strict):
    cast=read(ROOT/'Art/Briefs/cast.json')
    profiles=[(x['id'],x['name'],LEADS[x['id']],x['prompt']) for x in cast]
    profiles.extend(t.split('\t') for t in (GEAR/'Samples.pnt').read_text().splitlines() if t)
    with (REPORTS/'Balance.csv').open() as f:curves={r['skin']:r for r in csv.DictReader(f)}
    roster=[]
    for key,name,role,prompt in profiles:
        main=key in LEADS
        path=REELS/(key+'_Solo.json')
        if not path.exists() and not strict and main:path=REELS/(key+'_Pair.json')
        if not strict and (key not in curves or not path.exists()):continue
        paired=path.stem.endswith('_Pair')
        item=read(path)
        rig=read(REPORTS/'Bundles'/(key+'.json') if main else REPORTS/'Live'/key[6:]/'bundle.json')
        assert item['actor']==key and not rig.get('fallback') and key in curves,key
        src=path.with_suffix('.mp4')
        glb=ROOT/'Art'/('Rigs' if main else 'Live')/(rig['id']+'.glb')
        assert (INK/(key+'.png')).exists() and src.is_file() and glb.exists(),key
        assert len(item['shots'])==52 and {s['clip'] for s in item['shots']}==set(rig['tracks'])|{'drive'},key
        if strict:
            assert item['sha256']==digest(src) and item['inputs'][key]==digest(GEAR/(key+'.pns')),key
            assert read(REPORTS/'Performances'/key/'edition.json')['glb']==digest(glb)
            check_stream(src,item['frames'],item['fps'],False)
        zone=curves[key]
        cuts=[]
        frame=0
        for s in item['shots']:
            assert s['start']==frame and s['frames']>0
            cuts.append([s['group'],s['name'],frame,s['clip']])
            frame+=s['frames']
        assert frame==item['frames']
        with Image.open(INK/(key+'.png')) as face:
            x,y,r,b=face.getchannel('A').point(lambda v:255 if v>123 else 0).getbbox()
            edge='shell' if x==0 and r==face.width and b<face.height else 'both' if x==0 and r==face.width else 'left' if x==0 else 'free'
        roster.append(dict(key=key,name=name,role=role,brief=prompt,bones=rig['bones'],form=RIG[rig['form']],edge=edge,
            color=TINT.get(key,'#5774b5'),lead=main,source='../'+glb.relative_to(ROOT).as_posix(),
            body=round(float(zone['body_mult']),3),head=round(float(zone['crit_mult']),3),
            src=src.relative_to(PROOF).as_posix(),duration=stamp(frame/item['fps']),fps=item['fps'],
            frames=frame,shots=cuts,pair=paired))
    return roster

def programme(cast,strict,force):
    film=read(REPORTS/'Debut.json')
    now=REELS/'Debut.mp4'
    fps=film['hz']
    if strict:
        check_stream(now,film['frames'],fps,True)
        for x in film['cast']:assert x['bundle']==digest(GEAR/(x['key']+'.pns')),x['key']
    output=[dict(key='debut',name='Meet the cast',detail=f"{len(film['cast'])} skins · Unreal reel",
                 duration=stamp(film['frames']/fps),src='Studio/Debut.mp4',cover='../Content/Ink/Cover.png',
                 shots=[['Cast',x['name'],x['frame'],x['key']] for x in film['cast']],
                 fps=fps,frames=film['frames'],skin='',kept=False)]
    roster={p['key']:p for p in cast}
    for take in MATCHES:
        m=read(REPORTS/(take+'.json'))
        path=PROOF/'Play'/(take+'.mp4')
        actor=roster[m['skin']]
        fps=m['rate']
        if strict:check_stream(path,m['frames'],fps,True)
        assert m['kept']==(m['place']==1) and m['blended']!=m['kept']
        events={s['event']:s['at'] for s in m['events']}
        chapters=[['Match','Lobby',0,'lobby']]
        for name,title in [('Sky','Drop'),('Land','Landing'),('Elimination_01','First KO'),('Report','Finish'),('Result','Results')]:
            if name not in events:continue
            t=events[name]
            if name.startswith('Elimination'):t-=1.04
            if round(t*fps)-chapters[-1][2]>=.67*fps:
                chapters.append(['Match',title,round(t*fps),name.lower()])
        assert len(chapters)>=4 and chapters[-1][2]<m['frames']
        still=cover(path,events['Sky']+.12,force)
        output.append(dict(key='match_'+actor['key'],skin=actor['key'],name=actor['name'],role=actor['role'],
                      detail=f"#{m['place']} of 16 · {m['score']} eliminations",tempo=m['tempo'],
                      kept=m['kept'],frames=m['frames'],fps=fps,duration=stamp(m['seconds']),src=path.relative_to(PROOF).as_posix(),
                      shots=chapters,cover=still))
    path=REELS/'Tidebreaker.mp4'
    tools=read(path.with_suffix('.json'))
    fps=tools['fps']
    if strict:
        from mallet_show import lineup
        check_stream(path,tools['frames'],fps,False)
        assert digest(path)==tools['sha256']
        expected=lineup()
        assert len(expected)==len(tools['shots'])
        for item,ready in zip(tools['shots'],expected):
            assert all(item[k]==v for k,v in ready.items()),item['actor']
    chapters=[]
    for shot in tools['shots']:
        who=shot['name']+(' · Meshy' if shot['source']=='meshy' else '')
        chapters.append(['Melee',who,shot['start'],shot['actor']])
    expected=expected_cast()
    assert len(chapters)==len(expected) and {row[3] for row in chapters}==expected
    output.insert(1,dict(key='tidebreaker',skin='',name='Tidebreaker',detail=f'{len(chapters)} rigs · {2*len(chapters)} swings',
         role='Mallet swings',frames=tools['frames'],fps=fps,duration=stamp(tools['frames']/fps),
         src=path.relative_to(PROOF).as_posix(),shots=chapters,cover=cover(path,2.56,force),silent=True,kept=False))
    spike=read(REPORTS/'Timing/SpikeCap/Roving.json')
    match=read(REPORTS/'Encore.json')
    path=PROOF/'Play/Encore/Roving.mp4'
    assert match['tag']==spike['round']
    fps=spike['rate']
    count=spike['frames']
    if strict:
        assert digest(path)==spike['sha256']
        check_stream(path,count,fps,True)
    chapters=[]
    offset=0
    for i,part in enumerate(spike['chapters']):
        chapters.append(['Match',part['label'],offset,'cut'+str(i+1)])
        offset+=part['end']-part['start']
    assert count==offset
    output.insert(1,dict(key='solo100',skin='',name='Solo 100',role=match['skin'],frames=count,fps=fps,
        detail=f"{match['skin']} · {match['score']} eliminations",src=path.relative_to(PROOF).as_posix(),
        duration=stamp(count/fps),shots=chapters,cover=cover(path,5.4,force),kept=match['place']==1))
    return output

def create(strict=False,force=False):
    cast=players(strict)
    films=programme(cast,strict,force)
    data=json.dumps(dict(cast=cast,films=films),ensure_ascii=False,separators=(',',':')).replace('</','<\\/')
    template=Path(__file__).with_name('gallery.html')
    if template.is_file():
        text=template.read_text()
        assert text.count('%%SCREENING%%')==1
        INDEX.write_text(text.replace('%%SCREENING%%',data))
    print(len(films),'films,',len(cast),'characters,',sum(len(p['shots']) for p in cast),'playback chapters')
    print('Solo reels:',sum(not p['pair'] for p in cast),'Families:',len({p['form'] for p in cast}))

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--strict',action='store_true')
    p.add_argument('--covers',action='store_true')
    options=p.parse_args()
    create(options.strict,options.covers)
