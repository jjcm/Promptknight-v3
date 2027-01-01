#include "NightTracer.h"
#include "NightFighter.h"
#include "NightImprints.h"
#include "NightRules.h"
#include "ReefGeometry.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

using namespace Reef;

namespace
{
    constexpr double Decay=.086;
    C Opacity(C Tint,double A)
    {
        Tint.A=FMath::Clamp(float(A),0.f,1.f);
        return Tint;
    }

    C SurfaceColor(V At,V Normal,ENightStrike Kind)
    {
        if(Kind==ENightStrike::Metal)return Dye(0x9cabbf);
        if(Kind==ENightStrike::Panel)return Dye(0xdda26c);
        if(Kind!=ENightStrike::Dirt || Normal.Z<.58)return Dye(0xa5998c);
        // Keep seam colours consistent with footsteps, including patchy snow.
        constexpr uint32 Soil[]={0x97734e,0xe7f4ff,0xb39554,0xf0bd7d,0xc7dcd9,0x795944,0xbba081,0xa59894};
        static_assert(UE_ARRAY_COUNT(Soil)==ShoalArt::FFooting::Count);
        const auto Mix=ShoalArt::Underfoot(At,FHitResult{});
        C Dust=C::Black;
        for(int I=0;I<ShoalArt::FFooting::Count;++I)Dust+=Dye(Soil[I])*Mix.Weight[I];
        return Opacity(Dust,1.);
    }

