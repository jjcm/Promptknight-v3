"""What feet sound like. Twenty grounds, seven soles and the landings.

A step is two waves at once. The sole is mostly weight, a low knock with a trace
of leather on it. The ground is everything else, and it should be the louder of
the two to the ear. Boot, Paw, Claw and Splash in foley.py have it the other way
round, and their noise covers much of what tells one floor from another.

Step 0 to 4 is the same foot in every family. Its heel, ball and toe fall at the
same moments on snow as on tile. Use one number for every layer of a step, and
a climate border sounds like one foot on mixed ground. Drop 0 to 2 is a landing
on each ground and Weight 0 to 2 is the body that comes with it.

All of it is 48 kHz mono. Levels inside a step are dB by ear, or flat in a sole.
Times are seconds and widths are octaves.

    python Tools/Sound/tread.py DIRECTORY
"""
from timbre import *
from zlib import crc32
from scipy.fft import rfft,irfft,rfftfreq,next_fast_len

HEEL=.004                       # every sole touches down here
CEILING=10.**(-2.1/20.)         # the peak of the steps in foley.py
UNDER=1.                        # dB from Boot down to a ground, by ear
STAND=4.                        # dB from the heaviest ground down to a sole, flat
SHOE,FLOOR=.883,.62             # how UNightSound::Footstep mixes the two
LATE=.15                        # 164 ms at the lowest pitch the game plays
TRIES=40
# One row for each foot. When the ball and the toe follow the heel, and how many
# dB they stand against it.
FEET=((.046,-4.,.100,-8.),      # an even roll
      (.029,-3.,.087,-11.),     # nearly flat
      (.058,-5.5,.111,-6.),     # a long roll and a firm push
      (.038,-4.5,.078,-4.5),    # quick, off the toes
      (.053,-3.,.095,-12.))     # heavy on the ball
# A landing in the same terms. The second foot, then the knees give.
LANDS=((.021,-2.,.112,-9.),
       (.034,-3.5,.128,-8.),
       (.015,-1.5,.098,-10.))
KNOTS=np.arange(6.,14.4,.25)    # quarter octaves from 64 Hz up
# Things that ring, as ratio, gain and fade in seconds. None of them is in tune.
PLANK=((1.,.8,.0135),(1.58,.9,.0115),(2.36,.95,.0095),(3.87,1.,.007),(5.35,.9,.0055),(7.9,.75,.004),(11.3,.6,.003))
HOLLOW=((1.,1.,.016),(1.74,.5,.011))
FIBRE=((1.,1.,.004),(1.78,.8,.003),(3.05,.5,.002))
CLAY=((1.,1.,.0078),(1.47,.95,.0066),(1.93,.95,.0056),(2.76,1.1,.0045),(3.61,1.1,.0036),(4.93,1.,.0026),(6.4,.8,.0018))
SLAB=((1.,1.,.0055),(1.74,.7,.004),(2.83,.5,.003))
PLATE=((1.,1.,.0032),(1.63,.9,.0027),(2.41,.9,.0021),(3.3,.7,.0016))
TWIG=((1.,1.,.0021),(1.87,.8,.0014),(3.05,.6,.0009))
ROCK=((1.,1.,.0034),(1.41,.9,.0028),(1.97,.85,.0021),(2.74,.7,.0015),(3.95,.5,.001))
MASS=((1.,1.,.015),(1.63,.45,.009))
BRICK=((1.,1.,.0066),(1.52,.9,.0055),(2.27,.95,.0043),(3.3,.9,.0032),(4.71,.7,.0022),(6.3,.5,.0015))
TREAD=((1.,1.,.0105),(1.47,.95,.0092),(2.21,1.,.0074),(3.34,1.,.0056),(4.9,.85,.0042),(7.2,.65,.003),(10.1,.45,.002))
SHEET=((1.,.55,.06),(1.83,.8,.052),(2.67,1.,.044),(3.94,1.,.036),(5.31,.95,.029),(7.1,.85,.023),(9.6,.7,.016),(13.2,.5,.01))
DRUM=((1.,1.,.03),(1.59,.5,.02),(2.14,.3,.014))
PANE=((1.,.7,.0125),(1.58,1.,.0098),(2.24,1.3,.0072),(3.17,1.3,.005),(4.4,1.,.0035))
PEBBLE=((1.,1.,.0022),(1.62,.7,.0015),(2.41,.5,.001))
STALK=((1.,1.,.0026),(2.04,.6,.0016),(3.1,.35,.001))
BLOCK=((1.,1.,.0085),(1.71,.6,.006),(2.9,.35,.0035))
POINT=((1.,1.,.0032),(1.73,.8,.0022),(2.9,.5,.0014))

def ease(x):
    x=np.clip(x,0.,1.)
    return x*x*(3.-2.*x)

# ---- Level

def a_curve(f):
    q=f*f
    r=12194.**2*q*q/((q+20.6**2)*np.sqrt((q+107.7**2)*(q+737.9**2))*(q+12194.**2))
    return 1.585*r*r

def k_curve(f):
    """The low cut and high shelf of broadcast loudness, near enough."""
    q=f*f
    return q/(q+38.**2)*(1.+q/1300.**2)/(1.+q/2060.**2)

def ear(f):
    """Power a step is worth at each pitch. The A curve forgets the weight of a
    heel and the K curve forgets small speakers, so this sits halfway."""
    return np.sqrt(a_curve(f)*k_curve(f))

def flat(f):
    return np.ones_like(f)

def heard(y,curve=ear):
    """A line as the ear weighs it, with room behind it for the edges."""
    n=next_fast_len(len(y)+4096,real=True)
    return irfft(rfft(y,n)*np.sqrt(curve(rfftfreq(n,1/RATE))),n)

def spans(z,seconds):
    """Mean power of every stretch this long."""
    run=np.cumsum(np.r_[0.,z*z])
    m=int(round(seconds*RATE))
    return (run[m:]-run[:-m])/m

def loudness(y,seconds=.08,curve=ear):
    """dB of the loudest stretch. Over 80 ms this is the active level of a step."""
    return 10.*np.log10(spans(heard(y,curve),seconds).max()+1.e-12)

def bulk(y):
    """Flat dB of all that route_film.py compares, spread over 80 ms."""
    return 10.*np.log10((y[:7200]**2).sum()/(.08*RATE)+1.e-12)

def boot(rng):
    """Boot as foley.py makes it. This is a ruler for level and is never saved.
    If Boot changes there, change it here."""
    t=timeline(.381)
    y=.27*noise(t,rng,377,3218)*gate(t,.0018,.038)+.136*noise(t,rng,1911,6017)*gate(t,.0018,.029)
    y+=.67*tone(t,233.,91.,.011)*gate(t,.0017,.036)
    add(y,.139*noise(t,rng,621,4190)*gate(t,.004,.061),round(.027*RATE))
    y=np.tanh(1.22*y/np.abs(y).max())
    return y*CEILING/np.abs(y).max()

