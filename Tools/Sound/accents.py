"""Accents. Original 48 kHz cues for the new things to find, drive and climb.

CofferNear is a shut chest breathing within ten metres. Squall is the weather
outside the circle. MotorLow and MotorHigh are one buggy engine an octave apart,
with MotorOn and MotorOff at either end of a drive and TyreRush underneath it.
PowerSlide, Handhold, VaultTop and WindBack are the body at work.

A loop is a ring with no first sample. Its noise is made of whole turns, its
tones close on themselves and its grains run round the join, so there is no
splice to hide. The two engine loops share one crank. Each order of the beat has
nearly the same phase in both, so they add up instead of cancelling in a fade.

Levels inside a cue are dB by ear against its own lead. Times are seconds and
widths are octaves. SHEET at the end holds the length and level of every file.
Without a directory they go to Saved/AudioSource, where Tools/sounds.py looks.

    python Tools/Sound/accents.py [DIRECTORY]
"""
from timbre import *
from collections import namedtuple
from zlib import crc32
from scipy.fft import rfft,irfft,rfftfreq,next_fast_len
from scipy.interpolate import PchipInterpolator

KNOTS=np.arange(5.,14.1,.25)    # quarter octaves from 32 Hz up
GLOW=D/1.9                      # one breath of the lamplight in NightChestArt.cpp

def ease(x):
    x=np.clip(x,0.,1.)
    return x*x*(3.-2.*x)

def ear(f):
    """Power a pitch is worth to the listener. The A curve forgets weight and the
    K curve forgets small speakers, so this sits halfway, as it does in tread.py."""
    q=f*f
    a=1.585*(12194.**2*q*q/((q+20.6**2)*np.sqrt((q+107.7**2)*(q+737.9**2))*(q+12194.**2)))**2
    k=q/(q+38.**2)*(1.+q/1300.**2)/(1.+q/2060.**2)
    return np.sqrt(a*k)

def runs(y,seconds,ring):
    """Mean power of every stretch this long, over all channels. A ring has as
    many of them as it has samples."""
    z=np.mean(np.reshape(y,(-1,np.shape(y)[-1]))**2,0)
    m=int(seconds*RATE)
    if ring:z=np.r_[z,z[:m]]
    pile=np.cumsum(np.r_[0.,z])
    return (pile[m:]-pile[:-m])/m

def mode(f,hz,q):
    """How far something that rings at one pitch answers every other."""
    f=np.maximum(f,1.)
    return 1./np.sqrt(1.+(q*(f/hz-hz/f))**2)

def struck(hz,modes,soft,seconds):
    """A touch on something that rings. Modes are ratio, gain and fade."""
    t=timeline(seconds)
    y=sum(gain*np.sin(D*hz*ratio*t)*np.exp(-t/fade) for ratio,gain,fade in modes)
    return y*-np.expm1(-t/soft)*ease((seconds-t)/(.3*seconds))

def curve(t,*marks):
    """A line through marks of seconds and value. It never overshoots one, and it
    stays level outside them."""
    at,value=np.array(marks,float).T
    return PchipInterpolator(at,value)(np.clip(t,at[0],at[-1]))

def glide(t,*marks):
    """The same for pitch in Hz, even to the ear."""
    return 2.**curve(t,*[(at,np.log2(hz)) for at,hz in marks])

