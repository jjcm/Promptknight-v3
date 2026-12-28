"""Survey a smooth, closed viaduct over Lantern Shoals. Run from the project root."""
from pathlib import Path
import struct
import numpy as np
from scipy import ndimage, optimize
from scipy.interpolate import CubicSpline

island = Path("Content/Archipelago/Lantern.pni").read_bytes()
_, width, stride, count = struct.unpack("<4I",island[:16])
assert width==1025 and stride==18
land=np.frombuffer(island,offset=16+28*count,dtype="<i2,<u2,<i2,8B,4B").reshape(width,width)

def field(k):
    return land['f'+str(k)].astype(float)
def sample(img,p):
    return ndimage.map_coordinates(img,[512+p[:,1]/375,512+p[:,0]/375],order=1,mode='nearest')

def path():
    # A periodic cubic spline in polar space guarantees one connected line
    # without hairpins. Reserve overhead clearance at every building footprint.
    n=52
    a=np.arange(2560)*2*np.pi/2560
    xy=np.stack([np.cos(a),np.sin(a)],axis=1)
    ref=69000.+12500.*np.sin(3*a+.97)+6600.*np.cos(4*a+.56)+3800.*np.sin(7*a+.46)
    basis=CubicSpline(np.arange(n+1)*2*np.pi/n,np.eye(n+1,n)+np.eye(n+1,n,-n),axis=0,bc_type='periodic')(a)
    space=field(2)
    dx,dy=np.gradient(space,375,375)
    def score(v):
        r=basis@v
        p=r[:,None]*xy
        d=sample(space,p)
        push=np.minimum(d-1950,0.)
        slope=xy[:,0]*sample(dy,p)+xy[:,1]*sample(dx,p)
        diff=v-np.roll(v,1)
        bend=diff-np.roll(diff,-1)
        grad=2* (basis.T@(push*slope+.0018*(r-ref))+.09*bend+1.7*(2*bend-np.roll(bend,1)-np.roll(bend,-1)))
        return push@push+.0018*((r-ref)@(r-ref))+.09*(diff@diff)+1.7*(bend@bend),grad
    seed=ref[np.floor(np.arange(n)*len(ref)/n).astype(int)]
    # Inflate the buffer if a rounded span just touches a cliff.
    for _ in range(3):
        seed=optimize.minimize(score,seed,jac=True,method='L-BFGS-B',bounds=[(40500,98500)]*n).x
        p=(basis@seed)[:,None]*xy
        margin=sample(space,p)
        for i in np.where(margin<720)[0][::6]:
            j=np.argmax(basis[i])
            side=1 if margin[np.argmax((basis@seed))]>0 else -1
            dirs=xy[i][None,:]*np.array([[-2400.],[2400.]])
            probe=sample(space,p[i]+dirs)
            seed[j]+=np.sign(probe[1]-probe[0] or side)*1150.
    seed=optimize.minimize(score,seed,jac=True,method='L-BFGS-B',bounds=[(40500,98500)]*n).x
    return (basis@seed)[:,None]*xy

def route():
    p=path()
    d=np.r_[0,np.cumsum(np.linalg.norm(p-np.roll(p,-1,axis=0),axis=1))]
    n=round(d[-1]/540/8)*8
    xy=CubicSpline(d,np.vstack([p,p[:1]]),bc_type='periodic')(np.arange(n)*d[-1]/n)
    # Clearance covers trees, stations and the width of the deck on a bank.
    ground=sample(field(0),xy)
    cover=sample(ndimage.maximum_filter(field(0),size=5),xy)
    margin=sample(field(2),xy)
    dz=sample(field(1),xy)
    top=cover+1820+np.maximum(0,1400-margin)*1.9
    for _ in range(4):
        top=np.maximum(top,np.roll(top,1)-55)
        top=np.maximum(top,np.roll(top,-1)-55)
    z=np.maximum.reduce([np.roll(top,i)-50.*abs(i) for i in range(-n//2,n//2+1)])
    z=ndimage.gaussian_filter1d(z,6,mode='wrap')+280
    xyz=np.rint(np.column_stack([xy,z])).astype(int)
    diff=np.roll(xyz,-1,axis=0)-xyz
    chord=np.linalg.norm(diff[:,:2],axis=1)
    heading=np.arctan2(diff[:,1],diff[:,0])
    yaw=np.angle(np.exp(1j*(np.roll(heading,-1)-heading)))
    print('Spans, length (m), tightest radius (m), max grade',n,round(d[-1]/100),round(np.min(chord/np.maximum(abs(yaw),1e-5))/100),round(max(abs(diff[:,2])/chord),3))
    print('Clearance min/mid/max, site min, roadway distance median (cm)',np.percentile(z-ground,[0,50,100]),int(min(margin)),int(np.median(dz)))
    print('Lower clearance',[(i,round(margin[i]),int(z[i]-ground[i]))for i in np.where(margin<200)[0]][::5][:20])
    # Choose stops with broad clear approaches on both sides and low grade.
    choices=[]
    score=np.abs(dz-2750)+np.abs(margin-4200)*.62+np.abs(diff[:,2])*45+np.maximum(0,2800-margin)*6+abs(yaw)*48000+(z-ground-2150)*.6
    for j in range(8):
        k=round((.04+j/8)*n)
        ids=np.arange(k-n//24,k+n//24)%n
        i=ids[np.argmin(score[ids])]
        choices.append(i)
    print('Stops',choices)
    return xyz,choices

if __name__=='__main__':
    pts,stops=route()
    dest=Path('Source/PromptsNight/NightViaduct.inl')
    rows=["// Generated in centimetres by Tools/Art/express_route.py.", "static constexpr int Stops[]={"+",".join(str(x) for x in stops)+"};","static constexpr int Rail[][3]={"]
    for i in range(0,len(pts),5):
        rows.append('    '+''.join('{%d,%d,%d},'%tuple(v) for v in pts[i:i+5]))
    dest.write_text('\n'.join(rows+["};",""]))
