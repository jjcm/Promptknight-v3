// Triangle diagnostics on the final UE palette. No engine or Blender dependencies.
// Rows are checked by load_stress.py before invoking this kernel.
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <vector>
namespace
{
struct V
{
    double x,y,z;
    V operator-(V other) const{return {x-other.x,y-other.y,z-other.z};}
    V operator+(V other) const{return {x+other.x,y+other.y,z+other.z};}
    V operator*(double k) const{return {x*k,y*k,z*k};}
    double dot(V b) const{return x*b.x+y*b.y+z*b.z;}
    V cross(V b) const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    double size2() const{return dot(*this);}
    double size() const{return std::sqrt(size2());}
};
inline V read(const double* p){return {p[0],p[1],p[2]};}
struct Face
{
    int a,b,c;
    double area,inv,along,h;
};
struct Totals
{
    double area,squeeze,pull,either,extreme,posed,flattened;
    void add(double rest,double s,double t,double areaRatio)
    {
        area+=rest;
        squeeze+=s<.5?rest:0.;
        pull+=t>2.?rest:0.;
        either+=(s<.5 || t>2.)?rest:0.;
        extreme+=(s<1./3. || t>3.)?rest:0.;
        flattened+=areaRatio<.25?rest:0.;
        posed+=rest*areaRatio;
    }
};
static_assert(sizeof(Totals)==sizeof(double)*7);
}
extern "C" void measure(const int nv,const int nf,const int nj,const int nr,
                        const double* p,const int32_t* f,const uint8_t* bones,const double* weight,
                        const double* palette,double* data,double* details)
{
    std::vector<Face> shapes;
    std::vector<V> at(nv);
    shapes.reserve(nf);
    for(int i=0;i<nf;++i)
    {
        int a=f[3*i],b=f[3*i+1],c=f[3*i+2];
        V r=read(p+3*a),u=read(p+3*b)-r,v=read(p+3*c)-r;
        const double twice=u.cross(v).size(),d=u.size();
        // Keep the original face indices for tracing any defect back to
        // source. Degenerate rest faces have no surface to measure.
        if(twice<=2.e-7 || d<=1.e-9)shapes.push_back({a,b,c,0,0,0,0});
        else shapes.push_back({a,b,c,.5*twice,1./d,u.dot(v)/d,d/twice});
    }
    for(int row=0;row<nr;++row)
    {
        const double* pose=palette+int64_t(row)*nj*12;
        std::vector<Totals> group(nj+1);
        for(int i=0;i<nv;++i)
        {
            V q=read(p+3*i),s{};
            for(int j=4*i;j<4*i+4;++j)if(weight[j])
            {
                const double* m=pose+12*bones[j];
                V value{q.dot(read(m))+m[3],q.dot(read(m+4))+m[7],q.dot(read(m+8))+m[11]};
                s=s+value*weight[j];
            }
            at[i]=s;
        }
        for(int i=0;i<nf;++i)
        {
            const auto& face=shapes[i];
            if(!face.area)continue;
            const auto a=face.a,b=face.b,c=face.c;
            V u=(at[b]-at[a])*face.inv;
            V v=(at[c]-at[a]-u*face.along)*face.h;
            // Eigenvalues of the two-dimensional metric tensor in an
            // orthonormal rest frame. Stable at an almost folded pose.
            const double xx=u.size2(),yy=v.size2(),xy=u.dot(v);
            const double twice=std::sqrt((xx-yy)*(xx-yy)+4*xy*xy);
            const double large=std::sqrt(.5*(xx+yy+twice));
            const double ratio=u.cross(v).size();
            const double small=large>1.e-15?ratio/large:0.;
            group[nj].add(face.area,small,large,ratio);
            for(int id:{a,b,c})
                group[bones[id*4]].add(face.area/3.,small,large,ratio);
            if(details)
            {
                const int64_t start=(int64_t(row)*nf+i)*3;
                details[start]=face.area;
                details[start+1]=small;
                details[start+2]=large;
            }
        }
        for(int b=0;b<=nj;++b)
        {
            double* dst=data+(int64_t(row)*(nj+1)+b)*7;
            const auto& t=group[b];
            dst[0]=t.area;dst[1]=t.squeeze;dst[2]=t.pull;dst[3]=t.either;
            dst[4]=t.extreme;dst[5]=t.posed;dst[6]=t.flattened;
        }
    }
}

extern "C" void draw_faces(int width,int height,int nf,const double* coords,
                           const int32_t* tri,const uint8_t* colors,int32_t* rgb)
{
    std::vector<float> depth(int64_t(width)*height,-1.e28f);
    for(int j=0;j<nf;++j)
    {
        const auto f=tri+j*3;
        const V a=read(coords+3*f[0]),b=read(coords+3*f[1]),c=read(coords+3*f[2]);
        const int left=std::max(0,int(std::floor(std::min({a.x,b.x,c.x}))));
        const int right=std::min(width-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
        const int top=std::max(0,int(std::floor(std::min({a.y,b.y,c.y}))));
        const int bottom=std::min(height-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
        const V u=b-a,v=c-a;
        const double det=u.x*v.y-v.x*u.y;
        if(std::abs(det)<1.e-10)continue;
        for(int y=top;y<=bottom;++y)
        for(int x=left;x<=right;++x)
        {
            const double s=((x-a.x)*v.y-(y-a.y)*v.x)/det;
            if(s<0. || s>1.)continue;
            const double t=((y-a.y)*u.x-(x-a.x)*u.y)/det;
            if(t<0. || s+t>1.)continue;
            const float z=float(a.z+s*u.z+t*v.z);
            const int at=y*width+x;
            if(z<depth[at])continue;
            depth[at]=z;
            rgb[at]=colors[3*j]+256*colors[3*j+1]+65536*colors[3*j+2];
        }
    }
}
