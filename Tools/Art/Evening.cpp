// Offline dome for the Lantern Shoals. A ray through turbulent signed cloud
// volumes plus a short light march. Colours are in linear scene space.
// clang++ -std=c++20 -O3 -ffast-math -o Saved/evening Tools/Art/Evening.cpp -I/opt/homebrew/include -L/opt/homebrew/lib -lpng
#include <png.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <random>
#include <thread>
#include <atomic>
#include <array>
#include <cstdio>
#include <string>
#include <chrono>

using F=float;
using V=F __attribute__((ext_vector_type(3)));
constexpr F pi=3.141592654f;
using std::max;
using std::min;
inline F sq(F a){return a*a;}
inline F sat(F a){return min(max(a,0.f),1.f);}
inline F step(F a,F b,F x){F t=sat((x-a)/(b-a));return t*t*(3.f-2.f*t);}
template<class T> inline T mix(T a,T b,F t){return a+(b-a)*t;}
inline F dot(V a,V b){V c=a*b;return c.x+c.y+c.z;}
inline F len(V a){return sqrtf(dot(a,a));}
inline V dir(F a,F b){return V{cosf(a)*cosf(b),sinf(a)*cosf(b),sinf(b)};}
inline uint32_t hash(uint32_t i)
{
    i^=i>>16;i*=0x7feb352du;i^=i>>15;i*=0x846ca68bu;i^=i>>16;
    return i;
}
inline F unit(uint32_t i){return (hash(i)&0x00ffffffu)/16777216.f;}
static F values[64*64*64];
inline F cell(int x,int y,int z){return values[(x&63)+64*((y&63)+64*(z&63))];}
inline F noise(V p)
{
    int x=int(floorf(p.x)),y=int(floorf(p.y)),z=int(floorf(p.z));
    p=p-V{F(x),F(y),F(z)};p=p*p*(3.f-2.f*p);
    auto layer=[&](int k){return mix(mix(cell(x,y,k),cell(x+1,y,k),p.x),
                                     mix(cell(x,y+1,k),cell(x+1,y+1,k),p.x),p.y);};
    return mix(layer(z),layer(z+1),p.z);
}
inline V spin(V p)
{
    return V{.8f*p.y+.6f*p.z,-.8f*p.x+.36f*p.y-.48f*p.z,-.6f*p.x-.48f*p.y+.64f*p.z};
}
inline F rumple(V p,int oct=4)
{
    F weight=.54f,sum=0;
    for(int l=0;l<oct;l++)
    {
        sum+=weight*noise(p);
        weight*=.487f;p=spin(p)*2.097f+7.f;
    }
    return sum;
}
const V sun=dir(-.6806784f,.166f);
const V moon=dir(2.701f,.451f);
struct Puff {V p; F r;};
struct Bank {
    std::vector<Puff> puffs;
    V origin; F radius,deck,weight;
};
std::vector<Bank> banks;
void populate()
{
    for(int i=0;i<64*64*64;i++)values[i]=unit(i+13197)*2.f-1.f;
    std::mt19937 rng(77138);
    auto r=[&](F a,F b){return mix(a,b,F(rng())/4294967295.f);};
    // Towers are born on a shallow flat shelf. Successive small volumes
    // make the tilted rising edge catch the sun.
    auto add=[&](F az,F distance,F deck,F scale,int count,F opacity=1.f){
        V forward=dir(az,0),side=dir(az+pi*.5f,0),up=V{0,0,1};
        V center=forward*distance+up*deck;
        Bank b{{},center,0,deck,opacity};
        F span=scale*count*.37f;
        auto ball=[&](V p,F radius){
            b.puffs.push_back({p,radius});
            b.radius=max(b.radius,len(p-center)+radius*1.21f+.34f);
        };
        for(int j=0;j<count;j++){
            F u=(j+.5f)/count*2.f-1.f;
            V p=center+side*(span*u)+forward*r(-.3f,.3f)*scale;
            F size=scale*(1.f-.64f*sq(u))*r(.49f,1.11f);
            ball(p+up*size*.19f,size);
            if(size>.6f*scale){
                V head=p+up*size*r(.57f,1.24f)+forward*r(-.35f,.35f)*size+side*.22f*size;
                ball(head,size*r(.47f,.89f));
                for(int m=0;m<2;m++){
                    V s=dir(r(-pi,pi),r(.02f,1.28f));
                    ball(head+s*.59f*size,r(.18f,.44f)*size);
                }
            }
            if(j%2==0)ball(p-forward*size*.56f+side*size*.59f+up*size*.16f,.6f*size);
        }
        banks.push_back(std::move(b));
    };
    for(int i=0;i<37;i++){
        F d=r(11.f,19.f);
        add(i*2*pi/37.f+r(-.045f,.045f),d,r(.14f,.54f),r(.18f,.95f),int(r(4.f,13.f)),.76f);
    }
    add(-2.8f,6.1f,.54f,1.37f,9);
    add(-2.2f,8.4f,.62f,.71f,8);
    add(-1.67f,7.1f,.39f,1.22f,10);
    add(-1.21f,5.3f,1.7f,.41f,6,.76f);
    add(-1.08f,9.6f,.44f,.59f,6);
    add(-.43f,7.8f,.41f,.53f,6);
    add(.08f,6.8f,.44f,1.61f,10);
    add(.62f,9.1f,.62f,.67f,7);
    add(1.03f,4.4f,.63f,1.12f,8);
    add(1.8f,7.6f,.34f,1.4f,9);
    add(2.21f,6.f,1.81f,.47f,11,.81f);
    add(2.49f,8.4f,.84f,.71f,7);
    add(3.05f,6.3f,.59f,1.13f,8);
    for(int i=0;i<34;i++){
        F a=r(-pi,pi);
        add(a,r(4.2f,9.f),r(.68f,3.8f),r(.118f,.375f),int(r(3,9)),r(.59f,.92f));
    }
    // A fixed front-to-back order prevents a far volume popping in front at the boundary.
    std::stable_sort(banks.begin(),banks.end(),[](auto& a,auto& b){return len(a.origin)<len(b.origin);});
}

