#include "Performer.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

namespace
{
    using FSocketGrid=FNightSocket;
    constexpr int Columns=FSocketGrid::Columns;
    constexpr int Rows=FSocketGrid::Rows;
    constexpr int LidRows=17;

    struct FEyePatch
    {
        TArray<FVector> Position,Normal;
        TArray<FVector2D> UV,Edge;
        TArray<FLinearColor> Color;
        TArray<int32> Faces;
        void Reserve(int N)
        {
            Position.Reserve(N);
            Normal.Reserve(N);
            UV.Reserve(N);
            Edge.Reserve(N);
            Color.Reserve(N);
        }
        void Stitch(int Height)
        {
            const int Start=Position.Num();
            Faces.Reserve(Faces.Num()+6*(Columns-1)*(Height-1));
            for(int X=1;X<Columns;++X)
                for(int Y=1;Y<Height;++Y)
                {
                    const int D=Start+X*Height+Y,B=D-Height,A=B-1,C=D-1;
                    Faces.Append({A,B,C,C,B,D});
                }
        }
        void Apply(UProceduralMeshComponent* Mesh)
        {
            if(!Mesh->GetNumSections())
                Mesh->CreateMeshSection_LinearColor(0,Position,Faces,Normal,UV,Edge,{},{},Color,{},false,false);
            else
                Mesh->UpdateMeshSection_LinearColor(0,Position,Normal,UV,Edge,{},{},Color,{},false);
        }
    };

