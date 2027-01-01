#include "NightBurst.h"
#include "Performer.h"
#include "ReefGeometry.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

using namespace Reef;

void FNightBurst::Reset()
{
    Evolve(0.f,true);
    Gunfire.Reset();
    Casings.Reset();
    Parts.Reset();
    Waves.Reset();
    Shells.Reset();
    Highlights.Reset();
    Pending.Reset();
    Active=false;
}

void FNightBurst::Emit(EPart Kind,V At,V Velocity,uint32 Hue,float Size,float Duration,float Drag,float Gravity,float Delay)
{
    // Evict old effects first during a pile-up. Capacity and simulation
    // cost stay independent of the number of players still in the match.
    if(Parts.Num()>=1536)Parts.RemoveAt(0,128,EAllowShrinking::No);
    Parts.Add({At,Velocity,Random.VRand(),Dye(Hue),-Delay,Duration,Size,Drag,Gravity,
               float(Random.FRandRange(-PI,PI)),float(Random.FRandRange(-13.f,13.f)),Kind});
}

void FNightBurst::Smoke(V Point,V Motion,bool Blast)
{
    const int Count=Blast?28:2;
    for(int I=0;I<Count;++I)
    {
        const V Scatter=Random.VRand();
        const bool Flame=Blast && I<9;
        const float Radius=Blast?Random.FRandRange(87.f,167.f):Random.FRandRange(19.f,32.f);
        const V Rise=V(0.,0.,Blast?217.:97.)+Scatter*(Blast?324.:36.);
        const uint32 Soot=(I%2)?0x384155:0x1d2534;
        Emit(EPart::Smoke,Point+Scatter*(Blast?35.:6.),Motion*.25+Rise,Flame?0xff8237:Soot,
            Radius,Flame?.34f:Blast?1.43f:.83f,1.6f,-109.f,Flame?0.f:I*.006f);
    }
    if(Blast)
        for(int I=0;I<48;++I)
            Emit(EPart::Fleck,Point,Motion*.38+(Random.VRand()+V::UpVector*.44)*853.,
                I%3==1?0x536883:0xffb539,Random.FRandRange(2.f,8.f),1.17f,1.6f,1094.f);
}

