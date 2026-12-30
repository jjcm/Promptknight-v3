// From the project root, run c++ -std=c++17 Tools/check_reticle.cpp -o Saved/check_reticle && Saved/check_reticle
#include "../Source/PromptsNight/NightReticle.h"
#include <cassert>
#include <cstdio>

int main()
{
    using NightReticle::Gap;
    using NightReticle::ShowHash;
    const double Radians=std::acos(-1.)/180.;
    // Stargazer ADS, from NightRules::Gun and ANightFighter::FiringCone.
    const double Cone=2.65*.058*Radians;
    const double Base=(16./9.)/std::tan(29.*Radians*.5);
    const double LongScope=Base*1.30;
    const double Stand=Gap(900.,LongScope,Cone,true,false);
    const double Run=Gap(900.,LongScope,1.52*Cone,true,false);
    const double Air=Gap(900.,LongScope,1.52*1.9*Cone,true,false);
    assert(std::abs(Stand-10.78767)<.0001);
    assert(std::abs(Run-16.39731)<.0001);
    assert(std::abs(Air-31.15533)<.0001);
    assert(ShowHash(32.,Run) && !ShowHash(32.,Air) && ShowHash(64.,Air));
    assert(Gap(900.,Base,Cone,true,false)==9.);
    assert(Gap(900.,LongScope,.76*Cone,true,false)==9.);

    struct FViewport { int Width,Height; };
    for(const auto View:{FViewport{1280,720},{1600,900},{1920,1080},{3840,2160},{3440,1440},{1024,768}})
    {
        const double Scale=std::min(View.Width/1600.,View.Height/900.);
        const double Height=View.Height/Scale;
        for(double Projection:{Base,LongScope})
        for(double Factor:{1.52,1.52*1.9})
        {
            // Project an edge ray to physical pixels independently of the HUD.
            const double A=Cone*Factor;
            const double Pixels=.5*View.Height*Projection*std::sin(A)/std::cos(A);
            const double Radius=Gap(Height,Projection,A,true,false);
            assert(std::abs(Radius*Scale-Pixels)<1.e-6);
        }
        // Even at maximum movement, precise scopes keep the original opening.
        for(double Lens:{17.,22.})
        {
            const double Spread=(Lens==17.?.85:1.45)*.01*1.52*1.9*Radians;
            assert(Gap(Height,1.3*(16./9.)/std::tan(Lens*Radians*.5),Spread,true,false)==9.);
        }
    }
    // Existing hip-fire, rifle ADS and shotgun bounds.
    assert(Gap(900.,Base,0.,false,false)==5.5);
    assert(Gap(900.,Base,.1,false,false)==67.);
    assert(Gap(900.,Base,.1,false,true)==96.);
    assert(Gap(900.,Base,.1,true,false)==67.);
    std::printf("Reticle passed. Legendary Stargazer at 1600x900, stationary %.2f, running %.2f, airborne %.2f px.\n",Stand,Run,Air);
}
