#include "NightBrushLife.h"
#include "NightIsland.h"
#include "NightAtlas.h"
#include "Engine/World.h"

namespace ShoalArt
{
namespace Burrow
{
using namespace Reef;
struct FBody
{
    FReefMesh Fur;
    int Limbs[7]{};
    // One small articulated model per region is shared by every local
    // animal. Poses move vertices in fixed index ranges, never repack UVs.
    void Build(int Region,bool Hare)
    {
        static const uint32 Colors[]={0xce5c32,0xfff5e8,0xdf9472,0xc35422,0xf5be7b,0xd7a45e,0xb2abd3,0x56435c};
        const FPaint Coat(Colors[Region],.9),Bib(0xffefcf,.85),Sock(Region==1?0x9784ac:0x332439,.85),
            Eye(0x211934,.26),Rose(0xe57b6c,.74),Spark(0xfffbe2,.31,.12,.19);
        auto& M=Fur;
        const double H=Hare?18:29;
        M.Globe(V(-4,0,H),V(Hare?20:31,13,15),Coat,12);
        M.Globe(V(13,0,H-4),V(13,11,12),Bib,10);
        Limbs[0]=M.P.Num();
        if(Hare)M.Globe(V(-23,0,H+2),V(8),Bib,8);
        else
        {
            M.Globe(V(-43,0,H+6),V(25,10,11),Coat,11,FRotator(-18,0,0).Quaternion());
            M.Globe(V(-62,0,H+14),V(14,9.6,9.6),Bib,10,FRotator(-29,0,0).Quaternion());
        }
        Limbs[1]=M.P.Num();
        M.Globe(V(22,0,H+15),V(15,14,14),Coat,13);
        M.Globe(V(Hare?32:35,0,H+11),V(Hare?7:10,9,7),Bib,10);
        M.Globe(V(Hare?38:44,0,H+13),V(2.9,3.6,2.2),Hare?Rose:Eye,8);
        for(int S:{-1,1})
        {
            V E(31,S*10.1,H+18);
            M.Globe(E,V(3.7),Eye,9);
            M.Globe(E+V(2.4,S*1.6,1.8),V(1.2),Spark,6);
            if(Hare)
            {
                const FQuat Lean=FRotator(-S*15.-25,0,-S*9.).Quaternion();
                const V At(18,S*5.,H+26);
                M.Globe(At+Lean.GetAxisZ()*11,V(4.5,4.1,17.),Coat,8,Lean);
                M.Globe(At+Lean.GetAxisZ()*12+Lean.GetAxisX()*3,V(2,2.6,13.5),Rose,8,Lean);
            }
            else
            {
                const V At(18,S*9,H+23);
                const double Top=Region==4?26.:16.;
                M.Lathe(At,-1.,Top,8.,0.,Sock,6);
                M.Lathe(At+V(2,0,0),-.5,Top*.86,7.1,0.,Coat,6);
                M.Lathe(At+V(5,0,1),0,Top*.56,4,0,Rose,6);
            }
        }
        for(int I=0;I<4;++I)
        {
            Limbs[2+I]=M.P.Num();
            const V Base=Hip(I,Hare);
            M.Globe(Base-V(0,0,H*.26),V((I>1?8.:5.),5.,H*.37),Coat,8);
            const V Toe(Base.X+2,Base.Y,3.7);
            M.Rod(Base-V(0,0,H*.43),Toe,3.8,Hare?Bib:Sock,7);
            M.Globe(Toe,V(Hare?8.:6.,4.8,3.8),Hare?Bib:Sock,8);
        }
        Limbs[6]=M.P.Num();
    }
    static V Hip(int I,bool Hare)
    {
        return V(I>1?(Hare?-13:-21):Hare?11:17,I%2?8:-8,Hare?18:29);
    }
};
static const FBody& Body(int Region,bool Hare)
{
    static FBody Library[8][2];
    auto& Profile=Library[Region][Hare?1:0];
    if(Profile.Fur.P.IsEmpty())Profile.Build(Region,Hare);
    return Profile;
}
}
void FBrushLife::FAnimal::Settle(USceneComponent* Parent,FVector Ground,int Cell,int Biome,FRandomStream& R)
{
    Patch=Cell;
    Region=Biome;
    Hare=Region==1 || Region==5 || (Region==2 && R.FRand()<.61f);
    Home=Position=Ground;
    Life=Anim=Footfall=Stride=Fright=0;
    Clock=R.FRandRange(0.f,31.f);
    Heading=FRotator(0,R.FRand()*360,0).Vector();
    const auto& M=Burrow::Body(Region,Hare).Fur;
    if(!Skin.IsValid())Skin=M.Render(Parent);
    else M.Section(Skin.Get(),0,TEXT("Enamel"));
    Skin->SetWorldLocation(Position-FVector(0,0,110.));
    Skin->SetVisibility(true);
    Skin->SetCullDistance(5700.f);
}
void FBrushLife::FAnimal::Present(ANightIsland& Land,FVector Camera,FVector Approach,float Dt)
{
    using V=FVector;
    Life+=Dt;
    Clock+=Dt;
    Fright=FMath::Max(0.f,Fright-Dt);
    auto* Model=Skin.Get();
    const double Proximity=V::DistSquared(Approach,Position);
    if(Proximity<FMath::Square(821.))
    {
        Fright=2.16f;
        Away=(Position-Approach).GetSafeNormal2D().RotateAngleAxis(18.*sin(Patch),V::UpVector);
    }
    const float Pace=Fright>0.f?(Hare?590.f:745.f):sin(.93*Clock)>.43?64.f:0.f;
    const V Toward=Fright>0?Away:V::DistSquared(Home,Position)>840.*840.?(Home-Position).GetSafeNormal2D():
        V(cos(Clock*.30),sin(Clock*.30),0.);
    Heading=Heading.RotateAngleAxis(FMath::Clamp(FMath::FindDeltaAngleDegrees(Heading.Rotation().Yaw,Toward.Rotation().Yaw),
        -220.*Dt,220.*Dt),V::UpVector);
    if(Pace>0.f)
    {
        Stride=FMath::FInterpTo(Stride,Pace,Dt,8.);
        V Next=Position+Heading*Dt*Stride;
        Next.Z=Land.Height(Next.X,Next.Y);
        if(Land.Room(Next,35) && NightReach::Clearance(FVector2D(Next))>41 && FMath::Abs(Next.Z-Position.Z)<29)
        {
            Position=Next;
            Footfall+=Dt*(Hare?6.1:5.4)*FMath::Sqrt(Stride*.032);
        }
        else
        {
            Heading=Heading.RotateAngleAxis(62.,V::UpVector);
            Away=Heading;
            Stride*=.5f;
        }
    }
    else Stride=FMath::FInterpTo(Stride,0.f,Dt,10.f);
    const double Run=FMath::Clamp(Stride*.0035,0.,1.);
    const double Swing=sin(Footfall)*Run;
    const double Bounce=Hare?FMath::Max(0.,Swing)*29.:FMath::Abs(Swing)*6.;
    const double Distance=V::Dist(Camera,Position);
    const double Hide=FMath::Max(FMath::SmoothStep(4110.,5280.,Distance),1.-FMath::SmoothStep(0.,.37,double(Life)));
    const auto Up=Land.Normal(Position.X,Position.Y);
    Model->SetWorldLocationAndRotation(Position+V(0,0,Bounce+1.-Hide*95.),FRotationMatrix::MakeFromZX(Up,Heading).ToQuat());
    if((Anim-=Dt)>0.f || Hide>.99 || !Model->WasRecentlyRendered(.35f))return;
    Anim=Distance<2100.?1.f/45:1.f/20;
    const auto& Body=Burrow::Body(Region,Hare);
    TArray<V> Points=Body.Fur.P,Normals=Body.Fur.N;
    auto Bend=[&](int Piece,V Pivot,FQuat R)
    {
        for(int I=Body.Limbs[Piece];I<Body.Limbs[Piece+1];++I)
        {
            Points[I]=Pivot+R.RotateVector(Points[I]-Pivot);
            Normals[I]=R.RotateVector(Normals[I]);
        }
    };
    const double H=Hare?18:29;
    Bend(0,V(-20,0,H),FRotator(11.*Swing,24*sin(Clock*4),0.).Quaternion());
    Bend(1,V(15,0,H+7),FRotator(7.*cos(Clock*5)-8.*Swing,16.*sin(.93*Clock)*(1.-Run),4.*sin(Clock*1.7)).Quaternion());
    for(int I=0;I<4;++I)
    {
        const double Step=Hare?(I>1?1.:-1.):I==1 || I==2?1.:-1.;
        Bend(I+2,Burrow::FBody::Hip(I,Hare),FQuat(V::RightVector,.63*Swing*Step));
    }
    Model->UpdateMeshSection_LinearColor(0,Points,Normals,{},{},{},false);
}

bool FBrushLife::Wander(ANightIsland& Land,FVector Eye,FVector Sound,FVector Threat,float Dt,bool Cut)
{
    using V=FVector;
    const bool InAir=Eye.Z-Land.Height(Eye.X,Eye.Y)>2610.;
    if(Cut || InAir)
    {
        for(auto& Animal:Animals)
        {
            Animal.Patch=INDEX_NONE;
            if(Animal.Skin.IsValid())Animal.Skin->SetVisibility(false);
        }
        Search=0.;
        if(InAir)return false;
    }
    bool Scattered=false;
    if((Search-=Dt)<=0.)
    {
        Search=.39;
        // Fixed patches, shared land survey, local visual reactions. Keep this
        // separate from loot, match RNG, net relevance and bullet queries.
        const FIntPoint Cell(FMath::FloorToInt(Eye.X/3130.),FMath::FloorToInt(Eye.Y/3130.));
        for(int I=-1;I<=1;++I)for(int J=-1;J<=1;++J)
        {
            const FIntPoint Key=Cell+FIntPoint(I,J);
            const int Code=(((Key.X+192)*512+Key.Y+192)*71)^31793;
            FAnimal* Free=nullptr;
            bool Occupied=false;
            for(auto& Animal:Animals)
            {
                if(Animal.Patch==Code)Occupied=true;
                if(Animal.Patch==INDEX_NONE && !Free)Free=&Animal;
            }
            if(!Free || Occupied)continue;
            FRandomStream R(Code);
            if(R.FRand()<.35f)continue;
            const auto XY=FVector2D(Key)+FVector2D(R.FRandRange(.11,.89),R.FRandRange(.11,.89));
            const auto P=Land.At(XY.X*3130.,XY.Y*3130.);
            if(V::DistSquared(Eye,P)>FMath::Square(5050.) || NightReach::Trail(FVector2D(P))<400 ||
               NightReach::Clearance(FVector2D(P))<175 || !Land.Room(P,62))continue;
            Free->Settle(Land.Landscape,P,Code,NightReach::Climate(FVector2D(P)).Region(),R);
            break;
        }
    }
    for(auto& Animal:Animals)
    {
        if(Animal.Patch==INDEX_NONE || !Animal.Skin.IsValid())continue;
        if(V::DistSquared(Eye,Animal.Position)>FMath::Square(5320.))
        {
            Animal.Skin->SetVisibility(false);
            Animal.Patch=INDEX_NONE;
            continue;
        }
        if(V::DistSquared(Sound,Animal.Position)<FMath::Square(3150.))
        {
            Scattered|=Animal.Fright<=0.;
            Animal.Fright=2.8f;
            Animal.Away=(Animal.Position-Sound).GetSafeNormal2D().RotateAngleAxis(12*sin(Animal.Patch),V::UpVector);
        }
        Animal.Present(Land,Eye,Threat,Dt);
    }
    return Scattered;
}
void FBrushLife::Clear()
{
    for(auto& Animal:Animals)if(Animal.Skin.IsValid())Animal.Skin->DestroyComponent();
}
}