    struct FCurvedEye
    {
        const FSocketGrid& Patch;
        FVector Front;
        bool Smile;
        TArray<FVector> Points,Normals;
        FCurvedEye(const FSocketGrid& Grid,const FNightRig& Rig,TArrayView<const FTransform> Space)
            :Patch(Grid),Front(Grid.Forward),Smile(Rig.Bone("cheekR")>=0)
        {
            const int Head=Rig.Eyes->Head;
            const auto& Bind=Rig.Rest;
            Points.SetNumUninitialized(Rows*Columns);
            Normals.SetNumUninitialized(Rows*Columns);
            for(int I=0;I<Points.Num();++I)
            {
                Points[I]=FVector(Patch.Surface[I]);
                const int Other=Grid.Bones[I];
                if(Grid.Weight[I] && Other!=Head)
                {
                    const FVector Offset=Points[I]+FVector(Bind[Head]-Bind[Other]);
                    const FVector Next=Space[Head].InverseTransformPosition(Space[Other].TransformPosition(Offset));
                    Points[I]=FMath::Lerp(Points[I],Next,double(Grid.Weight[I])/255.);
                }
            }
            for(int X=0;X<Columns;++X)
                for(int Y=0;Y<Rows;++Y)
                {
                    const int A=FMath::Max(0,X-2),B=FMath::Min(Columns-1,X+2);
                    const int U=FMath::Max(0,Y-2),V=FMath::Min(Rows-1,Y+2);
                    const int Side=FMath::Clamp(X,1,Columns-2);
                    const FVector Right=Points[B*Rows+Y]-Points[A*Rows+Y];
                    const FVector Down=Points[Side*Rows+V]-Points[Side*Rows+U];
                    const FVector N=FVector::CrossProduct(Right,Down).GetSafeNormal();
                    Normals[X*Rows+Y]=(N+.065*Front).GetSafeNormal();
                }
        }
        static double U(int X)
        {
            return .5-.5*FMath::Cos(UE_DOUBLE_PI*X/(Columns-1));
        }
        double FoldLine(int X,double H) const
        {
            const auto& E=Patch.Edges[X];
            const double Arc=4.*H*(1.-H);
            // The seam follows a single smooth arc between canthi, even
            // on a slightly uneven rim in the source reconstruction.
            const auto& Left=Patch.Edges[0];
            const auto& Right=Patch.Edges.Last();
            const double Mid=FMath::Lerp(double(Left.Top+Left.Bottom),double(Right.Top+Right.Bottom),H)*.5;
            const double Height=FMath::Max(double(E.Bottom-E.Top),.001);
            const double Fold=(Mid+(Smile?.042:.134)*Arc-E.Top)/Height;
            return FMath::Lerp(.63+.077*Arc,FMath::Clamp(Fold,.39,.812),FMath::Min(Arc*2.,.8));
        }
        void AddGlass(FEyePatch& Mesh,bool Create,int Side) const
        {
            if(Create)Mesh.Stitch(Rows);
            for(int X=0;X<Columns;++X)
            {
                const auto& E=Patch.Edges[X];
                const double H=U(X);
                const float Occlusion=float(FoldLine(X,H));
                for(int Y=0;Y<Rows;++Y)
                {
                    Mesh.Color.Emplace(Occlusion,0.f,0.f,1.f);
                    const double T=double(Y)/(Rows-1);
                    const int I=X*Rows+Y;
                    Mesh.Position.Add(Points[I]);
                    Mesh.Normal.Add(Normals[I]);
                    const double Converge=Side==0?-.026:.026;
                    Mesh.UV.Emplace(H-.5+Converge,FMath::Lerp(double(E.Top),double(E.Bottom),T)+.021);
                    Mesh.Edge.Emplace(H,T);
                }
            }
        }
        void AddLid(FEyePatch& Mesh,bool Create,bool Upper,double Shut) const
        {
            if(Create)Mesh.Stitch(LidRows);
            for(int X=0;X<Columns;++X)
            {
                const auto& E=Patch.Edges[X];
                const double H=U(X);
                const double Arc=4.*H*(1.-H);
                const double Seam=FoldLine(X,H);
                const double Stop=Upper?FMath::Min(1.,Shut*(Seam+.008)):1.-Shut*(1.-Seam+.008);
                for(int J=0;J<LidRows;++J)
                {
                    // The growing upper fold and the rising lower lid use
                    // independent arc lengths along the same curved cornea.
                    const double F=double(J)/(LidRows-1);
                    const double T=Upper?F*Stop:FMath::Lerp(Stop,1.,F);
                    const double S=T*(Rows-1);
                    const int Row=FMath::Clamp(FMath::FloorToInt(S),0,Rows-2);
                    const int I=X*Rows+Row;
                    const double K=S-Row;
                    const FVector P=FMath::Lerp(Points[I],Points[I+1],K);
                    const FVector N=FMath::Lerp(Normals[I],Normals[I+1],K).GetSafeNormal();
                    // Return the fixed edge of the lid under the face. Only
                    // the rolling edge lifts off the curved cornea.
                    const double Depth=Upper?F:1.-F;
                    const double Pin=1.-FMath::SmoothStep(.0,.184,Depth);
                    const double Lip=(.011+.009*FMath::Sin(F*UE_DOUBLE_PI)+(Upper?.003:.0))*FMath::Sqrt(Arc);
                    const double Bulge=FMath::Lerp(Lip,.006,Pin);
                    const FVector Offset=(.72*Front+.28*N)*Patch.Width*Bulge;
                    Mesh.Position.Add(P+Offset);
                    Mesh.Normal.Add(N);
                    FLinearColor Skin=Upper?E.Upper:E.Lower;
                    if(Smile && Upper)
                    {
                        const float Shade=.793f+.162f*FMath::Sin(float(F)*UE_PI);
                        Skin*=Shade;
                        Skin.A=1.f;
                    }
                    Mesh.Color.Add(Skin);
                    const double Distance=FMath::Abs(T-Stop)*double(E.Bottom-E.Top);
                    const double Rim=Upper?(Smile?.034:.019):(Smile?.009:.005);
                    Mesh.UV.Emplace(Depth,Distance-Rim*FMath::Min(1.,Shut*4.)*FMath::Sqrt(Arc));
                    Mesh.Edge.Emplace(H,T);
                }
            }
        }
    };
}