F shape(const Bank &b,V p,bool detail=true)
{
    F d=1.e7f;
    for(const auto& puff:b.puffs){
        V v=p-puff.p;
        F r=puff.r;
        F l=len(v)-r;
        F h=sat(1.f-std::abs(l-d)*6.667f);
        d=min(d,l)-h*h*.0375f;
    }
    d=max(d,b.deck-p.z+(d+.32f)*.093f);
    if(d>.4f || d<-.39f)return d;
    F edge=rumple(p*3.89f,detail?5:3);
    F rough=.236f*noise(p*1.43f)+.193f*edge;
    return d-rough*(.76f+.29f*step(-.10f,.28f,p.z-b.deck));
}
V background(V d)
{
    const F h=max(d.z,0.f);
    const F sd=len(d-sun),md=len(d-moon);
    F solar=expf(-sd*1.21f);
    V deep=V{.012f,.014f,.086f},zenith=V{.021f,.051f,.212f};
    V haze=mix(V{.803f,.263f,.306f},V{2.31f,.72f,.164f},solar);
    V upper=mix(V{.155f,.105f,.428f},V{.22f,.275f,.655f},solar);
    V color=mix(haze,upper,step(-.05f,.386f,h));
    color=mix(color,zenith,step(.18f,.73f,h));
    color=mix(color,deep,step(.65f,1.f,h));
    color+=V{.29f,.124f,.06f}*expf(-24.f*h);
    // High wind streaks and the last sun pillars.
    V p=d/max(h,.072f);
    p=V{1.76f*p.x-2.05f*p.y,.98f*p.y+.64f*p.x,p.z*1.53f};
    p+=.43f*V{noise(2.34f*p),noise(3.04f*p+4.7f),rumple(p*1.4f)};
    const F cirrus=rumple(p*.81f,5)+.19f*rumple(p*5.f);
    color+=V{.33f,.141f,.168f}*step(.033f,.34f,h)*step(.14f,.82f,cirrus)*(.55f+1.8f*solar)*(1.f-.84f*h);
    color+=V{.97f,.435f,.064f}*(.41f*expf(-3.1f*sd)+1.64f*expf(-10.6f*sd)+1.79f*expf(-24.f*sd));
    color+=V{2.f,3.f,1.79f}*step(.0555f,.0535f,sd);
    const V shift=dir(2.678f,.483f);
    F crescent=step(.0528f,.0511f,md)*step(.0504f,.0527f,len(d-shift));
    color+=V{.15f,.4f,.86f}*(.72f*expf(-12.f*md)+.38f*expf(-3.4f*md));
    color+=V{1.91f,2.71f,3.62f}*crescent;
    return color;
}
struct Interval { const Bank *b; F enter,exit; };
V light(V p,const Bank &b,V d,F rho)
{
    F toward=dot(d,sun)*.5f+.5f;
    F rim=expf(13.f*(toward-1.f));
    F facing=0,ambient=1;
    F tx=1, s=.035f;
    for(int k=0;k<6;k++){
        F density=step(.048f,-.18f,shape(b,p+sun*s,false));
        if(k==0)facing=sat(.51f+(rho-density)*.76f);
        tx*=expf(-min(.81f,s*1.13f)*density*3.2f);
        s=s*1.78f+.051f;
    }
    ambient=step(-.31f,.41f,shape(b,p+V{0,0,.34f},false));
    F altitude=step(.016f,.43f,d.z);
    V bounce=mix(V{.156f,.06f,.183f},V{.037f,.035f,.162f},altitude);
    V top=V{.255f,.193f,.486f}*(1.f-.43f*altitude);
    V lit=mix(V{1.34f,.386f,.154f},V{2.52f,1.08f,.295f},rim);
    F warm=sat(.21f+toward*.48f+rim*.51f);
    F powder=.66f+.36f*(1.f-expf(-2.36f*rho));
    V col=bounce+top*(.15f+.92f*ambient);
    col+=lit*(.047f+.17f*tx+1.71f*tx*tx*powder)*(.57f+.47f*facing)*warm;
    col+=V{.78f,.268f,.241f}*rim*(.096f+.26f*facing);
    F mist=.019f+step(4.5f,26.f,len(p))*.65f+step(.17f,0.f,d.z)*.134f;
    return mix(col,mix(V{.63f,.207f,.343f},V{2.017f,.733f,.24f},rim),mist);
}
V trace(V d,uint32_t seed)
{
    V sky=background(d);
    if(d.z<.001f)return sky;
    Interval list[96];int n=0;
    for(const Bank &b:banks){
        F t=dot(d,b.origin);
        if(t<=0.f)continue;
        F h=sq(b.radius)-dot(b.origin,b.origin)+t*t;
        if(h<=0)continue;
        h=sqrtf(h);
        F a=max(.02f,max(t-h,(b.deck-.36f)/d.z)),end=t+h;
        if(a>=end)continue;
        list[n++]={&b,a,end};
    }
    V front={0,0,0};F tx=1.f;
    for(int i=0;i<n;i++){
        const Bank &b=*list[i].b;F t=list[i].enter;
        t+=.021f*unit(seed+i*2257888u);
        for(;t<list[i].exit;){
            V p=d*t; F dist=shape(b,p);
            if(dist>.043f){t+=max(.017f,(dist-.023f)*.57f);continue;}
            F rho=step(.044f,-.165f,dist);
            const F stride=mix(.017f,.061f,rho);
            const F a=1.f-expf(-rho*12.11f*stride*b.weight);
            if(a>.0003f){
                V color=light(p,b,d,rho);
                front+=color*(tx*a);
                tx*=1.f-a;
                if(tx<.008f)return front+color*tx;
            }
            t+=stride;
        }
    }
    return front+sky*tx;
}

