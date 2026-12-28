"""Compare rendered wall runs, then publish reproducible sightline counts.

First collect the three layouts with the same -NightEaves options, and
a pair of single route runs with -NightDriveYaw=87 and screenshots at 190.
A standard run preserves 36 historical orbits. Use -NightWideEaves for 72.
"""
import argparse
import json
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from eaves import ROOT, summary, source

SAVED=ROOT/'Saved'
PROOF=ROOT/'Proof'

def verify(tag,chairs):
    log=(SAVED/f'{tag}.log').read_text(errors='replace')
    data=source(tag)
    assert '-nullrhi' not in log.lower() and 'Night roof review' in log and '-NightHz=60' in log
    assert len(data)==9
    for line,a in data.items():
        assert a.shape[2]==chairs
        assert np.all(a[:,:,:,0]==np.arange(a.shape[0])[:,None,None])
        assert np.all(a[:,:,:,0:4]==a[:,:1,:1,0:4])
        assert np.all(a[:,:,:,6]==np.arange(chairs))
        assert np.allclose(a[:,0,0,1],a[:,0,0,0]/60.,atol=.0001)
    return data

def plate(tags):
    frame=190
    captures=[SAVED/'Shots'/tag for tag in tags]
    rows=[np.genfromtxt(d/'travel.csv',delimiter=',',names=True)[frame] for d in captures]
    for k in ('frame','seconds','x','y','z','motor','yaw','heading','station','integrity'):
        assert rows[0][k]==rows[1][k],k
    assert rows[0]['frame']==frame
    assert abs(rows[0]['heading']-rows[0]['yaw']-87)<.001
    canvas=Image.new('RGB',(2592,816),'#121525')
    d=ImageDraw.Draw(canvas)
    def font(size,bold):
        name='Arial Bold.ttf' if bold else 'Arial.ttf'
        return ImageFont.truetype('/System/Library/Fonts/Supplemental/'+name,size)
    for i,(folder,title) in enumerate(zip(captures,['Before','With roof clearance'])):
        im=Image.open(folder/f'f{frame:06d}.png').convert('RGB')
        assert im.size==(1280,720)
        x=10+1292*i
        canvas.paste(im,(x,86))
        d.text((x+18,45),title,fill='#fbfcff',font=font(38,True),anchor='lm')
        caption=f"Beacon Hill    /    {rows[i]['motor']*.036:.0f} km/h    /    87° side view"
        d.text((x+1254,45),caption,fill='#ffcf6c',font=font(29,False),anchor='rm')
    canvas.save(PROOF/'Motors/Lintel.jpg',quality=95,subsampling=0)
    return dict(scene='Beacon Hill',route='w111b1',frame=frame,hz=60,yaw=87,
                speedKmh=round(.036*float(rows[0]['motor']),2),path='Motors/Lintel.jpg')

def report(args):
    before=verify(args.earlier,4)
    tested={n:verify(args.current+str(n),n) for n in (1,2,4)}
    for data in tested.values():
        assert data.keys()==before.keys()
        for lane,a in data.items():
            assert np.array_equal(a[0,:36,0,4:6],before[lane][0,:,0,4:6])
    paired={k:v[:,:36] for k,v in tested[4].items()}
    for lane in before:
        assert np.array_equal(before[lane][:,:,:,:7],paired[lane][:,:,:,:7]),lane
    labels={1:'Dune Buggy',2:'Tide Runner',4:'Reef Rover'}
    result=dict(
        method='Nine drives into buildings at 60 Hz in Unreal. The same car and damage state feed independent camera springs. The reference view is 16 by 9. The baseline and matched Rover use identical trajectories, seat IDs, input angles and frame times.',
        visibility='Six points per seat, three each across the head and torso. Check the view frustum and both sides of actual standing architectural triangles, including decorative trim. Debris, particles, other riders, loose props and the vehicle itself are excluded.',
        definitions=dict(fullyOut='All six points outside frame',noneClear='No point both on screen and clear of architecture',trimBlocked='One or more on-screen points blocked by architecture',seatsClipped='One or more points outside frame',noHead='No visible head sample',cameraNear='Lens within 54 cm of the seat reference',jumpsOver1m='Camera moved more than 100 cm relative to the car in a frame',pitchOver10='Pitch changed more than 10 degrees in a frame'),
        reference=dict(prior=summary(before)['overall'],matched=summary(paired)['overall']),
        vehicles={labels[n]:summary(tested[n]) for n in labels},
        total=summary({(n,k):a for n,data in tested.items() for k,a in data.items()})['overall'],
        orbits=next(iter(tested[4].values()))[0,:,0,4:6].astype(int).tolist(),
        captures=dict(earlier=args.earlier,current=args.current,stills=args.stills))
    print(result['reference'],result['total'])
    if args.publish:
        assert args.stills
        result['still']=plate(args.stills)
        dest=PROOF/'Validation/Island/Eaves322.json'
        dest.write_text(json.dumps(result,indent=2)+'\n')

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('earlier')
    ap.add_argument('current')
    ap.add_argument('--stills',nargs=2)
    ap.add_argument('--publish',action='store_true')
    report(ap.parse_args())
