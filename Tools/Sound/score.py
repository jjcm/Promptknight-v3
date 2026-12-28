"""Original score. House Lights, Last Ferry, Trophy and Into the Mix."""
from timbre import *
import argparse

def reed(note,length,palm=.4):
    # A pressure swell and a slight downward glide on the end of a note.
    t=timeline(length+.49)
    x=(np.maximum(t-length,0.))
    amp=(1.-np.exp(-t/.029))*np.exp(-t*.75-11.*x)
    f=D*tune(note)*(t-.00021*(-np.expm1(-t/.019))-.00015*x
                   +.000044*np.sin(t*D*4.78)*np.minimum(t*5.,1.))
    y=.75*np.sin(f+.092*np.sin(3*f))+.22*np.sin(f*2.001)+.29*np.sin(f*3.002)
    return (y+palm*.3*np.sin(f*5)*np.exp(-t*4.))*amp

def pad(note,hold):
    t=timeline(hold+.93)
    f=t*tune(note)*D
    v=.33*rail(f)+.28*rail(f*1.004)+.29*rail(f*.9951)+.16*np.sin(f*2.001)
    env=(1.-np.exp(-t/.091))*np.exp(-.49*t-5.7*np.maximum(0.,t-hold))
    return v*env

def bass(note,duration,lithe=False):
    t=timeline(duration+.29)
    f=tune(note)*D*(t-(.00019 if lithe else -.00026)*(-np.expm1(-t/.009)))
    body=np.sin(f+.16*np.sin(2*f)*np.exp(-3.*t))+.27*np.sin(2*f)+.06*np.sin(3*f)
    rim=(.22*np.sin(3.01*f)+.23*np.sin(4*f))*(.46 if lithe else 1.)*np.exp(-t/.057)
    return (body+rim)*gate(t,.007,.89)*np.exp(-22.*np.maximum(0.,t-duration))

def steel(note,hold):
    t=timeline(hold+.65)
    f=tune(note)*D*(t+.000114*(-np.expm1(-t/.005)))
    shimmer=.15*np.sin(2.002*f)+.21*np.sin(3.008*f)+.11*np.sin(4.022*f)
    body=np.sin(f+.24*np.sin(2.01*f)*np.exp(-t/.03))
    return (body+shimmer*np.exp(-t*3.1))*gate(t,.0024,.38)*np.exp(-6.*np.maximum(0,t-hold))

def rhythm(line,at,rng,bar,calm=False):
    if not calm:
        pattern=[0,7,10] if bar%4==3 else [0,6,10] if bar%2 else [0,7,10,15]
        for i,pulse in enumerate(pattern):
            line.place(at(pulse),kick(),.49 if i==0 else .32)
        for x in [4,12]:
            line.place(at(x),snare(rng),.17,-.06)
            line.place(at(x)+.012,rim(rng),.09,.16)
    else:
        for x in [4,12]:line.place(at(x),rim(rng),.17,.26)
    for x in range(16):
        if calm and x%2==0:continue
        power=.064 if x%4==2 else .029 if not x%2 else .017
        line.place(at(x)+rng.uniform(-.007,.007),shaker(rng,.037 if x!=14 else .072),power,.38*(-1 if x%2 else 1))
    extra=[3,9,11] if bar%2 else [6,9,14]
    for i,x in enumerate(extra):line.place(at(x)+.005,rim(rng),.053+.029*(i==1),-.47 if i!=1 else .31)

