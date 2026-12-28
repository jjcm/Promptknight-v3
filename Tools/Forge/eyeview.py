"""Photograph the fitted 3D sockets for a consistent H3 facial reference."""
import numpy as np
import studio,led

def blend(x,a,b):
    t=np.clip((x-a)/(b-a),0.,1.)
    return t*t*(3.-2.*t)

def surface(a,socket,side,aim=(0.,0.),res=512):
    k=str(side)
    pts=np.array(socket['pts'+k])+a.at('head')
    tb=socket['tb'+k]
    columns,rows=pts.shape[:2]
    dx=np.gradient(pts,axis=0)
    dy=np.gradient(pts,axis=1)
    n=studio.normalize(np.cross(dx,dy))
    n[[0,-1]]=n[[1,-2]]
    u=(1.-np.cos(np.linspace(0.,np.pi,columns)))*.5
    uv=np.zeros((columns,rows,2))
    uv[:,:,0]=u[:,None]
    uv[:,:,1]=np.linspace(0.,1.,rows)
    q=np.arange(len(uv)*rows).reshape(columns,rows)
    tri=np.vstack([np.column_stack([x.ravel() for x in (q[:-1,:-1],q[:-1,1:],q[1:,:-1])]),
                   np.column_stack([x.ravel() for x in (q[1:,:-1],q[:-1,1:],q[1:,1:])])])
    v,x=(np.mgrid[:res,:res].astype('f')+.5)/res
    top,bot=[np.interp(x,u,edge) for edge in tb.T]
    p=socket['profile']
    R,P=p[6:]
    y=top*(1.-v)+bot*v
    qx=(x-.5+(-.026 if not side else .026)-aim[0])/R
    qy=(y+.021-aim[1])/R
    ang=np.arctan2(qy,qx)
    radial=np.hypot(qx,qy)
    line=np.minimum(np.minimum(1.12*x,1.12*(1.-x)),np.minimum(v,1.65*(1.-v)))
    ring=blend(radial,P-.022,P+.022)
    shade=.58+1.03*blend(qy,-.83,.88)+.072*np.sin(52*ang+2*np.cos(13*ang+8*radial))+.043*np.cos(94*ang)
    dye=p[:3]*np.sqrt(np.maximum(.001,shade*(1.-.71*blend(radial,.79,1.))))[:,:,None]
    dark=np.array([11.,8.,15.])
    color=dark+(dye-dark)*ring[:,:,None]
    color+=(p[3:6]-color)*blend(radial,.97,1.016)[:,:,None]
    sx,sy=qx+.51*aim[0]/R,qy+.51*aim[1]/R
    shine=(1.-blend(np.hypot(sx+.323,sy+.443),.121,.177))*255.+(1.-blend(np.hypot(sx-.437,sy-.369),.045,.097))*215.
    sheen=np.exp(-((sx+.09)**2+(sy+.47)**2)*6.)
    color+=shine[:,:,None]+np.array([17.,25.,36.])*sheen[:,:,None]
    color=dark+(color-dark)*blend(line,.016,.063)[:,:,None]
    power=.835+.175*blend(line,.01,.289)
    tex=np.clip(power[:,:,None]*color,0.,255.).astype('u1')
    if led.panel(a):
        tex=led.texture(a,p,x,v,y,aim,line)
    return dict(v=pts.reshape(-1,3),n=n.reshape(-1,3),uv=uv.reshape(-1,2),f=tri,tex=tex)

def photo(a,folder,w,h,axes,step,center):
    import finish
    finish.prepare(a)
    img,depth=studio.project(a.surface(),w,h,axes,step,h*.5,center)
    info=[]
    if (folder/'sockets.npz').is_file():
        data=np.load(folder/'sockets.npz',allow_pickle=False)
        for k in range(2):
            view=surface(a,data,k)
            points=(view['v']-center)@axes
            xy=points[:,:2]/step+np.array([w,h])*.5
            info.append(np.r_[xy.min(0),xy.max(0)])
            studio.project(view,w,h,axes,step,h*.5,center,buffer=(img,depth))
    img[img[:,:,3]==0,:3]=[79,86,107]
    return img[:,:,:3],np.array(info)