class Reel:
    """One cue on the bench. A loop is a ring and a one-shot is a strip."""
    def __init__(self,seed,seconds,loop=False,wide=False):
        self.rng=np.random.default_rng([4409,seed])
        self.size=int(round(seconds*RATE))
        self.seconds=self.size/RATE
        self.loop=loop
        self.t=np.arange(self.size)/RATE
        self.f=rfftfreq(self.size,1/RATE)
        self.octave=np.log2(np.maximum(self.f,1.))
        self.mix=np.zeros((2,self.size) if wide else self.size)

    # ---- Curves over time

    def since(self,at):
        """Seconds since a moment. A ring counts on round the join."""
        x=self.t-at
        return np.mod(x,self.seconds) if self.loop else np.maximum(x,0.)

    def press(self,at,up,down):
        """One push, from nothing to one and away."""
        y=gate(self.since(at),up,down)
        return y/y.max()

    def hump(self,at,rise,fall):
        """A swell about a moment. On a ring its skirts reach round the join."""
        y=np.zeros(self.size)
        for lap in (-1,0,1) if self.loop else (0,):
            x=self.t-at+lap*self.seconds
            y+=np.exp(-(x/np.where(x<0.,rise,fall))**2)
        return y

    def sway(self,slow,fast):
        """Unit wander between two rates in Hz, without a freak in it."""
        y=self.weave(((self.f>=slow)&(self.f<=fast)).astype(float))
        return np.clip(y/y.std(),-2.4,2.4)

    # ---- Noise

    def weave(self,shade):
        """Noise with this strength at each pitch. Its end meets its beginning."""
        z=self.rng.standard_normal((2,len(self.f)))
        z=(z[0]+1j*z[1])*shade
        z[0]=0.
        return irfft(z,self.size)

    def haze(self,low,high,tilt=0.,soft=.3):
        """Unit noise, equal in every octave from low to high. Tilt leans it, in
        dB an octave, and it dies away softly beyond both ends."""
        past=np.maximum(np.log2(low)-self.octave,0.)+np.maximum(self.octave-np.log2(high),0.)
        y=self.weave(10.**((tilt-3.01)*self.octave/20.)*np.exp(-.5*(past/soft)**2))
        return y/y.std()

    def wash(self,loud,pitch,below,above):
        """Noise painted over time. Loudness and pitch may both be curves."""
        centre=np.log2(np.broadcast_to(pitch,self.size))
        y=np.zeros(self.size)
        for knot in KNOTS:
            x=knot-centre
            force=np.exp(-.5*(x/np.where(x<0.,below,above))**2)
            if force.max()<.001:continue
            y+=force*self.weave(2.**(-.5*self.octave)*np.maximum(1.-4.*np.abs(self.octave-knot),0.))
        return loud*y

    # ---- Contacts

    def thud(self,at,hz,low,down):
        """Weight arriving. The pitch sinks as whatever it hit gives way."""
        t=self.since(at)
        return tone(t,hz,low,.012)*gate(t,.0016,down)

    def chips(self,at,loud,hz,fade):
        """Small things that ring for a moment. Each has a sample, a strength, a
        pitch and a fade."""
        count=len(at)
        hz=np.clip(np.broadcast_to(hz,count),60.,15000.)[:,None]
        last=RATE*np.broadcast_to(fade,count)[:,None]
        k=np.arange(int(6.*last.max())+2)
        y=np.sin(D*(hz*k/RATE+self.rng.random((count,1))))*np.exp(-k/last)*-np.expm1(-k/4.)
        y*=np.broadcast_to(loud,count)[:,None]
        where=np.asarray(at,int)[:,None]+k
        if self.loop:where%=self.size
        return np.bincount(where.ravel(),y.ravel(),self.size+len(k))[:self.size]

    def grit(self,count,force,pitch,spread,fade,wild=.6):
        """Loose grains, thick and hard where the force is. Big ones are rare and
        lower. A short fade is a crumb and a long one is a stone."""
        rng=self.rng
        force=np.broadcast_to(np.asarray(force,float),self.size)
        pile=np.cumsum(force)
        at=np.minimum(np.searchsorted(pile,rng.random(count)*pile[-1]),self.size-1)
        size=np.exp(wild*np.clip(rng.standard_normal(count),-2.2,1.6))
        hz=np.broadcast_to(np.asarray(pitch,float),self.size)[at]*2.**(spread*rng.standard_normal(count))*size**-.3
        last=fade*2.**(.5*np.clip(rng.standard_normal(count),-2.,2.))
        return self.chips(at,size*np.sqrt(force[at]),hz,last)

    def creak(self,at,seconds,first,last,modes):
        """Leather under load. It sticks and slips from one rate in Hz to another,
        quicker as it takes the weight and slower as it lets go."""
        count=int(.5*(first+last)*seconds)
        steps=self.rng.uniform(.75,1.25,count)/np.linspace(first,last,count)
        when=at+np.cumsum(steps)*seconds/steps.sum()
        loud=np.sin(pi*(np.arange(count)+.5)/count)
        return sum(gain*self.chips(when*RATE,loud,hz,fade) for hz,gain,fade in modes)

    def drop(self,at,y):
        """A line with one short sound set down in it."""
        line=np.zeros(self.size)
        first=int(round(at*RATE))
        if self.loop:return np.bincount((first+np.arange(len(y)))%self.size,y,self.size)
        add(line,y,first)
        return line

    # ---- Balance

    def tint(self,line,shade):
        """Colour a line by pitch alone. No pitch moves in time, so beats stay put."""
        n=self.size if self.loop else next_fast_len(self.size+9600,real=True)
        return irfft(rfft(line,n)*shade(rfftfreq(n,1/RATE)),n)[...,:self.size]

    def level(self,line,seconds):
        """dB by ear of the loudest stretch this long."""
        return 10.*np.log10(runs(self.tint(line,lambda f:np.sqrt(ear(f))),seconds,self.loop).max()+1.e-12)

    def lay(self,db,line,seconds=.02):
        """Add a layer. Its loudest stretch plays at this many dB by ear."""
        self.mix+=line*10.**((db-self.level(line,seconds))/20.)

# ---- The chest

