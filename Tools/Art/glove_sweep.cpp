// Measure intersections of the deformed hand and trunk triangles on the Unreal pose.
// Vertices are in centimetres. The result is the length of the crossing curves.
// Tangent points and coplanar faces add zero. Both cases avoid a false crossing
// at a palm merely resting against clothing.
#include "surface_cut.h"
namespace
{
struct Cell{int x,y,z;};
class Bin
{
    static constexpr int N=13;
    std::vector<int> cells[N*N*N];
    std::vector<Face> faces;
    std::vector<int> visited;
    Bounds hull;
    P scale{};
    int frame=0;
    static int clip(double t){return std::clamp(int(t),0,N-1);}
    Cell cell(P p) const
    {
        p=p-hull.low;
        return {clip(p.x*scale.x),clip(p.y*scale.y),clip(p.z*scale.z)};
    }
    template<class Op> void each(const Bounds& b,Op operation)
    {
        Cell a=cell(b.low),d=cell(b.high);
        for(int z=a.z;z<=d.z;++z)
            for(int y=a.y;y<=d.y;++y)
                for(int x=a.x;x<=d.x;++x)operation(cells[x+N*(y+N*z)]);
    }
public:
    void set(const P* p,const int32_t* tri,int n)
    {
        for(auto& c:cells)c.clear();
        faces.clear();
        hull=Bounds{};
        frame=0;
        visited.assign(n,0);
        for(int i=0;i<n;++i)
        {
            const Face& f=faces.emplace_back(p,tri+i*3);
            hull.add(f.bounds.low);
            hull.add(f.bounds.high);
        }
        auto d=hull.high-hull.low;
        scale={N/std::max(.01,d.x),N/std::max(.01,d.y),N/std::max(.01,d.z)};
        for(int i=0;i<n;++i)
            each(faces[i].bounds,[&](std::vector<int>& c){c.push_back(i);});
    }
    double query(const Face& a)
    {
        if(faces.empty() || !hull.overlaps(a.bounds))return 0.;
        ++frame;
        double sum=0.;
        each(a.bounds,[&](const std::vector<int>& c)
        {
            for(int k:c)
            {
                if(visited[k]==frame)continue;
                visited[k]=frame;
                if(faces[k].bounds.overlaps(a.bounds))sum+=crossing(faces[k],a);
            }
        });
        return sum;
    }
};
struct M
{
    P rows[3];
    P rotate(P v) const{return {rows[0].dot(v),rows[1].dot(v),rows[2].dot(v)};}
};
}
extern "C" void intersectHands(int frames,int joints,int vertices,const P* p,
    const uint8_t* index,const double* weight,const M* spin,const P* offset,
    int trunk,const int32_t* body,int left,const int32_t* l,int right,const int32_t* r,double* output)
{
    std::vector<P> posed(vertices);
    Bin a,b;
    for(int t=0;t<frames;++t)
    {
        for(int i=0;i<vertices;++i)
        {
            P point{};
            for(int j=i*4;j<i*4+4;++j)
            {
                if(weight[j]<=0.)continue;
                int q=joints*t+index[j];
                point=point+(spin[q].rotate(p[i])+offset[q])*weight[j];
            }
            posed[i]=point;
        }
        a.set(posed.data(),l,left);
        b.set(posed.data(),r,right);
        double x=0.,y=0.;
        for(int i=0;i<trunk;++i)
        {
            Face face(posed.data(),body+i*3);
            x+=a.query(face);
            y+=b.query(face);
        }
        output[t*2]=x;
        output[t*2+1]=y;
    }
}
