"""Powder, shell and tide. Every weapon cue as a 48 kHz mono one-shot.

Nothing here is a recording and no layer is plain noise. A shot is a pressure
front, burning gas, the weight behind them, the moving parts of the gun and the
island answering. A hit or a break is hard things touching. High pitches always
leave first, which is what separates a blast from static.

foley.py and workshop.py still draw the first draft of each cue. recast() never
saves that draft. It measures it, then brings the new take to the same length,
ceiling and loudness. The balance in the game, its headroom and its voice count
stay as they were.

Levels are dB, times are seconds and pitches are Hz. Contact is at zero.
"""
from timbre import *
from zlib import crc32
from scipy.fft import rfft,irfft,rfftfreq,next_fast_len
from scipy.signal import resample_poly

LEAD=.0006                      # room for the edge of the first front
FINE=4                          # clipping runs at four times the rate
KNOTS=np.arange(5.,14.3,.25)    # quarter octaves from 32 Hz up
# Things that ring, as ratio, gain and fade in seconds. None of them is in tune.
SLIDE=((1.,1.,.012),(1.46,.9,.0105),(2.09,1.,.009),(2.83,.8,.0075),(3.77,.75,.006),(5.06,.5,.0045),(6.7,.35,.003))
CHASSIS=((1.,1.,.015),(1.57,.7,.012),(2.34,.5,.009),(3.41,.35,.006),(5.1,.2,.0035))
PLATE=((1.,.8,.05),(1.41,1.,.046),(1.93,.8,.038),(2.62,.9,.03),(3.35,.7,.023),(4.4,.5,.016),(5.9,.3,.01))
BRASS=((1.,1.,.075),(1.52,.9,.062),(2.27,.8,.046),(2.96,.5,.034),(4.1,.35,.022),(5.6,.2,.013))
NACRE=((1.,1.,.009),(1.47,.9,.0075),(2.11,.9,.006),(2.78,.8,.0048),(3.7,.6,.0034),(5.2,.4,.0022))
TIMBER=((1.,1.,.024),(1.68,.8,.018),(2.41,.9,.013),(3.52,.7,.009),(4.87,.5,.006),(7.2,.35,.0035))
BRICK=((1.,1.,.008),(1.53,.9,.0066),(2.17,.8,.0052),(2.94,.7,.004),(4.2,.5,.0028),(6.1,.3,.0019))
GLASS=((1.,1.,.07),(1.59,.7,.052),(2.41,.6,.036),(3.37,.4,.023),(4.6,.25,.014))
HOLLOW=((1.,1.,.022),(1.71,.5,.014))

# ---- Level

def ear(f):
    """Power a sound is worth at each pitch, halfway between the A curve and
    broadcast loudness. The first forgets weight and the second small speakers."""
    q=f*f
    a=12194.**2*q*q/((q+20.6**2)*np.sqrt((q+107.7**2)*(q+737.9**2))*(q+12194.**2))
    k=q/(q+38.**2)*(1.+q/1300.**2)/(1.+q/2060.**2)
    return 1.259*a*np.sqrt(k)

def heard(y):
    """A line as the ear weighs it, with room behind it for the edges."""
    n=next_fast_len(len(y)+4096,real=True)
    return irfft(rfft(y,n)*np.sqrt(ear(rfftfreq(n,1/RATE))),n)

def spans(z,seconds):
    """Mean power of every stretch this long."""
    run=np.cumsum(np.r_[0.,z*z])
    m=int(round(seconds*RATE))
    return (run[m:]-run[:-m])/m

def loudness(y,seconds=.08):
    """dB of the loudest stretch, by ear."""
    return 10.*np.log10(spans(heard(y),seconds).max()+1.e-12)

def lay(db,line):
    """Set a layer by ear. Its loudest 10 ms plays at this level."""
    return line*10.**((db-loudness(line,.01))/20.)

def hit(db,line):
    """Set a front or a weight by its peak. Those two decide the headroom."""
    return line*10.**(db/20.)/max(np.abs(line).max(),1.e-9)

def dull(x,*corners):
    """Air, cloth or a wall takes the top off, gently and without ringing."""
    for hz in corners:x=sosfilt(butter(1,hz,fs=RATE,output='sos'),x)
    return x

def bend(x):
    """A ceiling at one with a soft edge. It leaves the lower half alone."""
    past=np.abs(x)-.5
    return np.where(past>0.,np.sign(x)*(.5+.5*np.tanh(2.*past)),x)

def press(x,drive,skew=.12):
    """Overload the microphone. The high rate keeps new partials from folding
    back down, and leaning to one side keeps them warm."""
    y=np.tanh(drive*resample_poly(x,FINE,1)+skew)-np.tanh(skew)
    return resample_poly(y,1,FINE)[:len(x)]

# ---- One sound

