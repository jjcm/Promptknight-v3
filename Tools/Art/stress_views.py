"""Orthographic review of the same skin triangles from two fixed angles."""
from load_stress import *
from PIL import Image,ImageFont,ImageDraw

base=(11,15,30)
fg=(239,244,255)
soft=(167,182,207)
orange=(255,147,62)
mint=(45,221,241)
violet=(184,124,252)
lime=(213,248,88)


def project(s,i,width,height,yaw,elevation,details):
    v=s.mesh(i)
    a,e=np.radians([yaw,elevation])
    view=np.array([np.cos(a)*np.cos(e),np.sin(a)*np.cos(e),np.sin(e)])
    side=np.array([-np.sin(a),np.cos(a),0.])
    up=np.cross(view,side)
    basis=np.stack([side,-up,view])
    q=v@basis.T
    q-=.5*(q.max(0)+q.min(0))
    q*=.95*min(width/np.ptp(q[:,0]),height/np.ptp(q[:,1]))
    q[:,:2]+=[width/2,height/2]
    u,r,t=q[s.tri.T]
    n=unit(np.cross(r-u,t-u))
    n*=np.where(n[:,2]>0,1.,-1.)[:,None]
    light=unit(np.array([-.31,-.66,.82]))
    f=(n@light).clip(-.5,1)[:,None]
    shade=(.57+.39*f)*np.array([167.,188.,216.])
    _,low,high=details.T
    squeeze=low<.5
    pull=high>2
    shade[squeeze]=mint*(.84+.19*f[squeeze])
    shade[pull]=orange*(.84+.19*f[pull])
    shade[squeeze&pull]=violet*(.88+.16*f[squeeze&pull])
    rgb=np.ascontiguousarray(shade.clip(0,255),dtype='u1')
    dpi=2
    xyz=np.ascontiguousarray(q*dpi,dtype=np.float64)
    w,h=width*dpi,height*dpi
    target=np.full((h,w),0x2c1b15,np.int32)
    raster=library().draw_faces
    raster.argtypes=[ct.c_int]*3+[ct.c_void_p]*4
    raster.restype=None
    raster(w,h,len(s.tri),xyz.ctypes.data,s.tri.ctypes.data,rgb.ctypes.data,target.ctypes.data)
    pixels=target.view('u1').reshape(h,w,4)[:,:,:3]
    return Image.fromarray(pixels).resize((width,height),Image.Resampling.LANCZOS)


def plate(rows,output,title,labels=(),width=1264):
    h=round(width*.24)
    margin=32
    inside=(width-2*margin-16)//2
    total=len(rows)*(h+88)+154
    im=Image.new('RGB',(width,total),base)
    draw=ImageDraw.Draw(im)
    def word(x,y,words,color=fg,size=20,bold=False,anchor='lm'):
        font=ImageFont.truetype(str(ROOT/'Content/Type'/('Reef-Bold.ttf' if bold else 'Reef-Medium.ttf')),size)
        draw.text((x,y),words,font=font,fill=color,anchor=anchor)
    word(margin,33,title,fg,28,True)
    if width>=1190:word(margin,75,'RUNTIME POSES    /    TWO ANGLES PER FRAME',soft,15,True)
    for x,label,color in [(width-650,'Under half',mint),(width-466,'Over double',orange),(width-258,'Both directions',violet)]:
        draw.rounded_rectangle((x,66,x+16,82),4,fill=color)
        word(x+24,74,label,color,17,True)
    cache={}
    for j,(tag,key,action,frame) in enumerate(rows):
        if (tag,key) not in cache:cache[tag,key]=Skin(tag,key)
        s=cache[tag,key]
        idx=s.sample(30,int(action),int(frame))
        strain,faces=analyze(s,[idx],True)
        area,low,high,both,*_=strain[0,-1]
        y=104+j*(h+88)
        word(margin,y+18,labels[j] if j<len(labels) else key.replace('guest_','').replace('_',' ').title(),fg,24,True)
        word(width-margin,y+18,f'{ACTIONS[int(action)].upper()}    /    FRAME {frame}',soft,17,True,'rm')
        for x,yaw,el in [(margin,-87,3),(margin+inside+16,-36,51)]:
            patch=project(s,idx,inside,h,yaw,el,faces[0])
            im.paste(patch,(x,y+42))
        word(margin,y+h+63,f'{100*both/area:.2f}% of surface outside the range',fg,17,True)
        word(width-margin,y+h+63,f'{100*low/area:.2f}% compressed     {100*high/area:.2f}% stretched',soft,17,False,'rm')
    word(margin,total-27,'Measured in two principal directions on each triangle. Rates use resting area and can overlap.',soft,16)
    im.save(output)


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('dest',type=Path)
    p.add_argument('title')
    p.add_argument('rows',nargs='+')
    p.add_argument('--labels',nargs='+',default=[])
    p.add_argument('--width',type=int,default=1264)
    args=p.parse_args()
    plate([r.split('/')for r in args.rows],args.dest,args.title,args.labels,args.width)
