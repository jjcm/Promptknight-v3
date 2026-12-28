#include "NightStructure.h"
#include "NightLandscape.h"

int FNightArchitecture::Strength(ENightPart Type)
{
    switch(Type)
    {
    case ENightPart::Timber:return 160;
    case ENightPart::Masonry:return 260;
    case ENightPart::Glass:return 95;
    case ENightPart::Roof:return 165;
    case ENightPart::Floor:return 190;
    case ENightPart::Stair:return 175;
    case ENightPart::Prop:return 85;
    }
    return 160;
}

int FNightBuild::Panel(ENightPart Type,int Strength)
{
    auto& Parts=Site.Architecture.Panels;
    int Id=Parts.AddDefaulted();
    auto& P=Parts[Id];
    P.Type=Type;
    P.Strength=Strength>0?Strength:FNightArchitecture::Strength(Type);
    P.Paint=MakeUnique<Reef::FReefMesh>();
    return Id;
}
int FNightBuild::Paving(bool Bedrock)
{
    // A pond skin or path stone touching terrain has no independent body.
    const int Id=Panel(ENightPart::Masonry);
    Site.Architecture.Panels[Id].Paving=true;
    Site.Architecture.Panels[Id].Bedrock=Bedrock;
    return Id;
}
Reef::FReefMesh& FNightBuild::Art(int Id)
{
    return *Site.Architecture.Panels[Id].Paint;
}
Reef::FReefMesh& FNightBuild::Ribbon(int Id)
{
    auto& Cloth=Site.Architecture.Panels[Id].Cloth;
    if(!Cloth)Cloth=MakeUnique<Reef::FReefMesh>();
    return *Cloth;
}
void FNightBuild::Kindle(int Id,V WorldCenter,double Radius,uint32 Hue)
{
    auto& A=Site.Architecture;
    const int Index=A.Lamps.Add({Id,WorldCenter,float(Radius),Hue});
    A.LampCells.FindOrAdd(FNightArchitecture::LampCell(WorldCenter)).Add(Index);
}
void FNightBuild::WorldWick(int Id,V WorldCenter,double Radius,uint32 Hue,int Sides)
{
    ShoalArt::FPort Port;
    Port.Shell=MoveTemp(Art(Id));
    Port.Wick(WorldCenter,Radius,Hue,Sides);
    Kindle(Id,WorldCenter,Radius,Hue);
    Art(Id)=MoveTemp(Port.Shell);
}
void FNightBuild::Block(int Id,V Center,V Half,FQuat R)
{
    auto& P=Site.Architecture.Panels[Id];
    P.Boxes.Add(Site.Obstacles.Num());
    Site.Obstacles.Add({At(Center),Half,Turn(R),Id});
}
void FNightBuild::Box(int Id,V Center,V Half,Ink Paint,FQuat R)
{
    Art(Id).Box(At(Center),Half,Paint,Turn(R));
}
void FNightBuild::Solid(int Id,V Center,V Half,Ink Paint,FQuat R)
{
    Box(Id,Center,Half,Paint,R);
    Block(Id,Center,Half,R);
}
void FNightBuild::Rod(int Id,V Start,V End,double Radius,Ink Paint,int Sides)
{
    Art(Id).Rod(At(Start),At(End),Radius,Paint,Sides);
}
int FNightBuild::Tether(int First,int Second)
{
    check(First!=Second);
    const int Id=Panel(ENightPart::Prop);
    Site.Architecture.Panels[Id].NeedsBoth=true;
    RestOn(Id,First);
    RestOn(Id,Second);
    return Id;
}
void FNightBuild::RestOn(int Id,int Support)
{
    auto& Parts=Site.Architecture.Panels;
    check(Id!=Support && Parts.IsValidIndex(Support));
    Parts[Id].Supports.AddUnique(Support);
}
void FNightBuild::Chest(V Foot,double Yaw,int SupportingFloor,FName Wing)
{
    Site.Architecture.Rooms.Add({At(Foot),Turn(FQuat(V::UpVector,Yaw)),SupportingFloor,false,Wing});
}
void FNightBuild::Walk(TArray<V> Feet)
{
    for(auto& P:Feet)P=At(P);
    Site.Architecture.Walks.Add(MoveTemp(Feet));
}
int FNightBuild::Stairs(V Start,double Yaw,double Run,double Rise,double Width,Ink Treads,Ink Stringer)
{
    check(Run>0. && Rise>0. && Run>Rise && Width>=140.);
    const int Id=Panel(ENightPart::Stair);
    const int Count=FMath::Max(2,FMath::CeilToInt(Rise/17.));
    FQuat R(V::UpVector,Yaw);
    auto Mark=[&](double U,double Y,double Up){return Start+R.RotateVector(V(U*Run,Y,U*Rise+Up));};
    const double Angle=atan2(Rise,Run);
    FQuat Incline=R*FQuat(V::RightVector,-Angle);
    const double Along=FMath::Sqrt(Run*Run+Rise*Rise);
    const V Mid=Mark(.5,0.,0.)-Incline.GetAxisZ()*9.;
    Solid(Id,Mid,V(Along*.5,Width*.5,9),Stringer,Incline);
    for(int K=0;K<Count;++K)
    {
        const double U=(K+.5)/Count;
        Box(Id,Mark(U,0.,-1.),V(Run*.5/Count+.2,Width*.5,Rise*.5/Count+1.),Treads,R);
    }
    for(int Sign:{-1,1})
        Box(Id,Mid+R.GetAxisY()*(Sign*(Width*.5-4.)),V(Along*.5,5.,15.),Stringer,Incline);
    return Id;
}
