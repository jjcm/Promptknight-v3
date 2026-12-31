#include "NightEvents.h"
#include "NightExpressArt.h"
#include "NightIsland.h"
#include "NightMountainLines.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightAtlas.h"
#include "ReefGeometry.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace NightRail
{
using namespace Reef;
#include "NightViaduct.inl"
constexpr int N=UE_ARRAY_COUNT(Rail),Stations=UE_ARRAY_COUNT(Stops);
constexpr double Spacing=1860.,Dwell=12.,Top=1930.,Ramp=5.0;
static V Node(int I)
{
    const int K=(I+N)%N;
    return V(Rail[K][0],Rail[K][1],Rail[K][2]);
}
struct FTrack
{
    double CM[N+1]{},When[Stations+1]{},Zero=0;
    FTrack()
    {
        for(int I=0;I<N;++I)CM[I+1]=CM[I]+V::Distance(Node(I),Node(I+1));
        Zero=CM[Stops[0]];
        for(int I=0;I<Stations;++I)
        {
            const double Run=(I+1==Stations?CM[N]+Zero:CM[Stops[I+1]])-CM[Stops[I]];
            check(Run>Ramp*Top);
            When[I+1]=When[I]+Dwell+Ramp+Run/Top;
        }
    }
    // The same time sample advances every car. Integrating distance in a
    // local tick on each coach would pull couplers apart after a hitch.
    double Distance(int32 Seed,double Sec,float& Speed) const
    {
        const double T=FMath::Fmod(Sec+When[(uint32(Seed)>>3)%Stations],When[Stations]);
        int I=0;
        while(I<Stations-1 && T>=When[I+1])++I;
        const double U=FMath::Max(T-When[I]-Dwell,0.);
        const double Tail=FMath::Max(When[I+1]-T,0.);
        const double Brake=FMath::Max(Ramp-Tail,0.);
        const double Travel=(U<Ramp?.5*U*U/Ramp:U-.5*Ramp)-.5*Brake*Brake/Ramp;
        Speed=Top*FMath::Min3(1.,U/Ramp,Tail/Ramp);
        return CM[Stops[I]]+Travel*Top;
    }
    V Sample(double Travel) const
    {
        const double Q=FMath::Fmod(Travel+CM[N],CM[N]);
        int A=0,B=N;
        while(A+1<B)
        {
            const int Mid=(A+B)/2;
            if(CM[Mid]<=Q)A=Mid;
            else B=Mid;
        }
        const double T=(Q-CM[A])/(CM[A+1]-CM[A]);
        return FMath::CubicInterp(Node(A),(Node(A+1)-Node(A-1))*.5,Node(A+1),(Node(A+2)-Node(A))*.5,T);
    }
};
static const FTrack& Map()
{
    static const FTrack Value;
    return Value;
}

// How far into the snow country a node lies, from 0 to 1. The painted climate decides, as it
// does for the ground, and only where Snowcap Ridge outweighs all its neighbours together. The
// weights never add up to more than 1, so no other land can have any winter at all.
static double Cold(int I)
{
    constexpr int Snowcap=1;
    return FMath::SmoothStep(.5,.8,double(NightReach::Climate(FVector2D(Node(I))).Weight[Snowcap]));
}
// People keep the deck clear for a few lengths on either side of a platform.
static double Unswept(int I)
{
    int Least=N;
    for(const int Stop:Stops)
    {
        const int Off=FMath::Abs((I+N)%N-Stop);
        Least=FMath::Min3(Least,Off,N-Off);
    }
    return FMath::SmoothStep(2.6,4.4,double(Least));
}
// The bearing that the gusts comb the grass along, see Comb in NightGarden.cpp, and the bearing
// that the sun stands on, see ANightIsland::Atmosphere. Its light goes the opposite way, 141.
static double Gale(V P){return .43+.52*sin(P.X*.00031+1.6*sin(P.Y*.00021));}
constexpr double Noon=-39.*UE_DOUBLE_PI/180.;

// Lays the winter along one sector of deck. It takes one more length at either end, which are
// not drawn, so that the light carries on across the seams.
static void Snow(FReefMesh& M,int First,int Last,V Offset)
{
    TArray<NightExpressArt::FJoint> Line;
    double Most=0.;
    for(int I=First-1;I<=Last+1;++I)
    {
        const V Here=Node(I),Behind=(Here-Node(I-1)).GetSafeNormal(),Ahead=(Node(I+1)-Here).GetSafeNormal();
        const V Before=V(-Behind.Y,Behind.X,0.).GetSafeNormal(),After=V(-Ahead.Y,Ahead.X,0.).GetSafeNormal();
        const V Side=(Before+After).GetSafeNormal();
        const double Wind=Gale(Here);
        auto& Joint=Line.AddDefaulted_GetRef();
        Joint.At=Here-Offset;
        Joint.Side=Side/FMath::Max(.5,Side|After);
        Joint.Up=((Behind^Before)+(Ahead^After)).GetSafeNormal();
        Joint.Mile=I<0?Map().CM[I+N]-Map().CM[N]:I>N?Map().CM[I-N]+Map().CM[N]:Map().CM[I];
        Joint.Cold=Cold(I)*Unswept(I);
        Joint.Lee=Side|V(cos(Wind),sin(Wind),0.);
        Joint.Sun=Side|V(cos(Noon),sin(Noon),0.);
        Joint.Node=(I+N)%N;
        Joint.Pier=Joint.Node%6==0;
        Most=FMath::Max(Most,Joint.Cold);
    }
    if(Most>0.)NightExpressArt::Snowline(M,Line);
}
}