class Step:
    """One footfall. Lay the ground under it a material at a time.

    Heft is one for a step. Below one everything gets bigger and lower, as it
    does under a landing.
    """
    def __init__(self,rng,row,after,heft=1.):
        ball,self.ball_db,toe,self.toe_db=row
        self.ball,self.toe,self.after=HEEL+ball,HEEL+toe,after
        self.rng,self.heft=rng,heft
        self.tint=rng.uniform(.93,1.08)*heft
        self.t=timeline(self.toe+after)
        self.mix=np.zeros(len(self.t))

    # ---- Curves over the step

    def press(self,at,up,down):
        """One push, from nothing to one and away."""
        y=gate(np.maximum(self.t-at,0.),up,down)
        return y/y.max()

    def load(self,up,down):
        """The weight on the ground through heel, ball and toe."""
        ball=10.**(self.ball_db/20.)*self.press(self.ball,1.6*up,1.1*down)
        toe=10.**(self.toe_db/20.)*self.press(self.toe,2.*up,.55*down)
        return np.sqrt(self.press(HEEL,up,down)**2+ball**2+toe**2)

    def glide(self,*pitches):
        """Hz under the heel, the ball and the toe."""
        return 2.**np.interp(self.t,(HEEL,self.ball,self.toe),np.log2(pitches))

    def rough(self,rate,depth):
        """Uneven pressure. Things that break give way in bursts and never to a beat."""
        count=int(2.*rate*self.t[-1])+4
        knots=np.cumsum(self.rng.uniform(.5,1.5,count))/rate
        return np.exp(depth*np.interp(self.t,knots,self.rng.standard_normal(count)))

    # ---- Materials

    def thump(self,at,hz,low,down,up=.0016):
        """The weight itself, sinking in pitch."""
        t=np.maximum(self.t-at,0.)
        return tone(t,self.tint*hz,self.tint*low,.007)*gate(t,up,down)

    def wash(self,loud,pitch,below,above):
        """Noise painted over time. Loudness and pitch may both be curves."""
        n=len(self.t)
        octave=np.log2(np.maximum(rfftfreq(n,1/RATE),1.))
        lace=np.maximum(1.-4.*np.abs(octave-KNOTS[:,None]),0.)
        z=self.rng.standard_normal((2,len(octave)))
        strips=irfft((z[0]+1j*z[1])*2.**(-.5*octave)*lace,n)
        x=KNOTS[:,None]-np.log2(self.tint*np.broadcast_to(pitch,n))
        return loud*(strips*np.exp(-.5*(x/np.where(x<0.,below,above))**2)).sum(0)

    def grit(self,count,force,pitch,spread,fade,wild=.7):
        """Small dry contacts, thick and hard where the foot presses.

        Big ones are rare and lower. A short fade is a crumb and a long one is
        glass.
        """
        rng=self.rng
        pile=np.cumsum(force)
        at=np.searchsorted(pile,rng.random(count)*pile[-1])
        size=np.exp(wild*np.clip(rng.standard_normal(count),-2.5,1.9))
        hz=np.broadcast_to(pitch,len(pile))[at]*2.**(spread*rng.standard_normal(count))*size**-.3
        hz=np.clip(self.tint*hz,120.,15000.)[:,None]
        last=RATE*fade*2.**(.5*np.clip(rng.standard_normal(count),-2.,2.))[:,None]
        k=np.arange(int(6.*last.max()))
        chips=np.sin(D*(hz*k/RATE+rng.random((count,1))))*np.exp(-k/last)*-np.expm1(-k/4.)
        chips*=(size*np.sqrt(force[at]))[:,None]
        return np.bincount((at[:,None]+k).ravel(),chips.ravel(),len(pile)+len(k))[:len(pile)]

    def bubbles(self,count,force,small,large,rise=.3):
        """Mud shuts on pockets of air. Each rings at three metres a second over
        its radius, chirps as it opens and dies in the mud."""
        rng=self.rng
        pile=np.cumsum(force)
        y=np.zeros(len(pile))
        for at in np.searchsorted(pile,rng.random(count)*pile[-1]):
            radius=small*(large/small)**rng.random()/self.heft
            hz=3./radius
            fade=2.6*(.13/radius+.0072*radius**-1.5)
            k=timeline(6./fade)
            line=np.sin(D*hz*k*(1.+.5*rise*fade*k))*np.exp(-fade*k)*-np.expm1(-hz*k)
            add(y,line*rng.uniform(.4,1.)*force[at]**.5,at)
        return y

    def knock(self,at,hz,body,touch,rub=.3,rest=1.,long=.09):
        """A sole meets something that rings, first with its edge and then flat.

        A long touch is a soft one, and rub is how much it scrapes. Every knock
        lands on another spot, so the modes never balance the same way twice.
        Give a body that rings on a long line to do it in.
        """
        rng=self.rng
        hz=hz*self.heft
        k=timeline(long)
        spot=rng.random()
        ring=sum(gain*(.5+.5*abs(np.cos(pi*(i+1)*spot)))*np.exp(-k/fade)*np.sin(D*hz*ratio*rng.uniform(.98,1.02)*k)
                 for i,(ratio,gain,fade) in enumerate(body))
        pulse=k/touch*np.exp(-k/touch)
        pulse/=pulse.sum()
        scrape=np.exp(-k/.0018)
        sole=rub*rng.standard_normal(len(k))*scrape/np.sqrt((scrape**2).sum())
        for late,loud in ((0.,1.),(rng.uniform(.0014,.0026),.7*rest),(rng.uniform(.0038,.0062),.45*rest)):
            add(sole,loud*pulse,int(round(late*RATE)))
        y=np.zeros(len(self.t))
        add(y,fftconvolve(sole,ring),int(round(at*RATE)))
        return y

    def lay(self,db,line,curve=ear):
        """Add a material. Its loudest 10 ms plays at this many dB by ear."""
        self.mix+=line*10.**((db-loudness(line,.01,curve))/20.)

    def echo(self,*walls):
        """Walls close by give back all that has been laid so far, duller, each this
        many seconds later and at this many dB."""
        dull=sosfilt(butter(1,[420.,4200.],'bandpass',fs=RATE,output='sos'),self.mix)
        for late,db in walls:add(self.mix,dull*10.**(db/20.),int(round(late*RATE)))

# ---- Grounds. Nothing sounds before 3 ms and the heel always leads.

