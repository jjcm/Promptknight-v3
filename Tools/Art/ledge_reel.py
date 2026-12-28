"""Cut a matched slow-motion study from Unreal's -NightShot=drive -NightShelf reels.

Use the same camera and clock on the archived and current game modules. The
only edits are static framing, captions and timing. All poses are rendered in
Unreal. There is one short hold on a real source frame in each chapter.
"""
import argparse
from dataclasses import dataclass, asdict
from functools import cache
from string import Template
import json
from pathlib import Path
import re
import subprocess
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
PROOF = ROOT/'Proof'
SAVE = ROOT/'Saved'
WIDTH, HEIGHT = 1920, 800
FPS, REPEAT, HOLD = 30, 2, 19
TINT = '#d9ff55'
ICE = '#79eafc'
PALE = '#c8b8ff'
WHITE = '#f3f7ff'
FOG = '#a4b9de'


@dataclass(frozen=True)
class Shot:
    take: str
    skin: str
    start: int
    mark: int
    end: int
    note: str
    # Fixed source area for both cameras, in fractional coordinates.
    framing: tuple = (.5, .5, 1.)

    def source(self, version):
        return self.take + version

    def rate(self):
        return 60

    def copies(self):
        assert (4*FPS) % self.rate() == 0
        return 4*FPS//self.rate()

    def verify(self):
        camera = []
        for version in ['old','new']:
            tag = self.source(version)
            log = (SAVE/(tag+'.log')).read_text(errors='replace')
            cmd = next(line for line in log.splitlines() if 'commandline=' in line)
            values = dict(re.findall(r' -(Res[XY]|Night\w+)=([^\s"]+)',cmd))
            assert '-NightShelf' in cmd and values['NightShot']=='drive' and int(values['NightHz'])==self.rate()
            assert self.skin in values['NightCast'].split('+')
            assert values.pop('NightOut')==tag and values['NightPhase']=='0'
            assert self.start<self.mark<self.end<int(values['NightFrames'])
            camera.append(values)
        assert camera[0]==camera[1], (camera,self.take)
        return camera[0]

    def file(self, version, frame):
        return SAVE/'Review'/self.source(version)/f'{self.skin}_drive_{frame:05}.png'

    def image(self, version, frame, camera):
        p = self.file(version, frame)
        x, y, span = self.framing
        with Image.open(p) as src:
            w, h = src.size
            assert (w,h)==(int(camera['ResX']),int(camera['ResY']))
            box = ((x-span/2)*w,(y-span/2)*h,(x+span/2)*w,(y+span/2)*h)
            assert min(box)>=-1.e-5 and box[2]<=w+1.e-5 and box[3]<=h+1.e-5
            box = (max(0,box[0]),max(0,box[1]),min(w,box[2]),min(h,box[3]))
            return src.convert('RGB').resize((912,513), Image.Resampling.LANCZOS, box=box)

    def index(self, camera, start, roster):
        return dict(**asdict(self),name=roster[self.skin]['name'],task=int(camera['NightScenario']),
                    in_frame=start,hold_frame=start+(self.mark-self.start)*self.copies(),
                    out_frame=start+(self.end+1-self.start)*self.copies()+HOLD)


SHOTS = [
    Shot('shell','guest_atlas',36,50,73,'Watch the heels of both hands as the fingers open across the edge.'),
    Shot('level','guest_saffron',35,51,69,'Follow the near wrist as the shoulder rises above the hand.'),
    Shot('heron','guest_iris',37,53,70,'Watch the thumb and fingers spread as the arms take weight.'),
    Shot('level','kiko',36,52,71,'Follow the sleeve from the catch to the push off the deck.'),
    Shot('surf','sumi',54,74,93,'Follow the tips of the tentacles as Sumi lands.',(.48,.42,.84)),
    Shot('surf','dash',54,74,93,'Watch the first paw step onto the platform.',(.48,.42,.84)),
    Shot('swell','guest_moss',64,85,103,'Watch the long tail catch up as the head moves forward.'),
    Shot('surf','guest_cider',54,74,93,'Follow the nearest arms where the old pose drops through the boards.',(.48,.42,.84)),
    Shot('strides','guest_saffron',54,74,93,'Watch the boots settle before the first running step.'),
]


