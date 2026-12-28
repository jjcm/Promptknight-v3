// Intersect the actual UE skin triangles of two riders. Refit the tree
// in each take. Coordinates match FNightSeatProbe before Station offsets.
#include "surface_cut.h"
#include <numeric>
namespace {
struct Tree {
    struct Node {
        int left=-1, right=-1, begin=0, end=0;
        Bounds hull;
    };
    std::vector<Node> nodes;
    std::vector<int> ids;
    std::vector<int32_t> tri;
    std::vector<P> pose;
    Tree(int n,int m,const int32_t* t,const P* p)
        :ids(m),tri(t,t+3*m),pose(p,p+n) {
        std::iota(ids.begin(),ids.end(),0);
        nodes.reserve(m/2+1);
        split(0,m);
    }
    int split(int begin,int end) {
        Bounds h;
        for(int i=begin;i<end;++i)
            for(int k=0;k<3;++k)h.add(pose[tri[ids[i]*3+k]]);
        int index=int(nodes.size());
        nodes.push_back({-1,-1,begin,end,h});
        if(end-begin>9) {
            P r=h.high-h.low;
            int axis=r.x>r.y ? (r.x>r.z?0:2):(r.y>r.z?1:2);
            auto key=[this,axis](int i){
                const auto* v=&tri[3*i];
                P c=pose[v[0]]+pose[v[1]]+pose[v[2]];
                return axis==0?c.x:axis==1?c.y:c.z;
            };
            int mid=begin+(end-begin)/2;
            std::nth_element(ids.begin()+begin,ids.begin()+mid,ids.begin()+end,
                             [&](int a,int b){return key(a)<key(b);});
            nodes[index].left=split(begin,mid);
            nodes[index].right=split(mid,end);
        }
        return index;
    }
    // While checking independent animation phases first bound every leaf
    // over the full trace. A disjoint pair of bounds rules out all pairs
    // of sample times, with no reliance on neighbouring frames.
    void boundRange(const P* low,const P* high) {
        for(auto i=nodes.rbegin();i!=nodes.rend();++i) {
            Bounds h;
            if(i->left<0) {
                for(int m=i->begin;m<i->end;++m)
                    for(int j=0;j<3;++j) {
                        auto v=tri[ids[m]*3+j];
                        h.add(low[v]);
                        h.add(high[v]);
                    }
            } else {
                h=nodes[i->left].hull;
                h.add(nodes[i->right].hull.low);
                h.add(nodes[i->right].hull.high);
            }
            i->hull=h;
        }
    }
    void refit(const P* p) {
        if(p!=pose.data())std::copy_n(p,pose.size(),pose.data());
        for(auto i=nodes.rbegin();i!=nodes.rend();++i) {
            Bounds h;
            if(i->left<0) {
                for(int m=i->begin;m<i->end;++m)
                    for(int j=0;j<3;++j)h.add(p[tri[ids[m]*3+j]]);
            } else {
                h=nodes[i->left].hull;
                h.add(nodes[i->right].hull.low);
                h.add(nodes[i->right].hull.high);
            }
            i->hull=h;
        }
    }
};
void candidates(const Tree& a,const Tree& b,P offset,uint8_t* x,uint8_t* y,int ia=0,int ib=0) {
    const auto& n=a.nodes[ia];
    const auto& m=b.nodes[ib];
    Bounds moved{m.hull.low+offset,m.hull.high+offset};
    if(!n.hull.overlaps(moved))return;
    if(n.left>=0 && (m.left<0 || n.end-n.begin>=m.end-m.begin)) {
        candidates(a,b,offset,x,y,n.left,ib);
        candidates(a,b,offset,x,y,n.right,ib);
    } else if(m.left>=0) {
        candidates(a,b,offset,x,y,ia,m.left);
        candidates(a,b,offset,x,y,ia,m.right);
    } else {
        for(int i=n.begin;i<n.end;++i)x[a.ids[i]]=1;
        for(int j=m.begin;j<m.end;++j)y[b.ids[j]]=1;
    }
}
double overlap(const Tree& a,const Tree& b,P offset,int ia=0,int ib=0,double* cuts=nullptr) {
    const auto& n=a.nodes[ia];
    const auto& m=b.nodes[ib];
    Bounds relative{m.hull.low+offset,m.hull.high+offset};
    if(!n.hull.overlaps(relative))return 0.;
    if(n.left>=0 && n.end-n.begin>=m.end-m.begin)
        return overlap(a,b,offset,n.left,ib,cuts)+overlap(a,b,offset,n.right,ib,cuts);
    if(m.left>=0)
        return overlap(a,b,offset,ia,m.left,cuts)+overlap(a,b,offset,ia,m.right,cuts);
    double result=0.;
    for(int i=n.begin;i<n.end;++i) {
        Face f(a.pose.data(),a.tri.data()+a.ids[i]*3);
        if(!f.bounds.overlaps(relative))continue;
        for(auto& v:f.v)v=v-offset;
        f.bounds={f.bounds.low-offset,f.bounds.high-offset};
        for(int j=m.begin;j<m.end;++j) {
            Face g(b.pose.data(),b.tri.data()+b.ids[j]*3);
            if(f.bounds.overlaps(g.bounds)) {
                double length=crossing(f,g);
                result+=length;
                if(cuts && length>0.)cuts[a.ids[i]]+=length;
            }
        }
    }
    return result;
}
}
extern "C" {
void* buildTree(int n,int m,const int32_t* tri,const P* p){return new Tree(n,m,tri,p);}
void poseTree(void* t,const P* p){static_cast<Tree*>(t)->refit(p);}
void freeTree(void* t){delete static_cast<Tree*>(t);}
// Drive the tree from the recorded joint transforms. This keeps a single
// pose resident for even the long steering circuit, with no vertex sampling.
static void skin(Tree& tree,const P* bind,const uint8_t* indices,const double* weights,
                 const P* rotation,const P* offset) {
    for(size_t v=0;v<tree.pose.size();++v) {
        P posed{};
        for(size_t i=v*4;i<4*(v+1);++i) {
            double w=weights[i];
            if(w<=0)continue;
            int j=indices[i];
            auto r=rotation+3*j;
            auto b=bind[v];
            posed=posed+(P{r[0].dot(b),r[1].dot(b),r[2].dot(b)}+offset[j])*w;
        }
        tree.pose[v]=posed;
    }
}

void skinTree(void* t,const P* bind,const uint8_t* indices,const double* weights,
              const P* rotation,const P* offset) {
    auto& tree=*static_cast<Tree*>(t);
    skin(tree,bind,indices,weights,rotation,offset);
    tree.refit(tree.pose.data());
}
void boundSkin(void* t,const P* bind,const uint8_t* indices,const double* weights,
               const P* rotation,const P* offset,int frames,int joints) {
    auto& tree=*static_cast<Tree*>(t);
    std::vector<Bounds> envelope(tree.pose.size());
    for(int frame=0;frame<frames;++frame) {
        skin(tree,bind,indices,weights,rotation+3*joints*frame,offset+joints*frame);
        for(size_t j=0;j<tree.pose.size();++j)envelope[j].add(tree.pose[j]);
    }
    std::vector<P> lo,hi;
    lo.reserve(envelope.size()); hi.reserve(envelope.size());
    for(const Bounds& b:envelope){lo.push_back(b.low);hi.push_back(b.high);}
    tree.boundRange(lo.data(),hi.data());
}
void rangeTree(void* t,const P* low,const P* high) {
    static_cast<Tree*>(t)->boundRange(low,high);
}
void candidateFaces(void* a,void* b,double x,double y,double z,uint8_t* first,uint8_t* second) {
    candidates(*static_cast<Tree*>(a),*static_cast<Tree*>(b),P{x,y,z},first,second);
}
void readTree(void* t,P* dst) {
    auto& tree=*static_cast<Tree*>(t);
    std::copy(tree.pose.begin(),tree.pose.end(),dst);
}
double checkParts(void* a,void* b,double x,double y,double z,double* cuts) {
    return overlap(*static_cast<Tree*>(a),*static_cast<Tree*>(b),P{x,y,z},0,0,cuts);
}
double checkPair(void* a,void* b,double x,double y,double z) {
    return overlap(*static_cast<Tree*>(a),*static_cast<Tree*>(b),P{x,y,z});
}
}