    // Both layers share the combat mesh components. Translucent edges
    // give the light contrast against snow and the sky, even without bloom.
    struct FTraceView
    {
        FReefMesh &Film,&Fire;
        V Eye,Right,Up,Forward;
        double Slope,Vertical,Pitch;
        FTraceView(APlayerController& Player,FReefMesh& A,FReefMesh& B):Film(A),Fire(B)
        {
            auto& Camera=*Player.PlayerCameraManager;
            Eye=Camera.GetCameraLocation();
            const FRotationMatrix Basis(Camera.GetCameraRotation());
            Forward=Basis.GetUnitAxis(EAxis::X);
            Right=Basis.GetUnitAxis(EAxis::Y);
            Up=Basis.GetUnitAxis(EAxis::Z);
            int32 Wide=0,High=0;
            Player.GetViewportSize(Wide,High);
            Slope=tan(FMath::DegreesToRadians(.5*FMath::Clamp(double(Camera.GetFOVAngle()),5.,160.)));
            Vertical=Slope*(Wide>0 && High>0?double(High)/Wide:.5625);
            // Reference pixels only determine the close-range look.
            Pitch=2.*Vertical/FMath::Clamp(double(High),600.,900.);
        }
        double Depth(V P) const {return (P-Eye)|Forward;}
        struct FBeam
        {
            double Width,Light;
        };
        static double Light(double Range2)
        {
            return 1./(1.+Range2/(14500.*14500.));
        }
        FBeam Beam(V P,double Z) const
        {
            // Cap the apparent diameter smoothly as the round moves away.
            // Use the same falloff for the tip, core and halo. A close flyby
            // brightens even when the shot originated far from this player.
            const double Range2=(P-Eye).SizeSquared();
            return {Z*Pitch/sqrt(1.+Range2/(3600.*3600.)),
                    Light(Range2)};
        }
        bool Visible(V P,double Radius) const
        {
            const V E=P-Eye;
            const double Z=E|Forward;
            return Z+Radius>8. && FMath::Abs(E|Right)<(Z+Radius)*Slope+Radius &&
                   FMath::Abs(E|Up)<(Z+Radius)*Vertical+Radius;
        }
        static void Vertex(FReefMesh& M,V P,C Hue)
        {
            M.Vertex(P,V::UpVector,FPaint(Hue));
        }
        static void Fan(FReefMesh& M,V P,V U,V R,C Tint,C Edge,int Sides=9)
        {
            const int K=M.P.Num();
            Vertex(M,P,Tint);
            for(int I=0;I<Sides;++I)
            {
                const double A=2.*PI*I/Sides;
                Vertex(M,P+U*cos(A)+R*sin(A),Edge);
                M.Tri(K,K+I+1,K+1+(I+1)%Sides);
            }
        }
        // The three bands share endpoints. The front is narrow and hot,
        // the rear fades out without suggesting a continuous laser.
        void Streak(V A,V B,double Tail,double Head,C Edge,double Alpha,double Gauge=1.) const
        {
            double ZA=Depth(A),ZB=Depth(B);
            constexpr double Near=16.;
            if(FMath::Max(ZA,ZB)<=Near || !Visible((A+B)*.5,(B-A).Size()*.5+8.))return;
            if(ZA<Near)
            {
                A=FMath::Lerp(A,B,(Near-ZA)/(ZB-ZA));
                ZA=Near;
            }
            else if(ZB<Near)
            {
                B=FMath::Lerp(B,A,(Near-ZB)/(ZA-ZB));
                ZB=Near;
            }
            const V Side=((B-A)^(A-Eye)).GetSafeNormal(SMALL_NUMBER,Right);
            const FBeam Ends[]={Beam(A,ZA),Beam(B,ZB)};
            auto Band=[&](FReefMesh& M,double Scale,C Hue,double Gain)
            {
                const int K=M.P.Num();
                for(int I=0;I<2;++I)
                {
                    const double W=sqrt(I?Head:Tail);
                    const V Center=I?B:A;
                    const V Span=Side*(Scale*Gauge*Ends[I].Width*(.5+.5*W));
                    Vertex(M,Center-Span,Opacity(Hue,0.));
                    Vertex(M,Center,Opacity(Hue,Alpha*W*Gain*Ends[I].Light));
                    Vertex(M,Center+Span,Opacity(Hue,0.));
                }
                for(int J=K;J<=K+1;++J)
                {
                    M.Tri(J,J+1,J+3);
                    M.Tri(J+3,J+1,J+4);
                }
            };
            Band(Film,5.15,Edge,1.45);
            Band(Fire,7.8,Dye(0xff7523),.145);
            Band(Fire,2.06,Dye(0xfff4bb),1.);
        }
        void Head(V At,double Energy,C Hue,double Gauge=1.) const
        {
            const double Z=Depth(At);
            if(Z<16.)return;
            const auto Tip=Beam(At,Z);
            const double Pixel=Tip.Width*Gauge;
            if(!Visible(At,Pixel*12.))return;
            Energy*=Tip.Light;
            // The tip is the only visible part of a near-axial trajectory.
            Fan(Film,At,Up*(Pixel*5.),Right*(Pixel*5.),Opacity(Hue,.94*Energy),Opacity(Hue,0.));
            Fan(Fire,At,Up*(Pixel*10.),Right*(Pixel*10.),Dye(0xffb23a,.34*Energy),Dye(0xff7717,0.));
            Fan(Fire,At,Up*(Pixel*2.65),Right*(Pixel*2.65),Opacity(Dye(0xffffea),Energy),Dye(0xffdea1,0.));
        }

        static double ContactScale(double Pixel)
        {
            // Keep the close framing, but cap the distant soil ring at
            // 2 m across. A camera pullback mustn't turn chips into boulders.
            const double Extra=FMath::Max(0.,Pixel-2.5)*.29;
            return FMath::Clamp(Pixel*1.58,.24,1.39)+Extra/(1.+Extra);
        }

