// Maximum squared edge length at any decoded frame of one movement.
// The Python caller owns the input, output and fixed-size frame tiles.
#include <cmath>
#include <cstddef>
#include <cstdint>

extern "C" int measure_edge_peaks(std::size_t frames, std::size_t count,
    std::size_t edges, std::uint32_t start, const float* points,
    const std::uint32_t* pair, float* peak, std::uint32_t* when)
{
    for (std::size_t i=0;i<edges*2;i++) if (pair[i]>=count) return 1;
    for (std::size_t f=0;f<frames;f++) {
        const auto* strip=points+3*count*f;
        for (std::size_t i=0;i<edges;i++) {
            const auto* a=strip+3*pair[2*i];
            const auto* b=strip+3*pair[2*i+1];
            const float dx=a[0]-b[0],dy=a[1]-b[1],dz=a[2]-b[2];
            const float d=dx*dx+dy*dy+dz*dz;
            if (!std::isfinite(d)) return 2;
            if (d>peak[i]) {
                peak[i]=d;
                when[i]=start+f;
            }
        }
    }
    return 0;
}