def coffer(r):
    """One sustained open vowel. No separate note attacks in the loop.

    Each throat has its own vowel resonances, pitch drift, slow breath and
    narrow vibrato. The glottal source, vibrato and breath all close on a
    whole number of turns. Long reflections wrap from the previous breath.
    """
    cycle=D*r.t/r.seconds
    rng=r.rng
    halo=.69+.245*np.sin(2*cycle-.52)+.065*np.sin(cycle-.68)
    voices=np.zeros(r.size)
    air=np.zeros(r.size)
    def throat(hz,size):
        # Soft "ah". Formant bandwidths widen toward the top of the voice.
        def bump(center,width):
            return np.exp(-.5*((hz-center*size)/width)**2)
        return (1.6*bump(801.,99.)+1.16*bump(1219.,124.)+.37*bump(2750.,198.)+
                .10*bump(3440.,264.)+.19*bump(436.,240.)+.015)
    for note,strength,color in [(59,.39,.97),(66,.62,1.03),(71,1.,1.08),(75,.46,1.11),(78,.13,1.14)]:
        for j in range(4):
            center=tune(note)*2.**((j*4.4-6.6+rng.uniform(-1.5,1.5))/1200)
            cycles=round(center*r.seconds)
            freq=cycles/r.seconds
            size=color*rng.uniform(.94,1.07)
            phase=cycle*cycles+rng.uniform(-np.pi,np.pi)
            vibrato=rng.integers(29,38)
            phase+=freq*.00147*np.sin(vibrato*cycle+rng.uniform(-3,3))
            phase+=freq*.00255*np.sin(rng.integers(3,9)*cycle+rng.uniform(-3,3))
            phase+=.075*r.sway(1.,11.)
            # All overtones follow the same glottal pulse.
            y=np.zeros(r.size)
            for n in range(1,1+int(4850./freq)):
                gain=throat(n*freq,size)/(n**1.35)
                y+=gain*np.sin(n*phase-.22*np.sqrt(n))
            breath=.76+.19*np.sin(cycle+rng.uniform(-np.pi,np.pi))+.05*r.sway(.4,2.5)
            voices+=strength*breath*y/np.std(y)
            air+=strength*breath*r.weave(throat(r.f,size)*np.exp(-r.f/4800.))
    voices*=halo
    r.lay(0.,voices,.32)
    r.lay(-15.5,air*halo,.28)
    # A diffuse airy octave, blooming behind the held chord.
    glimmer=np.zeros(r.size)
    for note,gain in ((83,.51),(90,.43),(95,.27),(99,.14)):
        peak=tune(note)
        glitter=r.weave(np.exp(-.5*((r.f-peak)/(peak*.007))**2))
        glimmer+=gain*glitter/glitter.std()
    r.lay(-17.,glimmer*halo**2,.25)
    r.lay(-25.,r.haze(3100.,8500.,-3.)*halo**2,.18)
    # Circular convolution keeps room reflections continuous across the join.
    impulse=rng.standard_normal(r.size)*np.exp(-r.t*3.12)*ease((r.t-.024)/.083)
    wet=irfft(rfft(voices)*rfft(impulse),r.size)
    r.lay(-2.,wet,.34)

# ---- The weather

def squall(r):
    """Rain with the wind behind it and thunder that stays out at sea. Nothing in
    it is an event, or the ninth second would give the loop away."""
    gust=1.+.15*r.sway(.1,.5)
    def wide(make,shared):
        """Two ears that agree about this share of the power."""
        return shared**.5*make()+(1.-shared)**.5*np.stack([make(),make()])
    for low,high,tilt,db,depth,swing in ((380.,1300.,0.,-5.,.1,.9),(1300.,3600.,-1.,0.,.12,1.1),
                                         (3600.,7000.,-4.,-8.,.16,1.5)):
        sheet=wide(lambda:r.haze(low,high,tilt),.3)
        r.lay(db,sheet*gust**swing*(1.+depth*r.sway(.6,5.)),.25)
    # Drops near enough to tell apart, then the fat ones off broad leaves.
    r.lay(-7.,wide(lambda:r.grit(4200,gust**2,2300.,.55,.0007,.5),.25),.25)
    r.lay(-13.,wide(lambda:r.grit(150,gust**2,760.,.4,.0026,.3),.2),.25)
    r.lay(-9.,wide(lambda:r.wash(gust**2.2,250.*gust**1.6,.8,.7),.5),.25)
    r.lay(-19.,wide(lambda:r.wash(gust**4,540.*gust**1.3,.16,.16),.4),.25)
    # The low octave leans on neither ear. The one above it carries the thunder
    # on small speakers.
    roll=np.exp(.42*r.sway(2.6,9.))*(.4+.6*r.hump(1.9,1.,2.3)+.42*r.hump(6.2,1.5,1.5))
    r.lay(-15.,wide(lambda:r.haze(38.,98.,-2.),.85)*roll,.25)
    r.lay(-14.,wide(lambda:r.haze(105.,270.,-4.),.6)*np.roll(roll,5200),.25)
    # Bright rain tires people out, and footsteps need the room.
    r.mix=r.tint(r.mix,lambda f:(1.+(f/7600.)**4)**-.5)
    r.mix/=np.sqrt(np.mean(r.mix**2,1,keepdims=True))

# ---- The buggy

IDLE=20.                        # four-stroke cycles a second. MotorHigh turns twice as fast
FIRING=((0.,1.),(.405,.86))     # when each cylinder fires in a cycle, and how hard
# What each exhaust likes to sing, as Hz, gain and sharpness.
PIPES=(((92.,1.,1.5),(212.,1.25,2.6),(455.,1.05,3.2),(890.,.6,3.4),(1650.,.26,3.)),
       ((92.,1.,1.5),(238.,1.2,2.6),(525.,1.05,3.2),(1010.,.55,3.4),(1820.,.24,3.)))
RATTLE=((1.,1.,.013),(2.31,.6,.008),(4.12,.4,.005))