        void Contact(V Point,V N,C Dust,int Seed,ENightStrike Kind,double Age,bool Mark,bool Pellet=false) const
        {
            const double Z=Depth(Point);
            if(Z<16. || !Visible(Point,180.))return;
            const bool Metal=Kind==ENightStrike::Metal;
            const bool Soil=Kind==ENightStrike::Dirt && N.Z>.58;
            const double Pixel=Z*Pitch;
            const double Scale=ContactScale(Pixel)*(Pellet?.48:1.);
            const bool Far=Pellet || Pixel>8.;
            const double A=FMath::Clamp((Z-16.)/140.,0.,1.)*Light((Point-Eye).SizeSquared());
            const double Phase=double(uint32(Seed)%127)*.47;
            V T,B;
            N.FindBestAxisVectors(T,B);
            const V P=Point+N*1.12;
            const V Anchor=P+N*FMath::Min(14.,Scale*(Soil?12.:6.));
            const V Face=(Eye-Anchor).GetSafeNormal(SMALL_NUMBER,-Forward);
            const C Rim=Metal?Dye(0x92ecff):Dye(0xffba44);
            const C Chalk=FMath::Lerp(Dust,C::White,.39f);
            const C Shade=FMath::Lerp(Dust,Dye(0x170f21),.82f);
            // A small dark divot stays on the surface to read the group.
            // Don't leave a world-space hole on a moving car or a missing wall.
            if(Mark && !Metal)
            {
                const double Hold=A*(1.-FMath::SmoothStep(.39,1.18,Age));
                const double R=FMath::Clamp(4.+.92*Pixel,3.,13.)*FMath::Min(1.,Scale*1.6);
                Fan(Film,P,T*(1.69*R),B*(1.52*R),Opacity(Shade,Hold*.84),Opacity(Dust,0.),11);
                Fan(Film,P+N*.08,T*R,B*(R*.9),Dye(0x160f1a,Hold),Opacity(Shade,Hold*.26),7);
            }
            if(Age>.58)return;

            // A chipped ring opens along the tangent plane. The flash and
            // plume sit above it so grazing hits on the ground still read.
            if(Age<.222)
            {
                const double U=Age/.222;
                const double R=(5.+(Soil?33.:26.)*(1.-FMath::Square(1.-U)))*Scale;
                const double Energy=(1.-U)*A;
                // A shallow shaded lip keeps the ring visible edge-on
                // and on snow. Metal keeps its flat, light-only pulse.
                // Share both edges with the next sector, including the seam.
                const int Sides=Metal?(Far?12:23):(Far?10:20);
                const int Hot=Fire.P.Num(),Base=Film.P.Num();
                const double Lift=R*(1.-U)*(Soil?.24:.13);
                for(int K=0;K<Sides;++K)
                {
                    const double Angle=Phase+2.*PI*K/Sides;
                    const V D=T*cos(Angle)+B*sin(Angle);
                    const double Ripple=cos(Angle*5.+Phase);
                    const double Reach=R*(1.+.073*Ripple);
                    V Crest=P+D*Reach;
                    if(!Metal)
                    {
                        Vertex(Film,Crest,Opacity(Shade,Energy*.84));
                        Crest+=N*(Lift*(1.+.39*Ripple))-D*(Reach*.17*(1.-U));
                        Vertex(Film,Crest,Opacity(Dust,Energy*.68));
                    }
                    Vertex(Fire,Crest,Opacity(Rim,Energy*.75));
                    Vertex(Fire,P+D*(Reach*(.57+.38*U)),Opacity(Rim,0.));
                }
                for(int K=0;K<Sides;++K)
                {
                    if((K+uint32(Seed))%7==4)continue;
                    const int J=2*K,L=2*((K+1)%Sides);
                    Fire.Tri(Hot+J,Hot+J+1,Hot+L);
                    Fire.Tri(Hot+J+1,Hot+L+1,Hot+L);
                    if(!Metal)
                    {
                        Film.Tri(Base+J,Base+J+1,Base+L);
                        Film.Tri(Base+J+1,Base+L+1,Base+L);
                    }
                }
                const double Flash=A*(1.-FMath::SmoothStep(.012,.138,Age));
                if(Flash>.001)
                {
                    const double Size=(Soil?13.:19.)*Scale*(.53+.47*Flash);
                    Fan(Fire,Anchor,Up*Size*1.52,Right*Size*1.52,Opacity(Rim,Flash*.88),Opacity(Rim,0.),12);
                    Fan(Fire,Anchor,Up*Size*.53,Right*Size*.53,Dye(0xfffff5,Flash),Dye(0xffde7f,0.));
                    // Off-axis flare, purposely shorter than the debris fan.
                    for(int I=0;I<6;++I)
                    {
                        const double Angle=Phase+I*PI/3.;
                        const V D=Right*cos(Angle)+Up*sin(Angle);
                        const V Edge=(D^Face).GetSafeNormal()*Size*.135;
                        const int J=Fire.P.Num();
                        Vertex(Fire,Anchor+Edge,Dye(0xffffd4,.94*Flash));
                        Vertex(Fire,Anchor-Edge,Opacity(Rim,Flash));
                        Vertex(Fire,Anchor+D*Size*(I%2?1.83:1.16),Opacity(Rim,0.));
                        Fire.Tri(J,J+1,J+2);
                    }
                }
            }

            // Replay analytic fragments from the shot seed, no per-chip
            // actor or simulation. Changing LOD never changes their paths.
            FRandomStream Plume(Seed);
            for(int I=0;I<(Pellet?1:Metal?2:Far?3:6);++I)
            {
                const V Way=Plume.VRandCone(N,Soil?.91f:1.26f);
                const double Reach=Plume.FRandRange(29.f,Soil?82.f:54.f);
                const double Size=Plume.FRandRange(16.f,Soil?35.f:25.f);
                const double T0=Age-I*.013;
                if(T0<=0.)continue;
                const double T1=FMath::Min(T0/.55,1.);
                const V Center=Anchor+(Way*Reach*(1.-exp(-5.4*T0))+V::UpVector*(T0*31.))*Scale;
                const double R=Scale*Size*(.37+1.21*sqrt(T1));
                const double Fade=A*(1.-T1)*(Metal?.34:Soil?.96:.76);
                const C Powder=I%3==0?Shade:I%3==1?Dust:Chalk;
                Fan(Film,Center,Up*(R*(Soil?1.3:.87)),Right*R,Opacity(Powder,Fade),Opacity(Dust,0.));
            }

            FRandomStream Spray(Seed^0x153635);
            for(int I=0;I<(Pellet?2:Far?6:Metal?14:10);++I)
            {
                const double Angle=Phase+I*2.4+Spray.FRandRange(-.27f,.27f);
                const V Side=T*sin(Angle)+B*cos(Angle);
                const double Rate=Spray.FRandRange(.65f,1.25f);
                const double Spin=Angle+Age*Spray.FRandRange(-16.f,16.f);
                const double Life=Spray.FRandRange(.21f,Metal?.41f:.52f);
                const double Throw=Spray.FRandRange(.52f,1.48f);
                if(Age>=Life)continue;
                const bool Spark=Metal || (!Soil && I%3==0);
                const V Speed=(N*(Soil?268.:157.)*Throw+Side*(Soil?117.:Spark?360.:193.)+V::UpVector*46.)*Rate;
                const V Delta=Speed*Age-V::UpVector*(413.*Age*Age);
                if((Delta|N)<-1.)continue;
                const V At=Anchor+Delta*Scale;
                const double Fade=A*(1.-FMath::SmoothStep(Life*.45,Life,Age));
                if(Spark)
                {
                    const V Tail=At-(Speed-V::UpVector*(826.*Age))*Scale*FMath::Min(.087,Age);
                    const V Offset=((At-Tail)^Face).GetSafeNormal(SMALL_NUMBER,Up)*FMath::Clamp(Pixel*1.16,Scale*1.56,Scale*3.6);
                    const int J=Fire.P.Num();
                    Vertex(Fire,Tail,Opacity(Rim,0.));
                    Vertex(Fire,At+Offset,Opacity(Rim,Fade));
                    Vertex(Fire,At-Offset,Dye(0xfff7dc,Fade));
                    Fire.Tri(J,J+1,J+2);
                    Fan(Fire,At,Up*Scale*2.7,Right*Scale*2.7,Dye(0xffffe7,Fade),Opacity(Rim,0.),6);
                }
                else
                {
                    const V U=(Right*cos(Spin)+Up*sin(Spin))*Scale*(Soil?3.5:5.6)*Throw;
                    const V D=(Right*sin(Spin)-Up*cos(Spin))*Scale*1.66*Rate;
                    const int J=Film.P.Num();
                    Vertex(Film,At+U,Opacity(Chalk,Fade));
                    Vertex(Film,At+D,Opacity(Dust,Fade));
                    Vertex(Film,At-U*.56,Opacity(Shade,Fade));
                    Vertex(Film,At-D,Opacity(Shade,Fade));
                    Film.Tri(J,J+1,J+2);
                    Film.Tri(J,J+2,J+3);
                }
            }
        }
    };
}

