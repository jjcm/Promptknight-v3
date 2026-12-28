// Scan surfaces from both directions, respecting the sign of the normals.
// The input uses coordinates in voxel units, including padding.
#include <cmath>
#include <cstdint>
#include <algorithm>
using namespace std;
struct Point{float v[3];};
struct Vote{int8_t seen,inside,enclosed;};
extern "C" void sample_field(const int *size, const Point* p,const Point* n,int vertices,
                            const int *face,int triangles,Vote* out) {
    int stride[3]={size[1]*size[2],size[2],1};
    const int cells=size[0]*stride[0];
    int8_t* hits=new int8_t[cells]();
    for(int depth=0;depth<3;++depth) {
        int X=(depth+1)%3,Y=(depth+2)%3;
        for(int f=0;f<triangles;f++){
            int a=face[3*f],b=face[3*f+1],c=face[3*f+2];
            if(min({a,b,c})<0 || max({a,b,c})>=vertices)continue;
            auto A=p[a].v,B=p[b].v,C=p[c].v;
            float dx=B[X]-A[X],dy=B[Y]-A[Y],ex=C[X]-A[X],ey=C[Y]-A[Y];
            float det=dx*ey-dy*ex;
            if(abs(det)<1.e-6)continue;
            int x0=max(0,(int)ceilf(min({A[X],B[X],C[X]})));
            int y0=max(0,(int)ceilf(min({A[Y],B[Y],C[Y]})));
            int x1=min(size[X]-1,(int)floorf(max({A[X],B[X],C[X]})));
            int y1=min(size[Y]-1,(int)floorf(max({A[Y],B[Y],C[Y]})));
            for(int x=x0;x<=x1;x++)for(int y=y0;y<=y1;y++){
                float j=((x-A[X])*ey-(y-A[Y])*ex)/det;
                float k=((y-A[Y])*dx-(x-A[X])*dy)/det;
                float i=1-j-k;
                if(min({i,j,k})<-.0001f)continue;
                float z=i*A[depth]+j*B[depth]+k*C[depth];
                float cosine=i*n[a].v[depth]+j*n[b].v[depth]+k*n[c].v[depth];
                int index=int(lroundf(z));
                if(index<0 || index>=size[depth])continue;
                int id=x*stride[X]+y*stride[Y]+index*stride[depth];
                if(abs(hits[id])<=100*abs(cosine))
                    hits[id]=cosine>0?min(100,1+int(cosine*100)):max(-100,-1+int(cosine*100));
            }
        }
        for(int x=0;x<size[X];x++)for(int y=0;y<size[Y];y++){
            int start=x*stride[X]+y*stride[Y],step=stride[depth];
            for(int sign:{1,-1}) {
                int last=0,touched=0;
                bool enclosed=false;
                for(int z=0;z<size[depth];z++){
                    int j=start+step*(sign>0?z:size[depth]-1-z);
                    if(hits[j]){
                        if(!touched || ((hits[j]>0)!=(last>0)))enclosed=!enclosed;
                        last=hits[j];
                        touched=1;
                        out[j].enclosed++;
                        out[j].seen++;
                        out[j].inside++;
                    } else if(last){
                        out[j].seen++;
                        out[j].inside+=int(last*sign<0);
                        out[j].enclosed+=int(enclosed);
                        touched=0;
                    }
                }
            }
        }
        fill(hits,hits+cells,0);
    }
    delete []hits;
}