def soil(s):
    """Tea and turf. The heel sinks, crumbs give way and the blades spring back."""
    s.lay(-4.,s.thump(HEEL,360.,225.,.012))
    s.lay(s.ball_db-7.,s.thump(s.ball,310.,210.,.012))
    s.lay(0.,s.wash(s.load(.0017,.014),s.glide(520.,430.,380.),.85,.8))
    s.lay(-6.,s.wash(s.load(.0024,.02)*s.rough(130.,.4),1150.,.6,.6))
    s.lay(-10.,s.grit(40,s.load(.0025,.02),1400.,.45,.0007))
    blades=s.press(.0032,.0042,.015)+.9*s.press(s.toe,.006,.011)
    s.lay(-3.5,s.wash(blades*s.rough(90.,.4),s.glide(3500.,3900.,4700.),.55,.5))
    s.lay(-13.,s.grit(14,blades,4400.,.35,.0005))

def frost(s):
    """Snow over ice. The crust snaps, then powder packs tighter and creaks upward."""
    s.lay(-6.,s.thump(HEEL,390.,240.,.011))
    s.lay(-1.,s.grit(26,s.press(HEEL,.0006,.005),3300.,.45,.0012,.8))
    s.lay(s.ball_db-4.,s.grit(12,s.press(s.ball,.001,.006),3600.,.4,.0012,.8))
    s.lay(0.,s.grit(380,s.load(.0022,.024)*s.rough(150.,.7),s.glide(1150.,1600.,2300.),.4,.0005,.75))
    s.lay(-4.,s.wash(s.load(.002,.017)*s.rough(130.,.4),600.,.7,.8))
    s.lay(-10.,s.wash(s.load(.006,.018)*s.rough(190.,.9),s.glide(760.,980.,1250.),.2,.2))
    s.lay(-14.,s.wash(s.press(s.toe,.005,.011),6500.,.5,.5))

def leaf(s):
    """Maple litter. Dry sheets crackle, stems snap and one leaf turns over late."""
    r=s.rng
    s.lay(-9.,s.thump(HEEL,340.,230.,.009))
    s.lay(0.,s.grit(24,s.press(HEEL,.0007,.006),2300.,.5,.0011))
    s.lay(-1.,s.grit(95,s.load(.002,.024)*s.rough(140.,.9),2600.,.55,.001,1.))
    s.lay(-4.,s.grit(300,s.load(.003,.03)*s.rough(110.,.8),5600.,.4,.0003,.8))
    s.lay(-5.,s.wash(s.load(.0015,.012)*s.rough(210.,.8),1050.,.55,.7))
    for at in (HEEL+r.uniform(.010,.022),s.ball+r.uniform(.003,.015)):
        s.lay(r.uniform(-9.,-5.),s.knock(at,r.uniform(1050.,1800.),TWIG,.00012,.2,0.))
    s.lay(-8.,s.wash(s.press(s.toe,.007,.012)*s.rough(120.,.6),s.glide(4800.,4300.,3600.),.6,.55))
    s.lay(-15.,s.grit(6,s.press(s.toe+.018,.003,.007),3400.,.3,.0007,.5))

def sand(s):
    """Dune. The heel sinks with a hush, dry grains pour in behind it and the toe
    flings a few. This is the one ground that never crackles."""
    s.lay(-6.,s.thump(HEEL,300.,205.,.010))
    s.lay(0.,s.wash(s.load(.0016,.013),s.glide(2300.,1800.,1500.),.95,.7))
    pour=np.hypot(s.press(HEEL+.008,.009,.022),.8*s.press(s.toe,.006,.011))
    s.lay(-5.,s.wash(pour*s.rough(160.,.2),s.glide(5400.,4500.,3600.),.6,.5))
    s.lay(-10.,s.grit(800,pour,7600.,.3,.00011,.5))
    s.lay(-16.,s.grit(40,s.press(s.toe+.012,.005,.009),6400.,.35,.0002))

def salt(s):
    """Mineral flats. A plate cracks, crystals crush under it and a few chips ring."""
    r=s.rng
    s.lay(-8.,s.thump(HEEL,420.,290.,.007))
    s.lay(-2.,s.knock(HEEL,r.uniform(1500.,1800.),PLATE,.00009,.35,.6))
    s.lay(s.ball_db-5.,s.knock(s.ball,r.uniform(1700.,2050.),PLATE,.00012,.35,.6))
    s.lay(0.,s.grit(30,s.press(HEEL,.0006,.006),3700.,.5,.0016,.8))
    s.lay(-1.,s.grit(85,s.load(.0015,.018)*s.rough(170.,.8),4200.,.5,.0017,.9))
    s.lay(-7.,s.grit(380,s.load(.002,.022),8800.,.35,.00014,.6))
    s.lay(-14.,s.grit(6,s.press(s.ball+.006,.01,.022),5600.,.35,.0045,.35))

def bog(s):
    """Marsh. A wet slap, mud squeezing out in bubbles, then it lets the sole go."""
    s.lay(-3.,s.thump(HEEL,320.,200.,.014))
    s.lay(0.,s.wash(s.load(.0019,.013),s.glide(470.,360.,330.),.7,.65))
    s.lay(-7.,s.wash(s.load(.0013,.009)*s.rough(160.,.5),3100.,.7,.6))
    s.lay(-3.,s.wash(s.load(.005,.018)*s.rough(100.,.8),s.glide(900.,620.,560.),.35,.4))
    s.lay(-3.,s.bubbles(26,s.load(.004,.02)*s.rough(120.,.6),.0012,.0042))
    # Suction. The hollow under the sole opens and its pitch climbs.
    s.lay(-5.,s.wash(s.press(s.toe,.006,.009),560.*2.**(1.1*ease((s.t-s.toe)/.024)),.35,.35))
    s.lay(-5.,s.bubbles(2,s.press(s.toe+.002,.0008,.004),.0046,.0066,.4))

def deck(s):
    """Old boards on joists. A hollow knock, then the ball on the next plank."""
    r=s.rng
    hz=r.uniform(186.,204.)
    s.lay(0.,s.knock(HEEL,hz,PLANK,.0002))
    # The air below is only a hint. The sole already fills that octave.
    s.lay(-12.,s.knock(HEEL,.64*hz,HOLLOW,.001,0.,0.))
    s.lay(s.ball_db-1.,s.knock(s.ball,1.07*hz,PLANK,.00028))
    s.lay(s.toe_db-5.,s.knock(s.toe,.95*hz,PLANK,.0004))
    s.lay(-6.,s.wash(s.load(.0007,.006),1700.,.8,.7))
    s.lay(-13.,s.grit(36,s.load(.002,.018),2900.,.5,.0006))
    if s.ball-HEEL>.05:
        # A slow roll gives the fibres time to stick and slip.
        slips=HEEL+.016+np.cumsum(np.linspace(.0042,.0085,9)*r.uniform(.65,1.35,9))
        s.lay(-12.,sum(np.sin(pi*(i+1)/10.)*s.knock(at,430.,FIBRE,.0003,.2,0.) for i,at in enumerate(slips)))
    else:
        # A quick one lets the board drop back on its nails.
        s.lay(-13.,s.knock(s.ball+r.uniform(.014,.021),2.2*hz,PLANK,.00014,.3,0.))

