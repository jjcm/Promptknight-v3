"""Original 48 kHz mono one-shots for impacts, elimination and gold pickups."""
import zlib
from timbre import add,gate,noise,np,reverb,timeline,tone,write,RATE

def make(name,length):
    rng=np.random.default_rng(zlib.crc32(name.encode()))
    roll=rng.uniform
    y=timeline(length)*0
    def mix(at,x):add(y,x,round(at*RATE))
    def bend(at,start,end,tau,decay,amount,up=.0006):
        t=timeline(min(length,6*decay+.011))
        mix(at,tone(t,start,end,tau)*gate(t,up,decay,.009)*amount)
    def brush(at,lo,hi,decay,amount,up=.0005):
        t=timeline(min(length,6*decay+.018))
        mix(at,noise(t,rng,lo,hi)*gate(t,up,decay,.015)*amount)
    def glass(at,f,decay,amount):
        for ratio,duty,vol in ((1.,1.,1.),(2.71,.53,.32),(4.27,.38,.16),(6.79,.24,.07)):
            if ratio*f<14800:bend(at,f*ratio*1.055,f*ratio,.0019,decay*duty,amount*vol)
    if name=='WardTap':
        # A small finger-struck resonator choked before the next SMG hit.
        brush(0,1110,8230,.009,.23)
        bend(0,608,161,.009,.041,.68)
        glass(.003,806,.058,.42)
        glass(.007,1207,.046,.19)
        glass(.034,1608,.039,.17)
        bend(.009,211,645,.067,.038,.16,.005)
    if name=='WardCrack':
        # A raised pitch before the crack, followed by fragments bouncing.
        bend(0,270,104,.024,.076,.82)
        bend(.002,540,1720,.035,.030,.27)
        brush(0,260,810,.014,.72)
        glass(.003,804,.082,.54)
        brush(.016,1950,11990,.043,.42,.0015)
        brush(.018,760,3110,.022,.72)
        for i in range(38):
            at=.016+roll(0.,.8)**2.5
            f=roll(1200,6120)
            level=roll(.08,.27)*np.exp(-5.4*at)
            glass(at,f,roll(.009,.068),level)
            if i%3==0:glass(at+.028,f*1.004,.036,level*.45)
        # Let a few larger pieces ring after the gun transient.
        for at,f,level in ((.097,1519,.27),(.137,2368,.25),(.169,1211,.23),
                           (.206,3653,.21),(.266,2537,.165),(.328,1830,.10)):
            glass(at,f,.058,level)
            glass(at+.009,f*.989,.038,level*.54)
        glass(.113,588,.12,.168)
        brush(.033,3710,13210,.151,.059,.024)
    if name=='HealthHit':
        # Short soft thud and wet granular tail. No voice or pitch cue.
        bend(.001,225,71,.013,.047,.86)
        brush(.001,65,620,.018,.55)
        brush(.002,690,2550,.014,.38)
        for i in range(20):
            at=roll(.006,.36)**1.85
            f=roll(310,1940)
            bend(at,f,f*roll(1.52,2.84),.006,roll(.003,.009),.24*np.exp(-14*at))
        brush(.015,480,3140,.046,.12,.004)
    if name=='NovaOut':
        # Double low impact and an upward sweep with a few bright landings.
        brush(0,60,2940,.029,.92)
        bend(.005,265,60,.028,.172,1.26)
        bend(.036,134,48,.075,.226,.61,.004)
        brush(.031,59,676,.12,.39,.009)
        brush(.011,2720,13120,.079,.203)
        brush(.056,690,6870,.178,.105,.049)
        for j in range(3):
            bend(.032+j*.014,236+j*18,716+j*91,.109,.122,.115,.022)
        for i in range(41):
            at=.044+roll(.05,.94)**1.74
            f=roll(448,3510)
            bend(at,f*roll(1.3,1.9),f,.005,.013,roll(.09,.29)*np.exp(-3.74*at))
            brush(at,1120,8250,.006,.11*np.exp(-3.1*at))
        for j,(at,f) in enumerate([(.093,493.88),(.156,739.99),(.226,987.77),(.335,1479.98)]):
            glass(at,f,.16,.126-j*.011)
    if name=='GoldRise':
        for at,f in ((.0,587.33),(.056,739.99),(.117,880.),(.19,1174.66)):
            glass(at,f,.19,.43)
            bend(at+.011,f*.994,f*1.001,.16,.174,.138,.016)
            brush(at,2320,9100,.007,.063)
        brush(.012,4200,12330,.18,.064,.042)
    add(y,reverb(y,rng,.28 if length<.6 else .74)*(.046 if length<.6 else .13))
    write(name,y,rng,-2.,drive=1.37)

if __name__=='__main__':
    for key,seconds in [('WardTap',.275),('WardCrack',.87),('HealthHit',.298),('NovaOut',1.37),('GoldRise',1.21)]:
        make(key,seconds)
