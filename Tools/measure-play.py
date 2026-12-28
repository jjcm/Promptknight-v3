"""Find visible spikes and contact issues in a set of UE replay traces."""
from pathlib import Path
import csv,sys,argparse,json
import numpy as np

def read_csv(path):
    return list(csv.DictReader(path.open()))

def table(rows,groups):
    names=sorted(set((x['skin'],int(x['profile'])) for x in rows))
    for skin,group in names:
        if groups and group not in groups:continue
        selection=[x for x in rows if x['skin']==skin and int(x['profile'])==group]
        get=lambda name,method=max:method(float(r[name]) for r in selection)
        peak=max(selection,key=lambda r:float(r['joint_max_deg']))
        print(f"{skin:12s} {group:1d} {get('joint_max_deg'):5.1f}° {peak['joint']:10s}@{float(peak['time_s']):5.2f} "
              f"{get('slide_p95_cm_per_frame'):6.3f}  {get('plant_p95_cm'):6.3f}  {get('root_max_cm'):5.2f} "
              f"{get('gear_step_max'):5.2f}  {get('grip_max_cm'):6.3f}   {get('gear_floor_min_cm',min):5.2f} {get('face_gap_min_cm',min):5.2f}")

def detail(folder,skin,profile,gun):
    key=f'{skin}-drive'+('' if profile==0 and gun==1 else f'-{profile}-{gun}')+'.csv'
    rows=read_csv(folder/key)
    column=lambda k:np.array([float(x[k]) for x in rows])
    clock=column('seconds')
    hz=round(1./(clock[1]-clock[0]))
    flags=(column('speed_x')**2+column('speed_y')**2)>100**2
    angles=column('angle')
    points=[]
    for j in range(4):
        if rows[0].get('load'+str(j)) is None:break
        load=column('load'+str(j))>.96
        phase=load&np.roll(load,1)&flags
        phase[0]=False
        points.extend(column('slide'+str(j))[phase].tolist())
    z=column('height')
    return dict(peak_angle=round(float(angles.max()),2),p95_angle=round(float(np.quantile(angles,.95)),2),
                above_25_deg=int((angles*hz/60>25).sum()),
                floor_contact_samples=len(points),max_step=round(float(max(points,default=0.)),3),
                p95_step=round(float(np.quantile(points,.95)),3) if points else 0.,
                root_height_acceleration=round(float(abs(np.diff(z,2)).max()),3))

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('input',type=Path)
    ap.add_argument('--profiles',type=int,nargs='*')
    ap.add_argument('--detail',type=Path,help='directory with traces saved with -NightDetailGun=-1')
    ap.add_argument('--out',type=Path)
    args=ap.parse_args()
    rows=read_csv(args.input)
    print('Skin         #  Peak   Joint        Time   Slide   Plant   Root    Gun   Grip   Floor  Face')
    table(rows,args.profiles)
    report=dict(scenarios=len(rows),frames=sum(int(x['frames']) for x in rows),by_skin={})
    if args.detail:
        for x in rows:
            skin=x['skin'];profile=int(x['profile']);gun=int(x['weapon'])
            data=report['by_skin'].setdefault(skin,{})
            if args.profiles and profile not in args.profiles:continue
            data.setdefault(str(profile),{})[str(gun)]=detail(args.detail,skin,profile,gun)
    if args.out:args.out.write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':main()