void FNightBurst::Impact(UPerformer& Body,V Point,V Normal,int Buffer,int Loss,bool Broken,bool Direct,bool Shot)
{
    const V Core=Body.CenterMass();
    const V N=Normal.GetSafeNormal(SMALL_NUMBER,V::UpVector);
    const V Out=(Point-Core).GetSafeNormal(SMALL_NUMBER,N);
    auto Range=[&](float A,float B){return Random.FRandRange(A,B);};
    if(Buffer)
    {
        // The entry point can be on the far side of a player. Carry the
        // flash around a short-lived shell fitted to their current pose.
        // Keep one per wearer even under automatic fire.
        const bool Sampled=Body.PrepareSurface() && !Body.Rig->Surface.CameraSites.IsEmpty();
        if(Sampled && Shells.Num()<40)
        {
            const auto& Mesh=Body.Rig->Surface;
            FBox Box(ForceInit);
            for(uint32 Sample:Mesh.CameraSites)Box+=Body.SurfacePose.Vertex(Sample,Mesh,Body.Rig->Rest);
            if(Box.IsValid)
            {
                const V Size=Box.GetExtent();
                const double Radius=FMath::Clamp(FMath::Max(Size.X,Size.Y)*1.14+12.,40.,141.);
                FShell* Current=Shells.FindByPredicate([&](const FShell& S){return S.Skin.Get()==&Body;});
                if(!Current)Current=&Shells.AddDefaulted_GetRef();
                *Current={&Body,Box.GetCenter(),V(Radius,Radius,FMath::Clamp(Size.Z*1.13+7.,40.,145.)),0.f,Broken};
            }
        }
        if(Waves.Num()<64)Waves.Add({Point+N*1.8,N,0.f,Broken?.33f:.21f,Broken?68.f:37.f,false});
        for(int I=0;I<(Broken?24:9);++I)
        {
            const V Ray=(N*.66+Random.VRand()).GetSafeNormal();
            Emit(EPart::Dart,Point+N*2.,Ray*Range(115,390)+V(0,0,42),
                 I%3?0x40eaff:0xeeffff,Range(1.1,2.7),Range(.11,.31),3.4f,268.f);
        }
        if(Broken)
        {
            // Break off the posed shell, all the way to the tips of
            // wings or tentacles. Fractures spread from the hit point.
            for(int I=0;I<36;++I)
            {
                V Site;
                if(Sampled)
                {
                    const auto& Mesh=Body.Rig->Surface;
                    const int Pick=Mesh.CameraSites[Random.RandHelper(Mesh.CameraSites.Num())];
                    Site=Body.GetComponentTransform().TransformPosition(
                        Body.SurfacePose.Vertex(Pick,Mesh,Body.Rig->Rest));
                }
                else Site=Core+Random.VRand()*V(39,39,67);
                const V Ray=(Site-Core).GetSafeNormal(SMALL_NUMBER,N);
                const V Velocity=Ray*Range(147,318)+Random.VRand()*78.+V(0,0,Range(99,261));
                const float Delay=FMath::Min(.096f,float(V::Dist(Site,Point))*.00054f);
                Emit(EPart::Glass,Site+Ray*6.,Velocity,I%3?0x18d6ff:0x317cff,
                     Range(6.2,15.6),Range(.31,.68),1.7f,726.f,Delay);
            }
            for(int I=0;I<14;++I)
                Emit(EPart::Star,Core+Random.VRand()*51.,Random.VRand()*161.+V(0,0,128),0x89fdff,
                     Range(3,7),Range(.23,.63),2.7f,154.f,Range(.02,.19));
        }
    }
    if(!Loss)return;
    const float Force=Direct?FMath::Clamp(.86f+Loss*.009f,.9f,1.33f):.68f;
    // A small, stylised spray in the contact normal. Preserve crimson and
    // dark edges on bright snow. Environmental ticks stay close to the skin.
    const V Start=Point+(Direct?N*2.:V(0.,0.,8.));
    const int Count=Direct?FMath::Clamp(16+Loss/4,17,27):7;
    int Kept=Count;
    if(Shot && Loss>0)
    {
        // A few of the same drops become one brighter, coherent plume that
        // clears the silhouette. The per-hit total never exceeds Count.
        // Slots withheld in a pile-up stay unspent.
        const int Share=FMath::Clamp(5+Loss/15,5,8);
        Kept=Count-Share;
        constexpr int Cluster=14,Ceiling=96;
        int Live=0,Fresh=0,Aloft=0;
        double Load=0.;
        V Memory=V::ZeroVector;
        for(const FPart& Q:Parts)
        {
            if(Q.Kind!=EPart::Spatter || Q.Time>=Q.Life)continue;
            ++Aloft;
            if(V::DistSquared(Q.Start,Core)>FMath::Square(200.))continue;
            ++Live;
            const bool New=Q.Time<.05f;
            if(New)++Fresh;
            Load+=1.-.6*FMath::SmoothStep(.3,1.,double(Q.Time/Q.Life));
            Memory+=Q.Spin*(New?3.:1.);
        }
        UWorld* World=Body.GetWorld();
        APlayerController* PC=World?World->GetFirstPlayerController():nullptr;
        const bool Watched=PC && PC->PlayerCameraManager;
        bool Victim=false;
        V Sight=-N;
        double Gap=1500.,Apparent=1500.;
        if(Watched)
        {
            const V Eye=PC->PlayerCameraManager->GetCameraLocation();
            Gap=V::Dist(Eye,Point);
            Sight=(Point-Eye).GetSafeNormal(SMALL_NUMBER,-N);
            const double Fov=FMath::Clamp(double(PC->PlayerCameraManager->GetFOVAngle()),18.,100.);
            Apparent=Gap*FMath::Tan(FMath::DegreesToRadians(Fov*.5))/FMath::Tan(FMath::DegreesToRadians(41.5));
            const AActor* Wearer=Body.GetOwner();
            const AActor* Self=PC->GetPawn();
            Victim=Wearer && (Wearer==Self || Wearer==PC->GetViewTarget());
        }
        const double Open=FMath::SmoothStep(260.,720.,Apparent);
        const double Roomy=FMath::SmoothStep(320.,850.,Gap);
        const int Full=Victim?2:FMath::Max(3,int(Share*FMath::Lerp(.55,1.,Open)+.5));
        int Grant=Full;
        if(Fresh>0)
        {
            // Pellets landing together top up one shared plume.
            const int Volley=Full+(Victim?0:3);
            Grant=FMath::Clamp(FMath::Max(Full-Fresh,FMath::Min(Victim?0:2,Volley-Fresh)),0,Full);
        }
        else if(Live>0)
        {
            const double Ease=FMath::Clamp(1.-Load/Cluster,0.,1.);
            Grant=FMath::Clamp(int(Full*Ease+.5),FMath::Min(Full,Victim?1:2),Full);
        }
        Grant=FMath::Min(Grant,FMath::Max(0,(Victim?4:Cluster)-Live));
        // The round that carries through a shield always shows red with the blue.
        if(Buffer && !Victim)Grant=FMath::Max(Grant,FMath::Min(Full,4));
        // Never crowd the shared pool or trigger its eviction of other effects.
        Grant=FMath::Max(0,FMath::Min3(Grant,Ceiling-Aloft,1536-160-Count-Parts.Num()));
        if(Grant>0)
        {
            V Across=V::UpVector^Sight;
            V Lift;
            if(Across.SizeSquared()<1.e-4)Sight.FindBestAxisVectors(Across,Lift);
            Across=Across.GetSafeNormal();
            Lift=(Sight^Across).GetSafeNormal();
            // Follow the shot across the screen when seen side on. Head on,
            // kick outward from the struck side. A plumb normal has no aim.
            const V Offset=Point-Core;
            const V Travel=-N;
            const double Aimed=1.-FMath::SmoothStep(.82,.97,FMath::Abs(N.Z));
            const double FollowX=(Travel|Across)*Aimed,FollowY=(Travel|Lift)*Aimed;
            double LeanX=1.6*FollowX+FMath::Clamp((Offset|Across)/30.,-1.,1.);
            double LeanY=.85+.35*FMath::Clamp((Offset|Lift)/50.,-1.,1.)+.6*FollowY;
            if(Live>0)
            {
                const V Prior=Memory.GetSafeNormal();
                const double Hold=Fresh>0?3.:.7;
                LeanX+=(Prior|Across)*Hold;
                LeanY+=(Prior|Lift)*Hold*.4;
            }
            const double Hand=FMath::Abs(LeanX)>.1?(LeanX<0.?-1.:1.):(Random.FRand()<.5f?-1.:1.);
            const double Wide=FMath::Max(FMath::Abs(LeanX),.45);
            double Steep=FMath::Clamp(LeanY/Wide,FMath::Abs(FollowX)>.5?.25:.55,2.1);
            // Seen from behind our own shoulders, slip out sideways.
            if(Victim)Steep=FMath::Min(Steep,.5);
            const V Kick=(Across*Hand+Lift*Steep).GetSafeNormal();
            const V Bend=(Sight^Kick)*Hand;
            // Positive recedes from the lens. Only a distant, head-on hit
            // leans toward the viewer, just enough to stay proud of the skin.
            const double Facing=-(N|Sight);
            // Facing>0: struck on the visible side. Otherwise the shot comes
            // through from behind and the plume follows it a little.
            double Recede=Facing>0.?-.2*Facing:.22*Facing*Aimed;
            Recede=FMath::Lerp(FMath::Max(Recede,.3),Recede,Roomy);
            if(Victim)Recede=.45;
            V Root=Point+N*5.;
            // Carry a follow-through plume out toward the exit side.
            Root+=Kick*(1.3*FMath::Clamp(-(Kick|Offset),0.,40.));
            if(Victim)Root+=Kick*24.;
            else Root-=Sight*(8.*Roomy);
            const double Heft=FMath::Clamp((Loss-6)/54.,0.,1.);
            const double Power=(.9+.22*Heft)*(Buffer?1.08:1.)*(Victim?.85:FMath::Lerp(.75,1.,Open));
            const double Spread=Victim?.2:.36+.1*Heft;
            // Lead flecks run down the spine, lighter ones trail and flank them.
            constexpr double Lanes[]={0.,.5,-.45,.95,-.9,.18,-.2,.72};
            constexpr double Paces[]={1.,.87,.82,.68,.64,.74,.58,.6};
            constexpr uint32 Reds[]={0xff2236,0xff3a2e,0xf7182f};
            const int Skip=Fresh>0 && !Buffer?3+Fresh%2:0;
            for(int I=0;I<Grant;++I)
            {
                const int L=(I+Skip)%8;
                const bool Lead=L<3;
                const double Lane=Lanes[L]+Range(-.1f,.1f);
                const double Swing=Lane*Spread;
                const V Way=(Kick*cos(Swing)+Bend*sin(Swing)+Sight*(Recede+Range(-.07f,.07f))).GetSafeNormal();
                const double Pace=Paces[L]*Range(.94f,1.06f);
                const V Velocity=Way*(560.*Pace*Power)+V(0,0,Range(25.f,70.f));
                const V From=Root+Way*(3.+11.*Pace)+Bend*(Lane*5.);
                const float Girth=(Lead?Range(3.1f,4.f):Range(2.2f,3.1f))*float(.94+.14*Heft)*(Victim?.7f:1.f);
                const float Span=(Lead?Range(.45f,.55f):Range(.36f,.47f))*(Victim?.72f:1.f);
                Emit(EPart::Spatter,From,Velocity,Reds[(I+L)%3],Girth,Span,3.8f,760.f,Lead?0.f:Range(.012f,.045f));
                // Spin keeps the plume axis for later pellets. Roll marks our own wounds.
                FPart& Made=Parts.Last();
                Made.Spin=Kick;
                Made.Roll=Victim?1.f:0.f;
            }
        }
    }
    for(int I=0;I<Kept;++I)
    {
        V Ray=((N+Out)*.4+Random.VRand()*(I%3?.94:1.41)).GetSafeNormal();
        // A fan tangent to the surface reads against a dark torso even
        // from directly opposite the incoming shot.
        if(I%3==0)Ray=FVector::VectorPlaneProject(Ray,N).GetSafeNormal(SMALL_NUMBER,Ray);
        const V Velocity=Ray*Range(179,431)*Force+V(0,0,Range(50,164));
        Emit(EPart::Drop,Start+Random.VRand()*6.,Velocity,I%4?0xfc193d:0xb00835,
             (I%3?Range(1.7,2.9):Range(3.1,4.9))*Force,Range(.21,.42),2.58f,794.f,Range(0,.026));
    }
}