class Cue:
    """One sound of a fixed length. Every line it makes runs the whole of it."""
    def __init__(self,name,count):
        # Its own chance. Changing one cue can never change another.
        self.rng=np.random.default_rng([826,crc32(name.encode())])
        self.n=count
        self.t=np.arange(count)/RATE-LEAD
        self.mix=np.zeros(count)
        self.octave=np.log2(np.maximum(rfftfreq(count,1/RATE),1.))
        self.lace=np.maximum(1.-4.*np.abs(self.octave-KNOTS[:,None]),0.)

    # ---- Curves

    def index(self,at):
        return round((at+LEAD)*RATE)

    def since(self,at):
        """Seconds after a moment, and zero before it."""
        return np.maximum(self.t-at,0.)

    def push(self,at,up,down):
        """One shove, from nothing to one and away."""
        y=gate(self.since(at),up,down)
        return y/max(y.max(),1.e-9)

    def arch(self,start,stop,lean=1.):
        """A swell between two moments. A lean below one peaks early."""
        return np.sin(pi*np.clip((self.t-start)/(stop-start),0.,1.)**lean)

    def rough(self,rate,depth):
        """Uneven force. Things that burn or break give way in bursts and never
        to a beat."""
        count=int(2.*rate*self.n/RATE)+4
        knots=np.cumsum(self.rng.uniform(.5,1.5,count))/rate
        return np.exp(depth*np.interp(self.t,knots,self.rng.standard_normal(count)))

    def later(self,line,seconds):
        return np.r_[np.zeros(round(seconds*RATE)),line][:self.n]

    # ---- Air

    def front(self,ms,at=0.,edge=.03):
        """The pressure front of a blast. It leaps, sinks below nothing as the air
        rushes back and leaves no offset behind. A short one cracks and a long
        one punches, around 160 Hz over its milliseconds."""
        x=1000.*self.since(at)/ms
        return -np.expm1(-x*ms/edge)*(1.-x)*np.exp(-x)

    def weight(self,hz,low,fall,down,at=0.,up=.0007):
        """The mass behind a blow. It drops to its note and leaves."""
        t=self.since(at)
        return (tone(t,hz,low,fall)+.2*tone(t,2.*hz,2.*low,fall,.7))*gate(t,up,down)

    def strips(self):
        """Fresh pink noise in quarter octaves. Every octave has unit level."""
        z=self.rng.standard_normal((2,len(self.octave)))
        y=irfft((z[0]+1j*z[1])*2.**(-.5*self.octave)*self.lace,self.n)
        return y*(self.n*RATE/2.77)**.5

    def smoke(self,*bands,at=0.,up=.0003,rough=None):
        """Burning gas. Each band is a pitch, its level and how long it lasts.
        Every quarter octave between them keeps a fade of its own, and outside
        them the level drops 24 dB an octave."""
        hz,db,fade=np.array(bands,float).T
        hz=np.log2(hz)
        over=np.maximum(KNOTS-hz[-1],0.)+np.maximum(hz[0]-KNOTS,0.)
        loud=10.**((np.interp(KNOTS,hz,db)-24.*over)/20.)
        last=2.**np.interp(KNOTS,hz,np.log2(fade))
        t=self.since(at)
        y=(self.strips()*loud[:,None]*np.exp(-t/last[:,None])).sum(0)*-np.expm1(-t/up)
        return y if rough is None else y*self.rough(*rough)

    def wash(self,loud,pitch,below,above):
        """Moving air or loose dust. Loudness and pitch may both be curves and
        the widths are octaves."""
        x=KNOTS[:,None]-np.log2(np.broadcast_to(pitch,self.n))
        return loud*(self.strips()*np.exp(-.5*(x/np.where(x<0.,below,above))**2)).sum(0)

    # ---- Solids

    def ring(self,hz,body):
        """What a struck part answers. No two blows land on the same spot, so its
        modes never balance the same way twice."""
        k=timeline(min(.5,7.*max(fade for _,_,fade in body)))
        spot=self.rng.random()
        y=np.zeros(len(k))
        for i,(ratio,gain,fade) in enumerate(body):
            pitch=hz*ratio*self.rng.uniform(.985,1.015)
            if pitch<15000.:y+=gain*(.5+.5*abs(np.cos(pi*(i+1)*spot)))*np.exp(-k/fade)*np.sin(D*pitch*k)
        return y

    def strike(self,at,hz,body,touch,rub=.25,chatter=((.0016,.5),(.0043,.3))):
        """Two parts meet. A short touch is a hard one, rub is how much it scrapes
        and the chatter behind it makes a clack out of a note."""
        ring=self.ring(hz,body)
        k=np.arange(len(ring))/RATE
        pulse=k/touch*np.exp(-k/touch)
        pulse/=pulse.sum()
        scrape=np.exp(-k/.0011)
        tap=pulse+rub*self.rng.standard_normal(len(k))*scrape/np.sqrt((scrape**2).sum())
        for late,loud in chatter:add(tap,loud*pulse,round(late*self.rng.uniform(.8,1.25)*RATE))
        y=np.zeros(self.n)
        add(y,fftconvolve(tap,ring),self.index(at))
        return y

    def ratchet(self,at,seconds,teeth,hz,body):
        """A part runs along its rail. Teeth pass at these rates on the way."""
        x=(self.t-at)/seconds
        live=(x>=0.)&(x<1.)
        turns=np.cumsum(np.interp(x,np.linspace(0.,1.,len(teeth)),teeth)*live)/RATE
        ticks=np.diff(np.floor(turns),prepend=0.)*self.rng.uniform(.35,1.,self.n)
        return fftconvolve(ticks*np.sin(pi*np.clip(x,0.,1.))**.6,self.ring(hz,body))[:self.n]

    def grit(self,count,force,pitch,spread,fade,wild=.7):
        """Small dry pieces, thick and hard where the force is. Big ones are rare
        and lower. A short fade is a crumb and a long one is glass."""
        rng=self.rng
        pile=np.cumsum(force)
        at=np.searchsorted(pile,rng.random(count)*pile[-1])
        size=np.exp(wild*np.clip(rng.standard_normal(count),-2.5,1.9))
        hz=np.broadcast_to(pitch,self.n)[at]*2.**(spread*rng.standard_normal(count))*size**-.3
        hz=np.clip(hz,110.,12500.)[:,None]
        last=RATE*fade*2.**(.5*np.clip(rng.standard_normal(count),-2.,2.))[:,None]
        k=np.arange(int(6.*last.max()))
        chips=np.sin(D*(hz*k/RATE+rng.random((count,1))))*np.exp(-k/last)*-np.expm1(-k/3.)
        chips*=(size*np.sqrt(force[at]))[:,None]
        return np.bincount((at[:,None]+k).ravel(),chips.ravel(),self.n+len(k))[:self.n]

    def tumble(self,pieces,when,hz,body,touch,hop=(.1,.2),keep=.5):
        """Loose pieces land, hop and settle. A big one is low and loud."""
        y=np.zeros(self.n)
        for _ in range(pieces):
            size=self.rng.random()
            at=when[0]+(when[1]-when[0])*self.rng.random()**1.3
            pitch=hz[1]*(hz[0]/hz[1])**size
            loud=.35+.65*size
            gap=self.rng.uniform(*hop)*(.6+.4*size)
            for bounce in range(4):
                if at>self.t[-1]-.04:break
                y+=loud*self.strike(at,pitch*self.rng.uniform(.96,1.04),body,touch*(.7+.6*size),chatter=())
                at+=gap
                loud*=keep*self.rng.uniform(.8,1.2)
                gap*=.6*self.rng.uniform(.9,1.1)
        return y

    def note(self,at,hz,down,glow=.3):
        """A small shell bell. Its upper partials leave first."""
        t=self.since(at)
        high=np.sin(D*2.003*hz*t)*np.exp(-2.*t/down)+.4*np.sin(D*3.01*hz*t)*np.exp(-3.*t/down)
        return (np.sin(D*hz*t)+glow*high)*gate(t,.0011,down)

    # ---- Places

    def outside(self,dry,slaps,db,*bands,roll=0.):
        """The island answers. Slopes and walls come back one by one, each a little
        duller. The rest runs together and its loudest 10 ms plays at this level."""
        room=self.smoke(*bands,at=.009,up=.012)*self.rough(13.,roll)
        walls=np.zeros(self.n)
        for late,loud,blur in slaps:
            k=timeline(9.*blur)
            edge=k/blur*np.exp(-k/blur)
            add(walls,10.**(loud/20.)*edge/edge.sum(),round(late*RATE))
        return fftconvolve(dry,walls)[:self.n]+lay(db,fftconvolve(dry,room)[:self.n])

    def nearby(self,db):
        """A little ground and air around a small sound."""
        self.mix+=self.outside(self.mix,((.0061,-17.,.00009),(.0137,-21.,.00013),(.0232,-25.,.0002)),db,
                               (240.,-3.,.05),(900.,0.,.045),(3000.,-5.,.028),(7000.,-16.,.012))

