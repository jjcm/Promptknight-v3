"""Unreal cue sheet for the first local cast. House Lights plays at 112.5 BPM."""
from pathlib import Path
import json,argparse
from night_bundle import bundle
from measure import ROOT

def plan():
    result=[]
    take={}
    def cast(id):
        nonlocal take
        k,n,bones,tracks,eye,gaze,drives=bundle(ROOT/'Content/Wardrobe'/(id+'.pns'))
        assert k==id
        take=dict(actor=id,tracks=tracks)

    def cut(beats,clip,yaw,arc,zoom=1.,at=0.,view='',pitch=7.,speed=1.,x=0,y=0,tag=''):
        def key(name,value):
            return {name:value[0],'to_'+name:value[1]} if type(value)==tuple else {name:value}
        seconds,weapon,loop,_=take['tracks'][clip]
        view='clean'+view
        count=round(beats*32)
        assert count==beats*32 and 0<=at and (loop or at<seconds) and speed>0
        if not loop:assert at+(count-1)*speed/60.<=seconds+.001,(clip,seconds,at+(count-1)*speed/60.)
        point=sum(s['count'] for s in result)
        result.append(dict(actor=take['actor'],clip=clip,gun=max(0,weapon),at=at,angle=yaw,arc=arc,count=count,
                           speed=speed,**key('x',x),**key('y',y),**key('zoom',zoom),**key('pitch',pitch),
                           view=view,frame=point,beat=point/32,tag=tag))

    cast('sol')
    cut(2,'idle',40,-30,(1.23,1.08),.55,'face',pitch=(9,2),x=(116,68),tag='Plate armor')
    cut(4,'run',-12,-83,(1.08,1.14),.25,pitch=(8,2),x=(85,18),tag='Run')
    cut(2,'run',-95,-33,(.983,.924),.25+128/60.,'steps',pitch=4,x=(-22,-15),tag='Foot plant')
    cut(3,'reload',54,54,(.94,1.04),.012,'grip',pitch=(7,16),speed=.895,tag='Carbine')
    cut(3,'aim_rifle',88,-75,(1.25,1.09),.24,pitch=(11,3),tag='Sight line')
    cut(2,'fire_rifle',18,-23,1.04,0.,'grip',pitch=4,speed=.26,tag='Recoil',y=32)
    cast('sumi')
    cut(2,'idle',-27,39,(1.00,1.173),.215,'face',pitch=8,x=(125,84),tag='Eight arms')
    cut(4,'walk',9,87,(1.13,1.07),pitch=(9,22),x=(51,-10),tag='Walk')
    cut(2,'walk',95,41,1.,128/60.,'steps',pitch=(22,35),tag='Arm contact')
    cut(4,'reload_smg',121,-76,(.93,1.11),0,'grip',pitch=(12,5),speed=.678,tag='Compact SMG')
    cut(4,'carry_smg',57,-58,(1.14,1.02),.27,pitch=(8,2),tag='Moving grip')
    cast('dash')
    cut(2,'idle',34,-19,(.93,.963),3.113,'face',pitch=4,x=95,tag='Four paws')
    cut(2,'run',10,44,1.13,.02,pitch=(5,1),tag='Gallop')
    cut(2,'run',54,39,.879,.02+64/60.,'steps',pitch=3,tag='Footfall')
    cut(2,'run',93,44,1.08,.02+128/60.,pitch=(7,13),tag='Stride')
    cut(3,'reload_pistol',112,-65,(1.08,.97),0,'grip',pitch=7,speed=.91,tag='Pistol mount')
    cut(3,'carry_pistol',47,-60,(1.08,1.17),.22,pitch=(11,3),tag='Harness')
    cut(2,'jump',-54,-41,(1.13,1.08),.02,pitch=2,speed=.682,tag='Leap')
    cast('kiko')
    cut(2,'idle',26,-24,(1.38,1.28),.179,'face',pitch=(2,7),x=(155,99),tag='Expressions')
    cut(4,'sprint',-34,-71,(1.15,1.07),.11,pitch=(7,2),tag='Sprint')
    cut(2,'sprint',-105,-38,.933,.11+128/60.,'steps',pitch=5,tag='Foot plant')
    cut(4,'reload_shotgun',112,-66,(.887,.92),0,'grip',pitch=(18,6),speed=.869,tag='Shotgun')
    cut(2,'aim_shotgun',52,-45,1.19,.57,pitch=8,tag='Ready')
    cut(2,'fire_shotgun',-25,-46,.854,0,'grip',pitch=6,speed=.26,tag='Recoil')
    cast('guest_fox')
    cut(4,'idle',2,43,(.90,1.037),.52,'face',pitch=(5,9),x=(101,55),tag='Coat')
    cast('guest_pea')
    cut(4,'win',-48,54,(1.08,1.14),.415,pitch=(7,3),x=101,tag='Large head')
    cast('guest_bulk')
    cut(4,'carry_rifle',62,-37,(1.17,1.06),.05,pitch=(5,1),x=(69,107),tag='Broad chest')
    cast('guest_scarab')
    cut(4,'run',-9,-83,(.887,.86),.23,pitch=(7,12),x=(109,82),y=-17,tag='Six legs')
    cast('guest_moss')
    cut(4,'run',93,-74,(.985,.92),.07,pitch=(13,7),x=(11,72),tag='Spine wave')
    cast('guest_cabinet')
    cut(4,'carry_smg',-67,86,(1.02,1.18),.19,pitch=(4,11),x=(10,55),tag='Hover')
    cast('guest_iris')
    cut(2,'run',-67,38,(1.13,1.05),.13,pitch=(5,8),x=(76,61),tag='Ear spring')
    cut(2,'idle',-17,25,(.758,.802),2.1,'face',pitch=(7,2),x=(53,19),y=(145,163),tag='Ear tips')
    cast('guest_nova')
    cut(4,'win',-17,39,(1.255,1.442),.24,'face',pitch=(6,3),x=(115,29),y=(61,65),tag='Smile')
    cast('kite')
    cut(2,'idle',34,-36,(.93,1.12),1.168,'face',pitch=1,x=89,tag='Flight')
    cut(4,'sprint',-5,-97,(1.01,1.07),.105,pitch=(7,29),tag='Glide')
    cut(4,'reload_sniper',106,-58,(.878,.898),0,'grip',pitch=(6,1),x=(-30,-66),speed=.877,tag='Scoped rifle')
    cut(2,'carry_sniper',60,-37,1.08,.42,pitch=1,tag='Gimbal')
    cut(4,'win',21,-62,(1.07,.93),.28,pitch=(4,16),x=(0,224),tag='Victory')
    assert sum(s['count'] for s in result)==3584
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('dest',type=Path,default=ROOT/'Saved/Plates/Debut.json',nargs='?')
    f=p.parse_args().dest
    script=plan()
    f.parent.mkdir(exist_ok=True,parents=True)
    f.write_text(json.dumps(script,indent=2)+'\n')
    print(f,len(script),'shots',sum(r['count'] for r in script),'frames')