void FNightBurst::Detonate(UPerformer& Body,V Velocity,V Strike)
{
    auto* PC=Body.GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager)return;
    const V Core=Body.CenterMass();
    const double Distance=FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),Core);
    if(Distance>33000.)return;
    // Use projected size. The 22-degree scope puts a character at 140 m
    // across more pixels than an ordinary 83-degree view at 40 m.
    const double Fov=FMath::Clamp(double(PC->PlayerCameraManager->GetFOVAngle()),18.,83.);
    const double Magnified=Distance*FMath::Tan(FMath::DegreesToRadians(Fov*.5))/FMath::Tan(FMath::DegreesToRadians(41.5));
    // Components are budgeted per local view. A bot behind the camera
    // must not take the last slot from a player in the centre of the shot.
    int X=0,Y=0;
    PC->GetViewportSize(X,Y);
    bool Visible=true;
    if(Distance>390. && X>0 && Y>0)
    {
        FVector2D Pixel;
        const double Edge=FMath::Min(X*.42,97.*X/(Distance*FMath::Tan(FMath::DegreesToRadians(Fov*.5))));
        Visible=PC->ProjectWorldLocationToScreen(Core,Pixel,true) &&
            Pixel.X>=-Edge && Pixel.X<=X+Edge && Pixel.Y>=-Edge && Pixel.Y<=Y+Edge;
    }
    Pending.Add({&Body,Core,Velocity,Strike,Magnified,Visible});
}

