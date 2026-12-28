"""Master an actual Unreal capture, with shot boundaries on the 60 Hz timeline."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,ImageFilter
import argparse,json,math,subprocess,sys,tempfile
import numpy as np

from measure import ROOT,REPORTS,PROOF,read,digest
from direction import plan

HEIGHT=1080
WIDTH=1920
LIME='#d7ff39'
ICE='#82f2ff'
WHITE='#f9f9ff'
INK='#10142b'
FONTS=ROOT/'Content/Type'
VIDEO=PROOF/'Studio/Debut.mp4'
SRC=ROOT/'Saved/Plates'
LABELS={'sol':'KNIGHT','sumi':'OCTOPUS','dash':'CORGI','kiko':'SCHOOL KID','kite':'MANTA RAY',
        'guest_fox':'FOX COURIER','guest_bulk':'RESCUE ROBOT','guest_pea':'PEA PILOT','guest_scarab':'BEETLE',
        'guest_iris':'HARE','guest_cabinet':'ARCADE','guest_moss':'DRAGON','guest_nova':'PILOT'}
NOTES={
    'sol':'Watch the stock slide past the chest plate as the rifle comes up. The hands stay on the grip and rail.',
    'sumi':'Two of the eight arms curl around the SMG. Follow the support arm as it lets go, reaches the magazine and curls back.',
    'dash':'The front and rear paw pairs land at different times. A side mount follows the chest so the paws can keep their stride.',
    'kiko':'The eyes close over moving corneas. The right shoulder follows the turn, giving the stock room to clear the sleeve.',
    'kite':'The fins continue to bank while the mount under the belly tilts to keep the long barrel clear.',
    'guest_fox':'The jaw, ears and coat move with the neck. Check the fur at the collar during the head turn.',
    'guest_pea':'The head stays upright over a short body through the victory motion. Try the damage calculator to inspect the two target areas.',
    'guest_bulk':'A long reaching arm and a very broad chest put the hands close to their maximum reach. The support hand can slide along the rail.',
    'guest_moss':'Look along the back as the curve travels from the shoulders to the tail. The head can turn independently.',
    'guest_cabinet':'The whole cabinet banks into the turn while a pivot on the side supports the SMG.',
    'guest_iris':'Follow the ears during the run and the head turn. The bends at the tips have a longer arc than the movement at the base.',
    'guest_nova':'Watch the eyelids, the lip corners and the lower jaw as the smile opens. These joints follow a close-up filmed on Sabin.',
    'guest_scarab':'Follow the six feet as the alternating sets of three take the weight of the shell.'}

def chapters(sheet):
    cast=[]
    for i,r in enumerate(sheet):
        key=r['actor']
        if not cast or cast[-1]['key']!=key:
            guest=key.startswith('guest_')
            src=REPORTS/'Live'/key[6:] if guest else REPORTS
            meta=read(src/'bundle.json' if guest else src/'Bundles'/(key+'.json'))
            sha=digest(ROOT/'Content/Wardrobe'/(key+'.pns'))
            if guest:
                cat=read(src/'catalog.json')
                assert cat['sha256']==sha and cat['bundle']==meta['sha256']
                title=next(line.split('\t')[1] for line in (ROOT/'Content/Wardrobe/Samples.pnt').read_text().splitlines()
                           if line.startswith(key+'\t'))
            else:
                title=meta['title']
                assert sha==meta['sha256']
            assert key in LABELS and not meta['fallback'] and len(meta['tracks'])==51
            item=dict(key=key,order=len(cast)+1,name=title,role=LABELS[key],note=NOTES[key],
                      bones=meta['bones'],tracks=len(meta['tracks']),bundle=sha,frame=r['frame'],frames=0,shots=[])
            cast.append(item)
        track=meta['tracks'][r['clip']]
        item['shots'].append(dict(title=r['tag'],clip=r['clip'],frame=r['frame'],frames=r['count'],
                                  source=track['take'],sha256=track['digest'],speed=r['speed']))
        item['frames']+=r['count']
    return cast

def lettering(im,x,y,word,size,tint=WHITE,anchor="ls",font="BarlowCondensed-ExtraBold",slant=0):
    face=ImageFont.truetype(str(FONTS/(font+'.ttf')),size)
    if slant:
        l,t,r,b=face.getbbox(word,anchor=anchor)
        width=r-l+2*size
        height=b-t+2*size
        layer=Image.new('RGBA',(width,height))
        ImageDraw.Draw(layer).text((size-l,size-t),word,anchor=anchor,font=face,fill=tint)
        layer=layer.transform(layer.size,Image.Transform.AFFINE,(1,slant,-slant*(size-t),0,1,0),Image.Resampling.BICUBIC)
        im.alpha_composite(layer,(round(x+l-size),round(y+t-size)))
    else:ImageDraw.Draw(im).text((x,y),word,font=face,fill=tint,anchor=anchor)

def caption(ch):
    size=(862,278)
    layer=Image.new('RGBA',size)
    x=74
    name=ch['name'].upper()
    points=108
    face=lambda s:ImageFont.truetype(str(FONTS/'BarlowCondensed-ExtraBold.ttf'),s)
    while face(points).getlength(name)>657:points-=1
    length=face(points).getlength(name)
    draw=ImageDraw.Draw(layer)
    def banner(x,y,w,h,color):draw.polygon(((x+6,y),(x+6+w,y),(x+w,y+h),(x,y+h)),color)
    # The same forward rake as the in-game wordmark.
    banner(x,46,51,35,LIME)
    lettering(layer,x+28,64,f"{ch['order']:02d}",26,INK,"mm",slant=.148)
    text=ch['role'] if ch['role']!=name else 'EXPLORER'
    banner(x+54,46,face(25).getlength(text)+30,35,INK)
    lettering(layer,x+70,64,text,25,WHITE,"lm",slant=.148)
    for n,c in ((6,INK),(0,WHITE)):
        lettering(layer,x-4-n//2,175+n,name,points,c,slant=.149)
    sh=Image.new('RGBA',size,INK)
    sh.putalpha(layer.getchannel('A').filter(ImageFilter.GaussianBlur(11)))
    sh.alpha_composite(layer)
    return sh

def closing():
    layer=Image.new('RGBA',(687,371))
    brand=Image.open(ROOT/'Content/Ink/Wordmark.png').convert('RGBA')
    brand.thumbnail((627,328),Image.Resampling.LANCZOS)
    layer.alpha_composite(brand,((layer.width-brand.width)//2,0))
    lettering(layer,330,347,'WIN THE MATCH. KEEP THE SKIN.',35,WHITE,'mm',slant=.13)
    return layer

def signature():
    logo=Image.open(ROOT/'Content/Ink/Brand.png').convert('RGBA')
    logo.thumbnail((86,86),Image.Resampling.LANCZOS)
    return logo

def ease(f):
    x=min(1.,max(0.,f))
    return x*x*(3.-2.*x)

class Graphics:
    def __init__(self,cast):
        self.cast=cast
        self.cards={s['key']:caption(s) for s in cast}
        self.mark=signature()
        self.end=closing()

    @staticmethod
    def place(im,layer,x,y,w):
        if w<=.001:return
        x=round(x)
        y=round(y)
        assert 0<=x<=WIDTH-layer.width and 0<=y<=HEIGHT-layer.height
        a=layer.getchannel('A')
        if w<.999:a=a.point(lambda x:x*w)
        im.paste(layer,(x,y),a)

    def draw(self,im,idx):
        ch=next(i for i in self.cast if i['frame']<=idx<i['frame']+i['frames'])
        n=idx-ch['frame']
        remaining=sum(s['frames'] for s in self.cast)-idx
        into=ease(n/12.)
        length=85 if ch['frames']>128 else 101
        away=ease((length-n)/14.)
        self.place(im,self.cards[ch['key']],21*into,HEIGHT-284+5*(1.-into),into*away)
        self.place(im,self.mark,WIDTH-152,58,.96*ease((remaining-101.)/21.))
        self.place(im,self.end,38,321, ease((106.-remaining)/33.)*ease(remaining/11.))
        return im

def stills(src,sheet,cast):
    out=SRC/'TitleStudy'
    out.mkdir(exist_ok=True)
    graphics=Graphics(cast)
    for i,ch in enumerate(cast):
        j=next(j for j,c in enumerate(sheet) if c['frame']==ch['frame'])
        im=Image.open(src/f'{j*3+1:06d}.png').convert('RGB').resize((WIDTH,HEIGHT),Image.Resampling.LANCZOS)
        graphics.draw(im,ch['frame']+sheet[j]['count']//2).save(out/f'{i:02d}.jpg',quality=94)
    im=Image.open(src/f'{3*len(sheet)-2:06d}.png').convert('RGB').resize((WIDTH,HEIGHT),Image.Resampling.LANCZOS)
    graphics.draw(im,sum(q['count'] for q in sheet)-64).save(out/'99.jpg',quality=94)

def getinfo(f):
    return json.loads(subprocess.check_output(['ffprobe','-v','error','-of','json','-show_streams','-show_chapters',str(f)]))

def valid(f,count):
    d=getinfo(f)
    v,=[x for x in d['streams'] if x['codec_type']=='video']
    assert (int(v['nb_frames']),v['width'],v['height'],v['r_frame_rate'])==(count,WIDTH,HEIGHT,'60/1')
    return d

def master(take,sheet,cast):
    from underscoring import compose
    events=compose(sheet)
    src=SRC/(take+'.mp4')
    assert read(SRC/(take+'.json'))==sheet,'Re-record the current cue list'
    total=sum(q['count'] for q in sheet)
    valid(src,total)
    metadata=';FFMETADATA1\ntitle=PromptKnight • First cast\nartist=PromptKnight\n'
    for item in cast:
        metadata+='[CHAPTER]\nTIMEBASE=1/60\nSTART={}\nEND={}\ntitle={}\n'.format(
            item['frame'],item['frame']+item['frames'],item['name'])
    chapters=SRC/(take+'.chapters')
    chapters.write_text(metadata,encoding='utf8')
    graphics=Graphics(cast)
    cmd=['ffmpeg','-hide_banner','-loglevel','error','-threads','4','-y']
    target=VIDEO.with_suffix('.part.mp4')
    encode=cmd+['-f','rawvideo','-video_size',f'{WIDTH}x{HEIGHT}','-pixel_format','rgb24',
            '-framerate','60','-i','-', '-i', str(events.with_suffix('.wav')), '-i',str(chapters),
            '-map','0:v:0','-map','1:a:0','-map_metadata','2','-map_chapters','2',
            '-c:v','libx264','-pix_fmt','yuv420p','-crf','15','-threads','5','-preset','medium',
            '-g','30','-force_key_frames',','.join(str(round(q['frame']/60.,6)) for q in sheet),
            '-c:a','aac','-b:a','248k','-movflags','+faststart',str(target)]
    with subprocess.Popen(cmd+['-i',str(src),'-f','rawvideo','-pix_fmt','rgb24','-threads','3','-'],stdout=subprocess.PIPE) as dec:
        with subprocess.Popen(encode,stdin=subprocess.PIPE) as enc:
            for i in range(total):
                pixels=dec.stdout.read(WIDTH*HEIGHT*3)
                im=Image.frombytes('RGB',(WIDTH,HEIGHT),pixels)
                graphics.draw(im,i)
                if i==32:im.save(PROOF/'Performance/Opening.jpg',quality=96,subsampling=0)
                enc.stdin.write(im.tobytes())
                if i%384==0:print('Frame',i,flush=True)
            enc.stdin.close()
            assert dec.stdout.read(1)==b''
            assert not enc.wait() and not dec.wait()
    info=valid(target,total)
    a,=[x for x in info['streams'] if x['codec_type']=='audio']
    assert abs(float(a['duration'])-total/60)<.019 and a['channels']==2
    assert len(info['chapters'])==len(cast) and all(
        ch['tags']['title']==row['name'] and abs(float(ch['start_time'])-row['frame']/60.)<.001
        for ch,row in zip(info['chapters'],cast))
    target.replace(VIDEO)
    receipt=dict(width=WIDTH,height=HEIGHT,hz=60,frames=total,cast=cast,cuts=sheet,
                 sha256=digest(VIDEO),raw=digest(src),score=read(events),mix=digest(events.with_suffix('.wav')))
    (REPORTS/'Debut.json').write_text(json.dumps(receipt,indent=2,ensure_ascii=False)+'\n')
    print('Mastered',VIDEO,round(VIDEO.stat().st_size/1e6,1),'MB')

def remix(sheet,cast):
    """Update only the score and transients, retaining every H.264 frame."""
    from underscoring import compose
    ledger=REPORTS/'Debut.json'
    receipt=read(ledger)
    assert receipt['cuts']==sheet and receipt['cast']==cast and receipt['sha256']==digest(VIDEO)
    target=VIDEO.with_suffix('.remix.mp4')
    events=compose(sheet)
    wav=events.with_suffix('.wav')
    ff=['ffmpeg','-hide_banner','-loglevel','error','-y']
    subprocess.run(ff+['-i',str(VIDEO),'-i',str(wav),'-map','0:v:0','-map','1:a:0','-map_metadata','0',
         '-map_chapters','0','-c:v','copy','-c:a','aac','-b:a','248k','-movflags','+faststart',str(target)],check=True)
    def track(file):
        return subprocess.check_output(ff+['-i',str(file),'-map','0:v:0','-c','copy','-f','hash','-hash','sha256','-'])
    assert track(VIDEO)==track(target)
    probe=valid(target,receipt['frames'])
    assert len(probe['chapters'])==len(cast) and all(
        row['name']==ch['tags']['title'] and abs(float(ch['start_time'])-row['frame']/60.)<.001
        for row,ch in zip(cast,probe['chapters']))
    target.replace(VIDEO)
    receipt.update(sha256=digest(VIDEO),score=read(events),mix=digest(wav))
    ledger.write_text(json.dumps(receipt,indent=2,ensure_ascii=False)+'\n')
    print('Replaced soundtrack, picture verified',receipt['sha256'][:16])

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('take')
    p.add_argument('--stills',action='store_true')
    p.add_argument('--remix',action='store_true')
    args=p.parse_args()
    sheet=plan()
    cast=chapters(sheet)
    if args.stills:stills(SRC/args.take,sheet,cast)
    elif args.remix:remix(sheet,cast)
    else:master(args.take,sheet,cast)