def engine(r,turns,beats):
    """An uneven twin, drawn against the angle of its crank and not the clock.

    One pipe is a little longer than the other, so the pair chatters low and high
    instead of droning. The pipes only colour the beat and never delay it. Beats
    holds the strength of every firing. Returns the growl and the rasp on it.
    """
    growl,rasp=np.zeros(r.size),np.zeros(r.size)
    grain=r.haze(260.,3400.,1.5)
    for (late,force),pipe,beat in zip(FIRING,PIPES,beats):
        lap=np.floor(turns-late)
        x=turns-late-lap
        force=force*beat[lap.astype(int)%len(beat)]
        shove,draw=x/.014,x/.064
        pulse=force*(shove*np.exp(1.-shove)-.42*draw*np.exp(1.-draw))
        shade=lambda f:f*f/(f*f+30.**2)*sum(gain*mode(f,hz,q) for hz,gain,q in pipe)
        growl+=r.tint(pulse,shade)
        rasp+=r.tint(force*grain*-np.expm1(-x/.006)*np.exp(-x/.075),shade)
    return growl,rasp

def inlet(r,turns):
    """Both cylinders draw half a cycle after they fire."""
    gulp=sum(np.sin(pi*np.clip(np.mod(turns-late-.5,1.)/.3,0.,1.))**2 for late,_ in FIRING)
    return r.haze(420.,2300.,-1.)*gulp

def valves(r,turns,laps):
    """Four light taps a cycle, none of them quite on its mark."""
    rng=r.rng
    when=(np.arange(laps)[:,None]+np.array((.12,.37,.61,.88))+.006*rng.standard_normal((laps,4))).ravel()
    at=np.interp(when,turns,np.arange(r.size))
    loud=np.tile((1.,.6,.85,.5),laps)*np.exp(.2*np.clip(rng.standard_normal(4*laps),-2.,2.))
    hz=2900.*2.**(.06*rng.standard_normal(4*laps))
    return r.chips(at,loud,hz,.0011)+.5*r.chips(at,loud,1.62*hz,.0007)

def gears(turns):
    """Straight-cut teeth. Two meshes sing with the crank and sway once a turn."""
    return sum(gain*(1.+.3*np.sin(D*turns+lean)+.2*np.sin(3.*D*turns))*np.sin(D*teeth*turns+.25*np.sin(2.*D*turns)+lean)
               for teeth,gain,lean in ((17,1.,0.),(29,.5,1.1)))

def warm(r,drive):
    """Lean the whole engine on a soft limit. It thickens and stays in step."""
    r.mix=np.tanh(drive*r.mix/np.quantile(np.abs(r.mix),.998))

def motor(r,cycles,hunt,uneven,rasp_db,inlet_db,valve_db,gear_db):
    """A steady engine on a ring, with a whole number of cycles in it.

    Play MotorLow at pitch p and MotorHigh at p/2 from the same frame. Both then
    turn at the same speed for good, and a straight crossfade holds its level.
    """
    lap=r.t/r.seconds
    turns=cycles*lap+hunt*(.7*np.sin(2.*D*lap)+.3*np.sin(5.*D*lap))
    beats=np.exp(uneven*np.clip(r.rng.standard_normal((2,cycles)),-2.,2.))
    growl,rasp=engine(r,turns,beats)
    lungs=1.+.06*r.sway(.3,1.7)
    r.lay(0.,growl*lungs,.25)
    r.lay(rasp_db,rasp*lungs,.25)
    r.lay(inlet_db,inlet(r,turns),.25)
    r.lay(valve_db,valves(r,turns,cycles),.25)
    r.lay(gear_db,gears(turns)*(1.+.12*r.sway(.3,3.)),.25)
    warm(r,1.3)

def motor_low(r):
    """Idling. It lopes, breathes and ticks, and the gears barely turn over."""
    motor(r,round(IDLE*r.seconds),.02,.07,-10.,-16.,-20.,-23.)

def motor_high(r):
    """Working. The beat closes up into a growl and the gears start to sing."""
    motor(r,2*round(IDLE*r.seconds),.006,.04,-8.,-14.,-24.,-14.)