void FNightBurst::Release(UPerformer& Body,V Core,V Velocity,V Strike,bool Near)
{
    const bool Sample=Near && Body.PrepareSurface();
    const V Carry=Velocity*.31;
    const bool Broken=Sample && Fracture(Body,Core,Carry,Strike);
    constexpr uint32 Palette[]={0x24dfff,0x45ffe1,0xffbe44,0xf868da,0x9180ff,0x71b5ff,0xfff8ca};
    auto Range=[&](float A,float B){return Random.FRandRange(A,B);};
    if(Waves.Num()<64)Waves.Add({Core,V::UpVector,Broken?-.23f:0.f,Broken?.38f:.58f,201.f,true,Broken});
    // Start at skinned vertices in the actual pose. The initial silhouette
    // carries through the first few frames for wings, arms and short legs.
    const int Samples=Broken?48:Near?136:38;
    for(int I=0;I<Samples;++I)
    {
        V Site;
        if(Sample)
        {
            const auto& Mesh=Body.Rig->Surface;
            const int J=Mesh.CameraSites.IsValidIndex(I)?int(Mesh.CameraSites[I]):Random.RandHelper(Mesh.Vertices.Num());
            Site=Body.GetComponentTransform().TransformPosition(Body.SurfacePose.Vertex(J,Mesh,Body.Rig->Rest));
        }
        else Site=Core+Random.VRand()*V(36,36,62);
        const V Ray=((Site-Core)*.021+Random.VRand()*.66).GetSafeNormal();
        const V Drift=Ray*Range(124,475)+V(0,0,Range(114,253))+Carry;
        const uint32 Hue=Palette[Random.RandHelper(UE_ARRAY_COUNT(Palette))];
        Emit(I%4?EPart::Fleck:EPart::Pearl,Site,Drift,Hue,
             I%4?Range(3.6,9.8):Range(1.6,4.4),Range(.34,1.12),Range(1.7,3.9),Range(268,623),Broken?Range(.21,.34):0.f);
    }
    // Fast tracer fan, then a slower, weightless tail of glints over the loot.
    for(int I=0;I<(Broken?26:Near?51:20);++I)
    {
        const V Ray=Random.VRand();
        const uint32 Hue=Palette[I%UE_ARRAY_COUNT(Palette)];
        Emit(EPart::Dart,Core+Ray*30.,Ray*Range(504,992)+V(0,0,173)+Carry,Hue,Range(1.7,4.3),Range(.19,.48),3.5f,385.f,Broken?Range(.19,.29):0.f);
        if(I%2)Emit(EPart::Star,Core+Ray*54.,Ray*Range(173,487)+V(0,0,Range(82,193))+Carry,Hue,Range(3,10),
                    Range(.43,1.03),3.36f,145.f,Broken?Range(.29,.51):Range(.06,.32));
    }
}

void FNightBurst::Shine(const USceneComponent& Gun,FVector Tip,bool Pickup)
{
    if(Highlights.Num()<128 && Gun.IsVisible())
        Highlights.Add({&Gun,Tip,Pickup});
}

// Shared mesh components for the whole view. Opacity gives drops and
// metal flecks weight against bright terrain. Additive light is reserved
// for thin glints, hot edges, tails and pressure fronts.
namespace
{
    C Tone(C Color,double Alpha)
    {
        Color.A=FMath::Clamp(float(Alpha),0.f,1.f);
        return Color;
    }
    struct FCanvas3D
    {
        FReefMesh Film,Fire;
        V Eye,Right,Up,Forward;
        explicit FCanvas3D(APlayerCameraManager& Lens)
        {
            Eye=Lens.GetCameraLocation();
            const FRotationMatrix Basis(Lens.GetCameraRotation());
            Right=Basis.GetUnitAxis(EAxis::Y);
            Up=Basis.GetUnitAxis(EAxis::Z);
            Forward=Basis.GetUnitAxis(EAxis::X);
        }
        static void Triangle(FReefMesh& Layer,V A,V B,V D,C CA,C CB,C CD)
        {
            const int K=Layer.P.Num();
            Layer.Vertex(A,V::UpVector,FPaint(CA));
            Layer.Vertex(B,V::UpVector,FPaint(CB));
            Layer.Vertex(D,V::UpVector,FPaint(CD));
            Layer.Tri(K,K+1,K+2);
        }
        static void Fan(FReefMesh& Layer,V At,V U,V R,C Core,C Edge,int Steps=10)
        {
            const int J=Layer.P.Num();
            Layer.Vertex(At,V::UpVector,FPaint(Core));
            for(int I=0;I<Steps;++I)
            {
                const double Arc=I*(2.*PI/Steps);
                Layer.Vertex(At+U*cos(Arc)+R*sin(Arc),V::UpVector,FPaint(Edge));
                Layer.Tri(J,J+1+I,J+1+(I+1)%Steps);
            }
        }
        void Glow(V At,double Radius,C Hue,double A)
        {
            Fan(Fire,At,Up*Radius,Right*Radius,Tone(Hue,A),Tone(Hue,0));
        }
        void Star(V At,double Radius,C Hue,double A,double Spin,bool Gold=false)
        {
            const V N=(Up*cos(Spin)+Right*sin(Spin))*Radius;
            const V E=(Right*cos(Spin)-Up*sin(Spin))*(Radius*.76);
            const C Ivory=Tone(C::White,A);
            for(double I:{1.,-1.})for(double J:{1.,-1.})
            {
                const V Mid=At+(N*I+E*J)*.19;
                const V Tip=At+N*I;
                const V Arm=At+E*J;
                if(Gold)
                {
                    Triangle(Film,At,Tip,Mid,Ivory,Tone(Hue,A*.76),Ivory);
                    Triangle(Film,At,Mid,Arm,Ivory,Ivory,Tone(Hue,A*.76));
                }
                Triangle(Fire,At,Tip,Mid,Ivory,Tone(Hue,A*.42),Tone(Hue,A));
                Triangle(Fire,At,Mid,Arm,Ivory,Tone(Hue,A),Tone(Hue,A*.42));
            }
            Glow(At,Radius*1.26,Hue,.44*A);
        }
        void Ring(V At,V Axis,double Radius,double Width,C Hue,double A,bool Blast)
        {
            V U,R;
            Axis.FindBestAxisVectors(U,R);
            const int Steps=Blast?72:40;
            int K=Fire.P.Num();
            for(int I=0;I<=Steps;++I)
            {
                double Angle=I*(2.*PI/Steps);
                V Ray=U*cos(Angle)+R*sin(Angle);
                const double Power=A*(.62+.38*FMath::Square(cos(Angle*3.)));
                Fire.Vertex(At+Ray*(Radius-Width),Axis,FPaint(Tone(Hue,0)));
                Fire.Vertex(At+Ray*Radius,Axis,FPaint(Tone(Hue,Power)));
                Fire.Vertex(At+Ray*(Radius+.24*Width),Axis,FPaint(Tone(Hue,0)));
                if(I>0)for(int J=K;J<K+2;++J)
                {
                    Fire.Tri(J-3,J-2,J);
                    Fire.Tri(J-2,J+1,J);
                }
                K+=3;
            }
        }
    };

