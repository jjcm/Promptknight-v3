"""The island and its props. Original studio effects, 48 kHz.

The weapon reports are finished in field_reports.py. What launch() and mechanical() draw here,
with Tag, Crit, Down, UnderFire, Dust and Metal, is a first draft that sets their
length and loudness and is never saved.
"""
from timbre import *
import powder

def stereo(s,at,name,line):
    for i in range(2):add(s.track[:,i],line[:,i],round(at*RATE))

def pulse(r,seconds=.38,band=(1640,8300),power=1.):
    t=timeline(seconds)
    w=np.sin(pi*t/seconds)**2.4
    spark=noise(t,r,*band)
    return w*(spark*.24+tone(t,454,259,.087)*.43)*power

def machine(r,mid,decay,clank=.51):
    t=timeline(decay*6.+.023)
    mechanical=.43*noise(t,r,470,4600)+.127*noise(t,r,6400,13200)
    for x,w in [(1,.74),(2.79,.41),(3.52,.23),(4.39,.193)]:
        mechanical+=tone(t,mid*x*1.17,mid*x,.004)*w*clank
    return mechanical*gate(t,.00042,decay,.026)

def click(x,at,r,mid=933,g=.55,decay=.011):
    add(x,machine(r,mid,decay)*g,round(at*RATE))

def launch(g,r,far=False):
    # Short click, pressure pulse, resonant body and a different breech
    # movement on each weapon. Keep the first 7 ms clear for timing.
    length=[.68,.49,.72,1.02,1.49][g]
    t=timeline(length)
    final=[129.,162.,98.,69.,62.][g]
    start=[1060.,1202.,711.,406.,1510.][g]
    thump=[.067,.047,.075,.111,.136][g]
    snap=[.054,.030,.060,.099,.133][g]
    fall=[.009,.007,.012,.013,.011][g]
    pressure=tone(t,start,final,fall)*gate(t,.0007,thump)
    pressure+=.64*tone(t,289.,final*.74,.015)*gate(t,.00062,thump*1.31)
    top=noise(t,r,1300,12500)*gate(t,.00018,.0095)
    mid=noise(t,r,510,6120)*gate(t,.001,snap*.61)
    body=noise(t,r,95,1080)*gate(t,.00075,snap*1.11)
    ring=tone(t,start*1.22,final*2.32,fall*1.78)*gate(t,.00031,snap*1.16)
    x=.97*pressure+.51*top+.44*mid+.78*body+.26*ring
    if g==3:
        # The wide spread has three clustered impulses with a low tail.
        for off in [.007,.019,.024]:
            add(x,noise(t,r,130,2580)*gate(t,.00061,.063)*.51,round(RATE*off))
        x+=.29*tone(t,88.,48.,.054)*gate(t,.004,.193)
    if g==4:
        x+=.54*tone(t,2234.,571.,.059)*gate(t,.001,.052)
        x+=noise(t,r,1910,8100)*gate(t,.00037,.036)*.43
    click(x,.0001,r,660.,.91,.0054)
    click(x,[.072,.046,.102,.217,.258][g],r,853.,.43,.0151)
    click(x,[.084,.052,.116,.282,.318][g],r,591.,.51,.009)
    tail=reverb(x,r,.54+g*.11,120,6430)
    add(x,tail*.171,round(.032*RATE))
    add(x,tail*.103,round(.124*RATE))
    if far:
        distant=sosfilt(butter(2,2200,fs=RATE,output='sos'),x)
        # Two reflections and an airy rolling echo off the cliffs.
        add(distant,reverb(x,r,.7,176,3418)*.24,round(.043*RATE))
        x=distant
    return x