def motor_on(r):
    """A solenoid, a hopeful starter, one cough and away. The crank settles on the
    same angle that MotorLow has after as many seconds. Start the loop silently on
    the same frame and it can be faded up underneath without a seam."""
    t=r.t
    crank=1.-ease((t-.42)/.09)
    pace=curve(t,(0.,0.),(.05,4.),(.16,7.),(.43,7.4),(.53,12.),(.74,31.),(1.,22.5),(1.16,IDLE),(1.6,IDLE))
    # Each compression holds the starter back.
    pace*=1.-.3*crank*np.cos(2.*D*np.cumsum(pace)/RATE)
    flare=np.exp(-((t-.73)/.11)**2)
    turns=np.cumsum(pace)/RATE
    settled=int(1.2*RATE)
    ahead=turns[settled]-IDLE*t[settled]
    pace+=flare*(round(ahead)-ahead)*RATE/flare[:settled+1].sum()
    turns=np.cumsum(pace)/RATE
    laps=int(turns[-1])+3
    beats=[curve(np.interp(np.arange(laps)+late,turns,t),(0.,0.),(.03,.16),(.44,.16),(.46,1.3),(.5,.5),
                 (.55,1.1),(.7,1.2),(1.1,1.),(1.6,1.)) for late,_ in FIRING]
    growl,rasp=engine(r,turns,beats)
    running=ease((t-.45)/.12)
    r.lay(0.,growl,.1)
    r.lay(-9.,rasp,.1)
    r.lay(-15.,inlet(r,turns)*running,.1)
    r.lay(-20.,valves(r,turns,int(turns[-1]))*(.25+.75*running),.1)
    r.lay(-21.,gears(turns)*running,.1)
    # The pinion lets go as the engine outruns it.
    teeth=58.*D*turns
    whirr=(np.sin(teeth+.7*np.sin(2.*teeth))+.35*np.sin(3.*teeth))*(.62-.38*np.cos(2.*D*turns))
    r.lay(-6.,whirr*crank*ease(t/.035),.1)
    r.lay(-15.,r.haze(900.,3800.,-2.)*crank*ease(t/.035)*(.7-.3*np.cos(2.*D*turns)),.1)
    r.lay(-6.,r.drop(.006,struck(640.,RATTLE,.0004,.08)))
    warm(r,1.2)

def motor_off(r):
    """The spark goes and the crank coasts. Every beat is softer and later than the
    one before. The last rocks the body on its springs, then the pipe ticks."""
    t=r.t
    stop=.64
    pace=IDLE*np.clip(1.-t/stop,0.,1.)**.75
    turns=np.cumsum(pace)/RATE
    laps=int(turns[-1])+3
    beats=[curve(np.interp(np.arange(laps)+late,turns,t),(0.,1.),(.05,1.),(.11,.52),(.3,.34),(stop,.24))
           for late,_ in FIRING]
    growl,rasp=engine(r,turns,beats)
    r.lay(0.,growl,.1)
    r.lay(-10.,rasp,.1)
    r.lay(-18.,inlet(r,turns)*pace/IDLE,.1)
    r.lay(-20.,valves(r,turns,int(turns[-1])),.1)
    r.lay(-22.,gears(turns)*np.sqrt(pace/IDLE),.1)
    r.lay(-17.,r.haze(230.,1400.,-3.)*r.press(.06,.06,.2),.05)
    for at,db in ((stop-.01,-7.),(stop+.105,-15.)):
        r.lay(db,r.thud(at,138.,72.,.05))
        r.lay(db-5.,r.drop(at+.004,struck(395.,RATTLE,.0007,.1)))
    for at,hz,db in ((.87,2630.,-21.),(1.05,2390.,-24.)):
        r.lay(db,r.drop(at,struck(hz,((1.,1.,.028),(1.48,.4,.015),(2.2,.2,.009)),.0006,.14)))
    warm(r,1.2)

def gravel(r):
    """Knobbly rubber over loose stones. The knobs give it a grain that quickens
    with pitch, so one loop serves a crawl and a sprint."""
    lugs=round(36.*r.seconds)/r.seconds
    knob=.5+.5*np.sin(D*lugs*r.t+.5*r.sway(.4,2.))
    rough=np.exp(.24*r.sway(.6,5.)+.2*r.sway(12.,60.))
    load=(.6+.4*knob)*rough
    r.lay(0.,r.grit(5200,load**2,2000.,.6,.0007,.5),.25)
    r.lay(-5.,r.grit(640,load**2,640.,.42,.0026,.4),.25)
    r.lay(-8.,r.haze(2600.,6800.,-3.)*load**1.5,.25)
    r.lay(-11.,r.haze(72.,230.,-1.)*(.55+.45*knob)*rough,.25)
    # Stones knock under the floor. They are spaced and matched so that no single
    # one marks where the loop comes round.
    count=11
    at=(np.arange(count)+r.rng.uniform(.2,.8,count))/count*r.size
    hz=1050.*2.**(.25*r.rng.standard_normal(count))
    loud=r.rng.uniform(.75,1.,count)
    r.lay(-12.,r.chips(at,loud,hz,.006)+.4*r.chips(at,loud,2.37*hz,.0035))

# ---- The body

LEDGE=((1.,1.,.026),(1.77,.6,.019),(2.86,.4,.012),(4.3,.2,.007))
BUCKLE=((1.,1.,.012),(1.46,.6,.008),(2.61,.35,.004))
STRAP=((610.,1.,.007),(1130.,.6,.005),(1890.,.25,.003))