FVector FNightTracerFX::FRound::Point(double Time) const
{
    // The ballistic parabola relative to its chord. This also fits a
    // quantized endpoint for each individual round or shotgun pellet.
    if(Time>=Duration)return End;
    if(Time<=0.)return Start;
    return FMath::Lerp(Start,End,Time/Duration)+V(0,0,.5*NightRules::FBallistics::Gravity*Time*(Duration-Time));
}

void FNightTracerFX::Launch(int Gun,int Tier,int Variant,V Start,V Aim,int Seed,float Cone,int Pellets)
{
    if(Start.ContainsNaN() || Aim.ContainsNaN() || Aim.IsNearlyZero() || !FMath::IsFinite(Cone))return;
    const auto Flight=NightRules::Flight(Gun,Variant);
    const bool Scatter=Gun==NightRules::Shotgun && Cone>0.f;
    // Signature weapons can override pellet count independently of the
    // underlying gun model. The launch packet is authoritative for this shot.
    const int Count=Scatter?FMath::Clamp(Pellets,1,Capacity):1;
    const double Weight=Scatter?.83:Gun==NightRules::Sniper?1.23:Gun==NightRules::Shotgun?1.11:Gun==NightRules::SMG?.92:1.;
    const double Trail=Scatter?.029:Gun==NightRules::Sniper?.053:Gun==NightRules::SMG?.044:.05;
    const C Edge=FMath::Lerp(Dye(0x8c2c13),Dye(NightRules::TierColor(Tier)),Tier?.27f:0.f);
    const V Axis=Aim.GetSafeNormal();
    FRandomStream Pattern(Seed);
    for(int I=0;I<Count;++I)
    {
        // Always consume the same draw as the server, including when the
        // impact for this ray beat an unreliable launch to the client.
        const V Ray=Scatter?NightRules::FireRay(Pattern,Axis,Cone):Axis;
        const int Id=NightRules::PelletSeed(Seed,I);
        if(Hits.ContainsByPredicate([Id](const FHit& H){return H.Seed==Id;}) ||
           Rounds.ContainsByPredicate([Id](const FRound& R){return R.Seed==Id;}))continue;
        const V End=Flight.Point(Start,Ray,Flight.Lifetime());
        if(Rounds.Num()>=Capacity)Rounds.RemoveAt(0,1,EAllowShrinking::No);
        Rounds.Add({Start,End,Flight.Lifetime(),Trail,Weight,0.,-1.,Edge,Id,Scatter});
    }
}

