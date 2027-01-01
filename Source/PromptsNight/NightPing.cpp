#include "NightCanvas.h"
#include "NightPilot.h"
#include "NightIsland.h"
#include "NightBook.h"

namespace Ink
{
// A squad signal is private even when it crosses the skyline. Project the
// actual vertical segment, including when the foot is behind a ridge or
// below the camera. No replicated light, world actor or shadow work.
void FUI::PingLights()
{
    if(P.Signals.IsEmpty() || !State.OnIsland())return;
    FVector Eye;
    FRotator Look;
    P.GetPlayerViewPoint(Eye,Look);
    const FVector Sight=Look.Vector();
    for(const auto& Entry:P.Signals)
    {
        const auto& Beacon=Entry.Value;
        if(!Beacon.Chosen || !State.Squad(Book.PlayerId,Entry.Key))continue;
        const Point Ground=Beacon.Spot;
        const double Age=FMath::Max(0.,double(P.Time()-Beacon.RaisedAt));
        const double Opening=1.-FMath::SmoothStep(.33,2.1,Age);
        const double Rise=1.-FMath::Pow(1.-FMath::Clamp(Age/.32,0.,1.),3.);
        const double Height=(13600.+12100.*Opening)*(.09+.91*Rise);
        const double Range=(Ground-Point(Eye)).Size();
        // Soften the beam when running through it. The nearby terrain pin
        // and its surface ring still show exactly where to stop.
        const double Gain=FMath::SmoothStep(150.,925.,Range)*(.51+.48*Opening);
        if(Gain<=.001)continue;
        const double Z=FMath::Max(0.,ANightIsland::Height(Ground.X,Ground.Y))+Beacon.Above+4.;
        // The terrain hides the lower beam. A deep valley can hide even the
        // normal crown, so keep a short signal above the visible skyline.
        const double Horizon=ANightIsland::TerrainHorizon(Eye,Ground);
        const bool Hidden=Horizon>Z;
        const double Clearance=FMath::Min(Height,Range*.065)*Rise;
        FVector Foot(Ground,Z),Crown(Ground,FMath::Max(Z+Height,Horizon+Clearance));
        if(Crown.Z<=Horizon)continue;
        const double Length=Crown.Z-Z;
        const double A=(Foot-Eye)|Sight;
        const double B=(Crown-Eye)|Sight;
        constexpr double Near=22.;
        if(FMath::Max(A,B)<Near)continue;
        if(A<Near)Foot.Z+=Length*(Near-A)/(B-A);
        if(B<Near)Crown.Z-=Length*(Near-B)/(A-B);
        Point Start,Finish;
        if(!P.ProjectWorldLocationToScreen(Foot,Start,true) ||
           !P.ProjectWorldLocationToScreen(Crown,Finish,true))continue;
        Start=(Start-Base)/S;
        Finish=(Finish-Base)/S;
        const Point Span=Finish-Start;
        double Low=0.,High=1.;
        auto Bound=[&](double Offset,double Step,double Min,double Max)
        {
            if(FMath::Abs(Step)<1.e-6)return Offset>=Min && Offset<=Max;
            double From=(Min-Offset)/Step,To=(Max-Offset)/Step;
            if(From>To)Swap(From,To);
            Low=FMath::Max(Low,From);
            High=FMath::Min(High,To);
            return Low<High;
        };
        if(!Bound(Start.X,Span.X,L-20.,R+20.) || !Bound(Start.Y,Span.Y,Y0-20.,Y1+20.))continue;
        // Clip in projected space. A world-height fraction gives the wrong
        // endpoint when the camera is tilted. Never move the landing flare
        // up onto the intervening hill.
        double Crest=-1.;
        if(Hidden)
        {
            if(Crown.Z<=Horizon || Span.SizeSquared()<=4.)continue;
            if(Horizon>Foot.Z)
            {
                Point CutAt;
                if(!P.ProjectWorldLocationToScreen(FVector(Ground,Horizon),CutAt,true))continue;
                Crest=(((CutAt-Base)/S-Start)|Span)/Span.SizeSquared();
                Low=FMath::Max(Low,Crest);
                if(Low>=High)continue;
            }
        }
        const Point Tip=Start+Span*High;
        const Point Root=Start+Span*Low;
        const C Tone=SignalColor(Entry.Key);
        const Point Axis=Span.GetSafeNormal();
        const Point Side(-Axis.Y,Axis.X);
        const double Scale=FMath::Clamp(1.12-Range*.0000024,.69,1.1);
        const double Width=(2.8+3.6*Opening)*Scale;
        auto Ribbon=[&](double Size,C Paint,double Alpha)
        {
            const Point Across=Side*Size;
            const Point End=Across*(1.-.51*High);
            const C NearInk=Tint(Paint,Gain*Alpha*(1.-.42*Low));
            const C FarInk=Tint(Paint,Gain*Alpha*(1.-.63*High));
            Tri(Root-Across,Root+Across,Tip-End,NearInk,NearInk,FarInk);
            Tri(Tip-End,Root+Across,Tip+End,FarInk,NearInk,FarInk);
        };
        if((Tip-Root).SizeSquared()>4.)
        {
            Ribbon(Width*3.6,Tone,.064);
            Ribbon(Width*2.0,Tone,.135);
            Ribbon(Width,Tone,.83);
            Ribbon(Width*.37,Paper,.71);
        }
        auto Spark=[&](Point At,double Size,double Alpha)
        {
            if(Crest>=0. && ((At-Start)|Axis)<Crest*Span.Size()+1.46*Size)return;
            if(Size<.1 || At.X<L-20. || At.X>R+20. || At.Y<Y0-20. || At.Y>Y1+20.)return;
            const C Light=Tint(Paper,Gain*Alpha);
            const C Edge=Tint(Tone,Gain*.83*Alpha);
            Disk(At.X,At.Y,Size*1.14,Tint(Tone,Gain*.16*Alpha));
            for(int I=0;I<4;++I)
            {
                const Point Up=Point(0.,-1.).GetRotated(I*90.);
                const Point Cross(-Up.Y,Up.X);
                const Point Ray=At+Up*Size*(I%2?.94:1.46);
                Tri(At,Ray,At+(Up+Cross)*(Size*.29),Light,Edge,Light);
                Tri(At,At+(Up-Cross)*(Size*.29),Ray,Light,Light,Edge);
            }
        };
        if(B>=Near)Spark(Finish,Scale*(5.+Opening*6.),1.);
        if(!Hidden && Age<1.48 && A>=Near && Start.X>L-90. && Start.X<R+90. && Start.Y>Y0-90. && Start.Y<Y1+90.)
        {
            for(double Offset:{0.,.22})
            {
                const double Beat=(Age-Offset)/1.26;
                if(Beat<0. || Beat>=1.)continue;
                const double Rad=(9.+64.*(1.-FMath::Square(1.-Beat)))*Scale;
                Arc(Start.X,Start.Y,Rad,Tint(Tone,Gain*(1.-Beat)),0,1,4.-2.*Beat);
                Arc(Start.X,Start.Y,Rad-3.,Tint(Paper,Gain*.75*(1.-Beat)),0,1,1.5);
            }
            Spark(Start,Scale*(5.+15.*(1.-Age/1.48)),1.-Age/1.48);
        }
        if(Opening>0.)for(int N=0;N<5;++N)
        {
            const double At=(Age-.075*N)/1.24;
            if(At<=0. || At>=1.)continue;
            const double Pos=At*At;
            if(Pos<Low || Pos>High)continue;
            Spark(Start+Span*Pos+Side*(sin(At*9.+N*2.)*12.),5.*Scale,Opening*sin(At*UE_DOUBLE_PI));
        }
    }
}
}