    // One closed teardrop in the view plane: a blunt nose ahead of At and a
    // tail drawn out behind it. Eight vertices, six triangles.
    void SpatterBlade(FReefMesh& Layer,V At,V Along,V Across,double Nose,double Tail,double Width,C Front,C Back,C Under)
    {
        const double Neck=FMath::Max(.55*Width,.36*Tail);
        const double Xs[]={Nose,.70*Nose,.08*Nose,-Neck,-Tail,-Neck,.08*Nose,.70*Nose};
        const double Ys[]={0.,.70,1.,.66,0.,-.66,-1.,-.70};
        const int K=Layer.P.Num();
        for(int I=0;I<8;++I)
        {
            const C Shade=I==4?Back:I>4?Under:I==3?FMath::Lerp(Front,Back,.35f):Front;
            Layer.Vertex(At+Along*Xs[I]+Across*(Ys[I]*Width),V::UpVector,FPaint(Shade));
        }
        // Zigzag across the spine keeps the strip free of slivers.
        constexpr int Order[]={0,1,7, 1,2,7, 7,2,6, 2,3,6, 6,3,5, 3,4,5};
        for(int I=0;I<18;I+=3)Layer.Tri(K+Order[I],K+Order[I+1],K+Order[I+2]);
    }
}

void FNightBurst::Draw(UWorld* World,float Dt,UProceduralMeshComponent* Surface,UProceduralMeshComponent* Light)
{
    FCanvas3D Canvas(*World->GetFirstPlayerController()->PlayerCameraManager);
    const V Right=Canvas.Right,Up=Canvas.Up,Eye=Canvas.Eye,Forward=Canvas.Forward;
    auto& Film=Canvas.Film;
    auto& Fire=Canvas.Fire;
    // Reserve two samples for impact and takeoff across a frame hitch.
    // Travel and loot pickup continue to use the replicated server clock.
    const auto Advance=[Dt](float Clock)
    {
        return Clock<.15f && Dt<.90f?FMath::Min(Dt,.083f):Dt;
    };
    if(!Pending.IsEmpty())
    {
        Pending.StableSort([](const FRelease& A,const FRelease& B)
        {
            return A.Visible==B.Visible?A.Distance<B.Distance:A.Visible;
        });
        for(const auto& Event:Pending)
            if(auto* Body=Event.Body.Get())
                Release(*Body,Event.Core,Event.Velocity,Event.Strike,Event.Distance<7600.);
        Pending.Reset();
    }
    Evolve(Dt);
    for(int J=Shells.Num()-1;J>=0;--J)
    {
        auto& S=Shells[J];
        const float T=S.Time/(S.Break?.30f:.28f);
        auto* Body=S.Skin.Get();
        if(T>=1.f || !Body || Body->GetOwner()->IsHidden())
        {
            Shells.RemoveAtSwap(J,1,EAllowShrinking::No);
            continue;
        }
        S.Time+=Advance(S.Time);
        const V At=Body->GetComponentTransform().TransformPosition(S.Center);
        const double Depth=(At-Eye)|Forward;
        if(Depth<68. || Depth>10500.)continue;
        const double Expand=.91+(S.Break?.27:.14)*T*(2.-T);
        const V Radius=S.Radius*Expand;
        const V Look=((Eye-At)/Radius).GetSafeNormal();
        V East,North;
        Look.FindBestAxisVectors(East,North);
        const C Cyan=Dye(0x55f9ff),Edge=Dye(0x1578ff);
        const double Life=1.-FMath::SmoothStep(.13,1.,double(T));
        const int Steps=64;
        // Fit the horizon of the ellipsoid to the camera, then layer a
        // cerulean rim, a narrow white caustic and a transparent interior.
        int K=Fire.P.Num();
        for(int I=0;I<=Steps;++I)
        {
            const double A=I*(2.*PI/Steps);
            const V Ray=East*cos(A)+North*sin(A);
            const V Rim=At+Radius*Ray;
            const double Fade=Life*(.25+.74*FMath::Square(cos(3.*A+.96*T)));
            const double Gate=S.Break?FMath::SmoothStep(.0,.19,double(.92-T+.28*sin(A*13.))):1.;
            Fire.Vertex(At+Radius*(Ray*.53+Look*.81),Look,FPaint(Tone(Edge,.05*Fade*Gate)));
            Fire.Vertex(At+Radius*(Ray*.89+Look*.42),Look,FPaint(Tone(Edge,.21*Fade*Gate)));
            Fire.Vertex(Rim,Look,FPaint(Tone(Cyan,Fade*Gate)));
            Fire.Vertex(Rim+Radius*Ray*.053,Look,FPaint(Tone(Cyan,0)));
            if(I>0)for(int H=K;H<K+3;++H)
            {
                Fire.Tri(H-4,H-3,H);
                Fire.Tri(H-3,H+1,H);
            }
            K+=4;
        }
    }
    for(int J=Waves.Num()-1;J>=0;--J)
    {
        auto& W=Waves[J];
        const float T=W.Time/W.Life;
        if(T>=1.f){Waves.RemoveAtSwap(J,1,EAllowShrinking::No);continue;}
        W.Time+=Advance(W.Time);
        if(T<0.f || ((W.At-Eye)|Forward)<8.)continue;
        const double Ease=T*(2.-T);
        const double Fade=FMath::Square(1.-T);
        const double R=W.Size*(.11+.89*Ease);
        if(W.Blast)
        {
            const C Sky=Dye(0x46eaff),Warm=Dye(0xffce76);
            if(W.Fractured)
            {
                // Keep the interior open so the posed plates read all the way
                // through takeoff. Just a thin expanding shock front.
                Canvas.Ring(W.At,W.Axis,R,R*.052,Warm,Fade*.46,true);
                Canvas.Ring(W.At,Forward,R*.88,R*.041,Sky,Fade*.26,true);
                continue;
            }
            Canvas.Ring(W.At,W.Axis,R,R*.127,Sky,Fade,true);
            Canvas.Ring(W.At,Forward,R*.81,R*.088,Dye(0xb985ff),Fade*.54,true);
            Canvas.Glow(W.At,72.+99.*Ease,Sky,.63*Fade);
            Canvas.Glow(W.At,51.+71.*Ease,Warm,.92*Fade);
            Canvas.Star(W.At,66.+47.*Ease,Warm,Fade,.34+.65*T);
            FCanvas3D::Fan(Fire,W.At,Right*(90.+86.*Ease),Up*(8.+4.*Ease),Tone(C::White,Fade),Tone(Sky,0));
        }
        else
        {
            const C Blue=Dye(0x35deff);
            Canvas.Ring(W.At,W.Axis,R,R*.27,Blue,Fade,false);
            Canvas.Glow(W.At,21.+R*.28,Blue,Fade*.72);
            Canvas.Star(W.At,12.+R*.1,Blue,Fade,.12+T);
        }
    }
    for(int J=Casings.Num()-1;J>=0;--J)
    {
        auto& Case=Casings[J];
        if(Case.Time>1.34f){Casings.RemoveAtSwap(J,1,EAllowShrinking::No);continue;}
        Case.Time+=Dt;
        if(Case.Time<0.f)continue;
        // A single downward trace on ejection gives each casing a floor.
        for(double Left=FMath::Min(.09f,Dt);Left>0. && Case.Bounces<3;)
        {
            const double Step=FMath::Min(1./90.,Left);
            Left-=Step;
            Case.At+=Case.V*Step;
            Case.At.Z-=490.*Step*Step;
            Case.V.Z-=980.*Step;
            Case.Angle+=Case.Spin*Step;
            if(Case.At.Z<Case.Floor && Case.V.Z<0.)
            {
                Case.At.Z=Case.Floor;
                Case.V*=V(.58,.58,-.39);
                Case.Spin*=-.54;
                ++Case.Bounces;
            }
        }
        const V At=Case.At;
        const double Z=(At-Eye)|Forward;
        if(Z<45. || Z>2480.)continue;
        const double Alpha=1.-FMath::SmoothStep(.92,1.34,double(Case.Time));
        const V Axis=Case.Bounces>2?Case.Axis.GetSafeNormal2D():FQuat(Case.Axis,Case.Angle).RotateVector(V::UpVector);
        const V A=At-Axis*Case.Half,B=At+Axis*Case.Half;
        const auto Brass=[Alpha](uint32 Shade){return Tone(Dye(Shade),Alpha);};
        const double R=Case.Radius;
        Film.Rod(A,B,R,Brass(Case.Hull?0xba3249:0xbc7631),7);
        Film.Rod(A-Axis*R*.36,A+Axis*R*.27,R*1.19,Brass(0xffcd68),7);
        Film.Rod(B,B+Axis*R*.13,R*.86,Brass(0x432329),7);
        const V Side=(Forward^Axis).GetSafeNormal();
        Film.Rod(A+Side*R*.92,B+Side*R*.92,R*.215,Brass(Case.Hull?0xffac87:0xffed97),4);
        if(Case.Time<.4f)Canvas.Glow(A,R*2.3,Dye(0xffbc51),.75*FMath::Square(cos(Case.Angle)));
    }
    const double Lens=FMath::Tan(FMath::DegreesToRadians(
        FMath::Clamp(double(World->GetFirstPlayerController()->PlayerCameraManager->GetFOVAngle()),18.,100.)*.5))/
        FMath::Tan(FMath::DegreesToRadians(41.5));
    for(int J=Parts.Num()-1;J>=0;--J)
    {
        auto& P=Parts[J];
        const float Age=P.Time;
        P.Time+=Advance(Age);
        if(Age<0)continue;
        if(Age>=P.Life){Parts.RemoveAtSwap(J,1,EAllowShrinking::No);continue;}
        const float T=Age/P.Life;
        // Closed form linear drag under gravity keeps trajectories stable
        // across frame rates, including the frame a match ends.
        const double Sum=-(FMath::Exp(-double(P.Drag)*Age)-1.)/P.Drag;
        const V At=P.Start+P.Speed*Sum-V(0,0,P.Gravity*(Age-Sum)/P.Drag);
        const double Depth=(At-Eye)|Forward;
        if(Depth<28.)continue;
        if(P.Kind==EPart::Spatter)
        {
            const double U=T,Seen=Depth*Lens;
            const bool Own=P.Roll>.5f;
            // Hold through the arc, then let go. Thin out well before the lens.
            double Show=(1.-FMath::SmoothStep(.64,1.,U))*FMath::SmoothStep(110.,300.,Depth);
            const V Rel=At-Eye;
            const double Off=FMath::Sqrt(FMath::Square(Rel|Right)+FMath::Square(Rel|Up))/Seen;
            const double Guard=Own?1.:1.-FMath::SmoothStep(320.,640.,Seen);
            if(Guard>0.)Show*=FMath::Lerp(1.,(Own?.1:.4)+(Own?.9:.6)*FMath::SmoothStep(.05,.2,Off),Guard);
            if(Own)Show*=.55;
            if(Show<.01)continue;
            const double Scale=(.58+.42*FMath::SmoothStep(260.,800.,Seen))*(1.+.5*FMath::SmoothStep(700.,2600.,Seen));
            const double Swell=.72+.28*FMath::SmoothStep(0.,.07,U);
            const double Wane=1.-.62*FMath::SmoothStep(.5,1.,U);
            const double Girth=FMath::Min(P.Size*Scale,Seen*.0105)*Swell*Wane;
            const V Velo=P.Speed*(1.-P.Drag*Sum)-V(0,0,P.Gravity*Sum);
            const V Flat=Velo-Forward*(Velo|Forward);
            const V Axis=P.Spin-Forward*(P.Spin|Forward);
            // Lean on the plume axis as the fleck slows so it never flips.
            const V Along=(Flat+Axis*45.).GetSafeNormal(SMALL_NUMBER,Up);
            V Across=Along^Forward;
            if((Across|Up)<0.)Across=-Across;
            const double Rush=FMath::Clamp(Flat.Size()/430.,0.,1.);
            const double Reach=Girth*(1.5+3.8*Rush*Rush+1.1*Rush);
            const double Nose=Girth*(1.25+.9*Rush);
            const double Width=Girth*(1.-.22*Rush);
            const C Hot=FMath::Lerp(P.Hue,Dye(0xc40f2e),float(.55*FMath::SmoothStep(.4,1.,U)));
            const C Edge=Tone(Dye(0x8c0a28),Show*.92);
            SpatterBlade(Film,At,Along,Across,Nose,Reach,Width,Edge,Tone(Dye(0x6e0824),Show*.8),Edge);
            // Bright fill rides high inside a narrow crimson keyline.
            const V Inner=At+Across*(Width*.13)+Along*(Girth*.06);
            SpatterBlade(Film,Inner,Along,Across,Nose*.84,Reach*.74,Width*.70,
                Tone(Hot,Show),Tone(FMath::Lerp(Hot,Dye(0xb80c2c),.6f),Show*.95),Tone(FMath::Lerp(Hot,Dye(0xd0102e),.45f),Show));
            if(Girth>1.2)
            {
                const C Glint=Tone(Dye(0xffb0a4),Show*(.85-.5*U));
                const V G=Inner+Along*(Nose*.22)+Across*(Width*.30);
                FCanvas3D::Triangle(Film,G+Along*(Nose*.30)-Across*(Width*.08),G-Along*(Girth*.7+Reach*.12),G-Across*(Width*.28),
                    Glint,Tone(Hot,Show*.6),Tone(Hot,Show));
            }
            continue;
        }
        const double A=FMath::SmoothStep(28.,114.,Depth)*(1.-FMath::SmoothStep(.57,1.,double(T)));
        // Prevent the smallest droplets and shards vanishing between
        // pixels at mid range. Keep the close-up contact size intact.
        const double FarScale=(P.Kind==EPart::Drop || P.Kind==EPart::Glass)?
            1.+.46*FMath::SmoothStep(465.,2110.,Depth):1.;
        // In a close orbit the same drop could hide the entire face. Keep
        // the more legible long-range size for the ordinary gun camera.
        const double NearScale=P.Kind==EPart::Drop?.52+.48*FMath::SmoothStep(265.,820.,Depth):1.;
        const double S=P.Size*FarScale*NearScale*(1.-T*T*.67);
        const double Angle=P.Angle+Age*P.Roll;
        const C Hue=P.Hue;
        if(P.Kind==EPart::Mist)
        {
            const double Radius=P.Size*(.25+.84*FMath::Sqrt(T));
            const double Weight=A*.29*(1.-T)*FMath::SmoothStep(66.,235.,Depth);
            FCanvas3D::Fan(Film,At,(Up*cos(Angle)+Right*sin(Angle))*Radius,
                (Right*cos(Angle)-Up*sin(Angle))*(Radius*.74),Tone(Hue,Weight),Tone(Hue,0),13);
        }
        else if(P.Kind==EPart::Smoke)
        {
            const double Radius=P.Size*(.21+.86*FMath::Sqrt(T));
            const double Opacity=A*FMath::SmoothStep(90.,255.,Depth);
            if(Hue.R>.7)Canvas.Glow(At,Radius*1.52,Hue,Opacity*.88);
            FCanvas3D::Fan(Film,At,Up*Radius,Right*(Radius*.87),Tone(Hue,Opacity*.69),Tone(Hue,0),14);
        }
        else if(P.Kind==EPart::Glass || P.Kind==EPart::Fleck)
        {
            const bool Ice=P.Kind==EPart::Glass;
            const V Side=(Right*cos(Angle)+Up*sin(Angle))*S;
            const V Long=(Up*cos(Angle)-Right*sin(Angle))*S;
            const V Axis=Side*(.27+.6*FMath::Abs(sin(Angle*1.64)))+P.Spin*S*.32;
            const V Tip=At+Long*1.19;
            const V Tail=At-Long*(Ice?.96:.65)-Axis*.18;
            const V Corner=At+Axis*.84;
            const V Shoulder=At-Axis*.69+Long*.28;
            const C Shine=Tone(FMath::Lerp(Hue,C::White,.67f),A);
            const C Bright=Tone(Hue,A*(Ice?.49:.86));
            const C Dark=Tone(Hue*.52f,A*(Ice?.74:.94));
            FCanvas3D::Triangle(Film,Tip,Shoulder,Tail,Shine,Bright,Dark);
            FCanvas3D::Triangle(Film,Tip,Tail,Corner,Bright,Dark,Shine);
            FCanvas3D::Triangle(Fire,Tip,Corner,At+Long*.42,Shine,Shine,Tone(Hue,0));
            if(Ice)FCanvas3D::Triangle(Fire,Shoulder,Tip,Tail,Shine,Tone(Hue,A*.62),Tone(Hue,0));
        }
        else if(P.Kind==EPart::Drop || P.Kind==EPart::Dart)
        {
            const bool Red=P.Kind==EPart::Drop;
            const V Velo=P.Speed*(1.-P.Drag*Sum)-V(0,0,P.Gravity*Sum);
            const V Flat=Velo-Forward*(Velo|Forward);
            const V Along=Flat.GetSafeNormal(SMALL_NUMBER,Up);
            const V Cross=Along^Forward;
            const V Across=Cross*S;
            const V Tail=At-Along*FMath::Min(Flat.Size()*(Red?.052:.072),S*(Red?5.1:15.));
            if(Red)
            {
                const C Rim=Tone(Dye(0x750a2b),A*.94);
                const C Body=Tone(Hue,A);
                FCanvas3D::Triangle(Film,Tail,At+Across,At-Across,Rim,Body,Rim);
                FCanvas3D::Fan(Film,At,Along*S*1.18,Across,Body,Rim,8);
                FCanvas3D::Fan(Film,At+Up*(S*.36),Along*S*.47,Across*.34,Tone(Dye(0xff8997),.86*A),Body,6);
            }
            else
            {
                for(double Sign:{1.,-1.})
                {
                    FCanvas3D::Triangle(Fire,At,Tail,At+Across*Sign,Tone(C::White,A),Tone(Hue,0),Tone(Hue,A*.85));
                    FCanvas3D::Triangle(Fire,At,At+Along*S,At+Across*Sign,Tone(C::White,A),Tone(Hue,.48*A),Tone(Hue,A*.85));
                }
                Canvas.Glow(At,S*2.8,Hue,A*.55);
            }
        }
        else if(P.Kind==EPart::Star)Canvas.Star(At,S*(.67+.46*sin(T*PI)),Hue,A,Angle*.28);
        else Canvas.Glow(At,2.1*S,Hue,A);
    }
    const double Seconds=World->GetTimeSeconds();
    for(const auto& Glint:Highlights)
    {
        const auto* Gun=Glint.Gun.Get();
        if(!Gun || !Gun->IsVisible() || !Gun->GetOwner() || Gun->GetOwner()->IsHidden())continue;
        const FTransform& X=Gun->GetComponentTransform();
        const double Depth=(X.GetLocation()-Eye)|Forward;
        if(Depth<26 || Depth>(Glint.Pickup?5600.:3600.))continue;
        // Anchor glints to actual rails in weapon space. A moving muzzle,
        // reload or dropped rifle never sheds highlights into the air.
        const double Phase=FMath::Frac(Seconds*.73+Gun->GetUniqueID()*.137);
        const double Side=X.InverseTransformPosition(Eye).Y>=0?1.:-1.;
        const V Tip=Glint.Tip;
        for(int I=0;I<3;++I)
        {
            const double Sweep=FMath::Frac(Phase+.33333*I);
            if(Sweep>.395)continue;
            const double T=Sweep/.395;
            const double A=FMath::Pow(sin(PI*T),1.3);
            const double Rear=Tip.X<27.?-3.:Tip.X<44.?-14.:Tip.X<62.?-23.:-25.;
            const V Rail=I==0?V(Rear,Side*3.28,Tip.Z+3.9):I==1?V(Tip.X*.42,Side*3.63,Tip.Z+5.5):
                V(Tip.X-2.,Side*2.7,Tip.Z+2.6);
            const V At=X.TransformPosition(Rail)+Up*.48+(Eye-X.GetLocation()).GetSafeNormal()*1.25;
            const double Radius=(Glint.Pickup?12.2:9.8)*(.33+.67*A)*FMath::Clamp(Depth/435.,.67,1.72);
            Canvas.Star(At,Radius,Dye(0xffcd48),A,.57-T*.79,true);
        }
    }
    Highlights.Reset();
    FReefMesh Traces;
    if(Gunfire.Live())Gunfire.Draw(*World,Dt,Film,Traces);
    Active=!Film.P.IsEmpty() || !Fire.P.IsEmpty() || !Traces.P.IsEmpty();
    if(!Film.P.IsEmpty())Film.Section(Surface,0,TEXT("Glass"));
    else if(Surface->GetNumSections())Surface->ClearAllMeshSections();
    if(!Fire.P.IsEmpty())Fire.Section(Light,0,TEXT("Add"));
    else if(auto* Old=Light->GetProcMeshSection(0);Old && !Old->ProcIndexBuffer.IsEmpty())Light->ClearMeshSection(0);
    // A single HDR section for the view, regardless of the number of rounds.
    // Isolate its exposure from shields, shatter, gun glints and other lights.
    if(!Traces.P.IsEmpty())
    {
        if(!Cast<UMaterialInstanceDynamic>(Light->GetMaterial(1)))
        {
            auto* Glow=UMaterialInstanceDynamic::Create(Reef::Material(TEXT("Add")),Light);
            Glow->SetScalarParameterValue(TEXT("Lux"),7.4f);
            Light->SetMaterial(1,Glow);
        }
        Light->CreateMeshSection_LinearColor(1,Traces.P,Traces.I,Traces.N,Traces.UV,Traces.Colors,{},false,false);
    }
    else if(auto* Old=Light->GetProcMeshSection(1);Old && !Old->ProcIndexBuffer.IsEmpty())Light->ClearMeshSection(1);
}