@cache
def font(style, size):
    faces = dict(heavy='BarlowCondensed-ExtraBold',bold='Reef-Bold',regular='Reef-Medium')
    return ImageFont.truetype(ROOT/'Content/Type'/(faces[style]+'.ttf'), size)


def label(draw, x, y, value, size, color=WHITE, style='bold', anchor='lm'):
    f = font(style,size)
    draw.text((x,y),value,font=f,fill=color,anchor=anchor)
    return draw.textlength(value, font=f)


@cache
def ground(heading='Climb study'):
    base = Image.new('RGB',(WIDTH,HEIGHT),'#0c142c')
    d = ImageDraw.Draw(base)
    for y in range(HEIGHT):
        t = (1-y/HEIGHT)**3
        d.line((0,y,WIDTH-1,y),fill=(11+round(11*t),18+round(18*t),39+round(39*t)))
    mark = Image.open(ROOT/'Content/Ink/Brand.png').convert('RGBA')
    mark.thumbnail((65,65),Image.Resampling.LANCZOS)
    base.paste(mark,(39,16),mark)
    label(d,119,48,'PROMPTKNIGHT',36,WHITE,'heavy')
    d.line((347,33,347,62),fill='#4c5e86',width=2)
    label(d,371,48,heading.upper(),27,ICE)
    return base


def picture(shot,item,camera,n,frame,freeze,heading='Climb study',editions=('0.3.8','0.3.9'),total=len(SHOTS)):
    out = ground(heading).copy()
    d = ImageDraw.Draw(out)
    title = item['name'].upper()
    label(d,960,45,title,56,WHITE,'heavy','mm')
    ledge = item.get('caption') or {22:'1.02 m',23:'1.62 m',24:'2.30 m'}[item['task']]+' ledge'
    label(d,1708,48,ledge,28,FOG,'regular','rm')
    label(d,1881,48,f'{n+1:02}   /   {total:02}',29,WHITE,'bold','rm')
    for v,x,title,accent in [('old',36,editions[0],PALE),('new',972,editions[1],TINT)]:
        d.rounded_rectangle((x,94,x+912,660),20,'#192644')
        d.ellipse((x+21,115,x+34,128),fill=accent)
        label(d,x+49,121,'EARLIER' if v=='old' else 'UPDATED',24,accent)
        label(d,x+887,121,title,24,FOG,'bold','rm')
        out.paste(shot.image(v,frame,camera),(x,147))
    d.rounded_rectangle((36,689,211,743),13,'#253663')
    label(d,123,716,'HOLD' if freeze else '0.25×',30,TINT if freeze else WHITE,'bold','mm')
    assert label(d,235,716,shot.note,32,WHITE,'regular')<1394, shot.note
    label(d,1883,716,f'FRAME   {frame:03}',25,FOG,'bold','rm')
    gap = 10
    w = (1848-(total-1)*gap)/total
    for j in range(total):
        x = 36+(w+gap)*j
        d.rounded_rectangle((x,766,x+w,773),4,fill=ICE if j<n else '#2e3c5a')
        if j==n:
            f = (frame-shot.start+1)/(shot.end-shot.start+1)
            d.rounded_rectangle((x,766,x+w*f,773),4,fill=TINT)
    return out