void UPerformer::FitEyes()
{
    LookTime=0.f;
    LastClose=-1.f;
    Look=FVector3f::ZeroVector;
    if(!Cornea)return;
    for(auto* Part:{Cornea.Get(),Lids.Get()})
    {
        Part->SetVisibility(false);
        Part->ClearAllMeshSections();
    }
    if(!Rig || !Rig->Eyes)return;
    auto* Glass=LoadObject<UMaterialInterface>(nullptr,Rig->IsRigid()?
        TEXT("/Game/Reef/M_Display.M_Display"):TEXT("/Game/Reef/M_Cornea.M_Cornea"));
    auto* Fold=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Lid.M_Lid"));
    if(!Glass || !Fold)return;
#if WITH_EDITOR
    // Capture must never see the temporary grey editor material.
    Glass->EnsureIsComplete();
    Fold->EnsureIsComplete();
#endif
    auto* M=UMaterialInstanceDynamic::Create(Glass,this);
    M->SetVectorParameterValue("Eye",Rig->Eyes->Iris);
    if(!Rig->IsRigid())
    {
        M->SetVectorParameterValue("White",Rig->Eyes->Sclera);
        M->SetVectorParameterValue("Pattern",Rig->Eyes->Pattern);
    }
    Cornea->SetMaterial(0,M);
    Lids->SetMaterial(0,Fold);
}

void UPerformer::PerformEyes()
{
    if(!Cornea || !Rig->Eyes)return;
    auto* Material=Cast<UMaterialInstanceDynamic>(Cornea->GetMaterial(0));
    if(!Material)return;
    const auto& Eyes=*Rig->Eyes;
    const auto& Head=Space[Eyes.Head];
    if(auto* PC=GetWorld()->GetFirstPlayerController())
        if(auto* View=PC->PlayerCameraManager.Get())
        {
            const auto World=GetComponentTransform().TransformPosition(Head.GetLocation());
            const double Limit=FMath::Max(1230.,Eyes.Socket[0].Width*318.);
            if(FVector::DistSquared(View->GetCameraLocation(),World)>Limit*Limit)
            {
                Cornea->SetVisibility(false);
                Lids->SetVisibility(false);
                return;
            }
        }
    const FVector2f Cue=Display.Shutter;
    float Shut=FMath::Clamp(Cue.X+(1.f-Cue.Y)*Look.X,0.f,1.f);
#if !UE_BUILD_SHIPPING
    static const float Test=[]()
    {
        float F=-1.f;
        FParse::Value(FCommandLine::Get(),TEXT("NightEye="),F);
        return F;
    }();
    if(Test>=0 && Test<=1)Shut=Test;
#endif
    const bool Closing=Shut>.032f;
    const bool First=!Cornea->GetNumSections();
    const bool FirstLid=!Lids->GetNumSections();
    const bool Glass=First||Eyes.Flexible;
    // Allocate the geometry with the eye. Avoid a render-proxy creation
    // and material switch on the first frame of the first blink.
    const bool Fold=FirstLid || (Closing && (Eyes.Flexible||!FMath::IsNearlyEqual(Shut,LastClose,.0001f)));
    Cornea->SetVisibility(true);
    Cornea->SetRelativeTransform(Head);
    Lids->SetVisibility(Closing);
    if(Closing)Lids->SetRelativeTransform(Head);
    Material->SetVectorParameterValue("Look",FLinearColor(Look.Y,Look.Z,Closing?Shut:0.f,0.f));
    LastClose=Shut;
    if(!Glass && !Fold)return;
    FEyePatch Lens,SkinFold;
    if(Glass)Lens.Reserve(Columns*Rows*2);
    if(Fold)SkinFold.Reserve(Columns*LidRows*4);
    for(int I=0;I<2;++I)
    {
        const FCurvedEye E(Eyes.Socket[I],*Rig,Space);
        if(Glass)E.AddGlass(Lens,First,I);
        if(Fold)
        {
            E.AddLid(SkinFold,FirstLid,true,Shut);
            E.AddLid(SkinFold,FirstLid,false,Shut);
        }
    }
    if(Glass)Lens.Apply(Cornea);
    if(Fold)SkinFold.Apply(Lids);
}
