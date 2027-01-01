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
Reef::FReefMesh& FNightBuild::Ribbon(int Id,ENightOverlay Surface)
{
    auto& Panel=Site.Architecture.Panels[Id];
    check(!Panel.Cloth || Panel.Overlay==Surface);
    if(!Panel.Cloth)
    {
        Panel.Overlay=Surface;
        Panel.Cloth=MakeUnique<Reef::FReefMesh>();
    }
    return *Panel.Cloth;
}
void FNightBuild::PoolSurface(int Id,V Center,FVector2D Half,bool Round)
{
    check(!Site.Architecture.Panels[Id].Cloth && Half.GetMin()>0. && Half.GetMax()<=510.);
    auto& Sheet=Ribbon(Id,ENightOverlay::Basin);
    // One uniform layout per panel, shared material and sky on the island.
    // Basin.ush interprets UV0 as a signed coordinate relative to the rim.
    const V Axis=Heading.GetAxisX();
    const double TurnAngle=atan2(Axis.Y,Axis.X)/UE_DOUBLE_TWO_PI;
    const FLinearColor Layout(Half.X/510.,Half.Y/510.,Round?1.f:0.f,TurnAngle<0.?1.+TurnAngle:TurnAngle);
    auto Point=[&](double X,double Y)
    {
        Sheet.Vertex(At(Center+V(Half.X*X,Half.Y*Y,0.)),V::UpVector,Ink(Layout,X,Y));
    };
    if(Round)
    {
        Point(0.,0.);
        for(int I=0;I<48;++I)
        {
            const double Angle=UE_DOUBLE_TWO_PI*I/48.;
            Point(cos(Angle),sin(Angle));
            Sheet.Tri(0,1+(I+1)%48,1+I);
        }
    }
    else
    {
        Point(-1.,-1.);Point(1.,-1.);Point(1.,1.);Point(-1.,1.);
        Sheet.Tri(0,2,1);Sheet.Tri(0,3,2);
    }
}
void FNightBuild::Hang(int Id,FNightArchitecture::ETrim Kind,V Local,V Facing,double Width,double Height)
{
    if(!FApp::CanEverRender())return;
    auto& A=Site.Architecture;
    const V Pin=At(Local);
    const int I=A.Trim.Add({Kind,Id,Pin,Heading.RotateVector(Facing),Width,Height});
    A.TrimCells.FindOrAdd(FNightArchitecture::LampCell(Pin)).Add(I);
}
void FNightBuild::Vent(int Id,V LocalMouth,float Size)
{
    if(FApp::CanEverRender())Site.Architecture.Vents.Add({Id,At(LocalMouth),Size});
}
void FNightBuild::Kindle(int Id,V WorldCenter,double Radius,uint32 Hue)
{
    auto& A=Site.Architecture;
    const int Index=A.Lamps.Add({Id,WorldCenter,float(Radius),Hue});
    A.LampCells.FindOrAdd(FNightArchitecture::LampCell(WorldCenter)).Add(Index);
}
void FNightBuild::Coals(int Id,V Bed,double Radius,bool Compact)
{
    if(!FApp::CanEverRender())return;
    // Dark crowns interrupt the hot bed. Only the crevices and an
    // occasional broken edge glow. Bake into the bowl's existing section.
    auto& M=Art(Id);
    FRandomStream Rand{int32(GetTypeHash(Bed))};
    const Ink Ash[]={Ink(0x42282b,.9f),Ink(0x291d28,.93f),Ink(0x73342d,.86f,.0f,.16f),
                     Ink(0x542423,.91f,.0f,.09f),Ink(0x863627,.90f,.0f,.23f)};
    // A small firepit has just 56 triangles for the whole bed. Open
    // undersides disappear inside the coals. Larger iron braziers get a
    // second, tapered ring with a broken rim instead of round pebbles.
    for(int K=0;K<2;++K)
    {
        const int Count=Compact?(K?3:11):(K?7:15);
        const double Offset=Rand.FRandRange(0.f,6.28f);
        for(int I=0;I<Count;++I)
        {
            const double A=Offset+(I+Rand.FRandRange(-.125f,.125f))*UE_DOUBLE_TWO_PI/Count;
            const V D(cos(A),sin(A),0.);
            const double Ring=Compact?(K?.32:.72):(K?.44:.82);
            const V P=Bed+Radius*(D*(Ring+Rand.FRandRange(-.04f,.04f))+
                                  V::UpVector*((K?.078:.01)+Rand.FRandRange(-.016f,.024f)));
            const double R=Radius*Rand.FRandRange(.86f,1.07f)*(Compact?.272:.175);
            const int Sides=Compact?4:7;
            const Ink Soot=Ash[Rand.RandRange(0,4)];
            const Ink Cinder(0xff5724,.74f,0.f,1.29f);
            const V Top=P+R*(V::UpVector*Rand.FRandRange(.49f,.81f)+D*Rand.FRandRange(-.23f,.23f));
            const double Twist=A+Rand.FRandRange(-.4f,.4f);
            const int First=M.P.Num();
            M.Vertex(Top,V::UpVector,Soot);
            for(int L=0;L<(Compact?1:2);++L)for(int J=0;J<Sides;++J)
            {
                const double B=Twist+(J+Rand.FRandRange(-.16f,.16f))*UE_DOUBLE_TWO_PI/Sides;
                const V Dir(cos(B),sin(B),0.);
                const V Radial=Dir*1.29-D*(.29*(D|Dir));
                const double Scale=Rand.FRandRange(.84f,1.08f)*(L || Compact?1.:.68);
                const double Z=L || Compact?-.32:Rand.FRandRange(.18f,.41f);
                const V Axis=(Dir+V::UpVector*(L?.16:.82)).GetSafeNormal();
                M.Vertex(P+(Radial*Scale+V::UpVector*Z)*R,Axis,((I+J)%5==1 && (L || Compact))?Cinder:Soot);
            }
            for(int J=0;J<Sides;++J)
            {
                const int U=First+1+J,W=First+1+(J+1)%Sides;
                M.Tri(First,W,U);
                if(!Compact){M.Tri(U,W,W+Sides);M.Tri(U,W+Sides,U+Sides);}
            }
        }
    }
}
void FNightBuild::Ignite(int Id,V Bed,double Radius,double Height,double Spill,V Source)
{
    if(!FApp::CanEverRender())return;
    auto& Flame=Site.Architecture.Panels[Id].Flames;
    if(!Flame)Flame=MakeUnique<Reef::FReefMesh>();
    const float Phase=FlameVolume(*Flame,Bed,Radius,Height);
    if(Spill>0.)
    {
        Kindle(Id,Source.IsZero()?Bed+V::UpVector*(Height*.38):Source,Spill,0xff862f);
        auto& Light=Site.Architecture.Lamps.Last();
        Light.Flicker=Phase;
        Light.Rate=FMath::Lerp(1.73f,1.f,FMath::Min(float(Height*.012),1.f));
    }
}
float FNightBuild::FlameVolume(Reef::FReefMesh& Flames,V Bed,double Radius,double Height)
{
    // Only the nearest face launches a ray. Keep the bounds world-aligned
    // even in mirrored buildings so that the material needs no per-site
    // transform, instance parameters or extra vertex streams.
    const V Center=Bed+V::UpVector*(Height*.5);
    const float Phase=float(1+GetTypeHash(Center)%254)/255.f;
    const int First=Flames.P.Num();
    Flames.Box(Center,V(Radius,Radius,Height*.5),Reef::FPaint(FLinearColor::White,float(Radius),float(Height)));
    for(int I=First;I<Flames.P.Num();++I)
    {
        const V Corner=Flames.P[I]-Center;
        Flames.Colors[I]=FLinearColor(Corner.X>0.,Corner.Y>0.,Corner.Z>0.,Phase);
    }
    return Phase;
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
void FNightBuild::Pavilion(int Deck,V Toe,V Top,TArray<int> Members,TArray<int> Ramp)
{
    const FVector2D Start(At(Toe));
    const FVector2D Down=Start-FVector2D(At(Top));
    Site.Architecture.Pavilions.Add({Deck,Start,Down.GetSafeNormal(),Down.Size(),At(Toe).Z,MoveTemp(Members),MoveTemp(Ramp)});
}

bool FNightArchitecture::InRunUp(FVector2D Point,double Radius) const
{
    // Leave one wide car and a little steering room in front of the
    // ramp. Terrain still sets how far back a driver can start.
    for(const auto& Ramp:Pavilions)
    {
        const FVector2D Offset=Point-Ramp.Toe;
        const double Along=Offset|Ramp.Out;
        if(Along>=-Radius && Along<=3000.+Radius && FMath::Abs(Offset^Ramp.Out)<221.+Radius)return true;
    }
    return false;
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