def mechanical(r):
    data={}
    # The cell magnet chirps on release, then seats with a firmer latch.
    x=np.zeros(int(.38*RATE))
    click(x,0,r,925.,.37,.008)
    click(x,.023,r,393.,.67,.019)
    add(x,pulse(r,.163,(1283,6780),.38),round(.018*RATE))
    click(x,.117,r,578.,.29,.012)
    data['Open']=x
    y=np.zeros(int(.437*RATE))
    add(y,pulse(r,.064,(460,6830),.71))
    click(y,.024,r,391.,.92,.026)
    click(y,.038,r,547.,1.09,.009)
    click(y,.077,r,746.,.47,.011)
    add(y,damped(75,.21)*.29,round(.063*RATE))
    data['Latch']=y
    x=np.zeros(int(.3*RATE))
    click(x,.0005,r,516.,.94,.008)
    add(x,pulse(r,.108,(1024,3280),.43))
    click(x,.087,r,977.,.8,.0082)
    click(x,.103,r,355.,.66,.018)
    data['Slide']=x
    t=timeline(.49)
    x=noise(t,r,637,7420)*np.sin(pi*t/.49)**1.92*.136
    for i,n in enumerate([93,85,81,76,74,81,85,93]):
        add(x,bell(n,.287,.044)*.309,round((.031+.047*i)*RATE))
    click(x,.389,r,727.,.99,.014)
    data['Swap']=x
    x=timeline(.27)*0.
    click(x,0,r,244.,.86,.025)
    add(x,pulse(r,.115,(1200,4900),.42))
    data['Focus']=x
    return data

def ui(r):
    samples={}
    for key,phrase in {'Pick':[(0,69),(.065,76),(.113,83)],
         'Ready':[(0,73),(.09,76),(.18,78),(.27,85)],
         'Click':[(0,78),(.033,83)],'Back':[(0,76),(.058,69)],
         'Tap':[(0,81)],'Pulse':[(0,66),(.056,78)],
         'Tag':[(0,81),(.049,85)],'Crit':[(0,85),(.043,92),(.078,97)],
         'Down':[(0,78),(.041,81),(.092,88),(.146,93)],
         'Drink':[(0,62),(.073,69),(.137,73),(.194,78)],
         'Heal':[(0,74),(.057,81),(.103,85),(.177,90)]}.items():
        duration=.49 if len(phrase)<=2 else .97
        x=np.zeros(round(duration*RATE))
        tag=key in ('Tag','Crit','Down')
        intro=key in ('Ready','Pick','Drink','Heal')
        for i,(pos,n) in enumerate(phrase):
            if tag:
                t=timeline(.19)
                line=.45*bell(n,.19,.047)+gate(t,.00032,.027)*(tone(t,2930,1530,.008)*.36+.27*noise(t,r,2040,9030))
                add(x,line,round(pos*RATE))
            else:
                length=.367 if intro else .113 if key=='Tap' else .187
                add(x,damped(n,length,r)*.72,round(pos*RATE))
                if intro:add(x,bell(n+12,.681,.218)*.32,round((pos+.015)*RATE))
        click(x,.001,r,875. if not tag else 1874.,.47 if key!='Tap' else .12,.0063)
        add(x,reverb(x,r,.24 if not intro else .68)*.107)
        samples[key]=x
    t=timeline(.55)
    samples['UnderFire']=gate(t,.00056,.074)*(.78*noise(t,r,149,934)+.44*tone(t,258,49,.031)+.22*noise(t,r,1633,4611))
    t=timeline(1.3)
    samples['Warning']=sum([.74*tone(t,x,159,.136)+tone(t,x*2+.6,320,.117)*.31 for x in [147,151]])*gate(t,.048,.4,.33)
    return samples

def padstep(r,kind):
    t=timeline(.381)
    scuff=gate(t,.0018,.038)*noise(t,r,377,3218)
    light=gate(t,.0018,.029)*noise(t,r,1911,6017)
    thud=tone(t,233.,91.,.011)*gate(t,.0017,.036)
    sand=scuff*.27+light*.136+thud*.67
    if kind=='Paw':return scuff*.325+light*.114+thud
    if kind=='Claw':
        click(sand,0,r,873.,.21,.006)
        click(sand,.017,r,612.,.28,.0065)
        return sand
    if kind=='Splash':
        for i in range(9):
            s=timeline(.137)
            base=r.uniform(366,1157)
            add(sand,.203*tone(s,base,base*1.61,.029)*gate(s,.003,.016),round((r.random()*.097)*RATE))
        return sand+.21*noise(t,r,2700,11060)*gate(t,.014,.071)
    add(sand,noise(t,r,621,4190)*gate(t,.004,.061)*.139,round(.027*RATE))
    return sand

