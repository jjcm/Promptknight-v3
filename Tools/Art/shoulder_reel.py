"""Replay matched 60 Hz camera approaches in Unreal. Label actual camera displacement."""
from pathlib import Path
import json

import numpy as np
from PIL import Image, ImageDraw
from ledge_reel import FOG, WHITE, PROOF, ROOT, ground, label
from outcrop_reel import TINTS, LEFT, SIZE, make

TAKES = (
    ('wallspawn', 'Kiko   /   Aiming beside a wall', 0, 77, 7, 'Watch the yellow sleeve as Kiko raises the rifle.'),
    ('lagoon', 'Coral Pearl   /   Landing behind a rail', 308, 408, 381, 'Watch the tentacles as the camera clears the timber.'),
)
STAGES = (('317k', '0.3.17'), ('318c', '0.3.18'))
NOTES = []


def render(scene):
    root, title, start, stop, check, note = TAKES[scene]
    plate=Image.new('RGB',SIZE,'#0b1227')
    plate.paste(ground(title),(0,0))
    pen=ImageDraw.Draw(plate)
    label(pen,1882,48,'QUARTER SPEED',24,FOG,'bold','rm')
    label(pen,38,884,note,25,WHITE,'regular')
    label(pen,1882,884,'Same run, aim and lens   /   60 Hz',23,FOG,'regular','rm')
    fields=[]
    mark=dict(study=title,start=start,end=stop,tracks={})
    for (key,build),x,ink in zip(STAGES,LEFT,TINTS,strict=True):
        base=ROOT/'Saved/Shots'/(root+key)
        data=np.loadtxt(base/'travel.csv',delimiter=',',skiprows=1)
        assert len(data)>stop and len(list(base.glob('f??????.png')))==len(data)-1
        if fields:
            assert (data[:,[0,1,2,3,4,27]]==fields[0][1][:,[0,1,2,3,4,27]]).all()
        assert not data[:,9].any()
        step=np.linalg.norm(np.diff(data[:,10:13],axis=0,prepend=data[0:1,10:13]),axis=1)
        local=step[start:stop+1]
        mark['tracks'][build]=dict(peakCm=round(float(local.max()),3),perStepCm=np.round(local,3).tolist())
        fields.append((base,data,step))
        pen.rounded_rectangle((x,94,x+912,838),20,'#18294b')
        pen.ellipse((x+24,119,x+37,132),fill=ink)
        label(pen,x+51,126,build,28,ink)
        label(pen,x+888,126,'UNREAL ENGINE',21,FOG,'regular','rm')
        label(pen,x+24,708,'Camera travel per frame',25,WHITE,'regular')
        label(pen,x+888,708,f'Peak   {local.max():.1f} cm',25,ink,'bold','rm')
        assert local.max()<64
        for h in (15,30,45,60):
            pen.line((x+28,812-h*1.18,x+884,812-h*1.18),fill='#293c60',width=1)
        for i,v in enumerate(local):
            px=x+28+856*i/(len(local)-1)
            pen.line((px,812-v*1.18,px,812),fill=ink,width=5)
    NOTES.append(mark)
    for i in range(start,stop+1):
        page=plate.copy()
        draw=ImageDraw.Draw(page)
        for (folder,_,travel),x in zip(fields,LEFT,strict=True):
            with Image.open(folder/f'f{i:06d}.png') as frame:
                assert frame.size==(960,540)
                page.paste(frame.convert('RGB').resize((912,513),Image.Resampling.LANCZOS),(x,158))
            px=x+28+856*(i-start)/(stop-start)
            draw.line((px,732,px,821),fill=WHITE,width=3)
            py=812-1.18*travel[i]
            draw.ellipse((px-5,py-5,px+5,py+5),fill=WHITE)
        if i==check:
            page.save(PROOF/'Motors'/(root.capitalize()+'.jpg'),quality=94)
        yield page,2


if __name__=='__main__':
    make(PROOF/'Motors'/'Shoulder.mp4',render,len(TAKES))
    (PROOF/'Validation/Island'/'Shoulder318.json').write_text(json.dumps(dict(
        method="Unreal at 60 Hz, identical XYZ position and aim pitch per tick. World-space camera travel in cm includes the player's own motion. Traces use the indicated frame numbers.",
        takes=NOTES),indent=2)+'\n')