F display(F v)
{
    v*=.83f;
    return powf(sat((v*(2.51f*v+.03f))/(v*(2.43f*v+.59f)+.14f)),1.f/2.2f);
}
void save(const std::string &file,int w,int h,const std::vector<uint8_t> &data)
{
    png_image image{};
    image.version=PNG_IMAGE_VERSION;
    image.width=w;image.height=h;
    image.format=PNG_FORMAT_RGB;
    if(!png_image_write_to_file(&image,file.c_str(),0,data.data(),0,nullptr))std::exit(1);
}
int main(int argc,char** argv)
{
    int w=argc>1?atoi(argv[1]):2048,h=w/4;
    std::string output=argc>2?argv[2]:"Saved/Evening";
    int threads=argc>3?atoi(argv[3]):8;
    auto before=std::chrono::steady_clock::now();
    populate();
    std::vector<uint8_t> palette(w*h*3),preview(w*h*3);
    std::atomic<int> row{0};
    std::vector<std::thread> pool;
    for(int i=0;i<threads;i++)pool.emplace_back([&](){
        for(;;){
            int y=row++;
            if(y>=h)break;
            F el=.5f*pi-(y+.5f)/h*(.5f*pi+.045f);
            for(int x=0;x<w;x++){
                F a=((x+.5f)/w-.5f)*2*pi;
                int id=x+w*y;
                V c=trace(dir(a,el),id);
                F delta=unit(id+17731u);
                for(int k=0;k<3;k++){
                    palette[3*id+k]=min(255,int(sqrtf(c[k]*.25f)*255.f+delta));
                    preview[3*id+k]=min(255,int(display(c[k])*255.f+delta));
                }
            }
        }
    });
    for(auto &t:pool)t.join();
    save(output+".png",w,h,palette);
    save("Saved/Dome.png",w,h,preview);
    printf("%dx%d in %.1fs\n",w,h,std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count());
}
