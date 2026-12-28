"""The land between the towns. Eight seamless 48 kHz beds, one for each region.

A bed is a ring with no first sample. Wind and leaves are woven from painted
40 ms frames of noise, and the last frames lap over the first. Water, animals
and their echo run round the same ring, so there is no splice to hide.

Calls are levelled against the bed around them, in the third of an octave
where they show best. Nothing keeps a steady beat at a walking or running
pace. That rhythm belongs to the other players.

    python Tools/Sound/pastures.py DIRECTORY
"""
from timbre import *
from zlib import crc32
from scipy.fft import rfft,irfft,rfftfreq,next_fast_len
from scipy.interpolate import PchipInterpolator

FPS=100                         # painted frames a second
HOP=RATE//FPS
WIN=4*HOP
F=rfftfreq(WIN,1/RATE)
OCTAVE=np.log2(np.maximum(F,1.))
# The root of a Hann window. A picture with unit power plays at unit level.
PANE=(np.sin(np.arange(WIN)*pi/WIN)*WIN/8**.5).astype(np.float32)
EDGES=90.*2.**(np.arange(22)/3)
THIRDS=((F>=EDGES[:-1,None])&(F<EDGES[1:,None]))*2./WIN**2
EARS=(-1,1)
AROUND=(-70,-24,24,70)          # enough bearings for air that comes from everywhere
# A little extra around 8 kHz reads as height.
OVERHEAD=1.+.8*np.exp(-.5*((OCTAVE-13.)/.22)**2)
# Things that ring, as ratio, gain and fade in seconds.
WOOD=((1.,1.,.085),(2.76,.3,.03),(5.4,.08,.012))
GLASS=((1.,1.,.17),(2.32,.4,.07),(4.25,.12,.03))
FROST=((1.,1.,.018),(1.58,.5,.01))

def ease(x):
    x=np.clip(x,0.,1.)
    return x*x*(3.-2.*x)

def arch(count,lean=1.,power=1.):
    """A hump from nothing to nothing. A lean below one peaks early."""
    return np.sin(pi*((np.arange(count)+.5)/count)**lean)**power

def band(octave,centre,below,above):
    """A soft band. Its centre and both widths are in octaves."""
    x=octave-centre
    return np.exp(-.5*(x/np.where(x<0.,below,above))**2)

def bloom(speed,pitch,below,above,force=1.,climb=0.):
    """Noise painted by frame and bin. Wind makes it louder, then higher.

    A climb of one is a needle or a wire, whose pitch follows the wind speed.
    """
    speed=np.maximum(speed,1.e-4)
    centre=np.log2(pitch)+climb*np.log2(speed/speed.mean())
    return band(OCTAVE,centre[:,None],below,above)*speed[:,None]**force

def thin(f,metres):
    """Distance takes the top off a sound."""
    return 10.**(-1.4e-4*metres*(f/1000.)**1.7)

def heard(f,az,side):
    """What reaches one ear from an azimuth. The head delays it and shades it.

    Low notes arrive almost alike on both sides, so nothing heavy ever hangs
    in one half of a pair of headphones.
    """
    away=np.abs(np.asarray(az,float)[...,None]-90.*side)
    lobe=1.16+.84*np.cos(np.radians(1.2*away))
    late=2.55e-4*np.where(away<90.,1.-np.cos(np.radians(away)),1.+np.radians(away-90.))
    w=1j*f/1250.
    return ((1.+lobe*w)/(1.+w)*np.exp(-1j*D*f*late)).astype(np.complex64)

def weigh(f):
    """Power that a quiet tone is worth to the ear. The usual A curve."""
    q=f*f
    r=12194.**2*q*q/((q+20.6**2)*np.sqrt((q+107.7**2)*(q+737.9**2))*(q+12194.**2))
    return 1.585*r*r

def mark(seconds):
    return int(round(seconds*RATE))

def phrase(notes):
    """Lay (seconds, line) pairs along one strip."""
    strip=np.zeros(max(mark(at)+len(line) for at,line in notes))
    for at,line in notes:add(strip,line,mark(at))
    return strip

def sing(*marks,curl=.07):
    """A whistle through marks of seconds, Hz and loudness, never quite still."""
    at,hz,loud=np.array(marks,float).T
    t=timeline(float(at[-1]))
    flutter=1.+.0022*np.sin(D*17.*t)+.0016*np.sin(D*29.3*t+1.)
    turn=D*np.cumsum(2.**PchipInterpolator(at,np.log2(hz))(t)*flutter)/RATE
    return np.maximum(PchipInterpolator(at,loud)(t),0.)*(np.sin(turn)+curl*np.sin(2.*turn))

def rasp(rates,modes,seconds):
    """Stick and slip: knocks at a changing rate, ringing through a few modes."""
    t=timeline(seconds)
    turns=np.cumsum(np.interp(t/seconds,np.linspace(0.,1.,len(rates)),rates))/RATE
    knock=np.diff(np.floor(turns),prepend=0.)
    k=timeline(.06)
    return fftconvolve(knock,sum(g*np.sin(D*hz*k)*np.exp(-k/fade) for hz,g,fade in modes))

def struck(hz,modes,soft,seconds):
    """A soft touch on something that rings."""
    t=timeline(seconds)
    y=sum(g*np.sin(D*hz*ratio*t)*np.exp(-t/fade) for ratio,g,fade in modes)
    return y*-np.expm1(-t/soft)*ease((seconds-t)/(.3*seconds))

def bubble(radius,rise=.1):
    """Water shuts on a pocket of air. It rings at three metres a second over
    its radius and chirps as it surfaces."""
    hz=3./radius
    fade=.13/radius+.0072*radius**-1.5
    t=timeline(min(.4,7./fade))
    return np.sin(D*hz*t*(1.+.5*rise*fade*t))*np.exp(-fade*t)*-np.expm1(-hz*t)