# ---- Guns

# One entry for each gun. A front is its milliseconds, level and moment. The
# weight is a level, two pitches, a fall and a fade. Grain is how often and how
# hard the gas tears. Smoke and tail are a level and then bands. A slap is a
# moment, a level and how blurred the wall returns it. Lag is how far the crack
# runs ahead of the boom at a distance.
GUNS=(
    # Saltpop. Round and bright, closer to a cork than a bark.
    dict(front=((.11,-3.,0.),(.42,0.,0.),(1.3,-3.,0.),(.3,-9.,.0019),(.36,-13.,.0044)),
         weight=(-1.5,252.,112.,.011,.052),grain=(420.,.5),drive=1.5,lag=0.,
         smoke=(-12.,(110.,-5.,.06),(420.,0.,.04),(1500.,-3.,.019),(5200.,-8.,.0065)),
         slap=((.017,-15.,.00012),(.041,-19.,.0002),(.083,-23.,.0003)),
         tail=(-23.,(130.,-4.,.15),(500.,0.,.12),(1800.,-6.,.06),(5000.,-18.,.024))),
    # Mako. Dry and tight. It is gone before the next one 79 ms later.
    dict(front=((.09,-2.,0.),(.32,0.,0.),(.95,-5.,0.),(.26,-10.,.0014),(.3,-14.,.0031)),
         weight=(-3.,292.,156.,.0075,.03),grain=(620.,.55),drive=1.5,lag=0.,
         smoke=(-12.,(150.,-6.,.03),(520.,0.,.024),(1900.,-2.,.013),(6200.,-7.,.005)),
         slap=((.013,-16.,.0001),(.031,-20.,.00018),(.062,-25.,.00026)),
         tail=(-25.,(180.,-5.,.1),(600.,0.,.085),(2000.,-6.,.045),(5200.,-18.,.018))),
    # Sunstreak. A hard crack over a warm chest.
    dict(front=((.085,-1.,0.),(.36,0.,0.),(1.7,-2.,0.),(.3,-8.,.0021),(.44,-12.,.0049)),
         weight=(-1.,236.,88.,.013,.066),grain=(380.,.6),drive=1.7,lag=.012,
         smoke=(-11.,(85.,-4.,.075),(340.,0.,.05),(1300.,-2.,.026),(5600.,-7.,.0075)),
         slap=((.019,-14.,.00012),(.047,-18.,.00022),(.096,-22.,.00034)),
         tail=(-22.,(100.,-4.,.19),(420.,0.,.15),(1500.,-6.,.08),(4600.,-18.,.03))),
    # Conch. Eight pellets leave in a crowd and the shell behind them booms.
    dict(front=((.14,-3.,0.),(.6,0.,0.),(2.6,-1.,0.),(.5,-6.,.0026),(.75,-8.,.0068),(1.1,-10.,.0125)),
         weight=(0.,192.,57.,.019,.115),grain=(240.,.7),drive=2.,lag=0.,
         smoke=(-9.,(60.,-3.,.13),(230.,0.,.085),(900.,-1.,.045),(3600.,-6.,.014),(8000.,-15.,.005)),
         slap=((.024,-13.,.00018),(.058,-16.,.0003),(.117,-20.,.00045),(.19,-24.,.0006)),
         tail=(-18.,(70.,-3.,.28),(300.,0.,.24),(1100.,-6.,.12),(3800.,-18.,.042))),
    # Nightglass. The longest fall, the hardest edge and a valley to answer it.
    dict(front=((.07,0.,0.),(.3,0.,0.),(1.2,-2.,0.),(3.4,-3.,0.),(.34,-8.,.0024),(.6,-11.,.0061)),
         weight=(0.,214.,50.,.017,.125),grain=(300.,.6),drive=2.1,lag=.026,
         smoke=(-9.,(55.,-3.,.16),(200.,0.,.1),(800.,-1.,.055),(3400.,-4.,.018),(8500.,-11.,.006)),
         slap=((.029,-12.,.0002),(.071,-15.,.00034),(.148,-18.,.0005),(.262,-21.,.0007),(.43,-25.,.0009)),
         tail=(-16.,(60.,-3.,.42),(260.,0.,.36),(950.,-6.,.19),(3300.,-17.,.065))))
