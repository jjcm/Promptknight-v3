#pragma once

#include "NightStructure.h"

namespace ShoalArt
{
// The ice trolley and the roof bar buy their parasols from the same maker.
// Stem is the local deck origin. Foot is the height of the socket above it.
inline void CanvasParasol(FNightBuild& K,int Shade,FVector Stem,double Foot,
                          Reef::FPaint Stripe,Reef::FPaint Gold)
{
    using V=FVector;
    using Ink=Reef::FPaint;
    auto Ray=[](double A){return V(cos(A),sin(A),0.);};
    K.Rod(Shade,Stem+V(0,0,Foot),Stem+V(0,0,341.),5.,Gold);
    K.Block(Shade,Stem+V(0,0,(Foot+337.)*.5),V(5.,5.,(337.-Foot)*.5));
    K.Art(Shade).Globe(K.At(Stem+V(0,0,345.)),V(11.),Gold,12);
    auto& Sail=K.Ribbon(Shade);
    const Ink Cream(0xfff4db,.05f),Silver(0xb6d6dc,.2f,.66f);
    constexpr int Count=12;
    auto Point=[&](double I,double R,double Height)
    {
        return Stem+Ray(I*2.*UE_DOUBLE_PI/Count)*R+V(0,0,Height);
    };
    for(int I=0;I<Count;++I)
    {
        const V End=Point(I,158.,269.);
        K.Rod(Shade,Stem+V(0,0,335.),Point(I,87.,315.),2.6,Gold,6);
        K.Rod(Shade,Point(I,87.,315.),End,2.35,Gold,6);
        K.Rod(Shade,Stem+V(0,0,278.),Point(I,87.,315.),1.54,Silver,5);
        K.Art(Shade).Globe(K.At(End),V(4.7),Gold,8);
        const Ink Dye=I%2?Stripe:Cream;
        for(int J=0;J<4;++J)
        {
            const double A=J*.25,B=A+.25;
            auto Q=[&](double T,double Radius,double H,double Sag)
            {
                return K.At(Point(I+T,Radius,H-Sag*sin(UE_DOUBLE_PI*T)));
            };
            Sail.Quad(Q(A,3.,338.,0.),Q(A,88.,318.,3.),Q(B,88.,318.,3.),Q(B,3.,338.,0.),Dye);
            Sail.Quad(Q(A,88.,318.,3.),Q(A,158.,271.,5.),Q(B,158.,271.,5.),Q(B,88.,318.,3.),Dye);
            Sail.Quad(Q(A,158.,271.,5.),Q(A,158.,262.,19.),Q(B,158.,262.,19.),Q(B,158.,271.,5.),Dye);
        }
    }
    // A ring of strips follows each pitch. The outer tier is
    // walkable and offers the same cover from every compass point.
    for(int I=0;I<12;++I)
    {
        const double A=UE_DOUBLE_PI*(I+.5)/6.;
        const V D=Ray(A);
        const FQuat R(V::UpVector,A);
        K.Block(Shade,Stem+D*120.+V(0,0,290.),V(44.,38.,4.),R*FQuat(V::RightVector,.561));
        K.Block(Shade,Stem+D*64.+V(0,0,319.),V(24.,20.,4.),R*FQuat(V::RightVector,.23));
    }
    K.Block(Shade,Stem+V(0,0,328.),V(43.,43.,5.));
    K.Block(Shade,Stem+V(0,0,333.),V(21.,21.,5.));
}
}
