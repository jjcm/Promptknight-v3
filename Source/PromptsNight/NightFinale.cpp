#include "NightFinale.h"
#include "ReefGeometry.h"
#include "NightRules.h"
#include "NightPilot.h"
#include "Engine/World.h"
#include "Camera/CameraTypes.h"

float FNightFinalShot::SlowSeconds() const
{
    if(Flight<0.f)return 0.f;
    return .32f+.76f*FMath::SmoothStep(10.f,600.f,float(FVector::Dist(Origin,Hit)));
}

FVector FNightFinalShot::At(double Fraction) const
{
    // A parabola from muzzle to contact. Using endpoints avoids amplifying
    // a compressed launch direction over a long sniper shot.
    const double T=FMath::Clamp(Fraction,0.,1.);
    const double Lift=.5*NightRules::FBallistics::Gravity*Flight*Flight*T*(1.-T);
    return FVector(Origin)+(FVector(Hit)-FVector(Origin))*T+FVector(0.,0.,Lift);
}

float ANightState::ReplayAge() const
{
    if(Phase!=ENightPhase::Results || FinalShot.Flight<0.f)return -1.f;
    const float Age=FMath::Max(0.f,NightRules::Now(GetWorld())-Started);
    return Age<FinalShot.SlowSeconds()+1.15f?Age:-1.f;
}

bool ANightPilot::ShowingBurst() const
{
    if(Position>1 && Time()-ResultTime<.82f)return true;
    if(!InBattle())return false;
    const auto* State=StateOfPlay();
    return State && State->ReplayAge()>=0.f && (Position<=1 || Watching || SquadWatching || Time()-ResultTime<=State->ReplayAge()+.25f);
}

namespace NightFinale
{
using namespace Reef;

struct FBeat
{
    V Point,Axis,Right,Up;
    double Slide,After,Span,Ratio,Close;
    FBeat(const FNightFinalShot& Shot,float Age)
    {
        After=Age-Shot.SlowSeconds();
        Slide=FMath::Clamp(double(Age)/FMath::Max(.01,double(Shot.SlowSeconds())),0.,1.);
        // A short race toward the target, a clear look at the rotating
        // round in the middle, then a snap into the impact.
        const double A=Slide-.5;
        const double Arc=.5+.58*A+1.68*A*A*A;
        const double Distance=V::Distance(Shot.Origin,Shot.Hit);
        Close=1.-FMath::SmoothStep(125.,330.,Distance);
        Span=FMath::Min(1.,930./FMath::Max(1.,Distance));
        Ratio=1.-Span*(1.-Arc);
        Point=Shot.At(Ratio);
        Axis=(Shot.At(Ratio+.0001)-Shot.At(Ratio-.0001)).GetSafeNormal(1.e-12,V::ForwardVector);
        Right=(V::UpVector^Axis).GetSafeNormal(1.e-8,V::RightVector);
        Up=Axis^Right;
    }
};

void Camera(UWorld* World,const FNightFinalShot& Shot,float Age,FMinimalViewInfo& View)
{
    FBeat B(Shot,Age);
    const double Chase=FMath::SmoothStep(.08,.99,B.Slide);
    const double Splash=FMath::SmoothStep(.0,.56,B.After);
    const double Kick=B.After>0.?FMath::Sin(B.After*19.)*FMath::Exp(-B.After*8.):0.;
    // A chase cam behind a short shot can end up looking through the
    // winner's back. Track these rounds in profile from the open side,
    // easing back to the full chase as the flight gets longer.
    const double Close=B.Close;
    const V Focus=B.Point+B.Axis*FMath::Lerp(24.-14.*Chase+9.*Splash,11.-7.*Chase,Close);
    const double Reach=FMath::Lerp(112.-59.*Chase+47.*Splash,138.+31.*Chase+57.*Splash,Close);
    const double Trail=FMath::Lerp(39.+124.*Chase+63.*Splash,4.+19.*Chase+18.*Splash,Close);
    FHitResult Result;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NightFinalCamera),false);
    Q.AddIgnoredActor(World->GetFirstPlayerController());
    double Lateral=(Shot.Seed&1)?1.:-1.;
    if(Close>0.)
    {
        // Make the side choice against the same midpoint for the
        // whole take, so a corner cannot reverse the camera mid-flight.
        const V Mid=Shot.At(.5);
        const V Across=(V::UpVector^(V(Shot.Hit)-V(Shot.Origin))).GetSafeNormal(1.e-8,V::RightVector);
        auto Room=[&](double Side)
        {
            FHitResult Wall;
            const V Edge=Mid+Across*Side*176.+V::UpVector*32.;
            return World->SweepSingleByChannel(Wall,Mid,Edge,FQuat::Identity,ECC_Camera,
                FCollisionShape::MakeSphere(10.f),Q)?Wall.Distance:180.f;
        };
        if(Room(Lateral)+25.<Room(-Lateral))Lateral=-Lateral;
    }
    const V Offset=B.Right*Lateral*Reach+B.Up*(17.+22.*Chase+15.*Splash)-B.Axis*(Trail+13.*Kick);
    // Shorten the boom along the shot when there's a wall behind it.
    const V Mount=B.Point-B.Axis*FMath::Min(20.,V::Distance(Shot.Origin,B.Point));
    const V Desired=B.Point+Offset;
    View.Location=Desired;
    if(World->SweepSingleByChannel(Result,Mount,Desired,FQuat::Identity,ECC_Camera,
                                   FCollisionShape::MakeSphere(9.f),Q) && !Result.bStartPenetrating)
    {
        View.Location=Result.Location;
        if(V::Distance(View.Location,B.Point)<35.)
            View.Location=Mount-B.Axis*29.+B.Up*5.;
    }
    View.Rotation=(Focus-View.Location).Rotation();
    View.Rotation.Roll=Lateral*(-5.5+7.5*Chase-2.*Splash);
    View.FOV=41.f+float(14.*Chase+8.*Splash+6.*Kick);
    auto& Post=View.PostProcessSettings;
    Post.ColorSaturation=FVector4(1.,1.,1.,.80+.28*Chase);
    Post.BloomIntensity=.37f+float(.45*FMath::Max(Kick,0.));
    Post.VignetteIntensity=.45f;
}