# The gun works after the shot. Each part is a moment, a pitch, what it is made
# of, how it touches and a level. The breech keeps the moments it always had.
PARTS=(
    ((.034,1650.,SLIDE,.00005,-23.),(.0715,1080.,SLIDE,.00006,-17.),(.0725,330.,CHASSIS,.0003,-19.),(.084,760.,SLIDE,.00008,-19.)),
    ((.019,1900.,SLIDE,.00005,-23.),(.046,1380.,SLIDE,.00005,-17.),(.0465,410.,CHASSIS,.00025,-19.),(.052,980.,SLIDE,.00007,-20.)),
    ((.044,1480.,SLIDE,.00005,-22.),(.1015,960.,SLIDE,.00006,-16.),(.1025,300.,CHASSIS,.0003,-17.),(.116,690.,SLIDE,.00009,-19.)),
    ((.217,820.,SLIDE,.00007,-17.),(.218,262.,CHASSIS,.0004,-17.),(.282,640.,SLIDE,.00007,-14.5),(.283,215.,CHASSIS,.0004,-15.),
     (.291,1250.,SLIDE,.00005,-22.)),
    ((.236,1720.,SLIDE,.00005,-22.),(.258,1010.,SLIDE,.00006,-18.),(.259,286.,CHASSIS,.0003,-19.),(.318,730.,SLIDE,.00007,-15.),
     (.319,232.,CHASSIS,.0004,-16.),(.331,1900.,SLIDE,.00004,-23.)))
# The pump and the bolt also run along a rail. Start, length, teeth, pitch, level.
RAILS=((),(),(),((.181,.034,(240.,560.),1350.,-23.),(.247,.034,(420.,660.),1200.,-22.)),
       ((.266,.048,(640.,320.,540.),1650.,-25.),))

def salt(s):
    """A cork leaves the bottle and a pinch of salt goes with it."""
    t=s.since(0.)
    return lay(-13.,tone(t,1180.,430.,.0075)*gate(t,.0003,.017))+lay(-27.,s.grit(14,s.push(.007,.004,.03),5200.,.3,.0035,.5))

def growl(s):
    """Two throats, a little out of tune with each other."""
    t=s.since(0.)
    return lay(-14.,(tone(t,742.,318.,.009)+tone(t,811.,349.,.009,1.1)+.4*tone(t,1497.,662.,.007,.4))*gate(t,.0004,.015))

def glare(s):
    """Sun off a blade, gone in a blink."""
    t=s.since(0.)
    return lay(-19.,(tone(t,3600.,1500.,.012)+.6*tone(t,5330.,2270.,.012,1.))*gate(t,.0006,.021))

def horn(s):
    """The hollow of the shell speaks under the blast."""
    t=s.since(.0015)
    return lay(-15.,(tone(t,268.,191.,.03)+.55*tone(t,549.,392.,.03,.5)+.2*tone(t,836.,596.,.03,1.))*gate(t,.0035,.07))

def glass(s):
    """A lens rings inside the crack while the floor drops away."""
    t=s.since(0.)
    return (lay(-23.,s.strike(.0012,1480.,GLASS,.00005,.1))+lay(-17.,tone(t,2234.,571.,.045)*gate(t,.001,.036))+
            hit(-7.,s.weight(76.,41.,.05,.17,.006)))

VOICES=(salt,growl,glare,horn,glass)

def fire(s,g):
    """What leaves the muzzle, before the gun has moved or the island answers."""
    gun=GUNS[g]
    y=VOICES[g](s)
    for ms,db,at in gun['front']:y+=hit(db,s.front(ms,at))
    db,*drop=gun['weight']
    y+=hit(db,s.weight(*drop))
    db,*bands=gun['smoke']
    y+=lay(db,s.smoke(*bands,rough=gun['grain']))
    return press(y,gun['drive'])

def shot(s,g):
    """The report as the shooter and the near side of a fight hear it."""
    gun=GUNS[g]
    dry=fire(s,g)
    db,*bands=gun['tail']
    s.mix+=dry+s.outside(dry,gun['slap'],db,*bands,roll=.3)
    for at,hz,body,touch,db in PARTS[g]:s.mix+=lay(db,s.strike(at,hz,body,touch))
    for at,seconds,teeth,hz,db in RAILS[g]:s.mix+=lay(db,s.ratchet(at,seconds,teeth,hz,SLIDE))

def distant(s,g):
    """The same gun past 26 metres. Air has taken the edge and some of the weight,
    the crack outruns the boom and the cliffs say nearly as much as the barrel."""
    gun=GUNS[g]
    dry=dull(fire(s,g),2500.,5200.)
    dry=s.later(sosfilt(butter(1,70.,'high',fs=RATE,output='sos'),dry),gun['lag'])
    if gun['lag']:dry+=hit(-4.,dull(s.front(.15)-.8*s.front(.19,.0011),6400.))
    slaps=[(1.6*late+.014,loud+6.,1.8*blur) for late,loud,blur in gun['slap']]
    db,*bands=gun['tail']
    bands=[(hz,loud-(5. if hz>1000. else 0.),1.25*fade) for hz,loud,fade in bands]
    s.mix+=dry+s.outside(dry,slaps,db+6.,*bands,roll=.5)

# ---- Reload and handling. The moments match the clips that play them.

def release(s):
    """Open. A thumb latch, a magnet letting go and the cell running out."""
    s.mix+=lay(-6.,s.strike(0.,2150.,SLIDE,.00005))
    s.mix+=lay(-1.,s.strike(.0085,610.,CHASSIS,.0002))+lay(-6.,s.strike(.0092,1480.,SLIDE,.00007))
    s.mix+=lay(-9.,s.weight(205.,128.,.01,.018,.0085))
    s.mix+=lay(-13.,s.ratchet(.015,.078,(420.,880.,720.),1850.,SLIDE))
    s.mix+=lay(-16.,s.wash(s.arch(.012,.108,.8),1500.*2.**(.9*s.arch(.012,.15)),.6,.5))
    s.mix+=lay(-6.,s.strike(.0965,455.,CHASSIS,.00024))+lay(-12.,s.strike(.0975,1900.,SLIDE,.00005))
    # The cell winds down as its contacts part.
    t=s.since(.012)
    s.mix+=lay(-21.,(tone(t,905.,302.,.045)+.4*tone(t,1360.,455.,.045,.8))*gate(t,.005,.05))
    s.nearby(-25.)