def runner(r,ice):
    """A continuous edge through the surface. Irregular changes in load and
    loose grains keep the long descent from sounding like the engine bed."""
    w=r.sway(.52,2.34)
    cloth=np.exp(.14*w+.074*r.sway(6.,11.))
    press=cloth*np.exp(.12*r.sway(12.,36.))
    r.lay(-7.,r.haze(82.,285.,-1.)*cloth)
    r.lay(-11.,r.haze(456.,950.,-2.1)/cloth)
    if ice:
        # Compressed snow squeaks in small clusters. Air fills the gaps.
        r.lay(0.,r.haze(870.,4900.,-1.9)*press)
        r.lay(-5.,r.haze(3900.,8900.,-2.)*cloth)
        r.lay(-7.,r.grit(4900,press**2,3090.,.57,.0012,.37))
        r.lay(-8.,r.haze(347.,553.,-.6)*np.exp(.27*r.sway(1.,5.)))
    else:
        # Heavier chatter and the low resonance of earth through cloth.
        r.lay(-2.,r.haze(310.,1300.,-1.6)*press)
        r.lay(-7.,r.haze(1700.,5300.,-1.8)*cloth)
        r.lay(0.,r.grit(3770,press**2,1770.,.7,.001,.42),.25)
        r.lay(-5.,r.grit(517,press**2,536.,.48,.0028,.42),.25)

def skid(r):
    """Hip and heel go down together and the ground drags past. The pitch falls
    with the speed, a few stones skip on ahead and one heel digs in."""
    hit,rest=.046,.72
    speed=1.-.82*ease((r.t-.08)/.67)
    drag=r.press(.007,.082,.79)*(1.-ease((r.t-.54)/.26))
    rub=np.exp(.3*r.sway(9.,40.)+.3*r.sway(60.,190.))
    r.lay(-14.,r.thud(hit,142.,86.,.053))
    r.lay(-15.,r.haze(420.,2100.,-1.)*r.press(hit,.009,.028))
    r.lay(0.,r.wash(drag*rub,200.+1750.*speed**.75,.85,.75),.04)
    r.lay(-6.,r.wash(drag*np.exp(.4*r.sway(20.,70.)),4300.*speed**.5,.5,.45),.04)
    r.lay(-9.,r.wash(drag*rub,240.*speed**.5,.6,.6),.04)
    r.lay(-6.,r.grit(650,(drag*speed)**1.41,3500.*speed**.4,.5,.0013),.04)
    r.lay(-13.,r.grit(16,r.hump(.5,.07,.08),2400.,.35,.0026,.4))
    r.lay(-11.,r.thud(rest,150.,82.,.03))
    r.lay(-14.,r.haze(700.,2800.,-2.)*r.press(rest-.004,.006,.022))

def bumper(r):
    r.lay(0.,r.thud(.012,186.,82.,.041))
    r.lay(-5.,r.haze(142.,2850.,-1.8)*r.press(.009,.0014,.064))
    for at,key,db in ((.014,265.,-8.),(.032,860.,-13.),(.128,172.,-10.),(.214,729.,-16.),(.307,754.,-21.)):
        r.lay(db,r.drop(at,struck(key,RATTLE,.002,.11)))
    r.lay(-12.,r.haze(860.,4680.,-2.)*r.hump(.096,.028,.063))

def wreck(r):
    bumper(r)
    r.lay(-1.,r.thud(.048,170.,53.,.164))
    r.lay(-3.,r.wash(r.press(.034,.012,.28),glide(r.t,(.02,1150.),(.14,525.),(.49,125.)),1.2,.94))
    r.lay(-8.,r.haze(2970.,8800.,-1.)*r.press(.125,.027,.42))
    for at,key,db in ((.058,82.,-1.),(.082,228.,-5.),(.177,441.,-7.),(.412,710.,-11.),
                      (.53,436.,-13.),(.772,1350.,-16.),(.94,1450.,-19.),(1.19,870.,-20.)):
        r.lay(db,r.drop(at,struck(key,RATTLE,.002,.46)))
    r.lay(-8.,r.grit(234,r.hump(.223,.123,.295),2300.,.72,.0035,.54),.06)

def handhold(r):
    """A palm slaps the ledge, four fingers close and the glove takes the weight."""
    hit=.01
    r.lay(0.,r.haze(480.,2500.,-1.)*r.press(hit,.0009,.0095))
    r.lay(-2.,r.thud(hit,232.,128.,.024))
    for late,db in ((.014,-9.),(.024,-8.),(.037,-11.),(.055,-12.)):
        r.lay(db,r.haze(1100.,3300.,-2.)*r.press(hit+late,.0008,.0045))
    # The ledge answers. It could be timber or stone.
    r.lay(-7.,r.drop(hit,struck(318.,LEDGE,.0012,.14)))
    r.lay(-11.,r.creak(.085,.17,62.,118.,STRAP))
    sleeve=r.hump(.12,.06,.1)*np.exp(.5*r.sway(14.,60.))
    r.lay(-11.,r.wash(sleeve,glide(r.t,(.04,1500.),(.14,2700.),(.34,1900.)),.6,.6),.04)
    r.lay(-16.,r.grit(30,r.hump(.17,.05,.1),3300.,.4,.001,.5))

