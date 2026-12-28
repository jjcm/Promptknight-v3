// Offline envelope of the animated four-weight skin in centimetres.
// Evaluate the whole vertex stream. A joint bound can miss a curled tip.
#include <cmath>
#include <algorithm>
#include <cstdint>

extern "C" void sweep_skin(int n,int joints,int frames,const float* verts,
                           const uint8_t* index,const float* wt,const float* matrices,float* measured)
{
    for(int t=0;t<frames;++t)
    {
        auto* out=measured+t*10;
        out[0]=out[1]=out[2]=1e8f;
        out[3]=out[4]=out[5]=-1e8f;
        out[6]=0;
        const auto* bones=matrices+t*joints*12;
        for(int i=0;i<n;++i)
        {
            const float* p=verts+3*i;
            float r[3]={0,0,0};
            for(int q=4*i;q<4*i+4;++q)
            {
                float w=wt[q];
                if(!w)continue;
                const float* m=bones+index[q]*12;
                for(int j=0;j<3;++j,m+=4)
                    r[j]+=w*(m[0]*p[0]+m[1]*p[1]+m[2]*p[2]+m[3]);
            }
            if(r[2]<out[2]){out[7]=r[0];out[8]=r[1];out[9]=index[i*4];}
            for(int j=0;j<3;++j){
                out[j]=std::min(out[j],r[j]);
                out[3+j]=std::max(out[3+j],r[j]);
            }
            out[6]=std::max(out[6],r[0]*r[0]+r[1]*r[1]);
        }
        out[6]=std::sqrt(out[6]);
    }
}