# (pitch of bass, close voicing from bottom to top)
D9=(38,[54,57,61,64])
E6=(40,[56,59,61,66])
A7=(33,[52,56,61,64])
F9=(30,[52,56,57,61])
C7=(37,[52,56,59,63])
B9=(35,[50,54,57,61])
Es=(40,[54,57,59,62])
A9=(33,[52,56,59,61])
Cdom=(37,[53,56,59,64])
def house(extended=False):
    rng=np.random.default_rng(5531)
    unit=60/112.5/4.
    prog=[D9,E6,C7,F9,B9,Es,A7,A9,D9,E6,F9,C7,D9,E6,F9,F9,B9,C7,D9,Es,D9,E6,C7,Cdom]
    # The extended film adds four measures between the bell break and
    # the return of the title theme. The menu retains its original loop.
    if extended:prog[20:20]=[D9,E6,A9,Es]
    reprise=len(prog)-4
    length=len(prog)*16*unit
    strings=Desk(length,True)
    groove=Desk(length,True)
    lead=Desk(length,True)
    reedbus=Desk(length,True)
    # Opening call. The second phrase leaves space for a lower response.
    phrases=[
      [(0,76,3),(3,73,2),(6,69,4),(12,71,2),(14,73,2)],
      [(1,71,5),(7,68,3),(12,66,3)],
      [(0,64,3),(3,68,2),(6,71,3),(9,73,3),(13,76,2)],
      [(0,73,6),(9,69,2),(12,68,2),(14,66,2)],
      [(2,66,3),(6,69,3),(11,73,4)],
      [(0,71,5),(7,69,2),(10,66,3),(13,68,2)],
      [(0,69,8),(12,64,2),(14,61,2)],
      [(0,64,3),(8,69,2),(11,71,3),(14,73,2)]]
    answers=[
      [(0,73,5),(6,76,5),(12,78,2),(14,76,2)],
      [(2,73,4),(7,71,6)],
      [(0,69,5),(7,73,3),(10,76,3)],
      [(2,75,3),(6,71,3),(12,68,3)],
      [(0,66,4),(6,69,4),(12,73,2),(14,76,2)],
      [(1,71,4),(7,69,3),(11,68,2),(13,71,3)],
      [(0,73,9),(11,69,2),(13,68,3)],
      [(0,66,6),(9,64,3),(13,61,2)]]
    for b,(root,ch) in enumerate(prog):
        def at(step):
            return (16*b+step+(.137 if int(step)%2 else 0.))*unit
        calm=16<=b<20
        rhythm(groove,at,rng,b,calm)
        # Low instrument backs off slightly during the kick.
        pattern=[(0,root,4),(6,root+12,2),(9,root+7,2),(12,root,2),(15,root+12,1)]
        if b%2:pattern=[(0,root,5),(7,root+7,2),(10,root,3),(14,root+12,1)]
        if calm:pattern=[(0,root,8),(10,root+7,4)]
        if b==len(prog)-1:pattern=[(0,root,5),(6,root+12,1),(9,root,2)]
        for i,(step,note,dur) in enumerate(pattern):
            groove.place(at(step)+(.026 if i==0 else .008),bass(note,unit*(dur-.34)),.32 if i==0 else .24)
        for j,pitch in enumerate(ch):
            pan=(-1 if j%2 else 1)*(.44+.09*j)
            strings.place(at(0)+.013*j,pad(pitch,2.06),.097,pan)
            for i,step in enumerate(([2,8,14] if b%2 else [2,6,11,14]) if not calm else [2,10]):
                strings.place(at(step)+.006*j,damped(pitch,unit*(3.5 if calm else 2.11),rng),.109 if i==0 else .077,-pan)
        if b<8 or b>=reprise:
            notes=phrases[b if b<8 else b-reprise]
            if b==len(prog)-1:notes=[(0,73,5),(6,68,2),(10,65,3)]
            for step,pitch,hold in notes:
                lead.place(at(step),steel(pitch,hold*unit),.271,-.097)
                lead.place(at(step)+.016,damped(pitch-12,.68),.118,.20)
        elif b<16:
            for step,pitch,hold in answers[b-8]:
                reedbus.place(at(step),reed(pitch-12,hold*unit),.21,.019)
                lead.place(at(step),bell(pitch,.93,.29),.139,-.18)
        elif b>=20:
            # A call on the steel and a short answering pickup on reed.
            line=[[(0,69,3),(4,73,2),(7,76,4),(13,73,2)],
                  [(1,71,5),(7,68,2),(10,66,3),(14,64,2)],
                  [(0,64,3),(3,69,6),(11,71,2),(14,73,2)],
                  [(1,71,4),(6,66,3),(10,69,3),(13,71,2)]][b-20]
            for j,(step,pitch,hold) in enumerate(line):
                lead.place(at(step),steel(pitch,hold*unit),.219,-.113)
                reedbus.place(at(step)+.036,reed(pitch-12,hold*unit),.183,.143)
                if j in (1,3):lead.place(at(step)+.17,bell(pitch,.8,.22),.102,.31)
        else:
            arp=[0,2,3,1,2,3,0]
            for i,step in enumerate([1,3,5,8,11,12,14]):
                pitch=ch[arp[i]]+(12 if i>1 else 0)
                lead.place(at(step),bell(pitch,.94,.26),.152,np.sin(step)*.38)
        if b in (3,6,11,18,reprise+2):
            for i,note in enumerate([ch[1],ch[3],ch[2]]):
                reedbus.place(at(9+i*2)+.016,reed(note,unit*2),.108,.27)
        if b in (7,15,19,23,len(prog)-1):
            t=timeline(.98)
            swell=noise(t,rng,1900,7600)*gate(t[::-1],.06,.24)*np.clip(t/.16,0.,1.)
            groove.place(at(16)-.93,swell,.103,-.11)
            for i,tom in enumerate([54,50,45]):
                groove.place(at(12+1.5*i),damped(tom,.24),.114+.018*i,.32-.33*i)
    strings.delay(unit*3,.17)
    strings.room(rng,.19,1.13)
    reedbus.delay(unit*3,.16)
    reedbus.room(rng,.17,.94)
    lead.delay(unit*3,.174)
    lead.delay(unit*6,.093)
    lead.room(rng,.244,1.42)
    groove.track+=strings.track+lead.track+reedbus.track
    groove.save('HouseLightsLong' if extended else 'HouseLights',rng,peak=-2.85,drive=1.08)