def seat(s):
    """Latch. The cell runs in, seats with weight, locks and wakes."""
    s.mix+=lay(-14.,s.ratchet(0.,.023,(380.,900.),1700.,SLIDE))
    s.mix+=lay(-15.,s.wash(s.arch(0.,.027,1.6),1900.,.6,.5))
    s.mix+=lay(-4.,s.weight(214.,126.,.009,.022,.0235))
    s.mix+=lay(0.,s.strike(.0235,392.,CHASSIS,.00025))+lay(-2.,s.strike(.0242,1120.,SLIDE,.00006))
    s.mix+=lay(-3.,s.strike(.038,1560.,SLIDE,.00005))+lay(-10.,s.strike(.0385,520.,CHASSIS,.0002))
    s.mix+=lay(-12.,s.strike(.077,2350.,SLIDE,.00004))
    t=s.since(.05)
    s.mix+=lay(-19.,(tone(t,560.,tune(75),.02)+.5*tone(t,840.,1.5*tune(75),.02,.5))*gate(t,.009,.055))
    s.nearby(-24.)

def rack(s):
    """Slide. Fingers close, the slide rides back, stops and slams home."""
    s.mix+=lay(-9.,s.strike(0.,1240.,CHASSIS,.0003))
    s.mix+=lay(-11.,s.ratchet(.005,.078,(260.,620.,980.),1500.,SLIDE))
    s.mix+=lay(-14.,s.wash(s.arch(.004,.09,1.4),1300.*2.**(1.1*np.clip(s.t/.09,0.,1.)),.6,.5))
    s.mix+=lay(-3.,s.strike(.087,830.,SLIDE,.00007))+lay(-6.,s.strike(.0875,365.,CHASSIS,.0003))
    s.mix+=lay(-6.,s.weight(192.,118.,.008,.02,.103))
    s.mix+=lay(0.,s.strike(.103,610.,SLIDE,.00008))+lay(-2.,s.strike(.1036,298.,CHASSIS,.0003))
    s.mix+=lay(-14.,s.strike(.1165,1750.,SLIDE,.00005))
    s.nearby(-24.)

def swap(s):
    """Swap. Cloth and a sling, one gun put by and the next one ready on .389."""
    cloth=(s.arch(.01,.2,.8)+.9*s.arch(.17,.39,1.1))*s.rough(38.,.55)
    s.mix+=lay(-9.,s.wash(cloth,950.*2.**(.9*s.arch(0.,.4)),.8,.6))
    s.mix+=lay(-4.,s.strike(.058,262.,CHASSIS,.0006,.1))+lay(-7.,s.weight(172.,108.,.01,.024,.058))
    for at,hz,db in ((.031,2480.,-19.),(.112,1930.,-16.),(.149,3120.,-20.),(.226,2270.,-17.),(.262,2790.,-21.)):
        s.mix+=lay(db,s.strike(at,hz,SLIDE,.00005))
    s.mix+=lay(-6.,s.strike(.301,415.,CHASSIS,.0005,.15))
    s.mix+=lay(0.,s.strike(.389,930.,SLIDE,.00006))+lay(-2.,s.strike(.3895,318.,CHASSIS,.0003))
    s.mix+=lay(-8.,s.strike(.404,1420.,SLIDE,.00005))
    for at,n in ((.15,76),(.22,81),(.29,85)):s.mix+=lay(-25.,s.note(at,tune(n),.05))
    s.nearby(-25.)

def shoulder(s):
    """Focus. Sleeve, shoulder, then the optic clicks in. It stays out of the way."""
    s.mix+=lay(-6.,s.wash(s.arch(0.,.12,.7)*s.rough(45.,.5),820.*2.**(.8*s.arch(0.,.14)),.8,.6))
    s.mix+=lay(-3.,s.weight(158.,98.,.012,.026,.016,.004))+lay(-5.,s.strike(.018,242.,CHASSIS,.0007,.08))
    s.mix+=lay(-8.,s.strike(.0525,2550.,SLIDE,.00005))+lay(-12.,s.strike(.0625,1720.,SLIDE,.00006))
    s.nearby(-27.)

# ---- Hits. Touch comes first and the notes stay clear of it, so they always read.

def tag(s):
    """Tag. A tap on a shell and a small thud. The mallet lands this on a rival too."""
    s.mix+=lay(-1.,s.strike(0.,1180.,NACRE,.00006))
    s.mix+=lay(-6.,s.weight(245.,128.,.008,.02))
    s.mix+=lay(-9.,s.smoke((260.,-4.,.013),(900.,0.,.01),(3200.,-5.,.0045)))
    s.mix+=lay(-5.,s.note(.001,tune(81),.042))+lay(-4.,s.note(.049,tune(85),.06))
    s.mix+=lay(-13.,s.strike(.049,2700.,NACRE,.00004))
    s.nearby(-27.)

def crit(s):
    """Crit. The shell splits and three notes climb out of the crack."""
    s.mix+=lay(0.,s.strike(0.,1420.,NACRE,.00005))+lay(-6.,s.strike(.0062,2050.,NACRE,.00004))
    s.mix+=lay(-6.,s.weight(270.,118.,.01,.028))
    s.mix+=lay(-9.,s.smoke((240.,-4.,.018),(850.,0.,.013),(3000.,-4.,.006)))
    s.mix+=lay(-13.,s.grit(22,s.push(.004,.002,.022),3700.,.4,.0016))
    for at,n,db,down in ((.001,85,-6.,.05),(.043,92,-5.,.06),(.078,97,-6.,.11)):
        s.mix+=lay(db,s.note(at,tune(n),down,.22))
    s.nearby(-25.)

