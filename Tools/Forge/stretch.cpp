// Fit LBS weights to an ensemble of the actual captured poses, retaining at
// most four influences per vertex. No rig or capture data is compiled in.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {
struct V
{
    double x,y,z;
    V operator+(const V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(const V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(double v)const{return {x*v,y*v,z*v};}
    double dot(const V b)const{return x*b.x+y*b.y+z*b.z;}
};
using W=std::array<double,4>;
struct M
{
    double a[4][4]{};
    void gram(const V* left,const V* right,double weight)
    {
        for(int row=0;row<4;row++)
            for(int col=0;col<4;col++)
                a[row][col]+=left[row].dot(right[col])*weight;
    }
    void sum(const M& b)
    {
        for(int row=0;row<4;row++)
            for(int col=0;col<4;col++)
                a[row][col]+=b.a[row][col];
    }
    void product(W& b,const W& v)const
    {
        for(int i=0;i<4;++i)
            b[i]+=a[i][0]*v[0]+a[i][1]*v[1]+a[i][2]*v[2]+a[i][3]*v[3];
    }
    M transpose()const
    {
        M t;
        for(int i=0;i<4;i++)for(int j=0;j<4;j++)t.a[i][j]=a[j][i];
        return t;
    }
};
struct Bone
{
    double r[3][4];
    V transform(const V& v) const
    {
        double y[3]{};
        for(int i=0;i<3;i++) y[i]=r[i][0]*v.x+r[i][1]*v.y+r[i][2]*v.z+r[i][3];
        return {y[0],y[1],y[2]};
    }
};
struct Neighbour { int index; M block; };
struct Vertex
{
    M diag;
    W b{};
    W w{};
    std::vector<Neighbour> adj;
};
// Minimize w'Hw - 2 b'w on each face of a four-dimensional probability
// simplex. Eliminate the base coordinate to enforce unit sum exactly.
W optimize(const M& H,const W& b)
{
    int S[4]={0,1,2,3};
    for(int size=4;size>1;--size)
    {
        int n=size-1,base=S[n];
        double A[3][4]{};
        for(int i=0;i<n;++i)
        {
            int a=S[i];
            for(int j=0;j<n;++j)
            {
                int c=S[j];
                A[i][j]=H.a[a][c]+H.a[base][base]-H.a[a][base]-H.a[base][c];
            }
            A[i][n]=b[a]-b[base]-H.a[a][base]+H.a[base][base];
        }
        for(int i=0;i<n;i++)for(int j=i+1;j<n;j++)
        {
            double f=A[j][i]/A[i][i];
            for(int k=i+1;k<=n;k++)A[j][k]-=f*A[i][k];
        }
        W x{};
        x[base]=1.;
        for(int i=n-1;i>=0;i--)
        {
            double y=A[i][n];
            for(int j=i+1;j<n;j++)y-=A[i][j]*x[S[j]];
            x[S[i]]=y/A[i][i];
            x[base]-=x[S[i]];
        }
        int worst=0;
        for(int i=1;i<size;++i)if(x[S[i]]<x[S[worst]])worst=i;
        if(x[S[worst]]>=0.)return x;
        std::swap(S[worst],S[n]);
    }
    W x{};x[S[0]]=1.;return x;
}
}

// Penalize the artificial shear from changing weights across an edge. For
// midpoint m this term is sum_i (w_i^1-w_i^0) T_i(m). Pure rigid rotation has
// zero cost. The positional data term keeps the authored joint boundaries.
extern "C" double refine(const int N,const int E,const int T,const int B,
        const V* XYZ,const int32_t* edges,const Bone* xforms,const int32_t* joints,
        double* weights,const double* anchor,const double length,const double stiffness)
{
    std::vector<Vertex> vs(N);
    for(int i=0;i<N;++i)
    {
        Vertex& v=vs[i];
        v.adj.reserve(7);
        const int32_t* ids=joints+4*i;
        const double weight=stiffness*anchor[i]/(length*length);
        for(int t=0;t<T;++t)
        {
            const Bone* pose=xforms+B*t;
            V d[4];
            V center=pose[ids[0]].transform(XYZ[i]);
            for(int k=0;k<4;k++)d[k]=pose[ids[k]].transform(XYZ[i])-center;
            v.diag.gram(d,d,weight/T);
        }
        for(int k=0;k<4;k++)
        {
            v.diag.a[k][k]+=anchor[i]*(.96+weight*9.);
            v.w[k]=weights[4*i+k];
        }
        v.diag.product(v.b,v.w);
    }
    for(int e=0;e<E;++e)
    {
        int i=edges[2*e],j=edges[2*e+1];
        if(i==j)continue;
        const int32_t* P=joints+4*i;
        const int32_t* Q=joints+4*j;
        V mid=(XYZ[i]+XYZ[j])*.5,diff=XYZ[i]-XYZ[j];
        double k=1./(diff.dot(diff)+.35*length*length);
        M ii,jj,ij;
        for(int t=0;t<T;++t)
        {
            const Bone* pose=xforms+B*t;
            V p[4],q[4];
            V orig=pose[P[0]].transform(mid);
            for(int b=0;b<4;b++)
            {
                p[b]=pose[P[b]].transform(mid)-orig;
                q[b]=pose[Q[b]].transform(mid)-orig;
            }
            ii.gram(p,p,k/T);jj.gram(q,q,k/T);ij.gram(p,q,k/T);
        }
        for(int b=0;b<4;b++)
        {
            ii.a[b][b]+=.15;
            jj.a[b][b]+=.15;
            for(int r=0;r<4;r++)if(P[b]==Q[r])ij.a[b][r]+=.15;
        }
        vs[i].diag.sum(ii);vs[j].diag.sum(jj);
        vs[i].adj.push_back({j,ij});
        vs[j].adj.push_back({i,ij.transpose()});
    }
    double maxDelta=0.;
    for(int iteration=0;iteration<75;iteration++)
    {
        maxDelta=0.;
        for(int num=0;num<N;++num)
        {
            int i=(iteration&1)?num:N-1-num;
            auto& v=vs[i];
            W b=v.b;
            for(auto& a:v.adj)a.block.product(b,vs[a.index].w);
            W w=optimize(v.diag,b);
            for(int j=0;j<4;j++)maxDelta=std::max(maxDelta,std::abs(w[j]-v.w[j]));
            v.w=w;
        }
        if(maxDelta<.00022)break;
    }
    for(int i=0;i<N;++i)
        for(int j=0;j<4;++j)weights[4*i+j]=vs[i].w[j];
    return maxDelta;
}

// Minimise the change to the skinned trajectory while projecting the small
// number of stretched edges back inside their permitted length. These use
// actual pose extremes. An average shear term can hide a single bad frame.
namespace {
struct Support
{
    M mass;
    bool ready=false;
    int touch=-1;
    double resistance=1.;
};

// Steepest descent of the edge length in the metric of the entire film.
// Equality of the weight sums removes the last free coordinate. If a point
// is on the simplex boundary, retain only feasible directions.
W direction(const Support& s,const W& weights,const W& g)
{
    if(s.resistance<=0.)return {};
    int slot[4]={0,1,2,3};
    const M& h=s.mass;
    for(int n=3;n>0;--n)
    {
        const int b=slot[n];
        double t[3][4]{};
        for(int k=0;k<n;++k)
        {
            const int i=slot[k];
            for(int l=0;l<n;++l)
            {
                const int j=slot[l];
                t[k][l]=h.a[i][j]+h.a[b][b]-h.a[i][b]-h.a[b][j];
            }
            t[k][n]=(g[i]-g[b])/s.resistance;
        }
        for(int k=0;k<n;++k)for(int l=k+1;l<n;++l)
        {
            double ratio=t[l][k]/t[k][k];
            for(int j=k+1;j<=n;++j)t[l][j]-=ratio*t[k][j];
        }
        W d{};
        for(int k=n-1;k>=0;--k)
        {
            double x=t[k][n];
            for(int j=k+1;j<n;++j)x-=d[slot[j]]*t[k][j];
            d[slot[k]]=x/t[k][k];
            d[b]-=d[slot[k]];
        }
        int remove=-1;
        for(int k=0;k<=n;++k)
        {
            int i=slot[k];
            if(weights[i]<1.e-8 && d[i]<-1.e-10 && (remove<0 || d[i]<d[slot[remove]]))remove=k;
        }
        if(remove<0)return d;
        std::swap(slot[remove],slot[n]);
    }
    return {};
}

struct Section
{
    int a,b;
    double length;
    double limit;
    double error;
    int step;
};

}

extern "C" int settle_edges(int n,int ne,int frames,int bones,const V* points,
    const int32_t* edges,const Bone* takes,const int32_t* joint,W* weights,
    const double* anchors,const double* allowance,double* report,int passes)
{
    std::vector<Support> nodes(n);
    std::vector<Section> lines;
    std::vector<int> moving;
    std::vector<int> selected;
    std::vector<int> live;
    std::vector<V> xyz(n);
    lines.reserve(ne);
    for(int i=0;i<n;++i)
    {
        Support& x=nodes[i];
        x.resistance=anchors[i];
        x.touch=-1;
    }
    for(int e=0;e<ne;++e)
    {
        int a=edges[e*2],b=edges[e*2+1];
        V d=points[a]-points[b];
        double l=std::sqrt(d.dot(d));
        if(a!=b)lines.push_back({a,b,l,l+allowance[e],0.,-1});
    }
    auto pose=[&](int i,const Bone* row)
    {
        V p{};
        for(int k=0;k<4;++k)
            if(weights[i][k]>0)p=p+row[joint[4*i+k]].transform(points[i])*weights[i][k];
        return p;
    };
    auto initialize=[&](int i)
    {
        auto& node=nodes[i];
        if(node.ready)return;
        // A small isotropic term preserves weights when two joints
        // happen to have almost the same trajectory in this library.
        for(int t=0;t<frames;++t)
        {
            V x[4];
            const Bone* row=takes+t*bones;
            V base=row[joint[4*i]].transform(points[i]);
            for(int k=0;k<4;++k)x[k]=row[joint[4*i+k]].transform(points[i])-base;
            node.mass.gram(x,x,1./frames);
        }
        for(int k=0;k<4;++k)node.mass.a[k][k]+=12.;
        node.ready=true;
        live.push_back(i);
    };
    std::vector<int> when(n,-1);
    int count=0;
    for(int round=0;round<=passes;++round)
    {
        selected.clear();
        moving.clear();
        for(int e=0;e<int(lines.size());++e)
        {
            auto& edge=lines[e];
            if(round>0 && nodes[edge.a].touch<round-1 && nodes[edge.b].touch<round-1)continue;
            edge.error=0.;
            edge.step=-1;
            selected.push_back(e);
            for(int i:{edge.a,edge.b})if(when[i]!=round)
            {
                when[i]=round;
                moving.push_back(i);
            }
        }
        for(int t=0;t<frames;++t)
        {
            const Bone* row=takes+t*bones;
            for(int i:moving)xyz[i]=pose(i,row);
            for(int e:selected)
            {
                auto& edge=lines[e];
                V d=xyz[edge.a]-xyz[edge.b];
                double l=d.dot(d);
                if(l>edge.error){edge.error=l;edge.step=t;}
            }
        }
        double greatest=0.;
        int bad=0;
        for(int e:selected)
        {
            auto& edge=lines[e];
            greatest=std::max(greatest,std::sqrt(edge.error)-edge.length);
            edge.error=std::sqrt(edge.error)-edge.limit;
            bad+=edge.error>.01;
        }
        selected.erase(std::remove_if(selected.begin(),selected.end(),[&](int e){return lines[e].error<=.01;}),selected.end());
        if(!round){report[0]=greatest;report[1]=bad;}
        report[2]=0.;
        report[3]=0.;
        for(auto& edge:lines)
        {
            report[2]=std::max(report[2],edge.error+edge.limit-edge.length);
            if(edge.error>.05)report[3]+=1.;
        }
        if(round==passes || selected.empty())break;
        std::sort(selected.begin(),selected.end(),[&](int a,int b)
            {return lines[a].error==lines[b].error ? a<b : lines[a].error>lines[b].error;});
        for(int e:selected)
        {
            auto& edge=lines[e];
            int a=edge.a,b=edge.b;
            initialize(a);
            initialize(b);
            const Bone* row=takes+edge.step*bones;
            for(int step=0;step<8;++step)
            {
                V left=pose(a,row),right=pose(b,row);
                V d=right-left;
                double length=std::sqrt(d.dot(d));
                if(length<=edge.limit+.004)break;
                d=d*(1./length);
                W grad[2]{},dir[2]{};
                double gain=0.,limit=1.e8;
                for(int side=0;side<2;++side)
                {
                    int i=side?b:a;
                    for(int k=0;k<4;++k)
                        grad[side][k]=d.dot(row[joint[4*i+k]].transform(points[i])-(side?right:left))*(side?-1.:1.);
                    dir[side]=direction(nodes[i],weights[i],grad[side]);
                    for(int k=0;k<4;++k)
                    {
                        double delta=dir[side][k];
                        gain+=grad[side][k]*delta;
                        if(delta<-1.e-10)limit=std::min(limit,weights[i][k]/-delta);
                    }
                }
                if(gain<=1.e-8 || limit<=0.)break;
                // Tangential changes can exceed the component along the
                // edge. Never step past the minimum of this quadratic.
                V diff{};
                for(int k=0;k<4;++k)
                {
                    diff=diff+row[joint[4*a+k]].transform(points[a])*dir[0][k];
                    diff=diff-row[joint[4*b+k]].transform(points[b])*dir[1][k];
                }
                const double best=gain*length/std::max(1.e-12,diff.dot(diff));
                const double move=std::min({limit,best,.90*(length-edge.limit)/gain});
                for(int side=0;side<2;++side)
                {
                    int i=side?b:a;
                    W& w=weights[i];
                    double sum=0.;
                    for(int k=0;k<4;++k)
                    {
                        w[k]=std::max(0.,w[k]+move*dir[side][k]);
                        sum+=w[k];
                    }
                    for(double& x:w)x/=sum;
                    nodes[i].touch=round;
                }
            }
        }
        count++;
    }
    report[4]=live.size();
    return count;
}