void FNightTracerFX::Impact(V Point,V Normal,int Seed,ENightStrike Kind,bool Pellet)
{
    if(Point.ContainsNaN() || Hits.ContainsByPredicate([Seed](const FHit& H){return H.Seed==Seed;}))return;
    if(auto* Round=Rounds.FindByPredicate([Seed](const FRound& R){return R.Seed==Seed;}))
    {
        // Invert the short parabolic fall to recover the actual travel
        // time, including for nearly vertical shots.
        const V Delta=Point-Round->Start;
        const V Gravity(0,0,.5*NightRules::FBallistics::Gravity);
        const double Speed=(Round->End-Round->Start+Gravity*FMath::Square(Round->Duration)).Size()/Round->Duration;
        double T=FMath::Min(Round->Duration,Delta.Size()/Speed);
        for(int I=0;I<3;++I)T=FMath::Min(Round->Duration,(Delta+Gravity*(T*T)).Size()/Speed);
        Round->Duration=T;
        Round->End=Point;
        Round->Fade=0.;
    }
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightTraceCheck")) && Seed>1000)
        UE_LOG(LogTemp,Display,TEXT("Tracer landing %d kind %d at %s, normal %s"),Seed,
            int(Kind),*Point.ToString(),*Normal.ToString());
#endif
    const V N=Normal.ContainsNaN()?V::UpVector:Normal.GetSafeNormal(SMALL_NUMBER,V::UpVector);
    if(Hits.Num()>=Capacity)Hits.RemoveAt(0,1,EAllowShrinking::No);
    Hits.Add({Point,N,SurfaceColor(Point,N,Kind),Kind,Seed,0.,0.,true,Pellet});
}