def tile(s):
    """Fired clay and polished floors. A short clack with grit turning under the ball."""
    r=s.rng
    hz=r.uniform(700.,770.)
    s.lay(0.,s.knock(HEEL,hz,CLAY,.00008,.35))
    s.lay(-6.,s.knock(HEEL,.36*hz,SLAB,.0004,.2))
    s.lay(s.ball_db-1.5,s.knock(s.ball,1.09*hz,CLAY,.00011,.35))
    s.lay(s.toe_db-5.,s.knock(s.toe,.94*hz,CLAY,.00016,.4))
    s.lay(-6.,s.grit(64,s.load(.0018,.016)*s.rough(150.,.6),3700.,.55,.0005,.8))
    s.lay(-11.,s.wash(s.press(s.ball,.006,.014)*s.rough(170.,.5),3000.,.6,.6))
    if s.ball_db>-4.2:
        # A loose one rocks home under a heavy ball.
        rock=s.ball+r.uniform(.017,.024)
        s.lay(-12.,s.knock(rock,1.38*hz,CLAY,.00007,.3,0.))
        s.lay(-17.,s.knock(rock+r.uniform(.010,.015),1.43*hz,CLAY,.00007,.3,0.))

def grass(s):
    """A meadow. The heel goes in with hardly a sound, and tall blades whip past the
    leg twice, once as it lands and once as it leaves."""
    s.lay(-6.,s.thump(HEEL,250.,150.,.015))
    s.lay(-4.,s.wash(s.load(.002,.013),s.glide(420.,360.,330.),.7,.8))
    s.lay(0.,s.wash(s.load(.0034,.019)*s.rough(80.,.5),s.glide(3300.,3800.,4300.),.7,.65))
    whip=.55*s.press(HEEL+.007,.007,.013)+s.press(s.toe,.008,.019)
    s.lay(-2.5,s.wash(whip*s.rough(70.,.5),s.glide(5200.,6000.,7600.),.5,.5))
    s.lay(-6.,s.grit(60,s.load(.0026,.022)*s.rough(90.,.8),s.glide(2900.,3200.,3600.),.45,.0005,.9))
    s.lay(-10.,s.grit(9,whip,1900.,.35,.0016,.5))

def trail(s):
    """A trodden road. The heel bites through loose gravel to something hard, and a
    few stones turn over behind it."""
    r=s.rng
    s.lay(-3.,s.thump(HEEL,300.,170.,.012))
    s.lay(s.ball_db-5.,s.thump(s.ball,270.,165.,.011))
    s.lay(-1.,s.grit(14,s.press(HEEL,.0006,.007),1500.,.4,.0022,.7))
    s.lay(0.,s.grit(76,s.load(.0018,.019)*s.rough(110.,1.),s.glide(1750.,1950.,2300.),.5,.0017,.95))
    s.lay(-6.,s.wash(s.load(.002,.016)*s.rough(140.,.5),s.glide(900.,780.,1000.),.6,.6))
    for at in (HEEL+r.uniform(.011,.022),s.ball+r.uniform(.003,.013),s.toe+r.uniform(.002,.011)):
        s.lay(r.uniform(-9.,-5.),s.knock(at,r.uniform(1250.,2100.),PEBBLE,.0001,.15,0.))
    s.lay(-7.,s.wash(s.press(s.toe,.004,.012)*s.rough(230.,.9),2600.,.45,.45))
    s.lay(-12.,s.grit(130,s.load(.003,.024),5200.,.4,.0003,.6))

def surf(s):
    """Sand the tide has just left. A flat slap, then the film of water closes over
    the print and fizzes."""
    s.lay(-3.,s.thump(HEEL,320.,165.,.013))
    s.lay(0.,s.wash(s.load(.0013,.0095),s.glide(880.,760.,700.),.75,.75))
    s.lay(-4.,s.wash(s.load(.001,.0065),2700.,.6,.6))
    s.lay(-6.,s.bubbles(16,s.load(.003,.016),.0009,.0027,.35))
    sheen=np.hypot(s.press(HEEL+.012,.012,.026),.8*s.press(s.toe+.004,.01,.026))
    s.lay(-4.5,s.wash(sheen*s.rough(110.,.35),s.glide(6400.,5600.,7200.),.5,.5))
    s.lay(-11.,s.grit(300,sheen,8600.,.3,.00016,.5))

def wade(s):
    """Ankle deep. A slap, a few round plops where the water shuts behind the leg,
    and the drops coming down."""
    s.lay(-4.,s.thump(HEEL,250.,130.,.02))
    s.lay(0.,s.wash(s.load(.0022,.019),s.glide(1350.,1050.,950.),.85,.85))
    s.lay(-2.,s.bubbles(3,s.press(HEEL+.003,.002,.005),.0075,.0125,.5))
    s.lay(-5.,s.bubbles(2,s.press(s.ball+.004,.002,.008),.0055,.009,.5))
    spray=s.load(.007,.036)*s.rough(75.,.7)
    s.lay(-2.5,s.wash(spray,s.glide(3900.,3600.,4300.),.8,.7))
    s.lay(-6.,s.bubbles(34,spray,.0011,.0042,.45))
    s.lay(-8.,s.bubbles(13,s.press(s.toe+.012,.012,.04),.0008,.0018,.5))
    # The foot comes out and draws a sheet of water up with it.
    s.lay(-9.,s.wash(s.press(s.toe+.004,.012,.03),900.*2.**(.9*ease((s.t-s.toe)/.06)),.5,.5))

def stone(s):
    """Bedrock and dressed blocks. A short dry tock that has nowhere to ring."""
    r=s.rng
    hz=r.uniform(1060.,1220.)
    s.lay(0.,s.knock(HEEL,hz,ROCK,.00009,.5))
    s.lay(-4.,s.knock(HEEL,r.uniform(182.,204.),MASS,.0011,.04,0.))
    s.lay(s.ball_db-1.,s.knock(s.ball,.87*hz,ROCK,.00015,.55))
    s.lay(s.ball_db-7.,s.knock(s.ball,r.uniform(168.,190.),MASS,.0013,.04,0.))
    s.lay(s.toe_db-6.,s.knock(s.toe,1.1*hz,ROCK,.0002,.6))
    s.lay(-6.,s.wash(s.load(.0011,.0085),s.glide(1800.,1500.,1700.),.8,.7))
    s.lay(-8.5,s.wash(s.press(s.ball+.003,.009,.017)*s.rough(240.,.7),s.glide(2500.,2300.,2800.),.5,.5))
    s.lay(-13.,s.grit(24,s.load(.002,.02),4300.,.5,.0004,.7))

