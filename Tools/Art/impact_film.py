"""Record a genuine chase camera run including the game sound mix."""
from argparse import ArgumentParser
import csv
import os
from pathlib import Path
import re
import shutil
import sys
from types import SimpleNamespace

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/"Saved"
sys.path.insert(0,str(ROOT/"Tools"))
import plates


def record(tag,route,plan,capacity,speed,hz,width):
    if not re.fullmatch("[a-zA-Z0-9]{2,30}",tag):
        raise ValueError("Use a short alphanumeric tag")
    if not re.fullmatch(r"[a-z0-9_]+",plan) or width % 32:
        raise ValueError("Invalid view plan or frame size")
    with (SAVED/"Views"/(plan+".csv")).open() as f:
        course,=[r for r in csv.reader(f) if r[0]==route]
    assert len(course)>5 and hz in (30,48,60)
    os.chdir(ROOT)
    dest=SAVED/'Plates'/tag
    for path in (SAVED/'Shots'/tag,SAVED/'BouncedWavFiles'/(tag+'.wav'),SAVED/(tag+'.log')):
        if path.exists():raise ValueError('Choose a new capture name for '+str(path))
    dest.mkdir(parents=True,exist_ok=False)
    os.environ.update(NIGHT_MIXDOWN='1',NIGHT_WIDTH=str(width),NIGHT_HEIGHT=str(width*9//16),NIGHT_CRF='16')
    options=SimpleNamespace(name=tag,out=dest/'raw.mp4',rate=hz,switches=[
        '-NightFly','-NightSkin='+course[5],'-NightCache='+tag,'-NightLimit=2500','-NoLoadingScreen',
        '-NightListen=60','-NightBounce='+tag,'-NightTravel='+route,'-NightTravelPlan='+plan,
        '-NightAscent','-NightImpactTrace','-NightPark=0.74','-NightSeats='+str(capacity)])
    if speed>0:
        options.switches+=['-NightCruise=%.1f'%(speed/.036),'-NightExpectStop']
    try:
        plates.stream(dest,None,options,['-NightExercise=survey'])
    finally:
        if (dest/'take.log').exists():
            shutil.copyfile(dest/'take.log',SAVED/(tag+'.log'))
    log=(SAVED/(tag+'.log')).read_text()
    assert 'Night crossing '+route+' '+('blocked' if speed>0 else 'ran') in log
    assert 'Impact contact' in log and 'Night mixer finished' in log
    for line in log.splitlines():
        if any(k in line for k in ['Night crossing ','Impact contact','Night mixer finished']):print(line)


if __name__=='__main__':
    p=ArgumentParser(description=__doc__)
    p.add_argument("tag")
    p.add_argument("--plan",default="percussion")
    p.add_argument("--route",default="w111b1")
    p.add_argument("--seats",type=int,choices=[1,2,4],default=1)
    p.add_argument("--kmh",type=float,default=0,help="Use throttle to hold a slow speed and expect to stop at the wall. Zero runs flat out.")
    p.add_argument("--hz",type=int,default=60)
    p.add_argument("--width",type=int,default=1600)
    a=p.parse_args()
    record(a.tag,a.route,a.plan,a.seats,a.kmh,a.hz,a.width)