void FNightTracerFX::Draw(UWorld& World,float Dt,FReefMesh& Film,FReefMesh& Fire)
{
    auto* PC=World.GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager)return;
    FTraceView View(*PC,Film,Fire);
    for(auto& R:Rounds)
    {
        const bool Flying=R.Fade<0.;
        const double T=Flying?FMath::Min(R.Duration,R.Age+FMath::Min(.5*Dt,.008)):R.Duration;
        const double Fade=Flying?1.:1.-FMath::SmoothStep(0.,Decay,R.Fade);
        const double Length=FMath::Min(T,R.Trail)*(.24+.76*Fade);
        V A=R.Point(T-Length);
        constexpr double Knots[]={0.,.31,.59,.80,.93,1.};
        for(int I=1;I<int(UE_ARRAY_COUNT(Knots));++I)
        {
            const V B=R.Point(T-Length*(1.-Knots[I]));
            View.Streak(A,B,Knots[I-1],Knots[I],R.Edge,Fade*R.Weight,R.Pellet?.49:1.);
            A=B;
        }
        View.Head(A,Fade*R.Weight,R.Edge,R.Pellet?.57:1.);
        if(Flying)
        {
            R.Age+=Dt;
            if(R.Age>=R.Duration)R.Fade=0.;
        }
        else R.Fade+=Dt;
    }
    Rounds.RemoveAll([](const FRound& R){return R.Fade>=Decay;});

    for(auto& H:Hits)
    {
        if(H.Kind!=ENightStrike::Body && H.Kind!=ENightStrike::Air)
        {
            // Destruction can remove the struck wall on the same tick.
            // Only the mark depends on it. The chips continue on their way.
            if(H.Kind==ENightStrike::Panel && H.Mark && H.Age>=H.NextCheck)
            {
                H.Mark=World.LineTraceTestByChannel(H.At+H.Normal*5.,H.At-H.Normal*5.,ECC_Visibility,
                    FCollisionQueryParams(SCENE_QUERY_STAT(NightSurfaceMark)));
                H.NextCheck=H.Age+.103;
            }
            View.Contact(H.At,H.Normal,H.Dust,H.Seed,H.Kind,H.Age+.014,H.Mark,H.Pellet);
        }
        H.Age+=Dt;
    }
    Hits.RemoveAll([](const FHit& H)
    {
        const bool Solid=H.Kind!=ENightStrike::Body && H.Kind!=ENightStrike::Air;
        return H.Age>=(Solid?(H.Mark && H.Kind!=ENightStrike::Metal?1.18:.58):.22);
    });
}