def pave(s):
    """Brick and flagstones laid in sand. Lower than a tile, and gritty all the way
    through the roll."""
    r=s.rng
    hz=r.uniform(455.,520.)
    s.lay(0.,s.knock(HEEL,hz,BRICK,.00012,.45))
    s.lay(-6.,s.knock(HEEL,.36*hz,MASS,.0009,.04,0.))
    s.lay(s.ball_db-1.,s.knock(s.ball,1.13*hz,BRICK,.00016,.45))
    s.lay(s.toe_db-5.,s.knock(s.toe,.92*hz,BRICK,.0002,.5))
    s.lay(-3.5,s.grit(92,s.load(.0016,.021)*s.rough(150.,.8),s.glide(2900.,3300.,3700.),.55,.0007,.9))
    s.lay(-9.,s.wash(s.press(s.ball,.006,.018)*s.rough(190.,.6),2500.,.55,.55))
    if s.toe_db>-7.:
        # A firm push tips a loose one, and it knocks twice on its bed.
        rock=s.toe+r.uniform(.009,.016)
        s.lay(-9.,s.knock(rock,1.31*hz,BRICK,.0001,.3,0.))
        s.lay(-14.,s.knock(rock+r.uniform(.011,.017),1.36*hz,BRICK,.0001,.3,0.))

def stair(s):
    """A wooden flight. A tread is short and held at both ends, so it answers higher
    than a deck, and it creaks as the weight goes over the edge."""
    r=s.rng
    hz=r.uniform(268.,296.)
    s.lay(0.,s.knock(HEEL,hz,TREAD,.00016,.35))
    s.lay(-7.,s.knock(HEEL+.0015,.54*hz,HOLLOW,.0011,0.,0.))
    s.lay(s.ball_db,s.knock(s.ball,.84*hz,TREAD,.0003))
    s.lay(s.toe_db-5.,s.knock(s.toe,1.12*hz,TREAD,.0003))
    s.lay(-7.,s.wash(s.load(.0008,.006),1900.,.7,.7))
    count=int(r.integers(10,15))
    slips=s.ball+r.uniform(.008,.018)+np.cumsum(np.linspace(.0055,.0032,count)*r.uniform(.8,1.2,count))
    creak=r.uniform(560.,660.)
    s.lay(r.uniform(-12.,-7.),sum(np.sin(pi*(i+1)/(count+1.))*s.knock(at,creak,FIBRE,.00022,.2,0.) for i,at in enumerate(slips)))
    s.lay(-14.,s.grit(20,s.load(.002,.016),2600.,.5,.0006))

def steps(s):
    """A stone flight. The edge of the heel clicks, the sole scrapes over the nosing
    and the walls beside it give the step back."""
    r=s.rng
    hz=r.uniform(820.,930.)
    s.lay(0.,s.knock(HEEL,hz,ROCK,.00008,.6))
    s.lay(-6.,s.knock(HEEL,.24*hz,MASS,.001,.04,0.))
    s.lay(s.ball_db,s.knock(s.ball,1.16*hz,ROCK,.00011,.6))
    s.lay(s.toe_db-4.,s.knock(s.toe,.9*hz,ROCK,.00015,.6))
    s.lay(-2.5,s.wash(s.load(.0009,.007),s.glide(1250.,1050.,1200.),.7,.7))
    s.lay(-6.5,s.wash(s.press(s.toe-.012,.007,.012)*s.rough(260.,.9),s.glide(2900.,3100.,3700.),.45,.45))
    s.lay(-12.,s.grit(26,s.load(.002,.02),4000.,.5,.0005,.7))
    s.echo((.0135,-7.),(.0232,-10.),(.0371,-13.))

def steel(s):
    """Copper roofs, gratings and plate. Thin sheet rings on after the foot has gone
    and buzzes where it is loose."""
    r=s.rng
    hz=r.uniform(312.,352.)
    s.lay(0.,s.knock(HEEL,hz,SHEET,.00007,.2,.5,.26))
    s.lay(-8.,s.knock(HEEL,r.uniform(118.,134.),DRUM,.0012,0.,0.,.16))
    s.lay(s.ball_db-1.,s.knock(s.ball,.94*hz,SHEET,.00012,.2,.4,.26))
    s.lay(s.toe_db-5.,s.knock(s.toe,1.05*hz,SHEET,.00016,.2,.3,.2))
    s.lay(-9.,s.wash(s.load(.0006,.005),3400.,.7,.6))
    taps=HEEL+.012+np.cumsum(np.linspace(.0065,.0125,6)*r.uniform(.75,1.25,6))
    s.lay(-12.,sum(.8**i*s.knock(at,r.uniform(1900.,2300.),PANE,.00005,.1,0.) for i,at in enumerate(taps)))

def glass(s):
    """Rooflights and panes. A high clear tick over a hollow, and then the pane
    complains about the weight."""
    r=s.rng
    hz=r.uniform(1850.,2150.)
    s.lay(0.,s.knock(HEEL,hz,PANE,.00005,.15,.5,.12))
    s.lay(-5.,s.knock(HEEL,r.uniform(208.,236.),DRUM,.0008,.05,0.,.14))
    s.lay(s.ball_db-1.,s.knock(s.ball,1.13*hz,PANE,.00007,.15,.5,.12))
    s.lay(s.toe_db-4.,s.knock(s.toe,.91*hz,PANE,.0001,.15,.4,.12))
    s.lay(-10.,s.wash(s.load(.0008,.007),2600.,.7,.7))
    slips=s.ball+r.uniform(.004,.01)+np.cumsum(np.linspace(.0026,.0015,18)*r.uniform(.88,1.12,18))
    s.lay(r.uniform(-12.,-8.),sum(np.sin(pi*(i+1)/19.)*s.knock(at,1.52*hz,PEBBLE,.00005,.1,0.) for i,at in enumerate(slips)))
    s.lay(-10.,s.grit(7,s.press(s.ball+.008,.008,.03),5600.,.35,.004,.6))

def cloth(s):
    """Carpet, awnings and padding. Nearly all of it is weight."""
    s.lay(0.,s.thump(HEEL,215.,124.,.021,.0026))
    s.lay(s.ball_db-1.,s.thump(s.ball,190.,118.,.019,.003))
    s.lay(-1.,s.wash(s.load(.0032,.016),s.glide(400.,340.,310.),.75,.75))
    s.lay(-5.,s.wash(s.load(.005,.02)*s.rough(110.,.5),s.glide(1650.,1450.,1900.),.7,.7))
    s.lay(-10.,s.wash(s.press(s.toe,.008,.014)*s.rough(90.,.4),3600.,.5,.5))