def warble(rng,hz):
    """The tea warbler. One held breath, then a flourish."""
    hold=rng.uniform(.82,1.02)
    return phrase([
        (0.,sing((0,hz*.985,0),(.16,hz,.14),(.6*hold,hz*1.005,.5),(.93*hold,hz*1.012,1.),(hold,hz*1.01,0))),
        (hold+.045,sing((0,hz*1.42,0),(.025,hz*1.55,.8),(.07,hz*1.95,.55),(.09,hz*2.05,0))),
        (hold+.15,sing((0,hz*2.9,0),(.02,hz*3.15,.85),(.055,hz*2.7,.7),(.085,hz*2.15,0))),
        (hold+.25,sing((0,hz*2.1,0),(.03,hz*2.35,.9),(.09,hz*1.8,.75),(.17,hz*1.5,.4),(.25,hz*1.4,0)))])

def hum(rng,seconds,hz):
    """A bumblebee between two flowers. Its wings labour as it lets go."""
    t=timeline(seconds)
    wander=PchipInterpolator(np.linspace(0.,seconds,9),rng.standard_normal(9))(t)
    turn=D*np.cumsum(hz*(1.+.05*np.exp(-t/.16)+.011*wander))/RATE
    return sum(np.sin(k*turn+.8*k*k)*k**-.9 for k in range(1,9))*ease(t/.11)*ease((seconds-t)/.19)

def ptarmigan(rng,count):
    """A dry rattle, then clucks that run out of breath."""
    rattle=rasp((31.,44.,37.),((1080.,1.,.0036),(1750.,.7,.0027),(2600.,.3,.002)),.44)
    notes=[(0.,.8*rattle/np.abs(rattle).max()*arch(len(rattle),1.4,.8))]
    at=.54
    for i in range(count):
        k=i/count
        t=timeline(.068+.03*k)
        turn=D*np.cumsum(rng.uniform(1120.,1200.)*(1.1-.36*t/t[-1]))/RATE
        cluck=(np.sin(turn)+.5*np.sin(2.02*turn)+.2*np.sin(3.1*turn))*(1.+.6*np.sin(D*86.*t))
        notes.append((at,cluck*arch(len(t),.55,1.1)*(.9-.5*k)))
        at+=.108+.17*k**1.8
    return phrase(notes)

def twitter(rng,seconds,low,high,pace,again):
    """Quick small slurs. Each is said a few times before the next one."""
    notes=[]
    at=0.
    while at<seconds:
        long=rng.uniform(.55,.95)/pace
        a,b,c=low*(high/low)**rng.random(3)
        loud=rng.uniform(.35,1.)
        note=sing((0,a,0),(.3*long,b,loud),(.7*long,(b*c)**.5,.7*loud),(long,c,0))
        for _ in range(int(rng.integers(1,again+1))):
            notes.append((at,note))
            at+=rng.uniform(1.,1.25)/pace
    return phrase(notes)

def swallows(rng):
    """Contact notes on the wing and one quick jumble of song."""
    notes=[]
    at=0.
    for _ in range(int(rng.integers(2,5))):
        hz=rng.uniform(.9,1.08)
        chirp=sing((0,3000*hz,0),(.02,4600*hz,1.),(.038,4000*hz,.6),(.062,2800*hz,0))
        notes.append((at,chirp*rng.uniform(.5,1.)))
        at+=rng.uniform(.16,.62)
    notes.append((at+.1,.7*twitter(rng,rng.uniform(.5,.9),2600.,4500.,13.,2)))
    return phrase(notes)

def cascade(rng,top,count):
    """A canyon wren. Clear slurs tumble down the rock and slow."""
    notes=[]
    at=0.
    for i in range(count):
        k=i/(count-1)
        hz=top*2.**(-1.3*k**.85)*rng.uniform(.985,1.015)
        long=.09+.07*k
        notes.append((at,sing((0,hz*.9,0),(.2*long,hz*1.1,.95-.35*k),(.55*long,hz*.95,.8-.3*k),(long,hz*.76,0))))
        at+=.12+.2*k**1.5
    return phrase(notes)

def plover(hz):
    """Two notes over open ground. The second is a question."""
    call=sing((0,hz*.97,0),(.05,hz,.7),(.13,hz*.96,.35),(.19,hz*1.02,.5),(.34,hz*1.4,1.),(.42,hz*1.45,0))
    return phrase([(0.,call),(1.15,.7*call)])

def riin(hz,rings):
    """A bell cricket. Two wings slightly out of tune make the shimmer."""
    t=timeline(.47)
    ring=(np.sin(D*hz*t)+np.sin(D*(hz+34.)*t))*arch(len(t),.75,1.2)
    return phrase([(.56*i,ring*np.sin(pi*((i+.6)/(rings+.2))**.8)) for i in range(rings)])

def frog(hz,beat,seconds):
    """A throat full of quick pulses, loudest just before it stops."""
    y=rasp((1.12*beat,beat,.86*beat),((hz,1.,.010),(2.23*hz,.5,.006),(3.4*hz,.16,.004)),seconds)
    return y*arch(len(y),1.7,.8)

def drip(rng):
    """A drop lands, shuts a bubble under itself and leaves a smaller one."""
    size=rng.uniform(.0019,.0042)
    return phrase([(0.,.4*bubble(.4*size)),(.013,bubble(size,.16)),(rng.uniform(.07,.13),.3*bubble(.78*size,.16))])