def downed(s):
    """Down. The last blow falls through the floor while four notes rise from it."""
    s.mix+=lay(-1.,s.strike(0.,930.,NACRE,.00007))+lay(-5.,s.strike(.0055,1480.,NACRE,.00005))
    s.mix+=lay(-3.,s.weight(238.,55.,.042,.11))
    s.mix+=lay(-7.,s.smoke((170.,-3.,.05),(600.,0.,.03),(2300.,-5.,.011),(5200.,-13.,.004),rough=(300.,.5)))
    s.mix+=lay(-15.,s.tumble(7,(.05,.3),(1500.,4300.),NACRE,.00005,(.05,.1)))
    for at,n,db,down in ((.001,78,-8.,.07),(.041,81,-7.,.08),(.092,88,-6.,.1),(.146,93,-6.,.19)):
        s.mix+=lay(db,s.note(at,tune(n),down,.25))
    s.nearby(-23.)

def hurt(s):
    """UnderFire. The chest takes it and the shell shield cracks over the top."""
    s.mix+=hit(.8,s.front(1.1))
    s.mix+=lay(-3.3,s.weight(226.,66.,.020,.083))+lay(-10.,s.strike(0.,196.,CHASSIS,.0006,.05))
    s.mix+=lay(-4.,s.smoke((120.,-3.,.062),(400.,0.,.049),(1300.,-3.,.027),(3200.,-12.,.010),rough=(210.,.45)))
    s.mix+=lay(-5.5,s.strike(.0035,690.,NACRE,.0005))+lay(-8.,s.strike(.0145,960.,NACRE,.00044))
    # A second impulse travels through the shell. Space its harmonics
    # away from the initial transient so rapid bursts keep their attack.
    s.mix+=lay(-4.9,s.strike(.021,471.,NACRE,.0012,.066))
    s.mix+=lay(-6.8,s.strike(.039,316.,CHASSIS,.002,.062))
    s.mix+=lay(-18.,s.grit(14,s.push(.012,.006,.05),2400.,.45,.0014,.6))
    s.nearby(-25.)

# ---- Where rounds land

def dirt(s):
    """Dust. A round bites into earth, timber or stone and a little of it comes back."""
    s.mix+=hit(0.,s.front(.13))+hit(3.,s.front(.5))
    s.mix+=lay(-5.,s.weight(232.,116.,.008,.019))
    s.mix+=lay(-2.,s.smoke((180.,-3.,.024),(620.,0.,.019),(2100.,-4.,.011),(5600.,-13.,.0045),rough=(520.,.7)))
    s.mix+=lay(-7.,s.strike(0.,540.,BRICK,.00012))
    s.mix+=lay(-9.,s.grit(52,s.push(.002,.002,.03),2700.,.5,.0009,.8))
    s.mix+=lay(-19.,s.wash(s.push(.012,.012,.055),1500.*2.**(-1.2*np.clip(s.t/.16,0.,1.)),.8,.6))
    s.mix+=lay(-21.,s.grit(11,s.push(.085,.012,.05),2200.,.4,.0012,.6))
    s.nearby(-25.)

def spang(s):
    """Metal. A plate takes the round and it leaves tumbling. The mallet rings this on
    whatever it cannot break, so the whine stays behind the plate."""
    s.mix+=hit(2.,s.front(.08))+hit(0.,s.front(.34))
    s.mix+=lay(0.,s.strike(0.,905.,PLATE,.00006,.15))+lay(-5.,s.strike(.0028,1290.,PLATE,.00005,.15))
    s.mix+=lay(-8.,s.weight(226.,138.,.008,.016))
    s.mix+=lay(-19.,s.grit(15,s.push(.002,.002,.02),5200.,.3,.0011,.5))
    # It passes the ear as it goes, and a wandering phase puts breath in it.
    t=s.since(.002)
    turn=D*np.cumsum(1080.+1520.*np.exp(-t/.1))/RATE+.09*np.cumsum(s.rng.standard_normal(s.n))
    spin=D*np.cumsum(36.+44.*np.exp(-t/.09))/RATE
    s.mix+=lay(-11.,(np.sin(turn)+.35*np.sin(2.01*turn+.7))*(.62+.38*np.sin(spin))*gate(t,.012,.09))
    s.nearby(-24.)

# ---- Tidebreaker and what it brings down

def yard(s,db):
    """The walls around a blow that is heavy enough to wake them."""
    s.mix+=s.outside(s.mix,((.011,-17.,.00014),(.027,-21.,.00022),(.052,-25.,.0003)),db,
                     (120.,-3.,.13),(500.,0.,.11),(1700.,-6.,.06),(4800.,-18.,.022))

def rush(s):
    """Rush. The hide creaks and the head goes by. Pitch follows its speed, so the
    air climbs into the blow on frame 25 and falls away behind it."""
    crest=.181
    speed=np.exp(-((s.t-crest)/np.where(s.t<crest,.066,.041))**2)
    s.mix+=lay(-1.,s.wash(speed**1.7*s.rough(26.,.16),300.*2.**(1.5*speed),.75,.6))
    s.mix+=lay(-6.,s.wash(speed**1.3,105.*2.**(.9*speed),.6,.6))
    s.mix+=lay(-10.,s.wash(speed**3.2,980.*2.**(1.2*speed),.5,.5))
    # The whirlpool cut in the plate hums.
    hum=D*np.cumsum(92.+118.*speed)/RATE
    s.mix+=lay(-10.,(np.sin(hum)+.5*np.sin(2.*hum+.6)+.22*np.sin(3.*hum+1.1))*speed**2.4)
    s.mix+=lay(-17.,s.wash(s.push(.225,.02,.05),420.*2.**(-.8*np.clip((s.t-.22)/.15,0.,1.)),.7,.6))
    s.mix+=lay(-22.,s.ratchet(.004,.055,(75.,150.,105.),640.,TIMBER))
    s.mix+=lay(-23.,s.strike(.053,2380.,BRASS,.00006,.1))+lay(-25.,s.strike(.104,1640.,BRASS,.00006,.1))
    s.nearby(-24.)

