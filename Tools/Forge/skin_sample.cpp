// Mirror the 32-bit, four-influence Sabin verification expression exactly.
// Build with -ffp-contract=off to keep the original multiply/add rounding.
#include <stdint.h>
#include <stddef.h>

extern "C" void skin4(size_t frames, size_t count, size_t bones, const int64_t *joint, const float *weight,
           const float *rest, const float *rotation, const float *offset, float *out)
{
    for (size_t frame=0;frame<frames;++frame) {
        const float *rot=rotation+9*bones*frame;
        const float *trans=offset+3*bones*frame;
        for(size_t i=0;i<count;++i) {
            const float x=rest[3*i], y=rest[3*i+1], z=rest[3*i+2];
            float ax=0.f, ay=0.f, az=0.f;
            for(size_t k=4*i;k<4*i+4;++k){
                size_t index=(size_t)joint[k];
                const float *m=rot+9*index;
                const float *p=trans+3*index;
                const float w=weight[k];
                ax+=(((m[0]*x+m[1]*y)+m[2]*z)+p[0])*w;
                ay+=(((m[3]*x+m[4]*y)+m[5]*z)+p[1])*w;
                az+=(((m[6]*x+m[7]*y)+m[8]*z)+p[2])*w;
            }
            *out++=ax; *out++=ay; *out++=az;
        }
    }
}

// The hammer clearances use double precision for each rotation about
// its bind joint, then round after adding each influence to float32.
extern "C" void grip4(size_t count, const int64_t *joint, const float *weight,
           const float *rest, const double *bind, const double *rotation,
           const double *position, float *out)
{
    for(size_t i=0;i<count;++i) {
        const double x=rest[3*i], y=rest[3*i+1], z=rest[3*i+2];
        float ax=0.f, ay=0.f, az=0.f;
        for(size_t k=4*i;k<4*i+4;++k) {
            size_t index=(size_t)joint[k];
            const double *m=rotation+9*index;
            const double *b=bind+3*index;
            const double *p=position+3*index;
            const double dx=x-b[0], dy=y-b[1], dz=z-b[2], w=weight[k];
            ax+=(((m[0]*dx+m[1]*dy)+m[2]*dz)+p[0])*w;
            ay+=(((m[3]*dx+m[4]*dy)+m[5]*dz)+p[1])*w;
            az+=(((m[6]*dx+m[7]*dy)+m[8]*dz)+p[2])*w;
        }
        *out++=ax; *out++=ay; *out++=az;
    }
}
