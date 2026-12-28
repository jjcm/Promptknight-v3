// Software orthographic rasterizer for training & inspections. XY pixels, larger Z nearer.
// Vertices have uv and linear exposure plus an optional training marker tint.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
using namespace std;
struct V {float x,y,z,u,v,light,r,g,b,a;};
// The capture path stays byte exact. High key lighting for a portrait
// needs a gentle rolloff before conversion to eight bit.
template<bool Studio>
static uint8_t tone(float x)
{
    if(Studio && x>202.f)x=255.f-53.f*expf((202.f-x)/53.f);
    return (uint8_t)clamp(x,0.f,255.f);
}
template<bool Studio>
static void render_view(uint8_t* image, float* depths, int W,int H, const V* vertices,
                        const int32_t* faces, int count,const uint8_t* tex,int tw,int th) {
    for(int n=0;n<count;++n){
        const V &a=vertices[faces[n*3]],&b=vertices[faces[n*3+1]],&c=vertices[faces[n*3+2]];
        float dx=b.x-a.x,dy=b.y-a.y,ex=c.x-a.x,ey=c.y-a.y;
        float det=dx*ey-ex*dy;
        if(fabsf(det)<.00001f)continue;
        int lo=max(0,(int)ceilf(min({a.x,b.x,c.x}))),hi=min(W-1,(int)floorf(max({a.x,b.x,c.x})));
        int top=max(0,(int)ceilf(min({a.y,b.y,c.y}))),bottom=min(H-1,(int)floorf(max({a.y,b.y,c.y})));
        float inv=1.0f/det;
        for(int y=top;y<=bottom;++y)for(int x=lo;x<=hi;++x){
            float j=((x-a.x)*ey-(y-a.y)*ex)*inv;
            float k=((y-a.y)*dx-(x-a.x)*dy)*inv;
            float i=1-j-k;
            if(i<-.00001f||j<-.00001f||k<-.00001f)continue;
            #define F(f) (i*a.f+j*b.f+k*c.f)
            int p=y*W+x;
            float z=F(z);
            if(z<=depths[p])continue;
            depths[p]=z;
            auto *q=image+4*p;
            int u=clamp(int(F(u)*tw),0,tw-1),v=clamp(int(F(v)*th),0,th-1);
            auto *t=tex+(v*tw+u)*3;
            float l=F(light),m=F(a);
            q[0]=tone<Studio>((t[0]*(1-m)+F(r)*m)*l);
            q[1]=tone<Studio>((t[1]*(1-m)+F(g)*m)*l);
            q[2]=tone<Studio>((t[2]*(1-m)+F(b)*m)*l);
            q[3]=255;
            #undef F
        }
    }
}

extern "C" void project(uint8_t* image,float* depths,int w,int h,const V* v,const int32_t* f,int n,const uint8_t* tex,int tw,int th)
{
    render_view<false>(image,depths,w,h,v,f,n,tex,tw,th);
}
extern "C" void portrait(uint8_t* image,float* depths,int w,int h,const V* v,const int32_t* f,int n,const uint8_t* tex,int tw,int th)
{
    render_view<true>(image,depths,w,h,v,f,n,tex,tw,th);
}

// Scalar attributes per texel in UV space, interpolated on the original
// triangles. Empty UV pixels have no point, including gaps between islands.
extern "C" void attributes(uint8_t* mask,float* channels,int w,int h,const float* vertices,
                           const int32_t* faces,int count,const uint8_t*,int stride,int size)
{
    for(int n=0;n<count;++n){
        auto a=vertices+faces[3*n]*stride;
        auto b=vertices+faces[3*n+1]*stride;
        auto c=vertices+faces[3*n+2]*stride;
        float dx=b[0]-a[0],dy=b[1]-a[1],ex=c[0]-a[0],ey=c[1]-a[1];
        float det=dx*ey-ex*dy;
        if (fabsf(det)<.00001f)continue;
        int x0=max(0,(int)ceilf(min({a[0],b[0],c[0]}))),x1=min(w-1,(int)floorf(max({a[0],b[0],c[0]})));
        int y0=max(0,(int)ceilf(min({a[1],b[1],c[1]}))),y1=min(h-1,(int)floorf(max({a[1],b[1],c[1]})));
        for (int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
            float j=((x-a[0])*ey-(y-a[1])*ex)/det,k=((y-a[1])*dx-(x-a[0])*dy)/det;
            float i=1-j-k;
            if(i<-.00001f||j<-.00001f||k<-.00001f)continue;
            int p=y*w+x;
            mask[p]=1;
            for(int l=0;l<size;++l)channels[p*size+l]=i*a[l+2]+j*b[l+2]+k*c[l+2];
        }
    }
}