def vault(r):
    """A push, a turn in the air with the coat behind it, then two boots."""
    left,right=.5,.552
    r.lay(-7.,r.haze(520.,2300.,-1.)*r.press(.012,.003,.03))
    r.lay(-9.,r.thud(.012,190.,120.,.022))
    coat=r.hump(.235,.12,.11)*np.exp(.4*r.sway(10.,45.))
    r.lay(-5.,r.wash(coat,glide(r.t,(.05,850.),(.26,2500.),(.45,1700.)),.7,.6),.04)
    r.lay(-8.,r.wash(r.hump(.25,.11,.12),glide(r.t,(.05,230.),(.26,560.),(.46,300.)),.5,.5),.04)
    # A shin brushes the edge on the way past.
    r.lay(-9.,r.wash(r.press(.3,.014,.03)*np.exp(.4*r.sway(60.,180.)),1450.,.6,.6))
    for at,hz,db in ((.165,2250.,-17.),(.338,2610.,-19.)):
        r.lay(db,r.drop(at,struck(hz,BUCKLE,.0005,.09)))
    for at,size,db in ((left,1.,0.),(right,.94,-4.)):
        r.lay(db-1.,r.thud(at,205.*size,86.*size,.042))
        r.lay(db-2.,r.haze(420.,2900.,-1.)*r.press(at,.0011,.011))
        r.lay(db-6.,r.wash(r.press(at+.006,.005,.03),1250.,.7,.7))
        r.lay(db-9.,r.drop(at,struck(352.*size,LEDGE,.0009,.12)))
    r.lay(-12.,r.grit(60,r.hump(.6,.04,.1),3000.,.45,.0009,.5))
    hem=r.hump(.66,.05,.09)*np.exp(.4*r.sway(10.,45.))
    r.lay(-12.,r.wash(hem,glide(r.t,(.6,2100.),(.8,1300.)),.6,.6),.04)

def winded(r):
    """Nothing left. The shoulders drop, the coat follows them and air leaves it.
    Every band here is wider than an octave. There is no throat in it."""
    stir=np.exp(.35*r.sway(5.,22.))
    r.lay(0.,r.wash(r.hump(.17,.08,.17)*stir,glide(r.t,(.05,880.),(.45,400.)),1.1,1.),.06)
    r.lay(-8.,r.wash(r.hump(.63,.12,.12),glide(r.t,(.45,430.),(.7,680.),(.9,560.)),1.,.9),.06)
    r.lay(-5.,r.wash(r.hump(.13,.055,.12)*stir,glide(r.t,(.05,2300.),(.35,1300.)),.6,.6),.04)
    r.lay(-12.,r.wash(r.hump(.56,.07,.1)*stir,glide(r.t,(.45,1500.),(.75,2000.)),.6,.6),.04)
    # The weight comes back onto the heels, twice.
    r.lay(-9.,r.thud(.075,148.,84.,.05))
    r.lay(-14.,r.thud(.5,136.,80.,.045))
    r.lay(-19.,r.creak(.23,.14,54.,31.,STRAP))

# ---- The sheet

LOW=32.                         # nothing below this is worth the headroom
# Aim is dBFS RMS over the span, or over the whole ring when there is none. Peak
# is a ceiling in dBFS and not a target. Tail is the fade at the end of a one-shot.
# MotorOn and MotorOff are measured over whole cycles at idle, to meet MotorLow.
Cue=namedtuple('Cue','name draw seconds loop wide aim peak span tail listen')
SHEET=(
    Cue('CofferNear',coffer,2.*GLOW,True,False,-19.6,-3.2,None,0.,'open choir vowel with two slow swells and a soft halo'),
    Cue('Squall',squall,9.,True,True,-20.,-4.,None,0.,'thunder leans in at 1.9 and 6.2'),
    Cue('MotorLow',motor_low,2.5,True,False,-18.,-3.,None,0.,'50 cycles, the first fires on sample 0'),
    Cue('MotorHigh',motor_high,2.5,True,False,-18.,-3.,None,0.,'100 cycles on the same crank'),
    Cue('MotorOn',motor_on,1.6,False,False,-18.,-2.,(1.15,1.3),.3,'solenoid .01, catch .46, flare .74, idle 1.16, fade 1.3 to 1.6'),
    Cue('MotorOff',motor_off,1.25,False,False,-18.,-3.,(0.,.05),.12,'cut .05, stop .63, rock .75, ticks .87 and 1.05'),
    Cue('TyreRush',gravel,3.6,True,False,-21.,-4.,None,0.,'even all the way round'),
    Cue('PowerSlide',skid,.87,False,False,-17.,-2.8,(.07,.44),.06,'down .046, drag to .72, heel .72'),
    Cue('MotorBump',bumper,.64,False,False,-16.,-2.4,(.013,.109),.06,'spring rebound and chain chatter'),
    Cue('MotorBreak',wreck,1.67,False,False,-14.,-1.9,(.04,.19),.16,'crumpling metal, radiator hiss, loose hardware'),
    Cue('Handhold',handhold,.46,False,False,-17.5,-2.1,(.005,.085),.07,'slap .01, fingers to .065, glove .085 to .255'),
    Cue('VaultTop',vault,.92,False,False,-16.5,-2.1,(.5,.58),.1,'push .012, coat .24, shin .3, boots .5 and .552'),
    Cue('WindBack',winded,.95,False,False,-21.,-6.,(.05,.35),.12,'sag .13, heels .075 and .5, air back .63'),
    Cue('PowderGlide',lambda r:runner(r,True),4.3,True,False,-19.,-3.5,None,0.,'snow and ice under a long slide'),
    Cue('TrailGlide',lambda r:runner(r,False),4.8,True,False,-19.,-3.5,None,0.,'cloth and grit under a long slide'))