def creak(rng):
    """A wooden axle that sticks, slips and lets go."""
    pull=rng.uniform(.85,1.15)
    y=rasp([pull*rate for rate in (13.,34.,27.,11.)],
           ((410.,1.,.014),(735.,.7,.009),(1290.,.35,.005)),rng.uniform(.7,1.1))
    return y*arch(len(y),.8,1.1)

def groan(rng,seconds,hz):
    """Grains slide in step until the slope hums. Upper partials carry it on
    small speakers and spare the bottom octave."""
    t=timeline(seconds)
    wander=PchipInterpolator(np.linspace(0.,seconds,13),rng.standard_normal(13))(t)
    turn=D*np.cumsum(hz*(1.04-.09*t/seconds+.008*wander))/RATE
    y=sum(g*np.sin(k*turn+k) for k,g in ((1,.8),(2,.55),(3,.3),(4,.14)))
    return y*(1.+.25*np.sin(D*5.2*t+wander))*arch(len(t),.8,1.7)

class Vale:
    """One bed on its ring. Lay the textures, settle them, then add the calls.

    Levels are dB against a unit bed, times are seconds and distances metres.
    Azimuth runs from -90 at the left ear to 90 at the right. A lag is a count
    of painted frames, 10 ms each.
    """
    def __init__(self,seed,seconds):
        self.rng=np.random.default_rng([7351,seed])
        self.seconds=seconds
        self.frames=seconds*FPS
        self.size=seconds*RATE
        self.f=rfftfreq(self.size,1/RATE)
        self.loom=np.zeros((2,self.frames,len(F)),np.complex64)
        self.bed=np.zeros((2,self.size))
        self.calls=np.zeros((2,self.size))
        self.send=np.zeros(self.size)

    # ---- Curves by frame. All of them close on the ring.

    def sway(self,low,high):
        """Unit noise that wanders between two rates in Hz."""
        f=rfftfreq(self.frames,1/FPS)
        z=self.rng.standard_normal((2,len(f)))
        y=irfft((z[0]+1j*z[1])*((f>=low)&(f<=high)),self.frames)
        return y/y.std()

    def breeze(self,calm,gusts,rough=.1):
        """Wind speed. A gust is its peak time, rise, fall and height."""
        t=np.arange(self.frames)/FPS
        speed=np.full(self.frames,float(calm))
        for peak,rise,fall,height in gusts:
            for lap in (-1,0,1):
                x=t-peak+lap*self.seconds
                speed+=height*np.exp(-(x/np.where(x<0.,rise,fall))**2)
        return np.maximum(speed*(1.+rough*self.sway(.2,1.8)),.05)

    def wheel(self,pace):
        """Turns made so far at a pace in Hz, trimmed to a whole number a lap."""
        turns=np.cumsum(pace)/FPS
        return turns*round(float(turns[-1]))/turns[-1]

    def moments(self,rate):
        """Random times for a rate in events a second."""
        pile=np.cumsum(rate)/FPS
        count=int(self.rng.poisson(pile[-1]))
        frame=np.searchsorted(pile,self.rng.random(count)*pile[-1])
        return (frame+self.rng.random(count))/FPS

    def mottle(self,depth,slow,fast,knit=.6):
        """Flicker by frame and bin. Knit is the share all pitches have in common."""
        knots=np.arange(5.4,15.5,.6)
        lace=np.maximum(1.-np.abs(np.clip(OCTAVE,knots[0],knots[-1])-knots[:,None])/.6,0.)
        lace/=np.sqrt((lace**2).sum(0))
        own=np.stack([self.sway(slow,fast) for _ in knots],1)
        return np.exp(depth*((1.-knit)**.5*own@lace+knit**.5*self.sway(slow,fast)[:,None]))

    # ---- Textures

    def paint(self,db,shade,az,metres):
        """Lay one body of noise on the loom. Its azimuth may move by frame."""
        shade=shade*thin(F,metres)
        shade=shade*10.**(db/20.)/np.sqrt((shade**2).sum(1).mean())
        z=self.rng.standard_normal((2,)+shade.shape,np.float32)
        z=(z[0]+1j*z[1])*shade.astype(np.float32)
        for ear,side in enumerate(EARS):self.loom[ear]+=z*heard(F,az,side)

    def field(self,db,speed,hue,fans,metres,lag=0,flicker=0.,rate=(4.6,14.),drift=0.,tint=1.):
        """One wind heard on several bearings. It reaches the right ear a lag
        after it passes the middle, and the left ear as long before."""
        for az in fans:
            here=np.roll(speed,round(lag*az/90.))*np.exp(.16*self.sway(.1,1.))
            shade=tint*bloom(here,*hue)
            if flicker:shade=shade*self.mottle(flicker,*rate)
            self.paint(db-10.*np.log10(len(fans)),shade,np.clip(az+drift,-88.,88.),metres)

    def wrap(self,ring,at,line):
        """Add a line to a mono ring. What runs off the end comes round again."""
        i=mark(at)%self.size
        k=min(len(line),self.size-i)
        ring[i:i+k]+=line[:k]
        ring[:len(line)-k]+=line[k:]

    def spread(self,db,lines,metres,colour=1.):
        """Turn mono rings to their own azimuths and lay them on the bed."""
        s=np.zeros((2,len(self.f)),complex)
        colour=colour*thin(self.f,metres)
        for az,line in lines:
            line=rfft(line)*colour
            for ear,side in enumerate(EARS):s[ear]+=line*heard(self.f,az,side)
        y=irfft(s,self.size)
        self.bed+=y*10.**(db/20.)/np.sqrt(np.mean(y**2))

    def grades(self,count,wild):
        """Uneven strengths without a freak among them."""
        return np.exp(wild*np.clip(self.rng.standard_normal(count),-3.,2.))

    def strew(self,db,pitch,below,above,metres,fans):
        """Small dry contacts. Each one lands and then scrapes twice more."""
        lines=[]
        for az,times in fans:
            hit=self.rng.choice((-1.,1.),len(times))*self.grades(len(times),.7)
            line=np.zeros(self.size)
            for late,loud in ((0.,1.),(.004,.6),(.011,.35)):
                at=(times+late*self.rng.standard_exponential(len(times)))*RATE
                line+=np.bincount(at.astype(int)%self.size,loud*hit,self.size)
            lines.append((az,line))
        self.spread(db,lines,metres,band(np.log2(np.maximum(self.f,1.)),np.log2(pitch),below,above))

    def burble(self,db,small,large,metres,fans,rise=.1,wild=.6):
        """Water out of sight. Bubbles of every size, by radius in millimetres."""
        lines=[]
        for az,times in fans:
            line=np.zeros(self.size)
            radii=.001*small*(large/small)**self.rng.random(len(times))**1.7
            gains=radii**.25*self.grades(len(times),wild)
            for at,radius,gain in zip(times,radii,gains):self.wrap(line,at,gain*bubble(radius,rise))
            lines.append((az,line))
        self.spread(db,lines,metres)

    def puff(self,loud,pitch,below,above,flicker=0.):
        """A short stroke of painted noise as a line of its own."""
        shade=bloom(loud,pitch,below,above)
        if flicker:shade=shade*self.mottle(flicker,5.,16.)[:len(shade)]
        z=self.rng.standard_normal((2,)+shade.shape)
        y=irfft((z[0]+1j*z[1])*shade,WIN)*PANE
        line=np.zeros((len(y)+3)*HOP)
        for j in range(4):
            strip=y[j::4].ravel()
            line[j*HOP:j*HOP+len(strip)]+=strip
        return line

    def settle(self):
        """Weave the loom into the bed, then measure what calls must stand above."""
        y=irfft(self.loom,WIN)*PANE
        self.loom=None
        for j in range(4):self.bed+=np.roll(y[:,j::4].reshape(2,-1),j*HOP,1)
        self.floor=(np.abs(rfft(self.bed.reshape(2,-1,WIN)))**2).mean(0)@THIRDS.T
        self.power=self.floor.sum(1).mean()

    # ---- Calls

    def lift(self,at,line,over):
        """Gain that stands a line this many dB clear of the bed around it.

        The ear sums about 120 ms and listens in the band that shows most. The
        small constant is the hush of a room. No call may outgrow the bed.
        """
        p=np.abs(rfft(np.pad(line,(WIN,2*WIN-len(line)%WIN)).reshape(-1,WIN)))**2@THIRDS.T
        p=(p[:-2]+p[1:-1]+p[2:])/3.
        first=int(at*RATE/WIN)
        near=np.arange(first-12,first+len(p)+12)%len(self.floor)
        floor=self.floor[near].mean(0)+1.e-3*self.power
        return min(10.**(over/20.)/np.sqrt((p/floor).max()),.8*np.sqrt(self.power/p.sum(1).max()))

    def turn(self,at,line,az):
        n=next_fast_len(len(line)+64,real=True)
        f,s=rfftfreq(n,1/RATE),rfft(line,n)
        for ear,side in enumerate(EARS):self.wrap(self.calls[ear],at,irfft(s*heard(f,az,side),n))

    def put(self,at,line,az,metres,over):
        """Stand a call in the land, or carry it along a path of azimuths."""
        n=next_fast_len(len(line)+192,real=True)
        line=np.pad(line,(96,n-96-len(line)))
        line=irfft(rfft(line)*thin(rfftfreq(n,1/RATE),metres),n)
        line*=self.lift(at,line,over)
        self.wrap(self.send,at,line*(metres/(metres+70.))**.5)
        if np.ndim(az)==0:
            self.turn(at,line,az)
            return
        # Overlapping 60 ms pieces, each a little further along.
        step=3*HOP
        count=-(-n//step)
        line=np.pad(line,(step,(count+1)*step-n))
        fade=np.sin(np.arange(2*step)*pi/(2*step))**2
        for i in range(count+1):
            where=np.interp(i/count,np.linspace(0.,1.,len(az)),az)
            self.turn(at+(i-1)*step/RATE,line[i*step:(i+2)*step]*fade,where)

    def echo(self,wet,seconds,top,cliffs=()):
        """The land answers the calls: a soft tail with rock faces standing in it."""
        t=timeline(seconds)
        room=[]
        for _ in EARS:
            tail=noise(t,self.rng,260,1100)*np.exp(-6.9*t/seconds)+.7*noise(t,self.rng,1100,top)*np.exp(-12.*t/seconds)
            tail*=ease(t/.035)
            for late,loud in cliffs:
                tail+=loud*noise(t,self.rng,300,.7*top)*np.exp(-.5*((t-late)/.018)**2)
            room.append(tail)
        room=np.stack(room)
        room*=wet/np.sqrt((room**2).sum(1).mean())
        self.calls+=irfft(rfft(self.send)*rfft(room,self.size),self.size)

    # ---- Finish

    def master(self):
        """Clear the lowest octave, ride the swells and set the level."""
        low=(1.+(62./np.maximum(self.f,.01))**6)**-.5
        # A shallow dip where boots scuff.
        feet=1.-.2*np.exp(-.5*(np.log2(np.maximum(self.f,1.)/1500.)/.8)**2)
        s=rfft(self.bed+self.calls)*low*feet
        s[:,0]=0.
        y=irfft(s,self.size)
        # Swells stop short of 3.5 dB over the mean. Lulls may fall by twice that.
        power=(y.reshape(2,-1,HOP)**2).mean((0,2))
        frame=np.arange(self.frames)
        blur=np.exp(-.5*(np.minimum(frame,self.frames-frame)/70.)**2)
        swell=10.*np.log10(irfft(rfft(power)*rfft(blur/blur.sum()),self.frames)/power.mean())
        held=np.where(swell>0.,3.5*np.tanh(swell/3.5),7.*np.tanh(swell/7.))
        y*=np.interp(np.arange(self.size)/HOP-.5,frame,10.**((held-swell)/20.),period=self.frames)
        # Dark beds sit a touch higher and bright ones lower, so a border is
        # a change of place and not of volume. Neither ear carries the bed.
        p=(np.abs(rfft(y.reshape(2,-1,WIN)))**2).mean((0,1))
        bright=10.*np.log10((p*weigh(F)).sum()/p.sum())
        aim=-23.+np.clip(.5*(-2.5-bright),-.7,.7)
        y*=10.**(aim/20.)/np.sqrt(np.mean(y**2,1,keepdims=True))
        # Rarely touched. Bends anything past .5 and never lets it reach .8.
        past=np.abs(y)-.5
        y=np.where(past>0.,np.sign(y)*(.5+.3*np.tanh(past/.3)),y)
        return y-y.mean(1,keepdims=True)

    def save(self,path):
        y=self.master()
        dither=self.rng.random(y.shape)-self.rng.random(y.shape)
        pcm=np.rint(y*32767.+dither).astype('<i2').T
        with wave.open(str(path),'wb') as out:
            out.setparams((2,2,RATE,self.size,'NONE','not compressed'))
            out.writeframes(pcm.tobytes())

def petal(v,seconds,az):
    """A petal sinks in slow swings, each longer than a stride. Returns its
    sound and the path it takes."""
    s=np.linspace(0.,1.,round(seconds*FPS))
    swing=D*.45*seconds*s
    line=v.puff(np.abs(np.cos(swing))**1.4*arch(len(s),.9,.7),4900.*2.**(-1.1*s),.4,.35)
    return line,az+24.*np.sin(swing)*(1.-.4*s)

def terraces():
    """Tea Terraces. Boughs at three depths slide past each other overhead."""
    v=Vale(0,31)
    r=v.rng
    wind=v.breeze(.3,((5.,2.,2.9,.5),(13.9,1.6,2.2,.34),(22.6,2.5,3.1,.58)))
    v.field(-3.,wind,(290,.85,1.1,.7,.25),AROUND,60,lag=90)
    # One sway moves them all, the near ones most.
    sway=v.sway(.06,.3)
    for az,metres,db,lag in ((-32,5,-15.,0),(42,7,-15.5,50),(-64,15,-16.,-40),(8,20,-16.5,30),
                             (66,24,-17.,90),(-18,60,-18.,140),(32,85,-18.5,200)):
        v.field(db,np.roll(wind,lag),(2200,.95,.8,1.25,.3),(az,),metres,
                flicker=.5,drift=75.*sway/metres,tint=OVERHEAD)
    v.strew(-14.5,3100,.8,.6,6,[(az,v.moments(12.+750.*np.roll(wind,lag)**2.6))
                                for az,lag in ((-36,0),(-6,25),(40,50))])
    v.settle()
    # Each lull has one visitor. A second bird replies from the far terraces.
    v.put(8.7,warble(r,1240),-50,90,8)
    v.put(17.3,warble(r,1400),57,150,6)
    # A bumblebee works along the camellias, across the join of the ring.
    for at,seconds,path in ((27.8,1.3,(-44,-14)),(29.7,.7,(-14,4)),(30.9,2.,(4,30,70))):
        v.put(at,hum(r,seconds,171),path,4,5)
    v.echo(.45,1.3,4200,((.21,.9),))
    return v

def ridge():
    """Snowcap Ridge. Firs sigh at the pitch of the wind and snow keeps the rest."""
    v=Vale(1,37)
    r=v.rng
    wind=v.breeze(.36,((6.4,3.,4.,.48),(18.6,2.6,3.3,.34),(29.2,3.4,4.2,.54)),.07)
    v.field(-3.6,wind,(205,.7,1.,.8,.3),AROUND,180,lag=150)
    for az,metres,lag in ((-58,14,-50),(-8,38,40),(40,20,100),(72,60,180)):
        v.field(-10.4,np.roll(wind,lag),(760,.5,.7,1.5,.8),(az,),metres,flicker=.25,rate=(.3,1.8))
    # The saddle blows across its own edge. Spindrift ticks over the crust.
    v.field(-13.5,np.roll(wind,90),(400,.13,.16,2.,.3),(26,),260)
    v.field(-19.,wind,(4200,.8,.5,2.2,.4),(-40,50),10,lag=100,flicker=.5)
    v.settle()
    for at,count,az,metres,over in ((12.2,9,-36,190,8),(15.3,4,54,330,5),(24.1,7,18,240,7)):
        v.put(at,ptarmigan(r,count),az,metres,over)
    # A bough lets go of its powder.
    for at,path,metres in ((9.4,(-50,-44),9),(32.2,(34,40),15)):
        v.put(at,v.puff(arch(140,.45,1.3),np.geomspace(2600,620,140),.6,.7),path,metres,5)
    v.echo(1.,3.,2600,((.72,1.6),(1.31,1.)))
    return v

def blossom():
    """Blossom Wood. Dry leaf rustle, thin bamboo and passing swallows."""
    v=Vale(2,34)
    r=v.rng
    wind=v.breeze(.28,((6.6,2.,2.8,.36),(17.6,1.8,2.6,.28),(28.4,2.3,3.,.4)))
    v.field(-5.5,wind,(300,.85,1.,.6,.2),AROUND,50,lag=80)
    v.field(-13.5,wind,(4000,.7,.55,1.3,.25),(-70,18,62),14,lag=70,flicker=.55,rate=(5.,15.))
    v.field(-9.4,wind,(1750,.76,.85,.7,.18),(-51,-17,38,66),18,lag=44,flicker=.54,rate=(3.,13.))
    v.settle()
    for at,seconds,az,over in ((10.6,4.2,-8,4),(23.2,3.7,34,3),(31.4,4.,-32,3)):
        v.put(at,*petal(v,seconds,az),3,over-.7)
    for at,path,metres,over in ((13.2,(-48,-12,36),30,6),(24.6,(56,20,-26),55,5),(2.2,(24,56),95,3)):
        v.put(at,swallows(r),path,metres,over)
    v.echo(.55,1.4,3800)
    return v

def brook():
    """A separate mix for the shallow margin of the water."""
    v=Vale(82,31)
    flow=v.breeze(.62,((3.4,3.2,3.8,.34),(21.,4.2,4.4,.38)),.05)
    v.field(-9.,flow,(520,1.,1.,1.,.2),AROUND,19,lag=54)
    def stream(rate,*fans):
        # Bubbles come in runs, and each stretch of water has its own.
        return [(az,v.moments(rate*flow**2.5*np.exp(.4*v.sway(.3,1.8)+.35*v.sway(5.,12.)))) for az in fans]
    v.burble(-14.,.7,4.,8,stream(108.,-54,-38,-25))
    v.burble(-18.,5.,12.,8,stream(1.3,-46,-32),wild=.3)
    v.field(-17.,flow,(1300,1.,.9,1.5),(-50,-30),8,flicker=.45,rate=(6.,18.))
    v.burble(-15.5,.5,2.2,26,stream(99.,46,59,72))
    v.settle()
    # A koi takes something from the surface.
    gulp=phrase([(0.,.3*bubble(.0045)),(.045,bubble(.0096,.24)),(.17,.4*bubble(.0066,.2))])
    v.put(9.2,gulp,-30,7,.2)
    v.put(27.2,gulp,-21,10,-1)
    v.echo(.55,1.4,3800)
    return v

def maples():
    """Maple Vale. Dry leaves, market ribbons and a cricket on silver wings."""
    v=Vale(3,29)
    wind=v.breeze(.25,((4.2,1.5,2.4,.56),(12.8,1.8,2.2,.42),(21.6,1.7,2.8,.6)),.12)
    v.field(-3.6,wind,(280,.8,1.05,.7,.2),AROUND,50,lag=80)
    v.field(-9.5,wind,(2900,1.,.75,1.5,.25),(-62,-16,34,70),13,lag=90,flicker=.65,rate=(5.,16.))
    v.strew(-13.5,3500,.75,.6,10,[(az,v.moments(8.+900.*np.roll(wind,lag)**2.6))
                                  for az,lag in ((-58,-50),(14,15),(64,60))])
    # Paper hangs still until there is wind enough to lift it.
    ribbons=[]
    for az,metres,beat,lag in ((-40,6,9.5,0),(-14,9,11.5,25),(26,7,8.6,35),(50,11,10.5,60)):
        here=np.roll(wind,lag)
        flap=v.wheel(beat*(.55+.6*here)*np.exp(.1*v.sway(.3,1.8)))
        raised=(.5-.5*np.cos(D*flap))**2*ease((here-.38)/.4)*np.exp(.35*v.sway(.5,1.9))
        v.paint(-17.5,bloom(raised,2500,.8,.65),az,metres)
        ribbons.append((az,v.moments(700.*raised)))
    v.strew(-14.5,3700,.6,.5,8,ribbons)
    # A paper pinwheel on a stall answers each gust late.
    spin=v.wheel(.4+32.*ease((np.roll(wind,70)-.33)/.5))
    vanes=np.interp(np.arange(1,round(float(spin[-1]))),spin,np.arange(v.frames))/FPS
    v.strew(-19.,1900,.55,.5,12,[(20,vanes)])
    v.settle()
    for at,rings,hz,az,metres,over in ((7.3,6,4080,-64,24,6),(16.3,4,4310,52,36,4),(25.6,5,4080,-62,24,5)):
        v.put(at,riin(hz,rings),az,metres,over)
    v.echo(.4,1.1,4200)
    return v

def dunes():
    """Saffron Dunes. Sand on the move, a slope that settles, a wren on the mesa."""
    v=Vale(4,36)
    r=v.rng
    wind=v.breeze(.33,((7.6,3.2,4.4,.48),(19.6,2.8,3.4,.36),(30.4,3.,3.8,.5)),.07)
    v.field(-3.2,wind,(245,.75,1.05,.8,.35),AROUND,120,lag=140)
    v.field(-8.,wind,(600,.5,.65,1.4,.5),(-44,10,56),90,lag=180,flicker=.2,rate=(.3,1.8))
    v.strew(-20.,5000,.6,.45,8,[(az,v.moments(5.+420.*np.roll(wind,lag)**3))
                                for az,lag in ((-52,-70),(6,10),(60,90))])
    v.settle()
    # Sheets of fine sand cross in front, higher as they quicken.
    for at,seconds,path,metres,over in ((4.4,5.,(-72,-30,40),8,5),(10.9,2.4,(56,22,-4),18,3),
            (17.4,4.4,(-50,0,66),12,5),(27.8,5.2,(74,10,-52),8,5),(33.2,2.,(-18,44),22,3)):
        rise=arch(round(seconds*FPS),.85,1.5)
        v.put(at,v.puff(rise,3900.*2.**(.55*rise),.65,.42,.35),path,metres,over)
    for at,hz,az,metres,over in ((22.8,104,-12,60,18),(8.6,97,18,130,12)):
        v.put(at,groan(r,4.8,hz),az,metres,over)
        v.put(at+.4,v.puff(arch(430,.5,1.4),np.geomspace(1500,780,430),.6,.7,.3),(az-16,az+4),.5*metres,4)
    v.put(13.4,cascade(r,4700,12),46,170,10)
    v.put(35.1,cascade(r,4300,7),-56,240,8)
    v.echo(.5,1.3,3600,((.36,1.6),(.83,.8)))
    return v

def downs():
    """Goldwind Downs. Waves of grain, an old mill and chimes a field away."""
    v=Vale(5,35)
    r=v.rng
    wind=v.breeze(.36,((2.4,1.2,2.,.4),(8.6,1.5,2.2,.54),(14.,1.2,1.8,.32),(21.4,1.6,2.4,.58),(27.,1.2,1.9,.36)))
    v.field(-3.6,wind,(310,.85,1.1,.8,.3),AROUND,80,lag=110)
    # The near row goes by in two seconds and the far row takes four.
    v.field(-8.5,wind,(2600,.9,.7,1.7,.45),(-76,-50,-25,0,25,50,76),7,lag=120,flicker=.5,rate=(5.,16.))
    v.field(-11.,wind,(1650,.85,.8,1.5,.4),(-62,-20,20,62),55,lag=280,flicker=.35)
    v.strew(-14.,3300,.7,.55,7,[(az,v.moments(15.+800.*np.roll(wind,round(1.3*az))**2.8)) for az in (-60,-20,20,60)])
    # Dry stalks break under the crest.
    v.strew(-20.,2000,.35,.4,9,[(az,v.moments(1.+60.*np.roll(wind,round(1.3*az))**3.5)) for az in (-45,0,45)])
    v.settle()
    # Twenty sails fill one lap, and the axle complains once a turn.
    for i in range(20):
        v.put(.3+1.75*i,v.puff(arch(92,.8,1.6),np.geomspace(430,290,92),.5,.6),(30,38),45,r.uniform(-4.,-1.5))
    for i in range(5):
        v.put(1.+7.*i+r.uniform(-.2,.2),creak(r),35,45,r.uniform(1.,4.))
    for at,count in ((9.3,5),(22.1,7),(27.7,3)):
        for _ in range(count):
            v.put(at,struck(r.choice((590.,688.,823.,947.,1145.)),WOOD,.003,.5),-42+r.uniform(-3.,3.),75,r.uniform(0.,5.))
            at+=.09+r.exponential(.34)
    # A lark goes up whenever the wind drops.
    for at,seconds,path,metres,over in ((30.6,4.4,(-26,10),120,7),(16.7,2.,(12,28),140,5)):
        song=twitter(r,seconds,2300.,4600.,11.,6)
        v.put(at,song*arch(len(song),.9,.7),path,metres,over)
    v.echo(.3,1.,3800)
    return v

def flats():
    """Mirror Flats. A high thin wind, and crystal that grows while you listen."""
    v=Vale(6,33)
    r=v.rng
    wind=v.breeze(.36,((5.6,2.2,3.,.48),(15.,2.4,2.6,.38),(25.8,2.8,3.3,.54)),.08)
    v.field(-3.8,wind,(320,.8,.95,.6,.2),AROUND,90,lag=90)
    v.field(-7.5,wind,(1100,.65,.85,1.3,.4),(-66,-20,30,72),40,lag=110,flicker=.25,rate=(.3,1.8))
    # Cut edges whistle under their breath. Each keeps drifting off its note.
    for hz,az,db in ((770,-50,-14.),(1310,36,-15.5),(2060,6,-17.5)):
        v.field(db,wind*np.exp(.45*v.sway(.06,.5)),(hz*2.**(.1*v.sway(.05,.4)),.1,.12,1.6,.15),(az,),30)
    v.settle()
    for at in v.moments(np.full(v.frames,2.1)):
        v.put(at,struck(2800.*2.3**r.random(),FROST,.0008,.12),r.uniform(-76.,76.),r.uniform(2.,14.),r.uniform(-5.,3.))
    for at in v.moments(np.full(v.frames,.7)):
        v.put(at,bubble(r.uniform(.0012,.0026),.14),r.uniform(-60.,60.),r.uniform(5.,15.),r.uniform(0.,5.))
    # A front of crystal creeps over a pan. Each break is higher and further out.
    for at,az,count in ((9.8,-20,20),(20.3,28,16),(31.6,-4,22)):
        for i in range(count):
            k=i/count
            ping=struck(2700.*2.**(.95*k)*r.uniform(.94,1.06),FROST,.0008,.12)
            v.put(at,ping,az+r.uniform(-1.,1.)*(6.+46.*k),5,r.uniform(-2.,3.)-3.*k)
            at+=r.uniform(.6,1.4)*(.15-.1*k)
    # Glass drops on the salt willows touch as the gust lets them go.
    for at,az,count in ((6.9,56,5),(16.4,-58,4),(27.3,58,6)):
        for _ in range(count):
            v.put(at,struck(r.uniform(2300.,3700.),GLASS,.0035,.8),az+r.uniform(-5.,5.),34,r.uniform(0.,5.))
            at+=.07+r.exponential(.26)
    v.put(11.9,plover(2050),60,130,8)
    v.put(22.2,plover(1980),-46,190,5)
    v.echo(.8,2.2,5200,((.31,.8),))
    return v

def marsh():
    """Moonlit Marsh. Frogs confer, caps drip and fireflies hand a light along."""
    v=Vale(7,32)
    r=v.rng
    wind=v.breeze(.28,((9.,3.,3.4,.34),(24.8,3.2,3.6,.4)),.07)
    v.field(-3.,wind,(230,.75,.95,.8,.2),AROUND,70,lag=100)
    v.field(-12.,wind,(1800,.8,.65,1.5,.3),(-64,12,58),18,lag=100,flicker=.35)
    v.burble(-16.,2.5,9.,10,[(az,v.moments(4.*np.exp(.5*v.sway(.1,1.)))) for az in (-56,-14,30,66)],rise=.2,wild=.4)
    v.settle()
    for start,stop in ((1.6,6.4),(17.6,22.)):
        for hz,beat,az,metres in ((380,29,-60,46),(432,33,-36,60),(334,26,-15,78)):
            at=start+r.uniform(0.,1.1)
            while at<stop:
                v.put(at,frog(hz*r.uniform(.97,1.03),beat,r.uniform(.34,.52)),az,metres,r.uniform(1.,5.))
                at+=r.uniform(1.15,2.)
    # Small ones answer from the other bank.
    for start,stop in ((8.,11.6),(23.6,27.4)):
        for hz,beat,az,metres in ((1820,66,38,30),(2050,73,61,46),(1690,61,20,62)):
            at=start+r.uniform(0.,1.4)
            while at<stop:
                peep=frog(hz,beat,.15)
                bout=phrase([(.185*i,peep*r.uniform(.7,1.)) for i in range(int(r.integers(3,6)))])
                v.put(at,bout,az,metres,r.uniform(1.,5.))
                at+=r.uniform(1.7,2.7)
    at=0.
    while at<30.4:
        at+=r.uniform(1.,3.2)
        v.put(at,drip(r),r.uniform(-72.,72.),r.uniform(4.,24.),r.uniform(4.,9.))
    for at,az in ((7.4,-30),(14.6,12),(22.4,-48),(30.2,40)):
        mud=[(.13*i+r.uniform(0.,.06),bubble(r.uniform(.009,.015),.22)*r.uniform(.5,1.)) for i in range(int(r.integers(2,5)))]
        v.put(at,phrase(mud),az,9,4)
    for start,way in ((13.,1),(29.2,-1)):
        for i in range(7):
            glow=v.puff(arch(95,.8,1.8),r.uniform(2450.,3350.),.045,.045)
            v.put(start+.52*i,glow,way*(-66+22*i),8,r.uniform(2.,5.))
    v.echo(.9,1.9,3400,((.17,.7),))
    return v

REGIONS=(terraces,ridge,blossom,maples,dunes,downs,flats,marsh)

def verify(path,seconds):
    """Read a finished bed back from disk and hold it to the brief."""
    with wave.open(str(path),'rb') as file:
        form=file.getnchannels(),file.getsampwidth(),file.getframerate(),file.getnframes()
        raw=file.readframes(form[3])
    name=path.stem
    assert 27<=seconds<=38 and form==(2,2,RATE,seconds*RATE) and len(raw)==4*form[3],(name,form,len(raw))
    y=np.frombuffer(raw,'<i2').reshape(-1,2).T/32768.
    peak,offset=np.abs(y).max(),np.abs(y.mean(1)).max()
    rms=10.*np.log10(np.mean(y**2,1))
    assert peak<.87 and offset<1.e-4 and np.all(np.abs(rms+23.)<1.),(name,peak,offset,rms)
    # Third differences over the join, against the sharpest thousandth elsewhere.
    seam=np.abs(np.diff(np.hstack([y[:,-3:],y[:,:3]]),3)).max()/np.quantile(np.abs(np.diff(y,3)),.999)
    f=rfftfreq(form[3],1/RATE)
    s=np.abs(rfft(y))**2
    bass=s[:,f<55.].sum()/s.sum()
    fold=10.*np.log10(np.mean(y.mean(0)**2)/np.mean(y**2))
    assert seam<6. and bass<.02 and fold>-3.6,(name,'seam, bass, mono',seam,bass,fold)
    power=(y.reshape(2,-1,HOP)**2).mean((0,2))
    def run(span):
        # Level of every stretch this long, round the join, against the whole.
        n=round(span*FPS)
        return 10.*np.log10(np.convolve(np.r_[power,power[:n-1]],np.ones(n)/n,'valid')/power.mean())
    start,rest=run(.1).max(),run(2.5).min()
    # How far the level in the footstep band repeats every .22 to .5 seconds.
    steps=irfft(rfft(y.sum(0))*((f>300.)&(f<4000.)),form[3]).reshape(-1,HOP)
    beat=np.abs(rfft(np.log((steps**2).mean(1)+1.e-9)))**2
    beat[rfftfreq(len(power),1/FPS)<1.5]=0.
    beat=irfft(beat,len(power))
    pace=(beat[22:51]/beat[0]).max()
    assert start<9. and pace<.35,(name,'start, pace',start,pace)
    print(name,'%d s  %.2f %.2f dB rms  peak %.2f  loudest %+.1f  rest %+.1f dB  bass %.2f%%  mono %+.1f  seam %.2f  pace %.2f  %08x'
          %(seconds,*rms,peak,start,rest,100.*bass,fold,seam,pace,crc32(raw)),flush=True)

def build(folder:Path):
    """Render Vale0 to Vale7 into a folder. Raises if a bed misses the brief."""
    folder=Path(folder)
    folder.mkdir(parents=True,exist_ok=True)
    lengths=set()
    for i,region in enumerate(REGIONS):
        path=folder/f'Vale{i}.wav'
        bed=region()
        bed.save(path)
        verify(path,bed.seconds)
        lengths.add(bed.seconds)
    # Two beds that share a border should never fall into step.
    assert len(lengths)==len(REGIONS),lengths
    ripples=brook()
    ripples.save(folder/"Brook.wav")
    verify(folder/"Brook.wav",ripples.seconds)

if __name__=='__main__':
    if len(sys.argv)!=2:sys.exit('usage: python Tools/Sound/pastures.py DIRECTORY')
    build(Path(sys.argv[1]))
