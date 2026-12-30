// clang++ -std=c++20 -O2 -I Source/PromptsNight Tools/test_squad_layout.cpp -o Saved/check-squad
#include "NightSquadLayout.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using NightSquadLayout::FRect;
struct FRects : std::vector<FRect>
{
    void Add(FRect Block){push_back(Block);}
};
using FLayout=NightSquadLayout::TLayout<FRects>;

static FRect Checked(FLayout& Layout,double X,double Y,double Width,bool Ground)
{
    const auto Area=Layout.Place(X,Y,Width,Ground);
    const auto& Screen=Layout.View;
    constexpr double Epsilon=1.e-6;
    assert(std::abs(Area.X1-Area.X0-Width)<Epsilon);
    assert(std::abs(Area.Y1-Area.Y0-(Ground?30.:27.))<Epsilon);
    assert(Area.X0>=Screen.X0+8.-Epsilon && Area.X1<=Screen.X1-8.+Epsilon);
    assert(Area.Y0>=Screen.Y0 && Area.Y1<=Screen.Y1);
    if(Ground)assert(Area.Y()>=Screen.Y0+156.-Epsilon && Area.Y()<=Screen.Y1-142.+Epsilon);
    for(size_t Index=0;Index+1<Layout.Taken.size();++Index)
    {
        const auto& Other=Layout.Taken[Index];
        assert(Area.X1+6.<=Other.X0+Epsilon || Area.X0>=Other.X1+6.-Epsilon ||
               Area.Y1+5.<=Other.Y0+Epsilon || Area.Y0>=Other.Y1+5.-Epsilon);
    }
    return Area;
}

static int Sweep(double Width,double Height)
{
    const double Scale=std::min(Width/1600.,Height/900.);
    const double L=800.-Width/(2.*Scale),T=450.-Height/(2.*Scale);
    const FRect Screen{L,T,1600.-L,900.-T};
    const double HudLeft=std::max(L,800.-.75*(Screen.Y1-T)),HudRight=1600.-HudLeft;
    // Three close teammates with heads above the view. The old reverse pass
    // could place the third name back on top of the second at this boundary.
    FLayout Close(Screen,HudLeft,HudRight,4,0,false);
    Close.Tip(800.,T+91.);
    for(int I=0;I<3;++I)Checked(Close,800.,T+65.,251.,false);

    // An isolated label keeps its normal offset. Ultrawide projections
    // outside the HUD column stay out there rather than drifting inward.
    FLayout Single(Screen,HudLeft,HudRight,2,0,false);
    const double X=L+154.;
    Single.Tip(X,516.);
    const auto Lone=Checked(Single,X,490.,121.,false);
    assert(std::abs(Lone.X()-X)<1.e-6 && Lone.Y()==490.);

    // Check reserved areas independently of the list created by TLayout.
    FLayout Corners(Screen,HudLeft,HudRight,4,5,true);
    const auto Party=Checked(Corners,HudLeft+185.,T+219.,251.,false);
    assert(Party.X1<=HudLeft+32. || Party.X0>=HudLeft+353. || Party.Y0>=T+250.);
    const auto Map=Checked(Corners,HudRight-135.,T+180.,86.,true);
    assert(Map.X1<=HudRight-247. || Map.X0>=HudRight-38. || Map.Y0>=T+330.);
    const auto Ping=Checked(Corners,800.,450.,86.,true);
    assert(std::abs(Ping.X()-800.)>=96. || std::abs(Ping.Y()-450.)>=61.);

    int Cases=0;
    for(int Remote=0;Remote<=4;++Remote)
    for(int Ix=0;Ix<=40;++Ix)
    for(int Iy=0;Iy<=32;++Iy)
    {
        const double U=L+(Screen.X1-L)*Ix/40.,V=T+(Screen.Y1-T)*Iy/32.;
        const double TipY=std::clamp(V,T+91.,Screen.Y1-19.);
        FLayout Layout(Screen,HudLeft,HudRight,4,5,true);
        for(int I=0;I<Remote;++I)
        {
            const double Bearing=800.+108.*(I-.5*(Remote-1));
            Layout.Taken.Add({Bearing-50.,T+98.,Bearing+50.,T+128.});
        }
        // Alternate coincident and partly overlapping projections.
        const double Offset=(Ix+Iy)%2 && Ix>0 && Ix<40?32.75:0.;
        Layout.Tip(U,TipY);
        Layout.Tip(U+Offset,TipY);
        Layout.Tip(U-Offset,TipY);
        for(int I=Remote;I<4;++I)Layout.Tip(U,V);
        Checked(Layout,U,TipY-26.,251.,false);
        Checked(Layout,U+Offset,TipY-26.,87.75,false);
        Checked(Layout,U-Offset,TipY-26.,214.25,false);
        for(int I=Remote;I<4;++I)Checked(Layout,U,V-65.,86.,true);
        ++Cases;
    }
    return Cases;
}

int main()
{
    const int Cases=Sweep(1024,768)+Sweep(1280,800)+Sweep(1920,1080)+Sweep(3440,1440)+Sweep(5120,1440);
    std::printf("Squad layout passed %d clustered cases over 5 viewports\n",Cases);
}
