"""Publish the two overlapping camera arcs for each of the playable rigs."""
from balance import HERE, CAST, samples
import json
import argparse

# movement clip, armed clip, azimuth, pitch & scale per shot
takes = dict(
    sol=('run', 'rifle', 85, 6, .99, 8, 1),
    sumi=('walk', 'smg', 85, 16, .95, 8, .97),
    dash=('sprint', 'shotgun', 85, 9, 1, 4, .994),
    kiko=('run', 'carry_sniper', 85, 7, .99, 7, 1),
    kite=('sprint', 'pistol', 85, 19, .92, 3, .95),
    guest_fox=('sprint', 'rifle', 89, 6, .93, 5, .94),
    guest_bulk=('run', 'aim_sniper', 69, 6, .96, 5, .84),
    guest_pea=('run', 'rifle', 85, 6, .984, 5, .93),
    guest_bolt=('run', 'rifle', 85, 6, .98, 5, .93),
    guest_tide=('run', 'rifle', 85, 10, .96, 5, .9),
    guest_scarab=('sprint', 'aim_shotgun', 80, 17, .93, 6, .92),
    guest_velvet=('walk', 'pistol', 77, 15, .97, 5, .96),
    guest_ice=('run', 'smg', 85, 8, .94, 4, .94),
    guest_mochi=('sprint', 'carry_rifle', 82, 9, .91, 8, .94),
    guest_cabinet=('sprint', 'aim_smg', 81, 5, .92, 5, .94),
    guest_viper=('walk', 'rifle', 78, 12, .9, 6, .88),
    guest_boba=('sprint', 'carry_sniper', 85, 17, .91, 7, .9),
    guest_moss=('run', 'shotgun', 90, 9, .91, 8, .89),
    guest_plum=('walk', 'aim_smg', 82, 10, .96, 5, .92),
    guest_swift=('sprint', 'rifle', 80, 14, .99, 8, 1),
    guest_pluto=('walk', 'carry_smg', 79, 10, .95, 7, .98),
    guest_tango=('run', 'aim_sniper', 72, 15, .93, 10, .93),
    guest_iris=('run', 'aim_pistol', 83, 7, .93, 6, .96),
    guest_nova=('sprint', 'aim_rifle', 78, 8, .98, 8, .99),
    guest_juno=('sprint', 'aim_smg', 76, 8, .95, 8, .98),
    guest_marin=('run', 'carry_shotgun', 81, 7, .96, 5, .93),
    guest_atlas=('sprint', 'aim_smg', 76, 8, .9, 6, .91),
    guest_delta=('run', 'aim_rifle', 83, 7, .91, 6, .92),
    guest_cider=('walk', 'carry_pistol', 84, 17, .92, 11, .91),
    guest_saffron=('run', 'aim_sniper', 82, 8, .99, 7, .91),
    guest_mango=('sprint', 'aim_shotgun', 83, 7, .975, 5, .96),
    guest_lagoon=('walk', 'smg', 85, 19, .92, 10, .91),
    guest_biscuit=('sprint', 'aim_pistol', 84, 16, .92, 7, .91),
    guest_shellseek=('run', 'smg', 81, 17, .94, 11, .9),
    guest_fiddle=('sprint', 'aim_smg', 80, 17, .93, 9, .92)
)

def plan(guests):
    shots=[]
    for actor in CAST + guests + [key+'_meshy' for key in CAST]:
        move,weapon,angle,pitch,zoom,second,fit=takes[actor.removesuffix('_meshy')]
        shots.extend([
            dict(actor=actor,view='zones',clip=move,at=0,count=162,angle=angle,arc=-68,pitch=pitch,zoom=zoom),
            dict(actor=actor,view='zones',clip=weapon,at=.53,count=194,angle=33,arc=58,pitch=second,zoom=fit),
        ])
    return shots

if __name__=='__main__':
    shots=plan(list(samples()))
    assert len(set(x['actor'] for x in shots))==len(shots)//2
    print(len(shots), 'camera setups,', sum(x['count'] for x in shots), 'frames')
    (HERE/'Areas.json').write_text(json.dumps(shots,indent=2)+'\n')