def thatch(s):
    """Reed, straw and tatami. Dry stalks crush under the heel, a few of them snap
    and the rest spring back."""
    r=s.rng
    s.lay(-6.,s.thump(HEEL,230.,150.,.013))
    s.lay(-2.,s.wash(s.load(.0024,.017)*s.rough(120.,.6),s.glide(820.,700.,640.),.6,.65))
    s.lay(0.,s.grit(190,s.load(.0022,.025)*s.rough(95.,1.),s.glide(3900.,4300.,4800.),.5,.00055,.9))
    s.lay(-3.5,s.grit(22,s.load(.0014,.022),1250.,.35,.0024,.6))
    for at in (HEEL+r.uniform(.006,.02),s.ball+r.uniform(.002,.012)):
        s.lay(r.uniform(-9.,-6.),s.knock(at,r.uniform(900.,1350.),STALK,.00012,.15,0.))
    s.lay(-6.,s.wash(s.press(s.toe,.009,.017)*s.rough(85.,.6),s.glide(6200.,6000.,6800.),.5,.5))

# Each ground, how long it takes to settle after the toe, and how many dB it stands
# over the others by ear. The first eight came first. Leave their recipes and their
# order alone, because test_step_time.py listens to those waves.
GROUNDS=((soil,.060,0.),(frost,.064,0.),(leaf,.074,0.),(sand,.072,0.),(salt,.064,0.),(bog,.068,0.),(deck,.046,0.),(tile,.042,0.),
         (grass,.078,-.5),(trail,.062,0.),(surf,.105,0.),(wade,.17,.5),(stone,.044,-2.),(pave,.05,-1.),
         (stair,.062,-.5),(steps,.075,-1.5),(steel,.17,0.),(glass,.1,-1.5),(cloth,.052,0.),(thatch,.07,0.))
# Where a heel knocks. Keep it with Grounds in NightFootfall.cpp.
HARD=(salt,deck,tile,trail,stone,pave,stair,steps,steel,glass)
# Those that meet and mix out of doors. A floor inside a building is all one thing.
OPEN=(soil,frost,leaf,sand,salt,bog,grass,trail,surf,wade,stone)

# ---- Soles, in flat dB. They say who is walking and leave the rest to the ground.

def leather(s,db,up,down):
    """The dry edge of a sole. It is faint, and it is what pins a step to one moment
    when route_film.py looks for it. A thud alone could lie a sample either way."""
    s.lay(db,s.wash(s.load(up,down)*s.rough(150.,.5),5800.,.9,.7),flat)

def heel(s):
    """A boot on a hard floor. The block of the heel, then the flat of the sole."""
    r=s.rng
    s.lay(0.,s.thump(HEEL,188.,104.,.028),flat)
    s.lay(s.ball_db-1.5,s.thump(s.ball,172.,100.,.022),flat)
    s.lay(-7.,s.knock(HEEL,r.uniform(345.,385.),BLOCK,.0005,.12),flat)
    s.lay(s.ball_db-9.,s.knock(s.ball,r.uniform(300.,340.),BLOCK,.0008,.12),flat)
    s.lay(-12.,s.knock(HEEL,r.uniform(2300.,2900.),POINT,.00005,.3),flat)
    leather(s,-10.,.0011,.011)

def sole(s):
    """A boot on anything that gives. No edge, only the weight going in."""
    s.lay(0.,s.thump(HEEL,166.,92.,.034),flat)
    s.lay(s.ball_db-.5,s.thump(s.ball,152.,90.,.027),flat)
    s.lay(-8.,s.wash(s.load(.0032,.016),s.glide(330.,290.,270.),.6,.6),flat)
    leather(s,-10.,.002,.014)

def nail(s):
    """A paw on a hard floor. Four claws tick close together and never at once."""
    r=s.rng
    s.lay(0.,s.thump(HEEL,232.,138.,.019),flat)
    s.lay(s.ball_db-3.,s.thump(s.ball,214.,132.,.016),flat)
    ticks=HEEL+np.r_[0.,np.sort(r.uniform(.002,.013,3))]
    s.lay(-8.,sum(s.knock(at,r.uniform(2100.,3100.),POINT,.00005,.2,0.) for at in ticks),flat)
    leather(s,-11.,.0015,.011)

def pad(s):
    """A paw on soft ground."""
    s.lay(0.,s.thump(HEEL,222.,132.,.02),flat)
    s.lay(s.ball_db-3.,s.thump(s.ball,205.,128.,.016),flat)
    s.lay(-8.,s.wash(s.load(.0022,.012),s.glide(420.,380.,350.),.6,.6),flat)
    leather(s,-11.,.002,.012)

def shell(s):
    """The tip of a crab's leg on a hard floor. It taps, and the next one taps after."""
    r=s.rng
    s.lay(0.,s.thump(HEEL,268.,160.,.014),flat)
    s.lay(s.ball_db-3.,s.thump(s.ball,250.,154.,.012),flat)
    s.lay(-5.,s.knock(HEEL,r.uniform(880.,1240.),POINT,.00008,.25),flat)
    s.lay(-7.,s.knock(HEEL+r.uniform(.014,.02),r.uniform(880.,1240.),POINT,.00008,.25),flat)
    leather(s,-11.,.001,.01)

def prong(s):
    """The same leg where it can dig in."""
    s.lay(0.,s.thump(HEEL,262.,158.,.015),flat)
    s.lay(s.ball_db-3.,s.thump(s.ball,248.,152.,.013),flat)
    s.lay(-7.,s.wash(s.load(.0014,.009),s.glide(760.,700.,680.),.6,.6),flat)
    leather(s,-11.,.0012,.01)

def curl(s):
    """An arm with suckers. It pats down, and they let go one after another."""
    s.lay(0.,s.thump(HEEL,214.,122.,.024),flat)
    s.lay(-5.,s.wash(s.load(.0019,.011),s.glide(620.,540.,500.),.6,.6),flat)
    s.lay(-9.,s.bubbles(7,s.load(.004,.02),.0028,.006,.45),flat)
    s.lay(-12.,s.bubbles(5,s.press(s.toe,.004,.012),.002,.0035,.5),flat)
    leather(s,-10.5,.002,.014)

# Each sole, and whether it is for hard ground. An arm is the same on any.
SOLES=((heel,True),(sole,False),(nail,True),(pad,False),(shell,True),(prong,False),(curl,None))

def weight(s):
    """A body coming down. Two heavy feet, the knees, and a rattle of what it carries."""
    s.lay(0.,s.thump(HEEL,165.,82.,.062),flat)
    s.lay(s.ball_db-2.,s.thump(s.ball,140.,78.,.05),flat)
    s.lay(-9.,s.wash(s.load(.003,.03),s.glide(300.,240.,220.),.7,.7),flat)
    rattle=s.press(HEEL+.012,.008,.035)*s.rough(45.,.9)
    s.lay(-20.,s.wash(rattle,s.glide(1500.,1700.,1300.),.8,.7),flat)
    s.lay(-23.,s.grit(9,rattle,2600.,.5,.004,.6),flat)

