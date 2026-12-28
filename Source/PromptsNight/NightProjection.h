#pragma once
#include "Performer.h"
#include "NightSurface.h"
#include "Wardrobe.h"

#if !UE_BUILD_SHIPPING
/** The near-plane guard and the visible fraction are different checks.
 * Compute the latter on the animated skin for each camera under test.
 * These probes measure framing, not occlusion by a scene or other limb. */
struct FNightProjection
{
    using P=FVector3f;
    struct FPoint
    {
        int Index;
        bool Head,Core;
    };
    TArray<FPoint> Sites;
    TArray<P> Points;
    FNightShape Shape;
    P Origin;
    int Heads=0,Trunks=0;
    FVector Reference;
    FQuat Facing;
    void Measure(const UPerformer& Model,FRotator Rotation)
    {
        if(!Model.Rig || Model.Skeleton().IsEmpty())return;
        const auto& Rig=*Model.Rig;
        const auto& Mesh=Rig.Surface;
        if(Sites.IsEmpty())
        {
            // Stratify the samples by triangle area at rest so a densely
            // tessellated helmet doesn't outweigh a smooth breastplate.
            TArray<double> Cumulative;
            double Total=0.;
            for(int I=0;I+2<Mesh.Indices.Num();I+=3)
            {
                const auto A=Mesh.Vertices[Mesh.Indices[I]].Bind;
                const auto B=Mesh.Vertices[Mesh.Indices[I+1]].Bind;
                const auto C=Mesh.Vertices[Mesh.Indices[I+2]].Bind;
                Total+=((B-A)^(C-A)).Size();
                Cumulative.Add(Total);
            }
            TArray<bool> Main;
            Main.Init(false,Rig.Names.Num());
            for(FName Name: {FName("pelvis"),FName("chest"),FName("neck"),FName("waist"),FName("keel"),FName("spine")})
            {
                const int I=Rig.Bone(Name);
                if(I!=INDEX_NONE)Main[I]=true;
            }
            Main[0]=true;
            constexpr int Samples=1024;
            int Face=0;
            for(int J=0;J<Samples && !Cumulative.IsEmpty();++J)
            {
                const double Cut=Total*(.5+J)/Samples;
                while(Face+1<Cumulative.Num() && Cumulative[Face]<Cut)++Face;
                const int I=int(Mesh.Indices[3*Face+J%3]);
                const auto& V=Mesh.Vertices[I];
                const bool Head=V.Vital>=128,Core=Main[V.Joint[0]] && !Head;
                Heads+=Head;
                Trunks+=Core;
                Sites.Add({I,Head,Core});
            }
            Points.SetNumUninitialized(Sites.Num());
        }
        Shape.Update(Mesh,Model.Skeleton());
        const auto T=Model.GetComponentTransform();
        Reference=T.GetLocation();
        Facing=Rotation.Quaternion().Inverse();
        const auto Basis=Facing*T.GetRotation();
        for(int I=0;I<Sites.Num();++I)
        {
            const FVector Vertex=Shape.Vertex(Sites[I].Index,Mesh,Rig.Rest);
            Points[I]=P(Basis.RotateVector(Vertex));
        }
    }
    void Append(FString& Out,int Frame,int Lens,FVector Eye,bool Guard,bool Climbing,double Fov=0.)
    {
        Origin=P(Facing.RotateVector(Eye-Reference));
        const float Horizontal=Fov>0.?float(FMath::Tan(FMath::DegreesToRadians(Fov*.5))):.8847253f;
        const float Vertical=Horizontal*9.f/16.f;
        int Head=0,Core=0,Inside=0,Close=0;
        for(int I=0;I<Points.Num();++I)
        {
            const P D=Points[I]-Origin;
            if(D.X<10.f || FMath::Abs(D.Y)>D.X*Horizontal || FMath::Abs(D.Z)>D.X*Vertical)continue;
            ++Inside;
            Head+=int(Sites[I].Head);
            Core+=int(Sites[I].Core);
            Close+=D.X<35.f;
        }
        Out+=FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n"),
            Frame,Lens,int(Guard),int(Climbing),Inside,Points.Num(),Head,Heads,Core,Trunks,Close);
    }
};
#endif
