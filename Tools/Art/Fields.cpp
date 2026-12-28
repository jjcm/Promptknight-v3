// Four-channel material input tiles, in linear space, wrapping in both axes.
// clang++ -std=c++20 -O3 -ffast-math Tools/Art/Fields.cpp -I/opt/homebrew/include -L/opt/homebrew/lib -lpng -o Saved/fields
#include <png.h>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <algorithm>
#include <vector>
#include <array>
using namespace std;
constexpr float tau=6.28318530718f;
inline float sat(float x){return clamp(x,0.f,1.f);}
inline float sq(float x){return x*x;}
inline float step(float a,float b,float x){x=sat((x-a)/(b-a));return x*x*(3-2*x);}
inline uint32_t roll(uint32_t i)
{
    i^=i>>16;i*=0x7feb352du;i^=i>>15;i*=0x846ca68bu;i^=i>>16;
    return i;
}
inline float rnd(int i){return (roll(i)&0xffffffu)/16777216.f;}
inline int key(int x,int y,int n){return (x+n*3)%n+17453*((y+n*3)%n);}
float sample(float x,float y,int n,int k)
{
    x*=n;y*=n;
    int a=int(floor(x)),b=int(floor(y));
    const auto value=[&](int i,int j){return rnd(key(i,j,n)+k);};
    float u=step(0,1,x-a),v=step(0,1,y-b);
    return lerp(lerp(value(a,b),value(a+1,b),u),lerp(value(a,b+1),value(a+1,b+1),u),v);
}
float grain(float x,float y,int base,int seed,int n=5)
{
    float w=.56f,d=0;
    for(int k=0;k<n;k++){d+=w*(sample(x,y,base,seed+k*386)-.5f);base*=2;w*=.523f;}
    return sat(.5f+d*1.33f);
}
struct Cell { float gap,first,fleck,core,value; };
Cell chips(float x,float y,int n)
{
    float a=10,b=10,line=.5f,c=0; int tag=0;
    x*=n;y*=n;
    auto ix=int(floor(x)),iy=int(floor(y));
    for(int j=iy-1;j<=iy+1;j++)for(int i=ix-1;i<=ix+1;i++){
        int k=key(i,j,n);
        float u=x-i-.095f-.81f*rnd(k+7),v=y-j-.095f-.81f*rnd(k+19);
        float dx=u+v*(rnd(k+11)*1.33f-.35f);
        float z=sq(dx)+sq(v);
        if(z<a){tag=k;b=a;a=z;}else b=min(z,b);
        float s=sq(dx*22.f)+sq(v*6.f);
        float w=(rnd(k+255)-.44f)*step(1.77f,.31f,s);
        line+=w;
        c=max(c,sat(1.f-s));
    }
    return {sqrt(b)-sqrt(a),sqrt(a),sat(line),c,rnd(tag+345)};
}
using Bytes=vector<unsigned char>;
void save(const char *file,int n,Bytes &b)
{
    png_image img{};img.version=PNG_IMAGE_VERSION;
    img.width=img.height=n;img.format=PNG_FORMAT_RGBA;
    if(!png_image_write_to_file(&img,file,0,b.data(),0,nullptr))exit(1);
}
int main()
{
    constexpr int n=1024;
    Bytes land(n*n*4),sea(land.size());
    auto encode=[](Bytes& buffer,int i,array<float,4> values){
        for(int k=0;k<4;k++)buffer[i*4+k]=(unsigned char)roundf(sat(values[k])*255);
    };
    vector<float> field(n*n,0);
    for(int k=0;k<191;k++){
        float length=4.f+powf(rnd(k+8736),2.33f)*135.f;
        float theta=(rnd(k+213)-.5f)*2.24f+.35f;
        float a=roundf(length*cosf(theta)),b=roundf(length*sinf(theta));
        float weight=.18f/powf(length,.85f);
        for(int y=0;y<n;y++){
            float s=tau*(b*y/n+rnd(k+38));
            float delta=tau*a/n,ds=sinf(delta),dc=cosf(delta);
            float l=sinf(s)*weight,h=cosf(s)*weight;
            for(int x=0;x<n;x++){
                field[y*n+x]+=l;
                float next=l*dc+h*ds;h=h*dc-l*ds;l=next;
            }
        }
    }
    auto height=[&](int i,int j){return field[((j+n)%n)*n+((i+n)%n)];};
    for(int j=0;j<n;j++)for(int i=0;i<n;i++){
        float x=(i+.5f)/n,y=(j+.5f)/n;
        float broad=grain(x,y,9,119,6);
        float fine=grain(x,y,75,975,4);
        auto gravel=chips(x+.009f*broad,y+.012f*grain(x,y,12,297),34);
        auto straw=chips(x,y,71);
        auto detail=chips(x-.042f,y+.03f,89);
        float chip=.56f*(gravel.value-.42f)*step(.54f,.39f,gravel.first)*step(.013f,.14f,gravel.gap);
        float glints=gravel.fleck+.82f*(straw.fleck-.5f)+.61f*(detail.fleck-.5f);
        encode(land,j*n+i,{broad,glints,.5f+chip+(fine-.5f)*.37f,fine});
        auto foam=chips(x+.034f*broad,y+.046f*grain(x,y,9,117),19);
        float slopeX=(height(i+1,j)-height(i-1,j))*13.f;
        float slopeY=(height(i,j+1)-height(i,j-1))*13.f;
        encode(sea,j*n+i,{.5f+slopeX,.5f+slopeY,.5f+.91f*height(i,j),foam.gap});
    }
    save("Art/Islands/Meadow.png",n,land);
    save("Art/Islands/Swell.png",n,sea);
}