def title(maker):
    return maker.__name__.title()

def worn(ground):
    """Every sole that steps on this ground, the boot first."""
    return [title(maker) for maker,hard in SOLES if hard is None or hard==(ground in HARD)]

# ---- Finish

def bend(x):
    """A ceiling at one with a soft edge. It leaves the lower half alone."""
    past=np.abs(x)-.5
    return np.where(past>0.,np.sign(x)*(.5+.5*np.tanh(2.*past)),x)

def master(s,aim,gauge=loudness,cap=None):
    """Lean on the ceiling until the ear gets the level it was promised, or until the
    wave is as heavy as cap allows."""
    x=sosfilt(butter(2,75.,'high',fs=RATE,output='sos'),s.mix)*ease((s.t[-1]-s.t)/s.after)
    x/=np.abs(x).max()
    low,high=-40.,40.
    for _ in range(32):
        lean=.5*(low+high)
        y=CEILING*bend(x*10.**(lean/20.))
        if gauge(y)<aim and (cap is None or bulk(y)<cap):low=lean
        else:high=lean
    return y,lean

# What a finished step may measure. Contact is where it first comes within 6 dB
# of its loudest 2 ms and summit is the middle of its loudest 3 ms. Late is what
# is left for the next step to run into. Snap is one millisecond against the
# whole step, and note is the share of the power held by one semitone.
LIMITS=dict(seconds=(.11,.195),peak=(.2,CEILING+.002),offset=(-.01,.01),
            contact=(.003,.013),summit=(.003,.013),late=(-200.,-24.),snap=(0.,14.),note=(0.,.25))
# Water, sheet metal and stone go beyond what the first eight keep to.
WIDE=dict(LIMITS,seconds=(.11,.34),contact=(.0025,.02),summit=(.003,.12),late=(-200.,-5.),snap=(0.,18.),note=(0.,.6))
# A landing is two feet and the knees.
FALLS=dict(WIDE,seconds=(.15,.6),contact=(.0025,.04),summit=(.003,.14),late=(-200.,1.))

def measure(y,gauge=loudness):
    z=heard(y)
    quick=spans(z,.002)
    late=y.copy()
    late[:int(LATE*RATE)]=0.
    f=rfftfreq(len(z),1/RATE)
    pile=np.cumsum(np.abs(rfft(z))**2)
    hz=np.geomspace(110.,11000.,160)
    share=np.interp(hz*2.**(1/24),f,pile)-np.interp(hz*2.**(-1/24),f,pile)
    return dict(seconds=len(y)/RATE,peak=np.abs(y).max(),offset=y.mean(),level=gauge(y),bulk=bulk(y),
                contact=.001+np.argmax(quick>.25*quick.max())/RATE,
                summit=.0015+np.argmax(spans(z,.003))/RATE,
                late=loudness(late,.01)-loudness(y,.01),
                snap=loudness(y,.001)-loudness(y),note=share.max()/pile[-1])

def faults(found,aim,limits=LIMITS,cap=None):
    bad=[key for key,(low,high) in limits.items() if not low<=found[key]<=high]
    met=abs(found['level']-aim)<.1 or (cap is not None and found['level']<aim and abs(found['bulk']-cap)<.1)
    return bad if met else bad+['level']

def render(seed,row,ground,after,aim,limits=LIMITS,gauge=loudness,cap=None,heft=1.,fits=None):
    """Draw one step until it meets the brief. The first good draw is kept. If there is
    none the best is, and build() says what is wrong with it."""
    best=None
    for take in range(TRIES):
        rng=np.random.default_rng([2903,*seed,take])
        s=Step(rng,row,after,heft)
        ground(s)
        y,lean=master(s,aim,gauge,cap)
        pcm=np.rint(y*32767.+rng.random(len(y))-rng.random(len(y))).astype('<i2')
        y=pcm/32768.
        bad=len(faults(measure(y,gauge),aim,limits,cap))
        short=np.inf if bad else max(0.,1.-fits(y)) if fits else 0.
        if best is None or (bad,short)<best[0]:best=(bad,short),pcm,lean,take
        if best[0]==(0,0.):break
    return best[1:]

def save(path,pcm):
    with wave.open(str(path),'wb') as out:
        out.setparams((1,2,RATE,len(pcm),'NONE','not compressed'))
        out.writeframes(pcm.tobytes())

def verify(path,aim,limits=LIMITS,gauge=loudness,cap=None):
    """Read a finished step back from disk and hold it to the brief."""
    with wave.open(str(path),'rb') as file:
        form=file.getnchannels(),file.getsampwidth(),file.getframerate()
        raw=file.readframes(file.getnframes())
    assert form==(1,2,RATE),(path.stem,form)
    y=np.frombuffer(raw,'<i2')/32768.
    found=measure(y,gauge)
    return y,found,faults(found,aim,limits,cap),crc32(raw)

# ---- The films. route_film.py finds every step of a recording by its sole and then
# measures the grounds under it. A sole this lean could slip past it, so each pair
# is put to the same test here.

HOME=3984                       # samples it searches before and after a step

def film(shoe,*grounds):
    """An own step as route_film.py meets it. Grounds are pairs of a wave and a gain.

    Returns how sure the match is, how far the right sample stands above every other
    one, where a sole on its own is 1, and the error in the balance it reads.
    """
    cue=shoe[:7200]
    mix=np.zeros(len(cue)+2*HOME)
    add(mix,SHOE*shoe,HOME)
    for y,gain in grounds:add(mix,FLOOR*gain*y,HOME)
    scores=fftconvolve(mix,cue[::-1],'valid')
    i=int(scores.argmax())
    sample=mix[i:i+len(cue)]
    power=np.dot(cue,cue)
    sure=scores[i]/np.sqrt(power*np.dot(sample,sample))
    grip=(scores[HOME]-np.delete(scores,HOME).max())/(SHOE*(power-np.dot(cue[1:],cue[:-1])))
    layers=[cue,*(y[:7200] for y,_ in grounds)]
    n=min(map(len,layers))
    gains=np.linalg.lstsq(np.column_stack([x[:n] for x in layers]),sample[:n],rcond=None)[0]
    error=np.linalg.norm(gains[1:]/gains[0]-[FLOOR/SHOE*gain for _,gain in grounds])
    return sure,grip,error

def suits(shoe,ground):
    """One or more when a sole is easy to find on this ground. With a grip of .3 on each
    of two grounds, a mix of both should hold as well."""
    sure,grip,_=film(shoe,(ground,1.))
    return min(sure/.55,grip/.3)