def ferry():
    # A leaner rhythm for the last three players. Leave the centre open
    # for directional effects and the sharp attacks on the damage cues.
    rng=np.random.default_rng(9752)
    unit=.125
    beats=Desk(32,True)
    harmony=Desk(32,True)
    for bar,root in enumerate([33,33,29,29,26,33,31,28,33,33,29,29,38,33,35,28]):
        def at(x):return 2*bar+unit*x
        notes=[57,60,64,67] if root==33 else [55,59,62,67] if root==31 else [53,57,60,64] if root==29 else [56,59,62,65] if root==28 else [53,57,60,62]
        half=bar<4 or bar==15
        for ix in ([0,6,9,14] if half else [0,3,6,9,12,14]):
            accent=ix in (0,6,12)
            offset=0 if accent else 12 if ix%2 else 7
            beats.place(at(ix),bass(root+offset,.19 if accent else .116,True),.33 if accent else .214)
        for ix in ([0,10] if half else [0,6,10,13] if bar%2 else [0,7,10]):
            beats.place(at(ix),kick(),.52 if ix==0 else .34)
        for ix in ([8] if half else [4,12]):
            beats.place(at(ix),snare(rng),.157)
            beats.place(at(ix)+.006,rim(rng),.134,-.13)
        for i in range(8):
            beats.place(at(2*i+.016),shaker(rng,.034),.058 if i%2 else .026,.55)
        for i in range(4):
            harmony.place(at(i*.09),pad(notes[i],1.91),.107,(-1.)**i*.68)
        for i,step in enumerate([2,5,8,11,13,15]):
            if half and i%2:continue
            n=notes[([0,1,2,0,2,3] if bar%2 else [0,2,1,3,1,2])[i]]
            harmony.place(at(step),damped(n,.26),.144 if step!=8 else .208,-.326 if i%2 else .51)
        if bar>=8 and bar<=14:
            for i,step in enumerate([0,6,8,14]):
                harmony.place(at(step),bell(notes[(3-i+bar)%4]+12,.55,.178),.076,.24)
        if bar%4==3:
            for i,n in enumerate([50,47,45,41]):
                beats.place(at(11+i),damped(n,.299,rng),.146,.63-.40*i)
    harmony.delay(3*unit,.195)
    harmony.room(rng,.235,1.26)
    beats.track+=harmony.track
    beats.save('LastFerry',rng,peak=-3.6)

def award(win):
    rng=np.random.default_rng(8 if win else 81)
    seq=[(0,64),(1,69),(2,73),(3,76),(5,83),(6,81)] if win else [(0,76),(1,74),(2,69),(4,64),(6,61)]
    desk=Desk(3.76)
    beat=.141 if win else .179
    for j,(step,pitch) in enumerate(seq):
        at=step*beat
        pan=(.09*j-.3)*(1. if win else -1.)
        desk.place(at,steel(pitch,1.4),.332,pan)
        desk.place(at+.02,reed(pitch-12,.178 if j+1<len(seq) else .672),.222,-pan)
        if win:desk.place(at+.031,bell(pitch+12,.81,.217),.085,pan+.2)
        if step in [0,3,4,6]:
            desk.place(at+.023,kick(),.224)
            desk.place(at+.007,shaker(rng,.11),.043,.28)
    chord=[45,52,57,61,64,69,71] if win else [42,49,52,57,61,64,68]
    for i,pitch in enumerate(chord):
        desk.place(beat*6+i*(.013 if win else .033),pad(pitch,1.04),.25,.11*i-.31)
        desk.place(beat*6+i*(.029 if win else .04),damped(pitch+12,1.23),.084,.41-.138*i)
    desk.delay(beat*3,.096)
    desk.room(rng,.265,1.7)
    desk.save('Trophy' if win else 'IntoTheMix',rng,peak=-2.4)
if __name__=='__main__':
    house()
    ferry()
    award(True)
    award(False)
