"""Fit close-up cameras to the painted island and the UE fishing village survey.

Run both builds on the same terrain file. The local X axis points in the
direction each artifact faces. Compare the same view relative to the base
for artifacts resited after terrain work, and keep both anchors on record.
"""
import argparse
import hashlib
import json
from math import atan2, degrees, hypot, radians
import re
import numpy as np
from scipy.ndimage import map_coordinates
from shoreline import ROOT, HALF, CELL, atlas

saved=ROOT/'Saved'
source=ROOT/'Source'/'PromptsNight'
FIND='ferry luncheon clog urn beetle pomegranate tenant kite squeezebox whistle sleigh bottle helmet mill toad flower tide courier breeze'.split()
COAST='Clock Turtles Gulls Floats Kayak Clam Rowboat Ribs Carp Fleet Net'.split()
# horizontal distance, eye height, centre height, lens angle
SCALE=dict(clock=(397,226,161,52),turtles=(276,131,28,58),gulls=(365,229,200,59),
    floats=(427,199,16,60),kayak=(565,195,33,60),clam=(381,159,49,54),
    rowboat=(559,185,27,62),ribs=(1193,362,120,68),carp=(608,225,146,59),
    fleet=(596,260,20,58),net=(683,216,159,63))
DUNE=dict(tenant=(604,202,137,61),sleigh=(840,281,123,62),
    toad=(614,210,96,60),beetle=(639,239,107,60),
    flower=(557,167,110,59),tide=(550,167,92,59),breeze=(550,167,92,59))

def direction(deg):
    t=radians(deg)
    return np.array([np.cos(t),np.sin(t)])

def generate(tag,prior=False,mode='all'):
    ground=ROOT/'Content/Archipelago/Lantern.pni'
    _,land=atlas(ground)
    def height(p):
        uv=(p[::-1]*.01+HALF)/CELL
        return map_coordinates(land['z'],uv[:,None],order=1,mode='nearest',output=float)[0]
    notes=dict(map=hashlib.sha256(ground.read_bytes()).hexdigest(),sites={})
    lines=[]
    def compose(name,xy,bearing,shots,scale):
        z=height(xy)
        def vec(p):return [round(float(v),2) for v in p]
        record=dict(base=vec([*xy,z]),bearing=round(bearing,3),views={})
        notes['sites'][name]=record
        distance,h,mark,fov=scale
        for field,turn,far,rise,focal in shots:
            label='coast_'+name+'_'+field
            eye=xy+direction(bearing+turn)*distance*far
            elev=max(z+h+rise,height(eye)+94)
            aim=xy-eye
            angle=degrees(atan2(aim[1],aim[0]))
            pitch=degrees(atan2(z+mark-elev,np.linalg.norm(aim)))
            pose=vec([*eye,elev,pitch,angle,fov+focal])
            lines.append(','.join([label,*map(str,pose),'water']))
            record['views'][field]=pose
    if mode!='coast':
        base= saved/'QA/Stage034/Source/PromptsNight/NightDrifts.inl' if prior else source/'NightDrifts.inl'
        for name,a in zip(FIND,re.findall(r'\{([-\d,]+)\}',base.read_text())):
            r,v,x,y,yaw=map(int,a.split(','))
            compose(name,np.array([x,y]),yaw,[('face',0,1,0,0),('turn',39,.97,94,0)],
                DUNE.get(name,(753,231,120,61)))
    if mode!='finds':
        plans=(source/'NightCove.cpp').read_text()
        report=(saved/(tag+'.log')).read_text(errors='replace')
        for name in COAST:
            pattern=r'\{TEXT\("'+name+r'"\),\{[^}]+\},\d+,(\d+),(\d+),'
            long,deep=map(float,re.search(pattern,plans).groups())
            raw=re.findall(r'\b'+name+r',(-?\d+),(-?\d+),185,[-\d.]+,([-\d.]+),78',report)
            assert raw and len(set(raw))==1, (name,tag,raw)
            x,y,angle=map(float,raw[0])
            xy=np.array([x,y])+direction(angle)*hypot(deep+230,long*.7+150)
            basis=angle-degrees(atan2(long*.7+150,deep+230))
            forward,side=direction(basis),direction(basis+90)
            shift=dict(Turtles=(-246,-158),Kayak=(12,-20),Net=(51,0),Gulls=(46,0))
            ahead,right=shift.get(name,(0,0))
            anchor=xy+forward*ahead+side*right
            shots=[('face',0,1,0,0),('turn',-68,.97,79,0)]
            if name=='Turtles':shots=[('face',-1,1.04,13,0),('turn',51,1.19,34,0)]
            if name=='Gulls':shots=[('face',21,.9,0,0),('turn',76,.71,56,0)]
            compose(name.lower(),anchor,angle+180,shots,SCALE[name.lower()])
    base='littoralref' if prior else 'littoral'
    directory=saved/'Views'
    directory.mkdir(parents=True,exist_ok=True)
    (directory/(base+'.csv')).write_text('\n'.join(lines)+'\n')
    (directory/(base+'.json')).write_text(json.dumps(notes,indent=2)+'\n')
    print(base,len(lines),'views')