def render(dest, only=None, *, shots=SHOTS, heading='Climb study', editions=('0.3.8','0.3.9')):
    dest.mkdir(exist_ok=True,parents=True)
    roster = json.loads((PROOF/'Sections/index.json').read_text())
    if only:
        for number in only:
            n = number-1
            take = shots[n]
            camera = take.verify()
            card = picture(take,take.index(camera,0,roster),camera,n,take.mark,True,heading,editions,len(shots))
            card.save(dest/f'grip{number}.jpg',quality=96)
        return
    path = dest/'Grip.mp4'
    temporary = path.with_suffix('.tmp.mp4')
    encoder = ['ffmpeg','-nostdin','-y','-loglevel','error','-f','rawvideo','-pix_fmt','rgb24',
               '-s',f'{WIDTH}x{HEIGHT}','-r',str(FPS),'-i','pipe:0','-an','-c:v','libx264',
               '-vf','scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p',
               '-colorspace','bt709','-color_primaries','bt709','-color_trc','bt709',
               '-g',str(FPS),'-crf','15','-threads','6','-preset','fast','-movflags','+faststart',
               '-metadata','title=PromptKnight • '+heading,str(temporary)]
    count = 0
    table = []
    with subprocess.Popen(encoder,stdin=subprocess.PIPE) as proc:
        for n,shot in enumerate(shots):
            camera = shot.verify()
            item = shot.index(camera,count,roster)
            table.append(item)
            print(item['name'],count,item['mark'],flush=True)
            for t in range(shot.start,shot.end+1):
                for freeze,copies in ((False,shot.copies()),(True,HOLD if t==shot.mark else 0)):
                    if not copies:
                        continue
                    pic = picture(shot,item,camera,n,t,freeze,heading,editions,len(shots))
                    if freeze:
                        pic.save(dest/f'Grip{n+1}.jpg',quality=95)
                    rgb = pic.tobytes()
                    for _ in range(copies):
                        proc.stdin.write(rgb)
                    count += copies
            assert count==item['out_frame']
        proc.stdin.close()
        assert proc.wait()==0
    frames = subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0','-show_entries',
                                      'stream=nb_frames','-of','csv=p=0',temporary],text=True)
    assert int(frames)==count
    temporary.replace(path)
    info=dict(fps=FPS,hold=HOLD,frames=count,shots=table)
    if all(s.rate()==60 for s in shots):
        info.update(source_fps=60,repeat=REPEAT)
    (dest/'Grip.json').write_text(json.dumps(info,indent=2,ensure_ascii=False)+'\n')
    print(path,count,round(count/FPS,2))


def page(items, *, title="Climb study", editions=("0.3.8", "0.3.9"), folder="Sections", number="nine",
         footnote="Both views use the same 60 fps clock. The yellow line marks contact.",
         numbers="""<p>For the <a href="Validation/GripStudy.json">grip test</a> we measure how close the surface of the hand gets to a patch on the ledge. The <a href="Validation/DeckExit.json">landing test</a> follows the whole skin through the first steps. A small clearance is normal while the character settles. Flying skins are excluded from the ground contact count. The interactive mesh inspector uses an earlier comparison pose so you can see the full change to the rig.</p>"""):
    raw = Path(__file__).with_name('climb.html').read_text()
    text = Template(raw).substitute(title=title, old=editions[0], new=editions[1], folder=folder,
                                    number=number, size=len(items), footnote=footnote, numbers=numbers)
    return text.replace('/*SHOTS*/', json.dumps(items, ensure_ascii=False))


def study(dest, images=True):
    # Sync with a single decoded image per frame. Pausing, seeking and
    # stepping work without two independent video clocks or a local server.
    root = dest/'Frames'
    root.mkdir(parents=True,exist_ok=True)
    info = json.loads((dest/'Grip.json').read_text())
    assert len(info['shots']) == len(SHOTS)
    for n,(item, shot) in enumerate(zip(info['shots'],SHOTS)):
        camera = shot.verify()
        assert item['skin']==shot.skin and item['mark']==shot.mark
        item['id'] = shot.skin.removeprefix('guest_') + ('-landing' if shot.take=='strides' else '')
        item['height'] = {22:'1.02',23:'1.62',24:'2.30'}[item['task']]
        item['event'] = 'Grip' if shot.mark<65 else 'Landing'
        for t in range(shot.start,shot.end+1):
            pair = root/f'{item["id"]}-{t}.webp'
            if images:
                row = Image.new('RGB',(1824,513))
                for i,v in enumerate(('old','new')):
                    row.paste(shot.image(v,t,camera),(912*i,0))
                row.save(pair,quality=91,method=4)
            assert pair.is_file()
        print(item['id'], shot.end+1-shot.start, flush=True)
    assert len(set(s['id'] for s in info['shots']))==len(SHOTS)
    (dest.parent/'Climb.html').write_text(page(info['shots']))


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dest',type=Path,default=PROOF/'Sections')
    parser.add_argument('--stills',type=int,nargs='+')
    parser.add_argument('--page',action='store_true')
    args = parser.parse_args()
    if not args.page:
        render(args.dest,args.stills)
    if not args.stills:
        study(args.dest,not args.page)
