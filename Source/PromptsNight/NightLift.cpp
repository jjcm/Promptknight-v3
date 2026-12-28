#include "Performer.h"
#include "ReefGeometry.h"

// Rigid floating actors have no feet to communicate acceleration. Anchor
// the slipstream to the bottom of the actual skin, below its motor joint.
// This light has no collision, shadow or contribution to the damage masks.
void UPerformer::FitThruster()
{
    if(Thruster)Thruster->SetVisibility(false);
    if(!Rig->IsRigid() || Rig->Surface.Vertices.IsEmpty())return;
    if(!Thruster)
    {
        Thruster=Reef::Make<UProceduralMeshComponent>(this);
        Thruster->SetCastShadow(false);
        Thruster->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Thruster->SetGenerateOverlapEvents(false);
        Thruster->SetMaterial(0,Reef::Material(TEXT("Add")));
    }
    const FVector Motor(Rig->Rest[Rig->Bone("motor")]);
    const float Height=Rig->Dimensions.Z;
    const float Base=FMath::Min(Rig->Dimensions.X,Rig->Dimensions.Y);
    float Z=MAX_flt;
    for(const auto& V:Rig->Surface.Vertices)Z=FMath::Min(Z,V.Bind.Z);
    FVector Center=FVector::ZeroVector;
    double Total=0;
    for(const auto& V:Rig->Surface.Vertices)
    {
        if(V.Bind.Z>Z+.11f*Height)continue;
        const FVector P(V.Bind);
        const double Weight=1./(1.+FVector::DistSquared2D(P,Motor)/(.065*Base*Base));
        Center+=P*Weight;
        Total+=Weight;
    }
    Center=Total>0?Center/Total:Motor;
    Center.Z=Z+.037*Height;
    Nozzle=Center-FVector(Rig->Rest[0]);
    NozzleWidth=FMath::Clamp(Base*.115f,5.f,17.f);
    Beat=0;
    Thrust=0;
    Power=1;
}

void UPerformer::PerformThrust()
{
    if(!Thruster || Space.IsEmpty())return;
    const FTransform& Root=Space[0];
    const FVector Position=Root.TransformPosition(Nozzle);
    const float On=Power*FMath::SmoothStep(3.f,22.f,float(Position.Z));
    Thruster->SetVisibility(On>.015f);
    if(On<=.015f)return;
    const FVector Up=Root.GetRotation().GetUpVector();
    const FVector Axis=FMath::Lerp(FVector::UpVector,Up,.84).GetSafeNormal();
    Thruster->SetRelativeTransform(FTransform(FQuat::FindBetweenNormals(FVector::UpVector,Axis),Position));
    const float Phase=FMath::Frac(Beat);
    const float Pump=.5f+.5f*FMath::Sin(Phase*(2.f*PI));
    const float Size=NozzleWidth;
    const float Height=FMath::Min(float(Position.Z)-2.f,(.66f+.39f*Thrust+.07f*Pump)*Rig->NaturalLift())*FMath::Sqrt(On);
    const float Intensity=(.69f+.2f*Pump+.24f*Thrust)*On;
    const float White=FMath::Clamp(.25f+.55f*Thrust,0.f,1.f);
    const FLinearColor Light(.22f+White*.5f,.98f,1.f);
    const FLinearColor Plume(.05f,.8f,1.f);
    const FLinearColor Iris(.24f,.38f,1.f);
    Reef::FReefMesh Geometry;
    constexpr int Steps=24;
    auto Ring=[&](float Z,float R,FLinearColor Tint,float Brightness,bool Start=false)
    {
        const int Begin=Geometry.P.Num();
        Tint.A=Intensity*Brightness;
        for(int J=0;J<Steps;++J)
        {
            double Sin,Cos;
            FMath::SinCos(&Sin,&Cos,J*(2.*UE_DOUBLE_PI/Steps));
            const FVector Radial(Cos,Sin,0.);
            Geometry.Vertex(Radial*(R*Size)-FVector::UpVector*(Z*Height),Radial,Reef::FPaint(Tint));
            if(Start)continue;
            const int A=Begin+J,B=Begin+(J+1)%Steps;
            Geometry.Tri(A,B-Steps,A-Steps);
            Geometry.Tri(A,B,B-Steps);
        }
    };
    Ring(-.02f,.67f,Light,.60f,true);
    Ring(.19f,.63f,Light,.83f);
    Ring(.44f,.48f,Plume,.35f);
    Ring(.82f,.06f,Iris,0);
    Ring(0.f,1.03f,Light,.12f,true);
    Ring(.19f,.96f,Plume,.31f);
    Ring(.5f,.75f,Plume,.098f);
    Ring(1.f,.19f,Iris,0);
    // A faint expanding rim dissipates towards the floor. Both ends
    // fade out so repeatable clip time and scrubbed frames agree.
    const float T=.18f+.81f*Phase;
    const float R=.79f+.67f*Phase;
    const float Rim=.56f*FMath::Sin(Phase*PI)*(1.f-.49f*Phase);
    Ring(T-.054f,R-.12f,Plume,0,true);
    Ring(T,R,Plume,Rim);
    Ring(T+.041f,R+.05f,Iris,0);
    if(!Thruster->GetNumSections())
        Thruster->CreateMeshSection_LinearColor(0,Geometry.P,Geometry.I,Geometry.N,Geometry.UV,Geometry.Colors,{},false,false);
    else
        Thruster->UpdateMeshSection_LinearColor(0,Geometry.P,Geometry.N,Geometry.UV,Geometry.Colors,{},false);
}
