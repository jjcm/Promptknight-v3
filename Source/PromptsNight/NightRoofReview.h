#pragma once
#if !UE_BUILD_SHIPPING
#include "NightBuggy.h"
#include "NightStructure.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraTypes.h"
#include "Misc/FileHelper.h"

// Drive every orbit through the very same replicated damage state. Physics
// deliberately omits decorative timber and trim. For this check use the
// original triangles, including narrow rails a sphere sweep may never see.
// A rendered run uses the uploaded sections to include ornamental details.
// A NullRHI run still has the raw panels, with most small trim omitted.
struct FNightRoofReview
{
    using V=FVector;
    struct FFace
    {
        int Panel;
        V A,B,C;
        double Middle(int Axis) const{return (A[Axis]+B[Axis]+C[Axis])/3.;}
    };
    struct FBranch
    {
        FBox Box{ForceInit};
        int Start=0,Stop=0,Left=-1,Right=-1;
    };
    struct FLens
    {
        double Yaw,Pitch;
        ANightBuggy::FOrbit Arm{};
    };
    TArray<FFace> Faces;
    TArray<FBranch> Tree;
    TArray<FLens> Lenses;
    FString Table;

    int Branch(int Start,int Stop,int Depth)
    {
        int Where=Tree.AddDefaulted();
        FBranch Node;
        Node.Start=Start;
        Node.Stop=Stop;
        for(int N=Start;N<Stop;++N)
        {
            const auto& Face=Faces[N];
            Node.Box+=Face.A;
            Node.Box+=Face.B;
            Node.Box+=Face.C;
        }
        Node.Box=Node.Box.ExpandBy(.01);
        if(Stop-Start>12 && Depth<32)
        {
            const V D=Node.Box.GetExtent();
            const int Axis=D.X>D.Y?(D.X>D.Z?0:2):(D.Y>D.Z?1:2);
            const double Split=Node.Box.GetCenter()[Axis];
            int Mid=Start;
            for(int I=Start;I<Stop;++I)if(Faces[I].Middle(Axis)<Split)Faces.Swap(I,Mid++);
            if(Mid==Start || Mid==Stop)Mid=(Start+Stop)/2;
            Node.Left=Branch(Start,Mid,Depth+1);
            Node.Right=Branch(Mid,Stop,Depth+1);
        }
        Tree[Where]=Node;
        return Where;
    }
    int Blocker(const FNightArchitecture& Art,int At,const V& Eye,const V& Target,const V& Delta,const V& Inv) const
    {
        const auto& Node=Tree[At];
        if(!FMath::LineBoxIntersection(Node.Box,Eye,Target,Delta,Inv))return -1;
        if(Node.Left!=-1)
        {
            const int Left=Blocker(Art,Node.Left,Eye,Target,Delta,Inv);
            return Left!=-1?Left:Blocker(Art,Node.Right,Eye,Target,Delta,Inv);
        }
        for(int I=Node.Start;I<Node.Stop;++I)
        {
            const auto& F=Faces[I];
            if(!Art.IsLive(F.Panel))continue;
            // Two-sided segment test. Ignore loose damage fragments.
            const V AB=F.B-F.A,AC=F.C-F.A;
            const V Cross=Delta^AC;
            const double Den=AB|Cross;
            if(FMath::Abs(Den)<1.e-7)continue;
            const V Offset=Eye-F.A;
            const double U=(Offset|Cross)/Den;
            if(U<0. || U>1.)continue;
            const V Side=Offset^AB;
            const double W=(Delta|Side)/Den;
            if(W<0. || U+W>1.)continue;
            const double T=(AC|Side)/Den;
            if(T>0. && T<1.)return F.Panel;
        }
        return -1;
    }
    bool Begin(const FNightArchitecture& Art,V From,V To)
    {
        FBox Near(ForceInit);
        Near+=From;
        Near+=To;
        Near=Near.ExpandBy(V(1280.,1280.,3600.));
        Faces.Reset();
        Tree.Reset();
        for(int I=0;I<Art.Panels.Num();++I)
        {
            const auto& Part=Art.Panels[I];
            if(!Art.IsLive(I))continue;
            if(auto* Model=Part.Model.Get())
            {
                const auto Transform=Model->GetComponentTransform();
                for(int Slot:{Part.Section,Part.ClothSection})
                {
                    auto* Section=Slot>=0?Model->GetProcMeshSection(Slot):nullptr;
                    if(!Section || !Near.Intersect(Section->SectionLocalBox.TransformBy(Transform)))continue;
                    const auto& Indices=Section->ProcIndexBuffer;
                    const auto Point=[&](int J){return Transform.TransformPosition(Section->ProcVertexBuffer[Indices[J]].Position);};
                    for(int J=0;J<Indices.Num();J+=3)Faces.Add(FFace{I,Point(J),Point(J+1),Point(J+2)});
                }
                continue;
            }
            for(const auto* Mesh:{Part.Paint.Get(),Part.Cloth.Get()})
            {
                if(!Mesh || Mesh->P.IsEmpty())continue;
                FBox Whole(Mesh->P);
                if(!Near.Intersect(Whole))continue;
                for(int J=0;J<Mesh->I.Num();J+=3)
                {
                    const V P=Mesh->P[Mesh->I[J]],Q=Mesh->P[Mesh->I[J+1]],R=Mesh->P[Mesh->I[J+2]];
                    FBox Bounds(ForceInit);
                    Bounds+=P;
                    Bounds+=Q;
                    Bounds+=R;
                    if(Near.Intersect(Bounds))Faces.Add(FFace{I,P,Q,R});
                }
            }
        }
        if(Faces.IsEmpty())return false;
        Branch(0,Faces.Num(),0);
        Lenses.Reset();
        const bool Wide=FParse::Param(FCommandLine::Get(),TEXT("NightWideEaves"));
        for(double Pitch:{-10.,-27.,5.,-49.,16.,-33.})
        {
            if(!Wide && (Pitch<-27. || Pitch>5.))continue;
            for(double Yaw:{0.,33.,-40.,87.,-87.,60.,-60.,113.,-113.,147.,-147.,180.})
                Lenses.Add(FLens{Yaw,Pitch});
        }
        Table=TEXT("frame,time,station,speed,yaw,pitch,seat,ax,ay,az,tilt,fov,reach,on,clear,head,range,obstacle,body\n");
        UE_LOG(LogTemp,Display,TEXT("Night roof review %d faces, %d branches, %d views"),Faces.Num(),Tree.Num(),Lenses.Num());
        return true;
    }
    void Measure(ANightBuggy& Car,const FNightArchitecture& Art,int Frame,double T,double Station,double Heading)
    {
        const auto Save=Car.Orbit;
        const V Here=Car.GetActorLocation();
        for(auto& Lens:Lenses)
        {
            Car.Orbit=Lens.Arm;
            FMinimalViewInfo View;
            Car.DriveView(FRotator(Lens.Pitch,Heading+Lens.Yaw,0.),View);
            Lens.Arm=Car.Orbit;
            const V Eye=View.Location;
            const double Edge=FMath::Tan(FMath::DegreesToRadians(View.FOV*.5));
            const auto Back=View.Rotation.Quaternion().Inverse();
            const V Arm=FRotator(0.,Heading,0.).UnrotateVector(Eye-Here);
            for(int I=0;I<Car.Seats();++I)
            {
                const auto Seat=Car.SeatAt(I);
                int In=0,Clear=0,Head=0,Id=-1,Body=-1;
                const double Range=V::Distance(Eye,Seat.TransformPosition(V(0.,0.,50.)));
                for(int K=0;K<6;++K)
                {
                    // Torso at 38 cm above the hip, head at 74 cm. Left,
                    // centre and right coverage count separately for each.
                    const V At=Seat.TransformPosition(V(0.,(K%3-1)*(K<3?21.:14.),K<3?38.:74.));
                    const V Local=Back.RotateVector(At-Eye);
                    if(Local.X<12. || FMath::Abs(Local.Y)>Local.X*Edge || FMath::Abs(Local.Z)>Local.X*Edge*9./16.)continue;
                    ++In;
                    const V Ray=At-Eye;
                    const int Hit=Blocker(Art,0,Eye,At,Ray,Ray.Reciprocal());
                    if(Hit<0){++Clear;Head+=K>=3;}
                    else Id=Hit;
                }
                if(In>Clear)
                {
                    FHitResult Hit;
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(RoofReview),false,&Car);
                    if(Car.Driver)Query.AddIgnoredActor(Car.Driver);
                    if(Car.GetWorld()->LineTraceSingleByChannel(Hit,Eye,Seat.TransformPosition(V(0,0,74)),ECC_Camera,Query))Body=1;
                    else Body=0;
                }
                Table+=FString::Printf(TEXT("%d,%.4f,%.1f,%.1f,%.0f,%.0f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.4f,%d,%d,%d,%.2f,%d,%d\n"),
                    Frame,T,Station,double(Car.Speed()),Lens.Yaw,Lens.Pitch,I,Arm.X,Arm.Y,Arm.Z,View.Rotation.Pitch,
                    double(View.FOV),Lens.Arm.Reach,In,Clear,Head,Range,Id,Body);
            }
        }
        Car.Orbit=Save;
    }
};
#endif
