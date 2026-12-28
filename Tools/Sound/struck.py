"""Impact colours for scenery, one mono voice per damaged group.

Run with the project's Python. The cues are original, synthesised at 48 kHz.
A tree cracking in the air and its branches hitting the floor share one cue,
so a whole copse falling never schedules hundreds of simultaneous one-shots.
"""
import zlib

from timbre import AUDIO,D,RATE,add,gate,noise,np,reverb,timeline,tone,write


def impact(name, seconds, wood=False, glass=False, tall=False, reeds=False, soft=False):
    rng=np.random.default_rng(zlib.crc32(name.encode()))
    roll=rng.uniform
    t=timeline(seconds)
    voice=t*0.

    def put(at,part,level):
        add(voice,part*level,round(RATE*at))

    def brush(at,lo,hi,rise,tail,volume):
        u=timeline(min(seconds,max(.017,tail*6)))
        put(at,noise(u,rng,lo,hi)*gate(u,rise,tail,.004),volume)

    def ring(at,frequency,tau,volume,metal=False):
        u=timeline(min(seconds,max(.055,tau*5)))
        for i,(step,amount) in enumerate(((1.,1.),(2.681,.44),(4.953,.21),(8.34,.11)) if metal else
                                         ((1.,1.),(1.56,.48),(2.96,.28),(4.26,.15))):
            f=frequency*step
            if f>15100:continue
            put(at,tone(u,f*(1.012 if metal else 1.27),f,.0017,roll(-.2,.2))
                *gate(u,.00023,tau/(1.+i*.56),.006),volume*amount)

    def snap(at,size,mass):
        f=(221 if wood else 162)*size
        ring(at,f,.032/size,mass*.44)
        brush(at,1000,10900,.00014,.0022/size,.82*mass)
        brush(at+.001,230,1830,.0004,.0077/size,.52*mass)
        ring(at+.0018,5.13*f,.012/size,mass*.26)

    if glass:
        ring(.002,961,.126,.29,True)
        ring(.004,1570,.092,.215,True)
        brush(.001,1260,13800,.00014,.005,.56)
        for i in range(23 if tall else 7):
            at=roll(.01,.92 if tall else .093)**1.3
            f=roll(1400,4770)
            ring(at,f,.032,.067/(1+3*at),True)
            ring(at+.011,f*1.018,.017,.032/(1+3*at),True)
        if tall:
            ring(.007,314,.177,.392,True)
            ring(.033,480,.242,.23,True)
            brush(.087,2000,9550,.059,.217,.142)
            for i in range(32):
                at=roll(.139,1.25)
                ring(at,roll(540,2270),.066,.108/(1.+1.2*at),True)
                brush(at,1800,8200,.0002,.003,.14)
    elif soft:
        brush(.001,55,1105,.001,.037,.7)
        brush(.001,1440,6400,.0002,.015,.29)
        ring(.012,81,.083,.31)
        if tall:
            for i in range(62):
                at=roll(.026,.81)**1.47
                ring(at,roll(124,451),roll(.012,.039),roll(.04,.25))
                brush(at,260,1120,.0015,.021,.099)
            brush(.02,1600,8900,.098,.32,.116)
            brush(.09,50,520,.03,.207,.17)
    elif wood:
        snap(.001,.83 if not reeds else 1.74,1.)
        for i in range(6 if tall else 3):
            snap(roll(.007,.036),roll(1.14,2.64),roll(.12,.36))
        if not tall:
            brush(.02,1285,7850,.004,.031,.085)
            ring(.004,318,.024,.164)
        else:
            snap(.061,.74 if not reeds else 1.84,1.12)
            snap(.114,1.,.56)
            brush(.017,70,382,.018,.134,.198)
            brush(.055,980,7180,.074,.304,.097)
            # A break spreads along the limb, then the crown rubs against
            # itself. Heavy wood arrives first. Twigs settle independently.
            for i in range(67):
                at=.036+roll(0,.72)**2.35
                brush(at,890,7900,.00015,roll(.002,.006),roll(.07,.205))
            for i in range(19):
                at=roll(.182,1.15)
                scale=roll(1.32,2.8) if reeds else roll(.61,1.96)
                weight=(1.43-at)*roll(.13,.29)
                snap(at,scale,weight)
                ring(at,(301. if reeds else 118.)*scale,.043,weight*.61,reeds)
            if not reeds:
                for at,weight in [(.261,.31),(.498,.52),(.613,.24),(.782,.16)]:
                    ring(at,roll(63,98),.048,weight)
                    brush(at+.002,99,1480,.001,.03,.43*weight)
            for i in range(98):
                at=.081+roll(0,1.31)**1.24
                brush(at,2400,10770,.0006,roll(.004,.016),roll(.007,.051))
    else:
        brush(.001,282,6560,.0003,.008,.826)
        ring(.002,306,.018,.51)
        ring(.003,792,.013,.416)
        for i in range(9):
            at=.012+roll(.01,.33)**1.55
            ring(at,roll(681,1390),.009,roll(.053,.131))
            brush(at,1200,9680,.00021,.005,.073)
    put(0,reverb(voice,rng,.44 if tall else .24),.096 if tall else .061)
    assert len(voice)==round(seconds*RATE) and np.isfinite(voice).all() and np.max(abs(voice))>.1
    write(name,voice,rng,-1.7 if tall else -2.7,drive=1.45 if tall else 1.2)
    return voice


if __name__=='__main__':
    impact('WoodTick',.41,wood=True)
    impact('GlassTick',.57,glass=True)
    impact('MasonTick',.46)
    impact('SoftTick',.43,soft=True)
    impact('FellWood',2.19,wood=True,tall=True)
    impact('FellReed',2.03,wood=True,tall=True,reeds=True)
    impact('FellSalt',1.86,glass=True,tall=True)
    impact('FellCap',1.94,soft=True,tall=True)