static void Streak(FReefMesh& M,V Start,V End,V Width,C Hue)
{
    // A bright spine with transparent sides and a tapered end.
    const int First=M.P.Num();
    C Clear=Hue;Clear.A=0;
    const V Mid=Start*.85+End*.15;
    M.Vertex(Start,V::UpVector,Hue);
    M.Vertex(Mid+Width,V::UpVector,Clear);
    M.Vertex(End,V::UpVector,Clear);
    M.Vertex(Mid-Width,V::UpVector,Clear);
    M.Vertex(Mid,V::UpVector,Hue);
    for(int I=0;I<4;++I)M.Tri(First+4,First+I,First+(I+1)%4);
}

void Draw(const FNightFinalShot& Shot,float Age,UProceduralMeshComponent* Metal,UProceduralMeshComponent* Light)
{
    FBeat B(Shot,Age);
    FReefMesh Slug,Halo;
    const FQuat Orient=FRotationMatrix::MakeFromZX(B.Axis,B.Right).ToQuat();
    const V P=B.Point;
    auto Radial=[&](double A){return B.Up*FMath::Sin(A)+B.Right*FMath::Cos(A);};
    if(B.After<0.)
    {
        // A jacket, two engraved rings, dark base and an incandescent core.
        const V Base=P-14.*B.Axis;
        Slug.Lathe(Base,0.,2.,2.38,2.72,FPaint(0x5a2e36,.24f,.72f),28,0.,2*PI,Orient);
        Slug.Lathe(Base,2.,9.,2.75,2.72,FPaint(0xff9524,.23f,.72f,.57f),28,0.,2*PI,Orient);
        Slug.Lathe(Base,9.,12.,2.72,1.77,FPaint(0xffd95e,.20f,.7f,.88f),28,0.,2*PI,Orient);
        Slug.Lathe(Base,12.,14.,1.77,.24,FPaint(0xfff4ce,.22f,.35f,1.4f),28,0.,2*PI,Orient);
        for(double D:{2.5,4.})Slug.Hoop(Base+B.Axis*D,2.76,.22,FPaint(0xfff2be,.2f,.5f,2.8f),28,6,Orient);
        Halo.Globe(Base, V(2.34),FPaint(Dye(0xffd57a,.72f)),16);
        for(int I=0;I<3;++I)
        {
            const double A=I*2*PI/3.+B.Slide*15.;
            const V Rad=Radial(A);
            Slug.Rod(Base+Rad*2.7+B.Axis*5.,Base+Rad*2.7+B.Axis*8.6,.20,
                     FPaint(0x452336,.2f,.35f),6);
            Streak(Halo,Base,Base-B.Axis*155.,Rad*6.,Dye(0xff8f20,.48f));
            Streak(Halo,Base,Base-B.Axis*101.,Rad*1.8,Dye(0xffeda3,.95f));
        }
        for(int K=0;K<3;++K)
        {
            const double U=FMath::Frac(3.*B.Slide+K/3.);
            const V At=Base-B.Axis*(3.+92.*U);
            for(int I=0;I<4;++I)
            {
                const double A=I*PI*.5+2.9*U+.7*K;
                Halo.Hoop(At,4.+16.*U,.23+.33*U,FPaint(Dye(0x84ecff,float(.43*(1.-U)))),
                          12,4,Orient,A,A+.94);
            }
        }
    }
    else
    {
        // Two broken shock fronts, a compact white core and a crown of
        // diamond-shaped sparks. The model's own dissolve starts here too.
        const double T=FMath::Clamp(B.After/.61,0.,1.);
        const double R=1.-FMath::Pow(1.-T,3.);
        const float Fade=float(FMath::Square(1.-T));
        const V Ctr=P-B.Axis*5.;
        // Tip the blast toward a profile shot so both shock fronts
        // remain readable instead of collapsing to a vertical line.
        const FQuat Front=FRotationMatrix::MakeFromZX(B.Axis+B.Right*(1.36*B.Close),B.Right).ToQuat();
        FRandomStream Dice(Shot.Seed);
        if(T<.35)
            Halo.Globe(Ctr,V(14.+26.*R),FPaint(Dye(0xffdda1,float(.55*(1.-T/.35)))),24);
        for(int K=0;K<2;++K)
            for(int I=0;I<9;++I)
            {
                const double A=I*2*PI/9.+K*.34+(K?1.:-1.)*T*.71;
                Halo.Hoop(Ctr-B.Axis*K*9.,14.+R*(K?143.:105.),.38+Fade*(K?1.6:3.2),
                          FPaint(Dye(K?0x6effff:0xffcc46,Fade)),15,5,Front,A,A+(K?.39:.60));
            }
        for(int I=0;I<30;++I)
        {
            const double A=I*2*PI/30.+Dice.FRandRange(-.09,.09);
            const V D=(Radial(A)-B.Axis*Dice.FRandRange(-.34,.67)).GetSafeNormal();
            const double Len=Dice.FRandRange(57.,194.);
            const V Spark=Ctr+D*Len*R-V::UpVector*(T*T*43.);
            const C Tint=Dye(I%5?0xffc846:0x92fbff,Fade);
            const V Across=Radial(A+.5*PI);
            Streak(Halo,Spark,Spark-D*(18.+39.*Fade),Across*(2.+4.*Fade),Tint);
            const double Size=Dice.FRandRange(1.3,4.7)*(1.-T);
            if(T<.88)
            {
                const V Wide=Across*Size;
                Halo.Quad(Spark-D*3.*Size,Spark+Wide,Spark+D*3.*Size,Spark-Wide,FPaint(Tint));
            }
        }
    }
    if(Slug.P.IsEmpty())Metal->ClearAllMeshSections();
    else Slug.Section(Metal,0,TEXT("Enamel"));
    if(Halo.P.IsEmpty())Light->ClearAllMeshSections();
    else Halo.Section(Light,0,TEXT("Add"));
}
}