#if !UE_BUILD_SHIPPING
bool FNightTracerFX::Check(UWorld& World)
{
    using namespace NightRules;
    auto* PC=World.GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager)return false;
    const V Aim=PC->PlayerCameraManager->GetCameraRotation().Vector();
    const V Eye=PC->PlayerCameraManager->GetCameraLocation();
    const V Start=Eye+Aim*320.;
    auto Valid=[](const FReefMesh& M)
    {
        if(M.P.IsEmpty() || M.I.IsEmpty() || M.I.Num()%3)return false;
        for(const V& Point:M.P)if(Point.ContainsNaN())return false;
        for(auto Hue:M.Colors)if(!FMath::IsFinite(Hue.R+Hue.G+Hue.B+Hue.A) || Hue.A<0.f || Hue.A>1.f)return false;
        for(auto Index:M.I)if(!M.P.IsValidIndex(Index))return false;
        return true;
    };
    FNightTracerFX Probe;
    {
        FReefMesh Film,Fire;
        FTraceView View(*PC,Film,Fire);
        double Previous=2.,Brightness=2.;
        for(double Z:{500.,2500.,5000.,10000.,20000.,40000.})
        {
            const V P=Eye+Aim*Z;
            const auto Tip=View.Beam(P,Z);
            const double Pixels=Tip.Width/(Z*View.Pitch);
            if(!(Pixels>0 && Pixels<Previous && Tip.Light>0 && Tip.Light<Brightness)
                || (Z<1000. && Pixels<.97) || (Z>=10000. && Pixels>.36)
                || (Z>=20000. && Tip.Light>.36))return false;
            View.Head(P,1.23,C::White); // Heaviest tracer, including close flybys.
            if(!Valid(Film) || !Valid(Fire))return false;
            Previous=Pixels;
            Brightness=Tip.Light;
        }
    }
    // At 90 degrees and 1600 wide the grazing dirt lip should stand
    // above the ground. Look for its shared dark / hot edge, not dust.
    for(auto Kind:{ENightStrike::Dirt,ENightStrike::Panel})
    {
        double Previous=1000.,Brightness=2.;
        for(double Z:{1400.,5000.,10000.,40000.})
        {
            FReefMesh Film,Fire;
            FTraceView View(*PC,Film,Fire);
            View.Pitch=2./1600.;
            const V Point=Eye+Aim*Z;
            const V N=Kind==ENightStrike::Dirt?V::UpVector:-Aim;
            View.Contact(Point,N,C::White,47,Kind,.08,false);
            if(!Valid(Film) || !Valid(Fire) || Film.P.Num()+Fire.P.Num()>300)return false;
            double Height=0.,Radius=0.,Energy=0.;
            for(int I=0;I<Fire.P.Num();++I)
            {
                const V P=Fire.P[I];
                if(!Film.P.ContainsByPredicate([P](const V& Q){return P.Equals(Q,.001);}))continue;
                Height=FMath::Max(Height,((P-Point)|N)-1.12);
                Radius=FMath::Max(Radius,(P-Point).Size());
                Energy=FMath::Max(Energy,double(Fire.Colors[I].A));
            }
            const double Pixels=Radius/(Z*View.Pitch);
            if(Height<2. || Radius>100. || Pixels>=Previous || Energy<=0. || Energy>=Brightness)return false;
            Previous=Pixels;
            Brightness=Energy;
        }
    }
    // Test all three chokes plus the Warden's signature override. An
    // out-of-order impact must not shift the remaining seeded directions.
    int Fans=0;
    for(int Model=0;Model<=Variants;++Model)
    {
        const int Variant=Model%Variants;
        const auto Travel=Flight(Shotgun,Variant);
        const auto Stats=RankedGun(Shotgun,2,Variant);
        const int Pellets=Model==Variants?12:Stats.Pellets;
        const int Seed=113+Model;
        for(float Cone:{Stats.Spread,Stats.Spread*.65f})
        {
            Probe.Reset();
            FRandomStream Pattern(Seed);
            const int Early=PelletSeed(Seed,2);
            Probe.Impact(Start+Aim*50.,-Aim,Early,ENightStrike::Metal,true);
            for(int J=0;J<2;++J)Probe.Launch(Shotgun,2,Variant,Start,Aim,Seed,Cone,Pellets);
            if(Probe.Rounds.Num()!=Pellets-1 || Probe.Hits.Num()!=1)return false;
            for(int I=0;I<Pellets;++I)
            {
                const V Ray=FireRay(Pattern,Aim.GetSafeNormal(),Cone);
                const int Id=PelletSeed(Seed,I);
                if(Id==Early)continue;
                const auto* Arc=Probe.Rounds.FindByPredicate([Id](const FRound& R){return R.Seed==Id;});
                if(!Arc || !Arc->Pellet || !Arc->Point(.01).Equals(Travel.Point(Start,Ray,.01),.001))return false;
                const V Site=Travel.Point(Start,Ray,.01);
                Probe.Impact(Site,-Ray,Id,ENightStrike::Metal,true);
                Probe.Impact(Site,-Ray,Id,ENightStrike::Metal,true);
            }
            if(Probe.Hits.Num()!=Pellets)return false;
            ++Fans;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Tracer verified %d shotgun patterns and reordered hits"),Fans);
    int Count=0;
    for(int Weapon=0;Weapon<Ammo;++Weapon)for(int Model=0;Model<Variants;++Model)
    {
        const auto Travel=Flight(Weapon,Model);
        for(const V& Ray:{Aim,V::UpVector,-V::UpVector,(Aim+V(.7,.8,-.35)).GetSafeNormal()})
        {
            Probe.Reset();
            Probe.Launch(Weapon,0,Model,Start,Ray,0);
            Probe.Launch(Weapon,0,Model,Start,Ray,0);
            if(Probe.Rounds.Num()!=1)return false;
            const auto& Arc=Probe.Rounds[0];
            for(int I=0;I<=20;++I)
            {
                const double Time=Travel.Lifetime()*I/20.;
                if(!Arc.Point(Time).Equals(Travel.Point(Start,Ray,Time),1.e-5))return false;
                ++Count;
            }
            const double Time=.41*Travel.Lifetime();
            const V Hit=Travel.Point(Start,Ray,Time);
            Probe.Impact(Hit,-Ray,0,ENightStrike::Body);
            if(!Arc.Point(Arc.Duration).Equals(Hit,.001) || FMath::Abs(Arc.Duration-Time)>.00001)return false;
            if(!Arc.Point(Time*.62).Equals(Travel.Point(Start,Ray,Time*.62),.002))return false;
        }
    }
    int Samples=0;
    for(int Rate:{15,30,60,120})
    {
        // Launch and landing in the same packet, including a vertical
        // wall just in front of the muzzle. Neither can eat the other.
        for(auto Kind:{ENightStrike::Panel,ENightStrike::Dirt,ENightStrike::Metal,ENightStrike::Body,ENightStrike::Air})
        {
            Probe.Reset();
            const V At=Start+Aim*95.;
            Probe.Launch(SMG,1,2,Start,Aim,-3);
            Probe.Impact(At,-Aim,-3,Kind);
            Probe.Impact(At,-Aim,-3,Kind);
            if(Probe.Hits.Num()!=1)return false;
            for(int K=0;K<Rate*2;++K)
            {
                FReefMesh Film,Fire;
                Probe.Draw(World,1.f/Rate,Film,Fire);
                if(K==0 && (!Valid(Film) || !Valid(Fire)))return false;
                if(K==0 && Kind==ENightStrike::Body)
                {
                    // No environment debris or overshoot on a body hit.
                    for(V P:Fire.P)if(((P-At)|Aim)>.001 || ((P-Start)|Aim)<-.001)return false;
                }
                if(K==0 && Kind==ENightStrike::Panel && Fire.P.Num()<150)return false;
                if(!Film.P.IsEmpty() && !Valid(Film))return false;
                if(!Fire.P.IsEmpty() && !Valid(Fire))return false;
                ++Samples;
            }
            if(Probe.Live())return false;
        }
    }
    Probe.Impact(Start,-Aim,47,ENightStrike::Metal);
    Probe.Launch(Rifle,1,2,Start,Aim,47);
    if(!Probe.Rounds.IsEmpty())return false;
    FReefMesh Opaque,Additive;
    Probe.Draw(World,.016f,Opaque,Additive);
    if(!Valid(Opaque) || !Valid(Additive))return false;
    Probe.Reset();
    for(int K=0;K<Capacity*4;++K)
    {
        Probe.Launch(Rifle,1,0,Start,Aim,K);
        Probe.Impact(Start,-Aim,-K-1,ENightStrike::Metal);
    }
    if(Probe.Rounds.Num()!=Capacity || Probe.Hits.Num()!=Capacity)return false;
    // Exhaust range with no landing packet, then drain the two batches.
    for(int K=0;K<50 && Probe.Live();++K)
    {
        FReefMesh Film,Fire;
        Probe.Draw(World,.033f,Film,Fire);
        if(Film.P.Num()+Fire.P.Num()>Capacity*660)return false;
    }
    if(Probe.Live())return false;
    UE_LOG(LogTemp,Display,TEXT("Tracer checks passed. %d ballistic samples, %d frames, %d rounds + %d impacts at capacity"),
           Count,Samples,Capacity,Capacity);
    return true;
}
#endif