def bend(x):
    """A ceiling at one with a soft edge. It leaves the lower half alone."""
    past=np.abs(x)-.5
    return np.where(past>0.,np.sign(x)*(.5+.5*np.tanh(2.*past)),x)

def level(y,span):
    """dBFS over the stretch that sets the level."""
    if span is not None:y=y[...,int(span[0]*RATE):int(span[1]*RATE)]
    return 10.*np.log10(np.mean(y*y)+1.e-12)

def master(r,cue):
    """Clear the bottom, close the ends of a one-shot, then lean on the ceiling
    until the level is the one on the sheet. Returns the lean in dB as well."""
    y=r.tint(r.mix,lambda f:f*f/(f*f+LOW*LOW))
    if not cue.loop:y=y*ease(r.t/.0015)*ease((r.seconds-r.t)/cue.tail)
    assert np.isfinite(y).all(),cue.name
    y=y/np.abs(y).max()
    ceiling=10.**(cue.peak/20.)
    low,high=-40.,12.
    for _ in range(32):
        lean=.5*(low+high)
        out=ceiling*bend(y*10.**(lean/20.))
        if level(out,cue.span)<cue.aim:low=lean
        else:high=lean
    if cue.loop:out=out-out.mean(-1,keepdims=True)
    return out,lean

def save(path,y,rng):
    pcm=np.rint(y*32767.+rng.random(y.shape)-rng.random(y.shape)).astype('<i2')
    with wave.open(str(path),'wb') as out:
        # One row is mono and two are left and right.
        out.setparams((y.ndim,2,RATE,y.shape[-1],'NONE','not compressed'))
        out.writeframes(pcm.T.tobytes())

def verify(path,cue,lean):
    """Read a finished cue back from disk and hold it to the sheet. Returns the
    sound and the names of whatever missed."""
    with wave.open(str(path),'rb') as file:
        form=file.getnchannels(),file.getsampwidth(),file.getframerate(),file.getnframes()
        raw=file.readframes(form[3])
    assert form==(1+cue.wide,2,RATE,int(round(cue.seconds*RATE))),(cue.name,form)
    y=np.frombuffer(raw,'<i2').reshape(-1,form[0]).T/32768.
    peak,offset,found=np.abs(y).max(),np.abs(y.mean(1)).max(),level(y,cue.span)
    faults=[]
    if peak>10.**(cue.peak/20.)+.004:faults.append('peak')
    if offset>.01:faults.append('offset')
    if abs(found-cue.aim)>.25:faults.append('level')
    if cue.loop:
        # Third differences over the join, against the sharpest thousandth
        # elsewhere. Then how far half a second strays from the whole.
        seam=np.abs(np.diff(np.hstack([y[:,-3:],y[:,:3]]),3)).max()/np.quantile(np.abs(np.diff(y,3)),.999)
        if seam>6.:faults.append('seam')
        stretch=10.*np.log10(runs(y,.5,True)/np.mean(y*y)+1.e-9)
        shape='seam %.2f  half seconds %+.1f to %+.1f dB'%(seam,stretch.min(),stretch.max())
    else:
        shape='loudest at %.3f s'%(np.argmax(runs(y,.005,False))/RATE+.0025)
    print('%-11s%d ch %6.3f s  %6.2f dB rms  peak %6.2f  lean %+5.1f dB  %s  %08x\n           listen: %s'
          %(cue.name,form[0],form[3]/RATE,found,20.*np.log10(peak),lean,shape,crc32(raw),cue.listen),flush=True)
    return y,faults

def in_step(low,high):
    """How far the two engine loops agree on the phase of the first twelve orders
    of the crank, weighted by strength. One is perfect and zero is chance."""
    cycles=round(IDLE*2.5)
    a=rfft(low.reshape(cycles,-1).mean(0))[1:13]
    b=rfft(high.reshape(2*cycles,-1).mean(0))[1:13]
    return (a*b.conj()).real.sum()/np.abs(a*b).sum()

def build(folder:Path):
    """Write every cue on the sheet into a folder. One that misses its brief is
    still written and named at the end, so a bad take can be heard."""
    folder=Path(folder)
    folder.mkdir(parents=True,exist_ok=True)
    takes,missed={},{}
    for seed,cue in enumerate(SHEET):
        r=Reel(seed,cue.seconds,cue.loop,cue.wide)
        cue.draw(r)
        y,lean=master(r,cue)
        path=folder/(cue.name+'.wav')
        save(path,y,r.rng)
        takes[cue.name],faults=verify(path,cue,lean)
        if faults:missed[cue.name]=faults
    step=in_step(takes['MotorLow'][0],takes['MotorHigh'][0])
    print('MotorLow and MotorHigh are %.3f in step'%step,flush=True)
    if step<.8:missed['MotorHigh']=missed.get('MotorHigh',[])+['step']
    assert not missed,missed

if __name__=='__main__':
    if len(sys.argv)>2:sys.exit('usage: python Tools/Sound/accents.py [DIRECTORY]')
    build(Path(sys.argv[1]) if len(sys.argv)==2 else AUDIO)