# Every camera is relative to the subject's centre so that a moved piece
# keeps the same scale. The two additional pieces have no prior model here.
NOTES={
    'ferry':('Turtle ferry','Trace the edge of the shell and the curved rails of the little passenger cabin.'),
    'luncheon':('Picnic parcel','Inspect the knotted cloth, the corners of the wrapping and the small rice ball.'),
    'clog':('Flower shoe','Look along the rolled toe and the flower stems inside the shoe.'),
    'urn':('Spilled urn','Follow the handles and the gold rings around the overturned jar.'),
    'beetle':('Clockwork beetle','Compare the reflections over the painted carapace and the windup key.'),
    'pomegranate':('Pomegranate','Check the outline of the rind and the seeds inside the cut fruit.'),
    'tenant':('Cactus planter','The dune used to swallow one side. Compare the new footing, the painted lip and the ribs on the cactus.'),
    'kite':('Owl kite','Inspect the painted eyes and the curves running out to the wings.'),
    'squeezebox':('Squeezebox','Follow the ends of the pleats into the round corners of the instrument.'),
    'whistle':('Bird whistle','Compare the bird’s beak and the painted sweep of its wing.'),
    'sleigh':('Glass sleigh','Check the curled runners and the cluster of crystals in the sleigh.'),
    'bottle':('Fish in a bottle','Inspect the shoulder, the stopper and the fish on its side.'),
    'helmet':('Diving helmet','Look around the porthole, the rim of the helmet and the hose.'),
    'mill':('Salt mill','Compare the rounded cap and the rigging above the wall.'),
    'toad':('Marsh toad','Inspect the eyes, cheeks and glowing mouth.'),
    'clock':('Sun dial','Follow the ring of the dial and the ends of its little rays.'),
    'turtles':('Turtle nesting beach','Compare the adult shell, fins and tiny hatchlings in the sand.'),
    'gulls':('The gull posts','Look across the backs of the gulls and the line of their wings.'),
    'floats':('Glass floats','Trace the knots and their shadows around the glass spheres.'),
    'kayak':('Ice kayak','Follow the rim of the cockpit and the taper of the hull.'),
    'clam':('Winter pearl','Compare the folds of the open shell with the pearl inside.'),
    'rowboat':('Grassland skiff','Look at the curve of the red gunwale and the planks near the bow.'),
    'ribs':('Wreck frame','Check the timber ribs and the keel where the ship meets the shore.'),
    'carp':('Carp figurehead','Compare the carp’s head, the fins and the curling wave at its base.'),
    'fleet':('Lantern pool','Follow the bows of the little boats around the pond.'),
    'net':('Fishing lift','Look at the frame and the ropes supporting the net.'),
}

def album(reference,current,jobs,groups):
    after,before=(json.loads((saved/'Views'/(a+'.json')).read_text()) for a in ('littoral','littoralref'))
    assert after['map']==before['map']
    for name,(title,note) in NOTES.items():
        old=before['sites'][name]
        new=after['sites'][name]
        moved=old['base']!=new['base']
        if moved:
            note+=' The two cameras follow the model at its original and revised sites.'
        else:assert old==new
        group=dict(name=title,notes=note,kind=-4 if name in FIND else -5,edition=0,
                   views=[],geometry=[],moved=moved)
        for field,label in [('face','From the trail' if name in FIND else 'From shore'),('turn','From the side')]:
            item='coast_'+name+'_'+field
            jobs.extend([(reference,item,'a'),(current,item,'b')])
            group['views'].append([item,label])
        groups.append(group)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('survey',help='Unreal -NightCheck -NightLandscape -NightCove -NightOut=TAG')
    parser.add_argument('--prior',action='store_true')
    parser.add_argument('--mode',choices=['all','coast','finds'],default='all')
    args=parser.parse_args()
    generate(args.survey,args.prior,args.mode)
