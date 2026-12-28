"""Alternate foundries for the five Tideworks families.

The body, slide and magazine stay in the original socket coordinate frame.
No model can change a hand position, muzzle location or rail path.
"""
import math
import numpy as np
from pose import ry,rz

# Northbank has midnight housings with brass fittings. Daybreak uses ivory
# ceramic fairings, indigo underframes and luminous vents.
PAINT = (
    [(243,126,72),(42,208,169),(254,193,78),(248,106,140),(176,141,255)],
    [(253,73,88),(48,227,234),(245,135,43),(246,95,198),(135,111,253)],
)
MINT=(139,249,215,.21,.08,1.14)
PULSE=(255,194,96,.24,.12,1.2)
GOLD=(210,144,60,.27,.8,0)
NIGHT=(28,34,54,.42,.64,0)
CLOUD=(240,247,233,.34,.31,0)
PLUM=(62,55,107,.37,.58,0)
STEEL=(118,141,159,.33,.57,0)

def finish(b,k,v,x,z):
    # Secondary colours differ across foundries, even through a gold finish.
    north=v==1
    paint=(*PAINT[v-1][k],.25,.51,0)
    trim=GOLD if north else CLOUD
    body=NIGHT if north else PLUM
    light=PULSE if north else MINT
    remap={(239,234,212):((62,85,109,.29,.69,0) if north else CLOUD),
           (40,48,70):body,(157,251,255):light,(242,170,54):trim}
    b.c=[remap.get(c[:3],c) for c in b.c]
    tube,box=b.barrel,b.panel
    def ring(a,width,r,mat,at=z):
        tube((a,0,at),width,r,mat,sides=24)
    # Fluted housings. Small stepped lips catch the sky at grazing angles.
    def jacket(a,before,r,teeth):
        ring(a,before,r,body)
        for i in range(teeth):
            u=a-before*.45+i*before*.90/(teeth-1)
            ring(u,min(.64,before/teeth*.56),r+.32,trim if i in (0,teeth-1) else STEEL)
        ring(a+before*.35,.33,r+.48,light)
    def drum(cx,depth,r,cz):
        b.piece=1
        cross=rz(math.pi/2)
        tube((cx,0,cz),depth,r,body,rot=cross,sides=24)
        for side in (-1,1):
            def coin(d,rad,mat,thickness=.27):
                tube((cx,(depth/2+d)*side,cz),thickness,rad,mat,rot=cross,sides=24)
            coin(.05,r*.91,trim)
            coin(.25,r*.78,body)
            for i in range(12):
                a=i*math.pi/6
                box((cx+r*.57*math.cos(a),side*(depth*.5+.43),cz+r*.57*math.sin(a)),
                    (r*.27,.18,.54),paint if i%3 else light,rot=ry(-a))
            coin(.43,r*.31,paint)
            coin(.65,r*.18,light)
        b.piece=0
    def pad(a,h,width,length=5.2):
        box((a,0,h),(length,width,1.35),trim,.34,.32)
        for side in (-1,1):
            box((a,side*(width/2-.16),h-.85),(length-.2,1.07,2.25),body,.42,.26)
            box((a,side*(width/2+.38),h-.74),(length*.58,.16,.53),light,.33,.1)
    b.piece=0
    if k==0:
        if north:
            # Gavel. A broad cylinder, weight beneath the nose and raised rib.
            for side in (-1,1):
                tube((4.2,side*3.,7.45),2.,3.62,body,rot=rz(math.pi/2),sides=24)
                tube((4.2,side*4.05,7.45),.36,2.95,GOLD,rot=rz(math.pi/2),sides=24)
                tube((4.2,side*4.24,7.45),.31,2.32,NIGHT,rot=rz(math.pi/2),sides=24)
                for j in range(6):
                    a=j*math.pi/3.
                    tube((4.2+1.48*math.cos(a),side*4.43,7.45+1.48*math.sin(a)),
                         .18,.44,light if j==0 else GOLD,rot=rz(math.pi/2),sides=10)
            box((14.7,0,4.36),(9.7,5.21,2.8),GOLD,.42,.4)
            b.piece=2
            box((7.5,0,12.65),(14.4,3.53,1.66),body,.54,.4)
            for i in range(5):box((2.3+2.4*i,0,13.34),(1.12,3.92,.69),GOLD)
        else:
            # Kestrel. Race optic, extended shoe and short cooling spines.
            b.piece=1
            box((-3.4,0,-11.26),(5.1,4.5,5.8),body,.28,.41,ry(.21))
            box((-4.1,0,-14.05),(6.65,5.81,2.22),paint,.32,.4,ry(.17))
            b.piece=2
            for s in (-1,1):
                box((1.,2.35*s,14.),(3.2,.89,4.35),body,.38,.19)
                for j in range(4):box((9.32+1.87*j,3.13*s,9.57),(.64,.34,3.5),trim,rot=ry(-.23))
            box((1.,0,16.17),(3.75,5.62,1.2),paint,.37,.32)
            box((1.,0,14.14),(.29,3.94,3.26),(32,116,138,.16,.6,.38))
    else:
        # Receiver tag and diagonal alignment marks stay clear of the bolt.
        for side in (-1,1):
            for j in range(v+1):
                box((-4.65+j*2.15,side*3.88,13.51),(.97,.22,2.27),light if j==0 else trim,rot=ry(.33))
            rear=[0,-10,-18,-21,-22][k]
            box((rear,side*3.51,8.75),(7.87,.56,3.36),body,.38,.21)
            box((rear,side*3.83,8.75),(5.38,.15,.72),paint,.46,.08)
        if k==1 and north:
            # Needle. High capacity drum, low pieced-together barrel shroud.
            drum(11.87,8.4,5.98,-5.03)
            jacket(x-9.85,5.56,3.98,4)
            pad(-.25,20.97,6.9)
        if k==1 and not north:
            # Reefcat. Vented square casing and stable folding support.
            for side in (-1,1):
                box((24.,side*3.68,9.85),(12.86,.95,5.63),trim,.51,.37)
                for j in range(4):
                    box((19.9+j*2.57,side*4.21,9.79),(1.08,.23,3.42),body,rot=ry(-.4))
            box((-9.6,0,3.2),(12.9,3.4,2.09),paint,.26,.21,ry(-.21))
            box((19.5,0,13.12),(9.4,6.79,2.43),trim,.5,.38)
        if k==2 and north:
            # Horizon. Small prism optic, slim magazine and a brass baffle stack.
            jacket(x-13.82,7.62,3.08,6)
            tube((.97,0,20.31),16.33,3.21,body,sides=24)
            for u in (-6.33,7.42): ring(u,1.89,3.68,trim,20.31)
            for u in (-7.22,9.18):ring(u,.39,2.91,light,20.31)
            box((4.,0,17.77),(6.66,4.56,4.45),body,.49,.53)
        if k==2 and not north:
            # Tempest. Two-stage spiral drum and low forward sight.
            drum(12.13,9.73,7.24,-6.84)
            pad(.21,20.75,7.58,6.84)
            for j in range(5):ring(x-11.62-j*1.6,.84,2.91,paint if j%2 else body)
        if k==3 and north:
            # Breaker. Two stacked ports. The upper port stays on the aim axis.
            ring(x-7.96,15.05,3.05,body,z-6.17)
            ring(x-2.19,3.4,3.31,trim,z-6.17)
            ring(x-.37,.83,3.02,body,z-6.17)
            ring(x+.02,.25,2.18,light,z-6.17)
            for side in (-1,1):
                box((x-8.11,side*2.52,z-3.31),(3.36,1.1,7.38),trim,.22,.32)
            for i in range(3):
                p=-22.3+i*3.03
                tube((p,3.83,9.8),6.6,1.37,paint,rot=ry(math.pi/2))
                tube((p,3.83,12.92),1.63,1.44,GOLD,rot=ry(math.pi/2))
        if k==3 and not north:
            # Riptide. Fan loader with a ringed jacket.
            drum(12.73,8.44,7.85,-4.83)
            jacket(x-14.23,7.73,4.13,5)
            for j in range(5):
                box((21.27+3.2*j,0,14.19),(1.63,7.3,2.14),paint,.42,.35)
        if k==4 and north:
            # Monolith. Heavy stepped cooler and tall windage turret.
            jacket(57.,17.66,3.88,8)
            ring(68.77,5.12,3.01,trim)
            tube((1.,0,26.83),4.,3.11,body,rot=ry(math.pi/2),sides=20)
            tube((1.,0,29.05),1.25,3.37,trim,rot=ry(math.pi/2),sides=20)
            for s in (-1,1):
                box((-.54,4.13*s,21.41),(16.36,1.73,2.37),GOLD,.55,.27)
            for j in range(3):ring(11.61+j*1.65,1.,4.49,trim,21.42)
        if k==4 and not north:
            # Stargazer. Low cheek fairing, night optic and a pair of braces.
            for s in (-1,1):
                box((52.32,2.44*s,8.3),(19.3,1.43,2.42),trim,.5,.25,ry(.13))
                box((52.55,3.21*s,8.32),(13.1,.22,.67),paint,rot=ry(.13))
            for j in range(3):ring(62.3+3.1*j,1.51,3.02,paint)
            pad(-1.,25.01,8.19,8.22)
            box((-21.84,0,12.54),(15.6,7.57,3.48),trim,.59,.64)
    b.piece=0
