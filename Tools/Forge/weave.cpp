// Reproject a textured surface onto a newly wrapped UV atlas.
// The bounds hierarchy and all sampling are local to a single invocation.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <numeric>
#include <thread>
#include <atomic>
using namespace std;
namespace {
struct V {
    float x,y,z;
    float at(int k)const {return k==0?x:k==1?y:z;}
    V operator +(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator -(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator *(float s)const{return {x*s,y*s,z*s};}
    float dot(V b)const{return x*b.x+y*b.y+z*b.z;}
    V cross(V b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    float sq()const{return dot(*this);}
    V unit()const{return *this*(1.f/sqrtf(max(sq(),1.e-14f)));}
    V low(V b)const{return {min(x,b.x),min(y,b.y),min(z,b.z)};}
    V high(V b)const{return {max(x,b.x),max(y,b.y),max(z,b.z)};}
};
struct Vertex{V p,n,t;float sign,u,v;};
struct Target{ Vertex vertex; V diffuse; float uniformity; };
struct Hit {V w;float e=1.e20f;int index=-1;};
struct Face {
    V p,b,c,normal,mid;
    float bb,bc,cc,recip;
    V nearest(V d)const{
        float db=d.dot(b),dc=d.dot(c);
        float j=(db*cc-dc*bc)*recip,k=(dc*bb-db*bc)*recip;
        if(j>=0 && k>=0 && j+k<=1 && recip>0)return {1-j-k,j,k};
        V edge=c-b;
        float u=clamp(db/max(bb,1.e-12f),0.f,1.f);
        float v=clamp(dc/max(cc,1.e-12f),0.f,1.f);
        float t=clamp((d-b).dot(edge)/max(edge.sq(),1.e-12f),0.f,1.f);
        float l0=(d-b*u).sq(),l1=(d-c*v).sq(),l2=(d-b-edge*t).sq();
        return l0<l1 ? (l0<l2?V{1-u,u,0}:V{0,1-t,t}) : (l1<l2?V{1-v,0,v}:V{0,1-t,t});
    }
};
struct Box {
    V lo{1e10f,1e10f,1e10f},hi{-1e10f,-1e10f,-1e10f};
    int a=-1,b=-1,start=0,end=0;
    void include(V p){lo=lo.low(p);hi=hi.high(p);}
    float gap(V p)const{return (p-p.high(lo).low(hi)).sq();}
};
struct Tree {
    vector<Face> faces;
    vector<int> order;
    vector<Box> nodes;
    Tree(const Vertex* src,const int* f,int count):faces(count),order(count) {
        iota(order.begin(),order.end(),0);
        for(int i=0;i<count;++i) {
            Face& t=faces[i];
            t.p=src[f[3*i]].p;
            t.b=src[f[3*i+1]].p-t.p;
            t.c=src[f[3*i+2]].p-t.p;
            t.mid=t.p+(t.b+t.c)*(1.f/3.f);
            t.normal=t.c.cross(t.b).unit();
            t.bb=t.b.sq();t.bc=t.b.dot(t.c);t.cc=t.c.sq();
            float area=t.bb*t.cc-t.bc*t.bc;
            t.recip=area>1.e-11f?1.f/area:0.f;
        }
        nodes.reserve(count*2);
        split(0,count);
    }
    int split(int start,int end){
        int index=(int)nodes.size();
        nodes.emplace_back();
        Box& box=nodes[index];
        box.start=start;box.end=end;
        for(int j=start;j<end;++j) {
            const auto &v=faces[order[j]];
            box.include(v.p);
            box.include(v.p+v.b);box.include(v.p+v.c);
        }
        if(end-start>7) {
            V d=box.hi-box.lo;
            int axis=d.x>d.y?(d.x>d.z?0:2):(d.y>d.z?1:2);
            int mid=(start+end)/2;
            nth_element(order.begin()+start,order.begin()+mid,order.begin()+end,[&](int a,int b){return faces[a].mid.at(axis)<faces[b].mid.at(axis);});
            box.a=split(start,mid);box.b=split(mid,end);
        }
        return index;
    }
    void find(V p,V n,Hit &hit,int index)const{
        const Box& box=nodes[index];
        if(box.a>=0){
            int a=box.a,b=box.b;
            float da=nodes[a].gap(p),db=nodes[b].gap(p);
            if(db<da){swap(da,db);swap(a,b);}
            if(.69f*da<hit.e)find(p,n,hit,a);
            if(.69f*db<hit.e)find(p,n,hit,b);
            return;
        }
        for(int j=box.start;j<box.end;++j){
            int f=order[j];
            const Face& s=faces[f];
            V w=s.nearest(p-s.p);
            V diff=p-s.p-s.b*w.y-s.c*w.z;
            float g=abs(n.dot(s.normal));
            float score=diff.sq()-.31f*powf(diff.dot(n),2)+.011f*(1.f-g);
            if(score<hit.e){hit={w,score,f};}
        }
    }
};
struct Texel {uint8_t r,g,b,x,y,rough,metal;};
struct Pixel {
    int i=-1;
    float a,b;
};
}
extern "C" void reproject(const Vertex *src,const int *source,int triangles,
                            const Texel *ink,int size,const Target* verts,const int *face,int count,
                            int width,uint8_t *out,float *quality){
    Tree tree(src,source,triangles);
    vector<Pixel> page(width*width);
    for(int i=0;i<count;++i){
        const auto& a=verts[face[3*i]].vertex;
        const auto& b=verts[face[3*i+1]].vertex;
        const auto& c=verts[face[3*i+2]].vertex;
        float ax=a.u*width-.5f,ay=a.v*width-.5f;
        float dx=b.u*width-.5f-ax,dy=b.v*width-.5f-ay;
        float ex=c.u*width-.5f-ax,ey=c.v*width-.5f-ay,det=dx*ey-dy*ex;
        if(abs(det)<1.e-9f)continue;
        int x0=max(0,(int)ceil(ax+min({0.f,dx,ex}))),x1=min(width-1,(int)floor(ax+max({0.f,dx,ex})));
        int y0=max(0,(int)ceil(ay+min({0.f,dy,ey}))),y1=min(width-1,(int)floor(ay+max({0.f,dy,ey})));
        for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
            float u=((x-ax)*ey-(y-ay)*ex)/det,v=((y-ay)*dx-(x-ax)*dy)/det;
            if(min({u,v,1-u-v})>=-.00001f)page[y*width+x]={i,u,v};
        }
    }
    atomic_int counter(0);
    auto process=[&](){
        for(;;) {
            int row=counter.fetch_add(1);
            if(row>=width)break;
            for(int col=0;col<width;col++){
                int texel=row*width+col;
                const auto& t=page[texel];
                if(t.i<0)continue;
                auto& A=verts[face[t.i*3]]; auto& B=verts[face[t.i*3+1]];auto& C=verts[face[t.i*3+2]];
                auto a=A.vertex,b=B.vertex,c=C.vertex;
                float u=t.a,v=t.b,s=1-u-v;
                V p=a.p*s+b.p*u+c.p*v, n=(a.n*s+b.n*u+c.n*v).unit();
                V tangent=(a.t*s+b.t*u+c.t*v).unit(),binormal=n.cross(tangent)*a.sign;
                V tint=A.diffuse*s+B.diffuse*u+C.diffuse*v;
                float confidence=A.uniformity*s+B.uniformity*u+C.uniformity*v;
                Hit h;
                tree.find(p,n,h,0);
                if(h.index<0)continue;
                a=src[source[h.index*3]];b=src[source[h.index*3+1]];c=src[source[h.index*3+2]];
                s=h.w.x;u=h.w.y;v=h.w.z;
                V foot=a.p*s+b.p*u+c.p*v;
                float distance=sqrtf((p-foot).sq());
                V N=(a.n*s+b.n*u+c.n*v).unit(),T=(a.t*s+b.t*u+c.t*v).unit(),Y=N.cross(T)*a.sign;
                float x=clamp((a.u*s+b.u*u+c.u*v)*size-.5f,0.f,size-1.0001f);
                float y=clamp((a.v*s+b.v*u+c.v*v)*size-.5f,0.f,size-1.0001f);
                int i=min(size-2,(int)x),j=min(size-2,(int)y);
                float rgba[7]={};
                for(int l=0;l<=1;++l)for(int k=0;k<=1;++k){
                    float f=(1-abs(x-i-k))*(1-abs(y-j-l));
                    auto* channel=(const uint8_t*)&ink[(j+l)*size+i+k];
                    for(int q=0;q<7;q++)rgba[q]+=channel[q]*f;
                }
                V color{rgba[0],rgba[1],rgba[2]};
                float aligned=abs(N.dot(n));
                float far=clamp((distance-.19f)/1.34f,0.f,1.f);
                float dull=min(.96f,far*.91f+.43f*clamp((.76f-aligned)*1.31f,0.f,1.f));
                // In a uniformly coloured patch, discard isolated texels
                // picked up across an old chart seam or dark inner shell.
                float discrepancy=sqrtf((color-tint).sq()/3.f);
                float salt=clamp((discrepancy-23.f)/45.f,0.f,1.f);
                float behind=clamp((distance-.125f)/.30f,0.f,1.f);
                dull=max(dull,confidence*salt*behind);
                V albedo=color*(1-dull)+tint*dull;
                V normal=T*(rgba[3]-127.5f)+Y*(rgba[4]-127.5f);
                normal=normal*((1-dull)*aligned)+N*(9.f*(N.dot(n)>=0?1:-1)*(1-dull)*aligned);
                auto* dst=out+8*texel;
                auto U=[](float q){return (uint8_t)clamp(roundf(q),0.f,255.f);};
                dst[0]=U(albedo.x);dst[1]=U(albedo.y);dst[2]=U(albedo.z);
                dst[3]=U(127.5f+normal.dot(tangent));dst[4]=U(127.5f+normal.dot(binormal));
                dst[5]=U(rgba[5]*(1-dull)+199.f*dull);dst[6]=U(rgba[6]*(1-dull));
                dst[7]=255;
                quality[texel]=distance;
            }
        }
    };
    thread first(process),second(process);
    process();first.join();second.join();
}

// For a skin measurement the metric is Euclidean. With a zero guide
// normal the angular penalty in Tree::find is a constant for every face.
extern "C" void closest_surface(const Vertex* src,const int* triangles,int faces,
                                const V* samples,int count,int* ids,V* weights) {
    Tree tree(src,triangles,faces);
    for(int j=0;j<count;++j){
        Hit hit;
        tree.find(samples[j],V{0,0,0},hit,0);
        ids[j]=hit.index;
        weights[j]=hit.w;
    }
}
