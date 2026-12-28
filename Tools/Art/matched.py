"""Create synchronized 60Hz films from two independent Sabin motion banks."""
import argparse,hashlib,json,math,os,subprocess,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
ART=ROOT/'Tools'/'Art'
DEST=ROOT/'Proof'/'Studio'
VALIDATION=ROOT/'Proof'/'Validation'
PLATES=ROOT/'Saved'/'Plates'
CAST=['sol','sumi','dash','kiko','kite']
HZ=60
def digest(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def plan(key,single=False,pilot=False,local=False):
    main=key
    base=main if single or pilot else key
    guest=key.startswith('guest_')
    source=VALIDATION/'Live'/key[6:] if guest else VALIDATION/'Motion'
    tracks=json.loads((source/('motion.json' if guest else base+'.json')).read_text())
    if guest:
        ledger=json.loads((VALIDATION/'Performances'/key/'edition.json').read_text())
        assert ledger['installed']==digest(ROOT/'Content/Wardrobe'/(key+'.pns'))
        assert ledger['bundle']==json.loads((source/'bundle.json').read_text())['sha256']
        actor=json.loads((source/'spec.json').read_text())
        kind=actor['rig']
    pairs=[key,key+'_meshy']
    if not single and not pilot and not guest:
        for skin in pairs:
            data=json.loads((VALIDATION/'Bundles'/(skin+'.json')).read_text())
            assert set(data['tracks'])==set(tracks) and not data['fallback'],skin
            assert data['sha256']==digest(ROOT/'Content'/'Wardrobe'/(skin+'.pns'))
    cuts=[];setup=[]
    group='Movement'
    def offer(clip,title,angle,arc,pitch=6,zoom=1.,gun=1):
        detail=tracks.get(clip)
        if not detail and clip!='drive':raise KeyError(clip)
        length=detail['duration_seconds'] if detail else 12.
        loop=bool(detail and detail['loop'])
        laps=max(1,int(round(2.324/length))) if loop else 1
        count=round(length*laps*HZ) + int(not loop and clip!='drive')
        scale=length*laps*HZ/(count-int(not loop and clip!='drive'))
        if key=='sumi':zoom*=1.14
        if key=='kite':zoom*=1.036
        if key=='dash':
            zoom*=1.06
            if clip.startswith('ready_'):angle,arc=38,45
            if clip=='jump':zoom*=.861
        if key=='sumi' and clip.startswith('ready_'):angle,arc=-31,-28
        if clip=='win':zoom*=.894 if key not in ('sumi','kite') else .942
        if clip=='down':zoom*=.92
        if single:zoom=min(.97,zoom*.87)
        if key=='kite' and clip in ('jump','win'):zoom*=.91
        if key=='sumi' and clip in ('win','fall','glide'):zoom*=.945
        if key=='kite' and clip.startswith(('carry_','aim_','fire_','reload')):pitch=3
        if key=='kite' and clip in ('run','walk','sprint','left','right'):pitch+=9
        if key=='sumi' and clip in ('run','walk','sprint','left','right'):pitch+=8
        if key=='sumi' and clip=='jump':pitch=7
        framing='main' if single else 'pair'
        if guest:
            framing='clean'
            zoom=1.024
            if kind in ('radial','crawler'):
                pitch+=9 if clip in ('walk','sprint','run','left','right','reverse') else 4
                if clip.startswith('ready_'):angle,arc=38,48
            if kind in ('quadruped','crawler','hover','serpent') and clip.startswith(('carry','aim','ready','fire','reload')):
                angle,arc,pitch=(62,-45,7) if not clip.startswith('fire') else (47,0,8)
            if kind=='biped':zoom=1.005
            if kind=='serpent':pitch+=12
            if clip in ('jump','drive','win','down','glide','fall'):zoom*=.906
            if clip in ('jump','drive'):zoom*=.939
        if (local or guest) and (key=='kite' or (guest and kind=='ray')):
            if clip.startswith(('aim','ready','carry','fire','reload')) or group not in ('Actions','Movement'):
                angle,arc,pitch=(54,-35,-6) if not clip.startswith('fire') else (-57,0,-5)
                if group=='Sniper':angle,arc=-28,-33
                if key!='kite':zoom=1.13
        if local and not guest:
            framing='clean'
            zoom=min(1.06,zoom if clip in ('jump','win','down','drive') else .999)
        setup.append(dict(actor=base,clip=clip,angle=angle,arc=arc,pitch=pitch,gun=gun,
                          zoom=round(zoom,4),speed=round(scale,7),view=framing,count=count))
        cuts.append(dict(name=title,clip=clip,group=group,start=sum(c['frames'] for c in cuts),frames=count,
                         loops=laps if loop else 0,seconds=round(length,5)))
    offer('run','Run',83,-53)
    offer('walk','Walk',-32,-49)
    offer('sprint','Sprint',104,-43)
    offer('left','Strafe left',-31,23)
    offer('right','Strafe right',18,36)
    offer('reverse','Reverse',138,-49)
    offer('start','Start',75,0)
    offer('stop','Stop',44,0)
    offer('turn','Turn',33,0)
    offer('crouch','Crouch',47,-29)
    offer('crouch_walk','Crouch walk',88,-58)
    offer('drive','Gameplay',34,105,7,.95)
    group='Actions'
    offer('idle','Idle',-64,125)
    offer('glide','Glide',147,-92,14)
    offer('jump','Jump',48,0,7,.969)
    offer('fall','Fall',-122,94,2)
    offer('landing','Land',81,0,3)
    offer('heal','Heal',66,-50)
    offer('hit','Hit',36,0)
    offer('swap','Switch',69,0)
    offer('down','Knockout',47,31,10)
    offer('win','Victory',-27,62,3)
    for i,group in enumerate(['Pistol','SMG','Rifle','Shotgun','Sniper']):
        gun=group.lower()
        offer(gun,'Performance',112,-92,7,.966,i)
        offer('ready_'+gun,'Ready',-29,-56,4,1.019,i)
        offer('aim_'+gun,'Aim',84,-48,4,1.025,i)
        offer('fire_'+gun,'Fire',74,0,5,1.079,i)
        offer('carry_'+gun,'Carry',44,66,6,.969,i)
        offer(('reload_'+gun) if i!=2 else 'reload','Reload',62,-31,11,1.041,i)
    assert set(t['clip'] for t in cuts)==set(tracks)|{'drive'} and len(cuts)==52
    return setup,cuts

def render(key,args):
    camera,cuts=plan(key,args.single,args.pilot,args.local)
    tag=args.prefix+key
    if args.pilot:
        # The rehearsal banks only have walk, run and the five weapon holds.
        camera=[c for c in camera if c['clip'] in ('run','walk','pistol','smg','rifle','shotgun','sniper')]
    source=PLATES/(tag+'.json')
    guest=key.startswith('guest_')
    export=DEST/(key+('_Solo.mp4' if guest or args.local else '_Pair.mp4'))
    private=args.single or args.trim or args.pilot
    if private:export=PLATES/(tag+'.mp4')
    source.parent.mkdir(exist_ok=True,parents=True)
    source.write_text(json.dumps(camera,indent=2)+'\n')
    frames=sum(c['count'] for c in camera)
    print(key,'\u00b7',len(camera),'shots',frames,'frames',round(frames/HZ,2),'s',flush=True)
    if args.plan:return
    env=dict(os.environ,NIGHT_WIDTH=str(args.width),NIGHT_HEIGHT=str(args.width*9//16))
    command=[sys.executable,'Tools/plates.py',tag,'--plan',str(source),'--out',str(export),'--rate',str(HZ),'--pipe']
    if args.trim:command.append('--trim')
    subprocess.run(command,check=True,env=env,cwd=ROOT)
    if private:return
    meta=dict(actor=key,fps=HZ,frames=frames,sha256=digest(export),shots=cuts,
              inputs={skin:digest(ROOT/'Content'/'Wardrobe'/(skin+'.pns')) for skin in ([key] if guest or args.local else [key,key+'_meshy'])})
    export.with_suffix('.json').write_text(json.dumps(meta,indent=2)+'\n')

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='*')
    p.add_argument('--prefix',default='matched_')
    p.add_argument('--single',action='store_true')
    p.add_argument('--local',action='store_true',help='Publish the fitted TRELLIS.2 character alone')
    p.add_argument('--trim',action='store_true')
    p.add_argument('--pilot',action='store_true')
    p.add_argument('--plan',action='store_true')
    p.add_argument('--width',type=int,default=1920)
    config=p.parse_args()
    assert config.width%32==0
    if config.pilot and not config.trim:raise SystemExit('Only short pilots may use the partial banks')
    guests=[line.split('\t')[0] for line in (ROOT/'Content/Wardrobe/Samples.pnt').read_text().splitlines()]
    for who in config.keys or CAST:
        assert who in CAST or who in guests
        render(who,config)