def maul(s):
    """Anvil. The steel plate lands, the lacquered core takes the load and the piston
    in the haft drives home a moment behind them. The brass shoes ring on."""
    s.mix+=hit(0.,s.front(.1))+hit(3.,s.front(.45))+hit(2.,s.front(2.1))
    s.mix+=lay(-2.,s.weight(178.,62.,.016,.085))+lay(-2.,s.strike(0.,404.,TIMBER,.0002))
    s.mix+=lay(-4.,s.strike(.0004,1130.,PLATE,.00006,.15))+lay(-10.,s.strike(.0015,742.,BRASS,.0001,.1))
    s.mix+=lay(-7.,s.smoke((140.,-3.,.055),(480.,0.,.04),(1700.,-5.,.018),(4800.,-13.,.007),rough=(260.,.6)))
    s.mix+=lay(-9.,s.strike(.019,318.,CHASSIS,.0003))+lay(-10.,s.weight(132.,72.,.01,.04,.019))
    s.mix+=lay(-20.,s.grit(20,s.push(.03,.02,.07),2300.,.5,.0012,.8))
    yard(s,-21.)

def splinter(s):
    """Splinter. A board bends and snaps, its fibres let go in a run and planks fall."""
    tear=(s.push(.003,.004,.03)+.55*s.push(.052,.006,.034)+.3*s.push(.118,.008,.05))*s.rough(125.,1.)
    # The blow lands with the mallet. The break speaks just after it.
    s.mix+=hit(2.,s.front(.9))+hit(0.,s.front(.22,.0035))
    s.mix+=lay(-3.,s.weight(164.,69.,.015,.08,.001))
    s.mix+=lay(0.,s.strike(.0035,352.,TIMBER,.00009,.4))+lay(-4.,s.strike(.0125,533.,TIMBER,.00007,.4))
    s.mix+=lay(-2.,s.grit(90,tear,1250.,.65,.0026,1.))+lay(-8.,s.grit(210,tear,3100.,.5,.0007,.9))
    s.mix+=lay(-6.,s.smoke((90.,-4.,.11),(330.,0.,.07),(1200.,-5.,.03),(3800.,-14.,.01),rough=(70.,.7)))
    for _ in range(7):
        at=.02+.17*s.rng.random()**1.4
        s.mix+=lay(-5.-45.*at,s.strike(at,s.rng.uniform(270.,880.),TIMBER,.00008,.5))
    s.mix+=lay(-7.,s.tumble(9,(.16,.5),(170.,520.),TIMBER,.00035))+lay(-12.,s.tumble(5,(.2,.6),(120.,260.),HOLLOW,.0008))
    s.mix+=lay(-18.,s.grit(45,s.push(.2,.08,.2),2600.,.5,.0011,.8))
    s.mix+=lay(-22.,s.wash(s.push(.06,.05,.22),900.*2.**(-.9*np.clip(s.t/.7,0.,1.)),.8,.6))
    yard(s,-22.)

def rubble(s):
    """Rubble. Mortar gives, the courses grind past each other and loose brick lands."""
    slide=(s.push(.004,.012,.07)+.7*s.push(.085,.03,.11)+.35*s.push(.24,.05,.17))*s.rough(85.,.95)
    s.mix+=hit(3.,s.front(2.8))+hit(0.,s.front(.5,.003))
    s.mix+=lay(-4.,s.weight(128.,47.,.022,.13,.001))
    s.mix+=lay(-1.,s.strike(.003,262.,BRICK,.0002,.4))+lay(-5.,s.strike(.0165,398.,BRICK,.00014,.4))
    s.mix+=lay(-1.,s.grit(260,slide,820.,.7,.0028,1.))+lay(-7.,s.grit(520,slide,2500.,.55,.0007,.9))
    s.mix+=lay(-4.,s.smoke((58.,-2.,.24),(190.,0.,.17),(650.,-4.,.085),(2100.,-13.,.03),rough=(42.,.6)))
    s.mix+=lay(-4.,s.tumble(15,(.07,.62),(210.,900.),BRICK,.0002))
    for at in (.11,.205,.33):s.mix+=lay(-9.,s.weight(132.,74.,.012,.03,at+s.rng.uniform(-.02,.02)))
    s.mix+=lay(-17.,s.grit(110,s.push(.28,.12,.24),2300.,.5,.0012,.8))
    s.mix+=lay(-21.,s.wash(s.push(.05,.06,.32),820.*2.**(-.8*np.clip(s.t/.9,0.,1.)),.8,.6))
    yard(s,-21.)

def shard(s):
    """Shard. One hard crack, then the pane lets go and its pieces ring on the floor."""
    s.mix+=hit(2.,s.front(.07))+hit(1.,s.front(.24,.0004))
    s.mix+=lay(-2.,s.strike(0.,2050.,NACRE,.00004))+lay(-9.,s.strike(.001,330.,HOLLOW,.0002))
    s.mix+=lay(-8.,s.weight(262.,148.,.008,.02))
    pane=np.zeros(s.n)
    for _ in range(30):
        small=s.rng.random()
        at=.002+.15*s.rng.random()**2
        pane+=(1.-.65*small)*np.exp(-at/.07)*s.strike(at,1700.*3.6**small,GLASS,.00004,.2,())
    s.mix+=lay(-2.,pane)+lay(-6.,s.tumble(14,(.17,.55),(1900.,6200.),GLASS,.00004,keep=.45))
    s.mix+=lay(-13.,s.grit(260,s.push(.001,.002,.035)+.4*s.push(.2,.06,.14),6000.,.35,.0011,.6))
    # Glass is all edge. Take the glare off the top of it.
    s.mix=dull(s.mix,9500.)
    yard(s,-22.)