# ---- Report

def colour(y):
    """A step by its colour alone, as the ear's dB in half octaves from 125 Hz."""
    z=heard(y)
    pile=np.cumsum(np.abs(rfft(z))**2)
    edges=np.interp(125.*2.**(np.arange(15)/2.),rfftfreq(len(z),1/RATE),pile)
    return np.maximum(10.*np.log10(np.diff(edges)/pile[-1]+1.e-9),-30.)

def whole(shoe,ground):
    """An own step as the game mixes it."""
    y=np.zeros(max(len(shoe),len(ground)))
    add(y,SHOE*shoe)
    add(y,FLOOR*ground)
    return y

def apart(looks):
    """dB from every step to the average of every ground."""
    return np.sqrt(((looks[:,:,None]-looks.mean(1))**2).mean(-1))

def nearest(gaps,i):
    """The ground most like this one, and the dB between them."""
    rest=gaps[i].min(0)
    rest[i]=np.inf
    return int(rest.argmin()),rest.min()

def build(folder:Path):
    """Write every wave into a folder. If any of them misses the brief it raises, but
    only at the end, so that all of them can be heard."""
    folder=Path(folder)
    folder.mkdir(parents=True,exist_ok=True)
    rng=np.random.default_rng(826)
    boots=[boot(rng) for _ in range(9)]
    curves=(ear,a_curve,k_curve,flat)
    ruler=[np.mean([loudness(y,curve=curve) for y in boots]) for curve in curves]
    aim=ruler[0]-UNDER
    print('Boot is %.2f dB by ear and %.2f dB flat. Every ground aims for %.2f dB by ear, give or take its own'%(ruler[0],ruler[3],aim),flush=True)
    names=[title(ground) for ground,*_ in GROUNDS]
    bank,missed={},[]

    def make(name,seed,row,ground,after,level,limits=WIDE,gauge=loudness,cap=None,heft=1.,fits=None):
        path=folder/f'{name}.wav'
        pcm,lean,take=render(seed,row,ground,after,level,limits,gauge,cap,heft,fits)
        save(path,pcm)
        y,found,bad,mark=verify(path,level,limits,gauge,cap)
        bank[name]=y
        if bad:missed.append('%s misses %s'%(name,{key:round(float(found[key]),4) for key in bad}))
        by=[loudness(y,curve=curve)-old for curve,old in zip(curves,ruler)]
        print('%-12s%4.0f ms  to Boot %+.1f ear %+.1f A %+.1f K %+.1f flat  peak %.2f  contact %.1f to %.1f ms  late %.0f dB  snap %.1f dB  note %.0f%%  lean %+.1f dB  draw %d  %08x'
              %(name,1000.*found['seconds'],*by,found['peak'],1000.*found['contact'],1000.*found['summit'],
                found['late'],found['snap'],100.*found['note'],lean,take,mark),flush=True)

    for i,(ground,after,_) in enumerate(GROUNDS[:8]):
        for foot,row in enumerate(FEET):make(f'{names[i]}{foot}',(i,foot),row,ground,after,aim,LIMITS)
    # No newer ground may weigh more than these do, or it would bury the soles.
    top=max(map(bulk,bank.values()))
    print('The heaviest is %.2f dB flat. Every sole stands %.1f dB under it'%(top,STAND),flush=True)
    for i,(maker,_) in enumerate(SOLES):
        for foot,row in enumerate(FEET):
            under=[bank[f'{title(ground)}{foot}'] for ground,*_ in GROUNDS[:8] if title(maker) in worn(ground)]
            make(f'{title(maker)}{foot}',(100+i,foot),row,maker,.05,top-STAND,gauge=bulk,
                 fits=lambda y:min(suits(y,each) for each in under))
    for i,(ground,after,over) in list(enumerate(GROUNDS))[8:]:
        for foot,row in enumerate(FEET):
            shoes=[bank[f'{shoe}{foot}'] for shoe in worn(ground)]
            make(f'{names[i]}{foot}',(i,foot),row,ground,after,aim+over,cap=top,
                 fits=lambda y:min(suits(each,y) for each in shoes))
    for i,(ground,after,over) in enumerate(GROUNDS):
        for k,row in enumerate(LANDS):
            make(f'{names[i]}Drop{k}',(200+i,k),row,ground,1.5*after+.04,aim+over+1.,FALLS,cap=top+2.,heft=.84)
    for k,row in enumerate(LANDS):make(f'Weight{k}',(300,k),row,weight,.16,top,FALLS,gauge=bulk)

    # Every ground under every sole that steps on it, and every two grounds that can
    # meet, in the shares test_step_time.py uses.
    takes=[]
    for ground,*_ in GROUNDS:
        mates=[other for other in OPEN if other is not ground] if ground in OPEN else []
        for shoe in worn(ground):
            for foot in range(len(FEET)):
                sound,first=bank[f'{shoe}{foot}'],bank[f'{title(ground)}{foot}']
                takes.append(film(sound,(first,1.)))
                takes+=[film(sound,(first,.63**.5),(bank[f'{title(other)}{foot}'],.37**.5)) for other in mates]
    sure,grip,error=np.array(takes).T
    low,high=np.percentile(sure,5),np.percentile(error,95)
    print('As route_film.py hears %d kinds of step: sure to %.2f and the balance within %.3f for 19 of 20, and %d are off by a sample. walks.py asks for .50 and .180'
          %(len(takes),low,high,(grip<0.).sum()),flush=True)
    if not (low>.53 and high<.1):missed.append('The films would find %.3f and %.3f'%(low,high))

    # How far each ground stands from the one most like it, as a whole step in a boot,
    # and the same grounds under the old Boot. This is for the listener to read. It
    # raises nothing.
    feet=range(len(FEET))
    new=apart(np.array([[colour(whole(bank[f'{worn(ground)[0]}{k}'],bank[f'{title(ground)}{k}'])) for k in feet] for ground,*_ in GROUNDS]))
    old=apart(np.array([[colour(whole(boots[k],bank[f'{title(ground)}{k}'])) for k in feet] for ground,*_ in GROUNDS]))
    for i,name in enumerate(names):
        (near,gap),(_,before)=nearest(new,i),nearest(old,i)
        print('%-6s stands %.1f dB from %s. Its own steps keep within %.1f dB. Under the old Boot it stood %.1f dB'
              %(name,gap,names[near],new[i,:,i].max(),before),flush=True)
    print('%d waves in %s'%(len(bank),folder),flush=True)
    assert not missed,'\n'.join(['']+missed)

if __name__=='__main__':
    if len(sys.argv)!=2:sys.exit('usage: python Tools/Sound/tread.py DIRECTORY')
    build(Path(sys.argv[1]))