def environment(r):
    data={}
    t=timeline(.87)
    x=tone(t,211.,54.,.043)*gate(t,.002,.098)+.35*noise(t,r,124,2906)*gate(t,.004,.081)
    x+=noise(t,r,1483,6520)*gate(t,.027,.145)*.217
    data['Land']=x
    t=timeline(.97)
    x=gate(t,.024,.175)*noise(t,r,341,2160)+.8*tone(t,80.,234.,.18)*gate(t,.026,.21)
    add(x,reverb(x,r,.71)*.238)
    data['Launch']=x
    for kind in ['Boot','Paw','Claw','Splash']:
        for i in range(3):data[kind+str(i)]=padstep(r,kind)
    for high in (False,True):
        t=timeline(.402)
        ricochet=noise(t,r,1490,6830)*gate(t,.001,.028)
        if high:ricochet+=tone(t,1466.,662.,.071)*gate(t,.0013,.061)*.64
        else:ricochet+=noise(t,r,271,910)*gate(t,.00086,.037)
        data['Metal' if high else 'Dust']=ricochet
    return data

def airflow(r,wind):
    duration=12.8 if wind else 25.6
    t=timeline(duration+1.28)
    target=round(duration*RATE)
    def channel():
        phase=t*D/duration
        phases=r.random(5)*D
        # A soft, low shared pressure bed. Stagger the wave crests at
        # the left and right edges so the image stays broad with headphones.
        p=np.sin(phase*4.+phases[0])+.42*np.sin(phase*8.+phases[1])+.44*np.sin(phase+phases[2])
        intensity=.39+.27*p
        hiss=noise(t,r,2150,9943)*(.067+.097*intensity)
        foam=noise(t,r,617,3610)
        body=noise(t,r,118,1160)
        wash=noise(t,r,64,237)
        if wind:v=wash*.38+body*.36+foam*.081+hiss*.24
        else:v=wash*.106+body*.22+foam*.273+hiss
        return v*(.65+intensity)
    common=channel()
    s=np.stack([channel()+common,channel()+common],axis=1)
    # Equal-power join between the two ends, then cycle the seam away
    # from the import boundary so it loops through an uncut waveform.
    n=len(t)-target
    x=np.linspace(0.,pi*.5,n)[:,None]
    s[:n]=s[:n]*np.sin(x) + s[-n:]*np.cos(x)
    s=np.roll(s[:target],target//4,axis=0)
    write('Aloft' if wind else 'Shoreline',s,r,loop=True,drive=.81,peak=-4.25)

def all_sources():
    # One stream of chance runs through every sound here. Keep the order and
    # keep drawing the weapon drafts, or the steps and chimes behind them change.
    r=np.random.default_rng(826)
    for g in range(5):
        for far in (False,True):
            powder.recast(('Distant' if far else 'Shot')+str(g),launch(g,r,far),r,peak=-1.1,drive=1.47)
    for f in [mechanical,ui,environment]:
        for name,y in f(r).items():
            save=powder.recast if name in powder.CUES else write
            save(name,y,r,peak=-2.1)
    for wind in (True,False):airflow(r,wind)
    # Only replace the drafts with the final outdoor takes when authoring the
    # full bank. The resulting SoundWave packages are checked into the project.
    import field_reports
    takes=ROOT/'Saved/QA/Sound62'
    if (takes/'Field/Original.wav').exists():
        field_reports.build(takes,AUDIO)
if __name__=='__main__':all_sources()
