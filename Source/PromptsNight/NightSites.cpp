#include "NightEvents.h"
#include "NightFormation.h"
#include "NightAtlas.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "ReefGeometry.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace NightExcursion
{
namespace Survey
{
    struct FSite {int Biome,X,Y; double Yaw;};
    #include "NightSites.inl"
    static bool Clear(ANightMode& Host,FVector Center,FQuat R,FVector Size)
    {
        const FCollisionQueryParams Params(SCENE_QUERY_STAT(NightWaystation),false);
        // This box lies above the surveyed terrain. It also sees real trees
        // and placed structures that are missing from the height map.
        return !Host.GetWorld()->OverlapBlockingTestByChannel(Center,R,ECC_Visibility,FCollisionShape::MakeBox(Size),Params);
    }
    static FVector Ground(FVector P)
    {
        return ANightIsland::At(P.X,P.Y);
    }
    static void PlaceStation(ANightMode& Host,const FTransform& Base,int N)
    {
        using K=ENightEvent;
        auto Add=[&](K Kind,FVector Offset)
        {
            return ANightEvent::Spawn(Host,Kind,FTransform(Base.GetRotation(),Base.TransformPosition(Offset)),N);
        };
        auto* Shop=Add(K::Garage,FVector::ZeroVector);
        if(Shop)Shop->Stow(Host,FVector(292.,236.,7),false);
        Add(K::Door,FVector(611,0,0));
        for(int Side:{-1,1})
        {
            Add(K::Window,FVector(0,Side*340,99));
            const auto Drum=Ground(Base.TransformPosition(FVector(321.,Side*459.,0)));
            ANightEvent::Spawn(Host,K::Barrel,FTransform(Base.GetRotation(),Drum),N);
        }
        const auto Out=Ground(Base.TransformPosition(FVector(-410,654.,0)));
        if(Host.Match->Island->Room(Out,168))ANightEvent::Spawn(Host,K::Pad,FTransform(Base.GetRotation(),Out),N);
    }
}
bool Towns(ANightMode& Host,FNightFormation& Plan)
{
    using namespace Survey;
    using namespace Reef;
    auto& Shops=Plan.Shops;
    auto& Taken=Plan.Shelters;
    while(Plan.NextShop<UE_ARRAY_COUNT(Garages))
    {
        const auto& Site=Garages[Plan.NextShop++];
        const int Bit=1<<Site.Biome;
        if(Taken&Bit)continue;
        const auto P=ANightIsland::At(Site.X,Site.Y);
        const auto Q=FRotator(0.,Site.Yaw,0).Quaternion();
        if(!Host.Match->Island->Room(P,428) || !Clear(Host,P+V(0,0,306),Q,V(719,474,220)))continue;
        bool Close=false;
        for(auto At:Shops)if(V::DistSquared(At,P)<15100.*15100.)Close=true;
        if(Close)continue;
        // Set the concrete slab just above the highest terrain triangle.
        // A short apron at either end removes the hard kerb for vehicles.
        double Z=P.Z;
        for(int I=-5;I<=5;++I)for(int J=-3;J<=3;++J)
            Z=FMath::Max(Z,Ground(P+Q.RotateVector(V(I*124.,J*118.,0))).Z);
        PlaceStation(Host,FTransform(Q,V(P.X,P.Y,Z+5.)),Site.Biome);
        Shops.Add(P);
        Taken|=Bit;
        return false;
    }
    return true;
}
bool Bridges(ANightMode& Host,FNightFormation& Plan)
{
    using namespace Survey;
    using namespace Reef;
    auto& Bridged=Plan.Bridges;
    while(Plan.NextBridge<UE_ARRAY_COUNT(Spans))
    {
        const auto& Site=Spans[Plan.NextBridge++];
        const int Bit=1<<Site.Biome;
        if(Bridged&Bit)continue;
        const auto P=V(Site.X,Site.Y,0);
        const auto Gap=FRotator(0.,Site.Yaw,0.).Vector()*2375.;
        const V A=Ground(P-Gap),B=Ground(P+Gap);
        const V Center=.5*(A+B)+V(0,0,14);
        const FQuat Q=(B-A).Rotation().Quaternion();
        const double Reach=V::Distance(A,B)*.5;
        if(!Host.Match->Island->Room(A,183) || !Host.Match->Island->Room(B,183) ||
            !Clear(Host,Center+V(0,0,204),Q,V(Reach+93,210,146)))continue;
        ANightEvent::Spawn(Host,ENightEvent::Bridge,FTransform(Q,Center),Site.Biome,V(Reach,0,0));
        Bridged|=Bit;
        return false;
    }
    UE_LOG(LogTemp,Display,TEXT("Island workshop regions 0x%02x, rope crossings 0x%02x"),Plan.Shelters,Bridged);
    return true;
}

bool Caverns(ANightMode& Host,FNightFormation& Plan)
{
    using namespace Survey;
    using namespace Reef;
    auto& Taken=Plan.Caves;
    while(Plan.NextCave<UE_ARRAY_COUNT(Grottos))
    {
        const auto& Site=Grottos[Plan.NextCave++];
        const int Bit=1<<Site.Biome;
        if(Taken&Bit)continue;
        const auto P=ANightIsland::At(Site.X,Site.Y);
        const auto Q=FRotator(0,Site.Yaw,0).Quaternion();
        if(!Clear(Host,P+V(0,0,584),Q,V(1590,571,369)) || !Host.Match->Island->Room(P,325))continue;
        bool Free=true;
        for(int Sign:{-1,1})if(!Host.Match->Island->Room(Ground(P+Q.RotateVector(V(1720*Sign,0,0))),228))Free=false;
        if(!Free)continue;
        const auto Transform=FTransform(Q,P);
        const V Prize=Ground(P+Q.RotateVector(V(91,243,0)));
        if(auto* Grotto=ANightEvent::Spawn(Host,ENightEvent::Cavern,Transform,Site.Biome))
        {
            Grotto->Stow(Host,Transform.InverseTransformPosition(Prize)+V(0,0,3),false);
            for(int Side:{-1,1})
            {
                const V Out=Ground(P+Q.RotateVector(V(2043*Side,-186,0)));
                if(Host.Match->Island->Room(Out,145))
                    ANightEvent::Spawn(Host,Side<0?ENightEvent::Barrel:ENightEvent::Pad,FTransform(Q,Out),Site.Biome);
            }
            Taken|=Bit;
            return false;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Island cavern regions 0x%02x"),Taken);
    return true;
}
}