# Every cue made here: how soon it has to speak, if it is answering something,
# then its recipe.
CUES=dict(Open=(.03,release),Latch=(.045,seat),Slide=(.11,rack),Swap=(None,swap),Focus=(.06,shoulder),
          Tag=(.006,tag),Crit=(.008,crit),Down=(.012,downed),UnderFire=(.012,hurt),
          Dust=(.006,dirt),Metal=(.006,spang),
          Rush=(None,rush),Anvil=(.008,maul),Splinter=(.02,splinter),Rubble=(.045,rubble),Shard=(.01,shard))
for gun in range(len(GUNS)):
    CUES[f'Shot{gun}']=(.006,shot,gun)
    CUES[f'Distant{gun}']=(.036,distant,gun)

# ---- Finish

def first(y,rng,peak,drive):
    """The draft as write() would finish it. It spends the same dither from the
    stream, so every step and chime drawn after it keeps the take it always had."""
    y=y-y.mean(0)
    y[:12]*=np.linspace(0.,1.,12)
    y[-400:]*=np.linspace(1.,0.,400)
    y=np.tanh(y*drive/max(.021,np.quantile(abs(y),.99998)))
    y*=10.**(peak/20)/max(1.e-6,np.max(abs(y)))
    rng.random(y.shape)
    rng.random(y.shape)
    return y

def master(mix,aim,ceiling):
    """Lean on the ceiling until the ear gets the level it was promised."""
    n=len(mix)
    edge=round(.08*n+.03*RATE)
    shape=np.ones(n)
    shape[:24]=np.linspace(0.,1.,24)
    shape[-edge:]=np.cos(.5*pi*np.arange(1,edge+1)/edge)**2
    fine=resample_poly(sosfilt(butter(2,34.,'high',fs=RATE,output='sos'),mix),FINE,1)
    fine/=np.abs(fine).max()
    low,high=-16.,14.
    for _ in range(14):
        lean=.5*(low+high)
        y=resample_poly(bend(fine*10.**(lean/20.)),1,FINE)[:n]
        y=(y-y.mean())*shape
        y*=ceiling/max(1.,np.abs(y).max())
        if loudness(y)<aim:low=lean
        else:high=lean
    return y,lean

def report(path,count,aim,ceiling,lean,late):
    """Read a cue back from disk. What has to hold raises. What only a listener can
    settle is marked."""
    with wave.open(str(path),'rb') as file:
        form=file.getnchannels(),file.getsampwidth(),file.getframerate(),file.getnframes()
        raw=file.readframes(count)
    y=np.frombuffer(raw,'<i2')/32768.
    top,offset,end=np.abs(y).max(),abs(y.mean()),np.abs(y[-48:]).max()
    assert form==(1,2,RATE,count) and .1<top<ceiling+.002 and offset<.003 and end<.004,(path.stem,form,top,offset,end)
    z=heard(y)
    quick=spans(z,.002)
    contact=.001+np.argmax(quick>.25*quick.max())/RATE-LEAD
    f=rfftfreq(len(z),1/RATE)
    pile=np.cumsum(np.abs(rfft(z))**2)
    def share(low,high):
        return (np.interp(high,f,pile)-np.interp(low,f,pile))/pile[-1]
    hz=np.geomspace(90.,11000.,170)
    note=share(hz*2.**(-1/24),hz*2.**(1/24)).max()
    low,air=share(0.,250.),share(6000.,RATE/2)
    gap=loudness(y)-aim
    marks=[mark for mark,wrong in (('level',abs(gap)>.5),('late',late is not None and contact>late),
                                   ('hiss',air>.35),('whistle',note>.6),('squashed',lean>11.)) if wrong]
    print('%-9s %4.0f ms  %.1f dB by ear, %+.1f to the draft  peak %.2f  lean %+.1f  contact %.1f ms  low %.0f%%  air %.0f%%  note %.0f%%  %08x%s'
          %(path.stem,1000.*count/RATE,aim+gap,gap,top,lean,1000.*contact,100.*low,100.*air,100.*note,crc32(raw),
            '  LISTEN '+' '.join(marks) if marks else ''),flush=True)

def recast(name,draft,rng,peak=-1.8,drive=1.22):
    """Take what write() takes, and save the new cue in place of the draft."""
    late,recipe,*which=CUES[name]
    draft=first(draft,rng,peak,drive)
    s=Cue(name,len(draft))
    recipe(s,*which)
    assert np.isfinite(s.mix).all(),name
    aim,ceiling=loudness(draft),10.**(peak/20.)
    # The pressure wave and mechanical layers have a lot of low end.
    # Give the report a separate, short-band crack and late reflections,
    # panned by the game at the same point as the blast. Retain a quieter
    # high-frequency part of the old debris layer behind the solid impact.
    band=None
    if name.startswith('Shot'):
        band=((1040.,.1),(1550.,.8),(930.,.6),(725.,1.1),(1260.,2.1))[int(name[-1])]
    elif name.startswith('Distant'):band=(780.,-1.9)
    elif name in ('Splinter','Rubble','Rush','Anvil','UnderFire','Tag','Crit'):
        band={'Splinter':(1170.,-1.),'Rubble':(1040.,-3.),'Rush':(260.,.8),
              'Anvil':(900.,-1.6),'UnderFire':(720.,-1.9),'Tag':(1190.,-5.),'Crit':(1870.,-4.)}[name]
    if band is not None:
        hz,level=band
        extra=sosfilt(butter(2,hz,'high',fs=RATE,output='sos'),draft)
        s.mix+=extra*10.**((loudness(s.mix)-loudness(extra)+level)/20.)
    y,lean=master(s.mix,aim,ceiling)
    pcm=np.rint(y*32767.+s.rng.random(s.n)-s.rng.random(s.n)).astype('<i2')
    AUDIO.mkdir(parents=True,exist_ok=True)
    path=AUDIO/(name+'.wav')
    with wave.open(str(path),'wb') as out:
        out.setparams((1,2,RATE,s.n,'NONE','not compressed'))
        out.writeframes(pcm.tobytes())
    report(path,s.n,aim,ceiling,lean,late)