FTransform NightEvents::TrainPose(int32 Seed,double T,int Index,float* Speed)
{
    const auto& Route=NightRail::Map();
    float Pace=0;
    const double Where=Route.Distance(Seed,T,Pace)+(1-Index)*NightRail::Spacing;
    if(Speed)*Speed=Pace;
    const auto Front=Route.Sample(Where+560.),Rear=Route.Sample(Where-560.);
    return FTransform((Front-Rear).Rotation(),(Rear+Front)*.5);
}
void NightEvents::Chart(TArray<FVector2D>& Path,TArray<FVector2D>& Platforms)
{
    for(int I=0;I<NightRail::N;I+=5)Path.Add(FVector2D(NightRail::Node(I)));
    for(int K:NightRail::Stops)Platforms.Add(FVector2D(NightRail::Node(K)));
}
bool NightEvents::Rails(ANightIsland& Island,int& Next)
{
    using namespace NightRail;
    const bool Painted=FApp::CanEverRender() && Island.GetNetMode()!=NM_DedicatedServer;
    // One draw per ~130 m sector. Collide the spine in longer spans to
    // keep the broad phase small. Leave room at ground level for cars.
    const int First=Next;
    {
        FReefMesh M;
        [[maybe_unused]] int Dressed=0,Icy=0;
        const V Offset=Node(First);
        for(int J=First;J<FMath::Min(First+24,N);++J)
        {
            const V A=Node(J),B=Node(J+1);
            const V Delta=B-A;
            const FQuat Rot=Delta.Rotation().Quaternion();
            const auto At=[&](V Point,V Size,FPaint Paint){M.Box(A-Offset+Rot.RotateVector(Point),Size,Paint,Rot);};
            if(Painted)
            {
                const double H=.5*Delta.Size();
                At(V(H,0,-60),V(H+3,216,35),FPaint(0x394568,.56,.24));
                for(int Sign:{-1,1})
                {
                    At(V(H,Sign*203,-84),V(H+4,20,25),FPaint(0xa93d42));
                    At(V(H,Sign*222,-56),V(H+4,3,7),FPaint(0xfbb642,.32,.36,.35));
                    At(V(H,Sign*138,-8),V(H+4,9,8),FPaint(0x8aa1ad,.29,.65));
                }
                for(int K=0;K<4;++K)
                    At(V((.25+.5*K)*H,0,-21),V(18,177,6),FPaint(K%2?0x88504a:0x77403c));
            }
            if(J%3==0)
            {
                const V Last=Node(FMath::Min(J+3,N)),Leg=Last-A;
                auto* Floor=Reef::Make<UBoxComponent>(Island.Landscape);
                Floor->SetBoxExtent(V(.5*Leg.Size()+6,219,46));
                Floor->SetWorldLocationAndRotation(A+Leg*.5-V(0,0,45),Leg.Rotation());
                Floor->SetCollisionObjectType(ECC_WorldStatic);
                Floor->SetCollisionResponseToAllChannels(ECR_Block);
                Floor->SetGenerateOverlapEvents(false);
                Floor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            }
            if(J%6!=0 || NightReach::Trail(FVector2D(A))<795. || NightReach::Clearance(FVector2D(A))<970.)continue;
            const double Bottom=NightReach::Height(A.X,A.Y)-195.;
            const double Height=A.Z-100.-Bottom;
            const V Foot(A.X,A.Y,Bottom);
            const auto Yaw=FRotator(0,Delta.Rotation().Yaw,0);
            if(Painted)
            {
                FReefMesh Stone;
                NightExpressArt::Pylon(Stone,Height);
                // In the snow country the box below is filled with the rock that the pier
                // stands on. Art only: the box is the same one everywhere.
                const double Frozen=Cold(J);
                if(Frozen>.3)
                {
                    const int Plain=Stone.I.Num();
                    const double Bearing=FMath::DegreesToRadians(Yaw.Yaw);
                    NightExpressArt::FWinter Weather;
                    Weather.Cold=Frozen;
                    Weather.Gale=Gale(A)-Bearing;
                    Weather.Noon=Noon-Bearing;
                    // Drifts end where the worn edge of a road or a path begins.
                    Weather.Reach=FMath::Clamp(double(NightReach::Trail(FVector2D(A)))-530.,265.,560.);
                    Weather.Place=Foot;
                    Weather.Yaw=Bearing;
                    Weather.Soil=NightReach::Climate(FVector2D(A)).Paint;
                    Weather.Pier=J/6;
                    const FQuat Turn=Yaw.Quaternion();
                    NightExpressArt::Footing(Stone,Height,Weather,[&](double X,double Y)
                    {
                        const V Spot=Foot+Turn.RotateVector(V(X,Y,0.));
                        return ANightIsland::Height(Spot.X,Spot.Y)-Bottom;
                    });
                    Icy+=Stone.I.Num()-Plain;
                    ++Dressed;
                }
                const int Base=M.P.Num();
                for(int K=0;K<Stone.P.Num();++K)
                {
                    M.P.Add(Foot-Offset+Yaw.RotateVector(Stone.P[K]));
                    M.N.Add(Yaw.RotateVector(Stone.N[K]));
                }
                M.Colors.Append(Stone.Colors);
                M.UV.Append(Stone.UV);
                for(int K:Stone.I)M.I.Add(Base+K);
            }
            auto* Pillar=Reef::Make<UBoxComponent>(Island.Landscape);
            Pillar->SetBoxExtent(V(84,102,.5*Height));
            Pillar->SetWorldLocationAndRotation(Foot+V(0,0,.5*Height),Yaw);
            Pillar->SetCollisionObjectType(ECC_WorldStatic);
            Pillar->SetCollisionResponseToAllChannels(ECR_Block);
            Pillar->SetGenerateOverlapEvents(false);
            Pillar->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        }
        if(Painted)
        {
            const int Plain=M.I.Num();
            Snow(M,First,FMath::Min(First+24,N),Offset);
            Icy+=M.I.Num()-Plain;
#if !UE_BUILD_SHIPPING
            // The climate is only known at run time, so say where winter came to.
            if(Icy>0 && FParse::Param(FCommandLine::Get(),TEXT("NightGeometry")))
            {
                FString Where;
                for(int J=First;J<FMath::Min(First+24,N);++J)if(Cold(J)>0.)Where.Appendf(TEXT(" %d"),J);
                UE_LOG(LogTemp,Display,TEXT("Night viaduct sector %d: snow at nodes%s. %d piers on rock, %d of %d triangles are winter"),
                    First,*Where,Dressed,Icy/3,M.I.Num()/3);
            }
#endif
            auto* Visible=M.Render(Island.Landscape);
            Visible->SetRelativeLocation(Offset);
            Visible->SetCullDistance(143000.f);
        }
    }
    Next+=24;
    return Next>=N;
}
bool NightExcursion::Railroad(ANightMode& Host,int& Next)
{
    using namespace NightRail;
    const int32 Seed=Host.Match->Seed;
    // Each train car or station is one unit of the host's warmup work.
    if(Next<4)
    {
        const int I=Next++;
        if(auto* Car=ANightEvent::Spawn(Host,ENightEvent::Coach,NightEvents::TrainPose(Seed,0.,I),I))
            if(I)Car->Stow(Host,V(I==2?0:-435,0,103));
        return false;
    }
    if(Next<4+Stations)
    {
        const int I=Next++-4;
        const double Stop=Map().CM[Stops[I]];
        const V Mid=Map().Sample(Stop);
        const FRotator Dir=(Map().Sample(Stop+430.)-Map().Sample(Stop-430.)).Rotation();
        const int Side=I%2?1:-1;
        const V Seat=Mid+Dir.RotateVector(V(0,548.*Side,100.));
        const FQuat Rot=Dir.Quaternion()*(Side>0?FQuat::Identity:FQuat(V::UpVector,PI));
        const FTransform Base(Rot,Seat);
        ANightEvent::Spawn(Host,ENightEvent::Station,Base,I);
        // Provide two ways on: land from the glider or ride up the cable.
        // Survey the entire approach so an uphill stop can't bury the lift.
        const V Landing=Base.TransformPosition(V(-560.,180.,0.));
        FRandomStream Finder(15821+I);
        for(int K=0;K<35;++K)
        {
            const double D=Finder.FRandRange(3650,6900);
            const double X=Finder.FRandRange(-3650,3650);
            const V Probe=Base.TransformPosition(V(X,D,0));
            V Lower=ANightIsland::At(Probe.X,Probe.Y);
            if(Lower.Z<120. || Landing.Z-Lower.Z<635. ||
                NightReach::Trail(FVector2D(Lower))<540 || NightReach::Clearance(FVector2D(Lower))<485 ||
                !Host.Match->Island->Room(Lower,159))continue;
            if(Host.GetWorld()->LineTraceTestByChannel(Lower+V(0,0,160),Landing+V(0,0,160),ECC_Visibility))continue;
            ANightEvent::Spawn(Host,ENightEvent::Cable,FTransform(FRotator(0.,(Landing-Lower).Rotation().Yaw,0.),Lower),I,Landing);
            break;
        }
    }
    else
    {
        // Group these light fixtures during island warmup. Each owns both
        // boarding points. Both clients and bots use the same event.
        static_assert(Stations==NightLines::Stations);
        const int Amount=FMath::Min(4,4+NightLines::Total-Next);
        NightLines::Place(Host,Next-4-Stations,Amount);
        Next+=Amount;
    }
    return Next>=4+NightLines::Total;
}
void NightLines::Place(ANightMode& Host,int First,int Amount)
{
    for(int I=First;I<First+Amount;++I)
    {
        const auto& Line=Routes[I];
        const FVector Lower=ANightIsland::At(Line.AX,Line.AY);
        // Hang the sheave out beyond the cliff. A short walkable landing
        // takes the rider the rest of the way to the flat part of the bench.
        const FVector Shore=ANightIsland::At(Line.BX,Line.BY,21.);
        const FVector Upper=Shore+(Lower-Shore).GetSafeNormal2D()*double(Line.Deck);
        const FRotator Facing(0.,(Upper-Lower).Rotation().Yaw,0.);
        ANightEvent::Spawn(Host,ENightEvent::Cable,FTransform(Facing,Lower),Stations+I,Upper);
    }
}
void ANightEvent::Coach()
{
    using namespace Reef;
    Block(V(0,0,67),V(900,230,33));
    if(Number!=2)
    {
        Block(V(0,0,435),V(820,230,15));
        if(!Number)Block(V(0,0,260),V(820,220,160));
        else for(int X:{-1,1})for(int Y:{-1,1})
        {
            Block(V(X*500,Y*215,147),V(320,15,47));
            Block(V(X*500,Y*217,384),V(320,13,36));
            for(int J:{197,803})Block(V(X*J,Y*216,271),V(17,14,77));
            if(Number==1)Block(V(X*500,Y*216,271),V(30,14,77));
            for(int J:{Number==1?342:405,Number==1?658:595})Block(V(X*J,Y*220,271),V(3,3,77));
        }
    }
    else for(int Side:{-1,1})Block(V(580*Side,-35,187.5),V(165,155,87.5));
    if(!LocalArt())return;
    FReefMesh M,Gear;
    NightExpressArt::Coach(M,Number);
    NightExpressArt::RunningGear(Gear);
    Draw(M);
    for(int Side:{-1,1})Draw(Gear)->SetRelativeLocation(V(Side*560,0,0));
}
void ANightEvent::Station()
{
    using namespace Reef;
    Block(V(0,0,-28),V(1140,296,28));
    for(int Side:{-1,1})Block(V(990*Side,234,153),V(14,14,153));
    if(!LocalArt())return;
    FReefMesh M;
    const FPaint Cedar(0x924239),Teal(0x126975,.37,.35),Gold(0xffb94e,.32,.57),Cream(0xffedbf,.72,.06,.16);
    M.Box(V(0,0,-32),V(1140,296,24),Teal);
    for(int I=-22;I<=22;++I)
        M.Box(V(I*50,0,-4),V(24.82,290,4),I%3?Cedar:FPaint(0x9e4c3b));
    for(int Side:{-1,1})
    {
        M.Box(V(0,288*Side,-2),V(1140,8,3),Gold);
        M.Box(V(0,296*Side,-20),V(1140,3,6),Cream);
        const V Post(990*Side,234,0);
        M.Rod(Post,Post+V(0,0,346),13,Teal,10);
        M.Drum(Post+V(0,0,39),21,74,Teal,10);
        for(double Z:{42.,83.,281.,334.})M.Drum(Post+V(0,0,Z),22,7,Gold,12);
        M.Globe(Post+V(0,0,321),V(29,29,37),FPaint(0xffe89c,.3,0,1.65),14);
        M.Lathe(Post,347,371,42,7,Teal,12);
        M.Globe(Post+V(0,0,371),V(9),Gold,9);
        for(int I=0;I<5;++I)
        {
            M.Box(V(Side*(93+I*210),-244,1),V(74,6,1.1),Cream);
            M.Rod(V(174*Side,I*113.-207,-73),V(180*Side,-525,-225),14,Teal);
        }
        for(int K=0;K<3;++K)
        {
            const auto A=V(Side*(866+K*56),-31,1);
            M.Box(A,V(16,61,1),Gold,FQuat(V::UpVector,-.4*Side));
        }
    }
    // The platform is cantilevered back to the main viaduct.
    for(int X:{-980,-460,460,980})
    {
        M.Box(V(X,-247,-91),V(21,518,36),Teal);
        M.Rod(V(X,206,-113),V(X,-538,-260),22,Teal);
        M.Box(V(X,239,-74),V(23,39,18),Gold);
    }
    Draw(M);
}
