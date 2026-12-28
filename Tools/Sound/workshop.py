"""Tidebreaker. Original 48 kHz one-shots for the workshop and caches.

The grip creaks, then an air wave peaks on frame 25. Contact is its own sound.
Rubble, panes and wood are composites. A whole wall falling costs one voice.

Only Coffer is saved as it is drawn here. The mallet and the three breaks are
finished in powder.py, and these drafts set their length and loudness.
"""
from timbre import *
import powder

def mix(x,s,y,volume=1.):
    add(x,y*volume,round(RATE*s))

def reflect(x,r,room=.46,g=.122):
    add(x,g*reverb(x,r,room,200,7910))
    return x

def body(r,hz=88,size=1.):
    t=timeline(.48)
    root=tone(t,hz*2.83,hz,.0154)*gate(t,.00074,.083,.09)
    box=(.28*noise(t,r,164,739)+.32*tone(t,hz*6,hz*2.12,.014))*gate(t,.00052,.034,.07)
    return root*size+box

def mallet(r):
    t=timeline(.455)
    a=np.zeros_like(t)
    # Leather and the shifting brass collar at the end of the haft.
    mix(a,.002,noise(t,r,511,6023)*gate(t,.006,.027),.102)
    mix(a,.013,tone(t,554,486,.026)*gate(t,.008,.018),.06)
    mix(a,.053,tone(t,2405,2290)*gate(t,.0004,.039),.044)
    flip=.5+.5*np.tanh((t-.17)*54)
    for width,delay,lo,hi,g in [(.056,.152,110,419,.51),(.049,.161,382,1188,.21),
                                  (.031,.175,1249,3970,.13),(.039,.181,5510,8920,.029)]:
        a+=noise(t,r,lo,hi)*np.exp(-((t-delay)/width)**2)*g
    a+=tone(t,562,99,.127)*np.exp(-((t-.176)/.053)**2)*.34
    a+=noise(t,r,72,287)*np.exp(-((t-.199)/.079)**2)*.14*flip
    return reflect(a,r,.32,.053)

def thunk(r):
    t=timeline(.51)
    hit=.3*noise(t,r,620,6812)*gate(t,.00027,.013,.039)
    mix(hit,0,body(r,84),1.25)
    for f,v,d in [(401,.52,.041),(953,.33,.079),(1627,.28,.103),(3602,.081,.061)]:
        hit+=tone(t,f*1.056,f,.0042)*gate(t,.00014,d,.092)*v
    return reflect(hit,r)

def knock(r,pitch,decay,crisp):
    t=timeline(max(.11,decay*6))
    modes=sum(tone(t,f*pitch*1.041,f*pitch,.0039)*v for f,v in [(1.,1.),(2.32,.53),(3.11,.21),(4.62,.13)])
    grit=noise(t,r,440,9871)*np.exp(-t*92)
    return (modes+grit*crisp)*gate(t,.00036,decay,.048)

def crack(r,stone=False):
    y=np.zeros_like(timeline(1.26 if stone else 1.03))
    mix(y,0,body(r,54 if stone else 77),1.3)
    mix(y,.003,knock(r,245 if stone else 366,.039,1.05),.65)
    # Short brittle lines followed by increasingly close bounces.
    if stone:
        t=timeline(.86)
        mix(y,.042,noise(t,r,111,911)*gate(t,.049,.21,.14),.47)
        mix(y,.027,noise(t,r,1884,7602)*gate(t,.025,.126,.14),.196)
    else:
        t=timeline(.49)
        mix(y,.012,noise(t,r,64,330)*gate(t,.009,.102,.12),.41)
        mix(y,.018,tone(t,712,184,.054)*gate(t,.004,.038),.21)
    for i in range(49 if stone else 27):
        f=r.uniform(160,632) if stone else r.uniform(486,1340)
        start=r.random()**2*(.5 if stone else .23)
        flake=knock(r,f,r.uniform(.009,.027) if stone else r.uniform(.003,.013),r.uniform(.43,2.4))
        for n in range(3):
            level=.39*np.exp(-start*2.57)*r.uniform(.44,1)*.56**n
            mix(y,start,flake,level)
            start+=r.uniform(.17,.338)*.59**n
    return reflect(y,r,.77,.19)

def crystal(r,small=False):
    y=np.zeros_like(timeline(.97))
    mix(y,.001,knock(r,1597,.027,1.81),.53)
    t=timeline(.37)
    mix(y,.006,noise(t,r,1901,13357)*gate(t,.004,.065),.39)
    for j in range(34):
        f=r.uniform(1198,5303)
        w=.56*r.uniform(.19,.71)*(1896/f)**.45
        p=tone(t,f)+.37*tone(t,1.63*f)+.17*tone(t,2.706*f)
        p*=gate(t,.00034,r.uniform(.016,.067),.08)
        start=r.uniform(0,.55)**1.72
        mix(y,start,p,w*np.exp(-start*1.8))
        mix(y,start+r.uniform(.067,.328),p,.33*w)
    return reflect(y,r,.55,.19)

def coffer(r):
    t=timeline(1.33)
    y=np.zeros_like(t)
    for start,hz,vol in [(0,400,.76),(.051,866,.46),(.106,266,.59),(.122,1277,.3)]:
        mix(y,start,knock(r,hz,.026,1.17),vol)
    for start,note,g in [(.123,71,.94),(.21,78,.75),(.284,83,.58),(.316,86,.34)]:
        mix(y,start,bell(note,.94,.215),g)
    mix(y,.21,noise(t,r,7298,12721)*gate(t,.039,.176),.09)
    return reflect(y,r,.631,.217)

if __name__=='__main__':
    for i,(name,fn) in enumerate([('Rush',mallet),('Anvil',thunk),('Splinter',crack),
                                    ('Rubble',lambda r: crack(r,True)),('Shard',crystal),('Coffer',coffer)]):
        rng=np.random.default_rng(190277+i)
        save=powder.recast if name in powder.CUES else write
        save(name,fn(rng),rng,peak=-2.7 if i in (0,4) else -1.9)
