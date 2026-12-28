"""Write the closeup cameras for the -NightStillLife equipment survey."""
from pathlib import Path
import math
import csv


# Positions and aim in cm relative to each model's origin.
SHOTS={
    'buggy':[
        ('front',(502,-538,232),(14,0,88),48),
        ('quarter',(-482,405,286),(-21,0,97),56),
        ('runner',(56,574,152),(5,0,94),52),
        ('nose',(369,148,155),(143,0,82),54),
        ('fender',(296,-235,144),(125,-75,102),47),
        ('tread',(177,220,58),(126,88,41),48),
        ('lamp',(287,-125,83),(144,-60,90),41),
        ('dash',(-49,14,194),(73,0,120),59),
        ('wheel',(-38,-70,165),(43,0,122),44),
        ('boot',(-318,43,160),(-129,0,95),54),
        ('seat',(124,-178,195),(-36,0,100),55),
        ('guard',(-106,-279,200),(-58,0,137),53)],
    'maul':[
        ('shell',(22,-72,86),(0,0,65),47),
        ('hammer',(90,-138,61),(0,0,32),61),
        ('head',(-74,-35,70),(-14,0,65),39),
        ('jewel',(-10,-57,70),(0,0,65),41),
        ('crown',(24,46,105),(0,0,72),43),
        ('grip',(45,-43,18),(0,0,22),55),
        ('butt',(-27,25,6),(0,0,-5),42),
        ('collar',(20,51,43),(0,0,45),49)],
    'coffer':[
        ('closed',(212,-125,98),(0,0,46),49),
        ('edge',(84,178,64),(0,0,43),52),
        ('wheel',(142,6,40),(42,0,33),43),
        ('shell',(-102,106,177),(0,0,64),51),
        ('gold',(117,-75,118),(16,-4,61),48),
        ('handle',(73,147,88),(4,48,49),46),
        ('lock',(135,-50,61),(42,0,33),40)],
    'open':[
        ('full',(218,-118,142),(0,0,60),54),
        ('shell',(152,71,123),(-22,0,88),55),
        ('inside',(84,-56,134),(0,0,50),53),
        ('lamps',(61,-158,70),(0,-8,49),56),
        ('back',(-267,51,153),(-23,0,74),50)]
}


# Same in-game pickups, paused at the mid-point of the hover. Frame them
# from eye level, just off the player's right shoulder and below the lid.
GOODS={
    group:[
        ('face',(123,-23,66),(0,0,50),51),
        ('turn',(91,89,82),(0,0,50),49),
        ('reverse',(-103,-67,61),(0,0,50),50),
        ('top',(65,-52,143),(0,0,50),53),
        ('seal',(64,-23,94),(0,0,64),41),
        ('edge',(18,119,73),(0,0,50),51)]
    for group in ('tonic','armor','ammo')
}


def write(path,groups=SHOTS):
    path.parent.mkdir(exist_ok=True,parents=True)
    with path.open('w') as out:
        rows=csv.writer(out,lineterminator='\n')
        for group,shots in groups.items():
            for name,eye,target,fov in shots:
                x,y,z=[b-a for b,a in zip(target,eye)]
                pitch=math.degrees(math.atan2(z,math.hypot(x,y)))
                yaw=math.degrees(math.atan2(y,x))
                rows.writerow([group+'_'+name,*eye,round(pitch,5),round(yaw,5),fov,'water'])


# Walk the game clock through the moving lid. Each shot receives the
# same strikes, flare and spring timing as the real game object.
def opening(folder):
    for name, eye, target, fov in [
        ('quarter', (246, -143, 141), (0, 0, 62), 53),
        ('brace', (14, 226, 97), (-18, 34, 65), 52),
        ('hinges', (-243, -69, 117), (-30, -2, 60), 55),
    ]:
        closed = [(f'wait{i:03}', eye, target, fov) for i in range(18)]
        moving = [(f'{round(1000*i/60):04}', eye, target, fov) for i in range(126)]
        write(folder/f'latch_{name}.csv', {'coffer': closed, 'hinge': moving})


if __name__=='__main__':
    folder=Path(__file__).resolve().parents[2]/'Saved/Views'
    write(folder/'objects.csv')
    write(folder/'goods.csv',GOODS)
    opening(folder)
