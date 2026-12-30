#pragma once

#include <algorithm>

namespace NightSquadLayout
{
struct FRect
{
    double X0,Y0,X1,Y1;
    double X() const {return .5*(X0+X1);}
    double Y() const {return .5*(Y0+Y1);}
};

// World projections use the physical viewport. Corner panels stay in the
// narrower HUD column, which can leave usable space on either side of them.
template<class RectList>
struct TLayout
{
    FRect View;
    RectList Taken;

    TLayout(FRect Screen,double HudLeft,double HudRight,int Rows,int Feed,bool Counter)
        :View(Screen)
    {
        const double Top=Screen.Y0,Bottom=Screen.Y1;
        Taken.Add({455.,Top,1145.,Top+72.}); // compass
        Taken.Add({743.,404.,857.,496.}); // sight
        Taken.Add({HudLeft+32.,Top,HudLeft+354.,Top+(Rows>1?18.+58.*Rows:88.)});
        if(Feed)
        {
            const double First=Top+(Rows>1?46.+58.*Rows:137.);
            Taken.Add({HudLeft+34.,First-16.,HudLeft+447.,First+39.*(Feed-1)+16.});
        }
        Taken.Add({HudRight-257.,Top,HudRight-28.,Top+358.}); // map and clock
        if(Counter)Taken.Add({HudRight-361.,Top+75.,HudRight-265.,Top+107.});
        Taken.Add({HudLeft+41.,Bottom-174.,HudLeft+446.,Bottom});
        Taken.Add({HudRight-591.,Bottom-204.,HudRight-30.,Bottom});
    }

    void Tip(double X,double Y)
    {
        Taken.Add({X-6.,Y-6.,X+6.,Y+6.});
    }

    // At a fixed X the nearest free Y is either the preferred position
    // or the edge of a blocker. Check every candidate against the whole
    // stack, including previous placements on the other side of the tip.
    FRect Place(double X,double Y,double Width,bool Ground)
    {
        const double W=Width*.5,H=Ground?15.:13.5;
        const double West=View.X0+W+8.,East=View.X1-W-8.;
        const double North=View.Y0+(Ground?156.:55.),South=View.Y1-(Ground?142.:19.);
        X=West<=East?std::clamp(X,West,East):View.X();
        Y=North<=South?std::clamp(Y,North,South):View.Y();
        FRect Best{X-W,Y-H,X+W,Y+H};
        double Cost=1.e30;
        auto Column=[&](double U)
        {
            const double DX=U-X;
            if(U<West || U>East || DX*DX>=Cost)return;
            auto TryRow=[&](double V)
            {
                const double DY=V-Y,Score=DX*DX+DY*DY;
                if(V<North || V>South || Score>=Cost)return;
                for(const FRect& Block:Taken)
                    if(U>Block.X0-W-6. && U<Block.X1+W+6. &&
                       V>Block.Y0-H-5. && V<Block.Y1+H+5.)return;
                Best={U-W,V-H,U+W,V+H};
                Cost=Score;
            };
            TryRow(Y);
            for(const FRect& Block:Taken)
            {
                if(U<=Block.X0-W-6. || U>=Block.X1+W+6.)continue;
                TryRow(Block.Y0-H-5.);
                TryRow(Block.Y1+H+5.);
            }
        };
        Column(X);
        if(Cost>0.)for(const FRect& Block:Taken)
        {
            Column(Block.X0-W-6.);
            Column(Block.X1+W+6.);
        }
        Taken.Add(Best);
        return Best;
    }
};
}
