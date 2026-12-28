#pragma once
// Triangle intersection shared by hand contact and multiple-seat checks.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace
{
struct P
{
    double x,y,z;
    P operator+(P b) const {return {x+b.x,y+b.y,z+b.z};}
    P operator-(P b) const {return {x-b.x,y-b.y,z-b.z};}
    P operator*(double k) const {return {x*k,y*k,z*k};}
    double dot(P b) const {return x*b.x+y*b.y+z*b.z;}
    P cross(P b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
};
struct Bounds
{
    P low={1.e16,1.e16,1.e16}, high={-1.e16,-1.e16,-1.e16};
    void add(P p)
    {
        low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
        high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
    }
    bool overlaps(const Bounds& b) const
    {
        return low.x<=b.high.x && low.y<=b.high.y && low.z<=b.high.z &&
            high.x>=b.low.x && high.y>=b.low.y && high.z>=b.low.z;
    }
};
struct Face
{
    P v[3];
    Bounds bounds;
    Face(const P* p,const int32_t* i) :v{p[i[0]],p[i[1]],p[i[2]]}
    {
        for(P pt:v)bounds.add(pt);
    }
};
bool cut(const Face& a,const Face& b,P* hits,int& count)
{
    // Intersect the three edges of a with b. Discard on a common side
    // of the plane, or where the intersection misses all of b.
    P u=b.v[1]-b.v[0],v=b.v[2]-b.v[0],normal=u.cross(v);
    double d[3];
    for(int i=0;i<3;++i)d[i]=normal.dot(a.v[i]-b.v[0]);
    if((d[0]>=0 && d[1]>=0 && d[2]>=0)||(d[0]<=0 && d[1]<=0 && d[2]<=0))return false;
    const double length=normal.dot(normal);
    if(length<1.e-18)return false;
    for(int i=0;i<3;++i)
    {
        int j=(i+1)%3;
        if((d[i]>0)==(d[j]>0))continue;
        P point=a.v[i]+(a.v[j]-a.v[i])*(d[i]/(d[i]-d[j]));
        P r=point-b.v[0];
        double s=r.cross(v).dot(normal),t=u.cross(r).dot(normal);
        if(s>=-1.e-8*length && t>=-1.e-8*length && s+t<=length*1.00000001)
            hits[count++]=point;
    }
    return true;
}
double crossing(const Face& a,const Face& b)
{
    P hits[4];
    int count=0;
    if(!cut(a,b,hits,count)||!cut(b,a,hits,count)||count<2)return 0.;
    double d=0.;
    for(int i=1;i<count;++i)
    {
        P delta=hits[i]-hits[0];
        d=std::max(d,delta.dot(delta));
    }
    return std::sqrt(d);
}
}
