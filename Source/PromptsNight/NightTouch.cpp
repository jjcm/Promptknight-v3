#include "NightTouch.h"
#if !UE_BUILD_SHIPPING
#include "Wardrobe.h"
#include "Misc/FileHelper.h"

float FNightTouch::FDistance::Sample(FVector3f V) const
{
    const FVector3f U=(V-Origin)/Step;
    const FVector3f A=U.ComponentMax(FVector3f::ZeroVector).ComponentMin(FVector3f(X-1,Y-1,Z-1));
    const int I=FMath::Min(int(A.X),X-2),J=FMath::Min(int(A.Y),Y-2),K=FMath::Min(int(A.Z),Z-2);
    const int8* P=Data+((I*Y+J)*Z+K);
    auto Planar=[&](const int8* Q)
    {
        return FMath::Lerp(FMath::Lerp(float(Q[0]),float(Q[1]),A.Z-K),
                           FMath::Lerp(float(Q[Z]),float(Q[Z+1]),A.Z-K),A.Y-J);
    };
    const float D=FMath::Lerp(Planar(P),Planar(P+Y*Z),A.X-I)/16.f;
    const float Outside=(U-A).SizeSquared()*Step*Step;
    return Outside<=0?D:FMath::Sqrt(Outside+FMath::Square(FMath::Max(0.f,D)))+FMath::Min(D,0.f);
}

bool FNightTouch::Begin(const FNightRig& Rig)
{
    Name=Rig.Id;
    const auto* Options=FCommandLine::Get();
    if(Rig.Harness.Base>=0 || FParse::Param(Options,TEXT("NightTailor")))Mounted=&Rig;
    Character=&Rig;
    Trace=!Mounted && FParse::Param(Options,TEXT("NightReadHands")) && (Rig.IsHuman() || Rig.IsOctopus());
    if(Trace)
    {
        Detail=TEXT("hz,profile,gun,frame,key,hand,release,min,vertex,x,y,z,main,weight,second,part,roll,pitch,yaw,baseX,baseY,baseZ,palmX,palmY,palmZ,forearm,qex,qey,qez,qew,qwx,qwy,qwz,qww\n");
        Wrist[0]=Rig.Bone("wristR");
        Wrist[1]=Rig.Bone("wristL");
        Tip[0]=Rig.Bone("palmR");
        Tip[1]=Rig.Bone("palmL");
        if(Rig.IsOctopus())for(int K=0;K<2;++K)
        {
            Wrist[K]=Rig.Bone(FName(*FString::Printf(TEXT("t%d_7"),Rig.Arms[K])));
            Tip[K]=Rig.Bone(FName(*FString::Printf(TEXT("t%d_8"),Rig.Arms[K])));
        }
        for(int K=0;K<2;++K)if(Wrist[K]<=0 || Tip[K]<=0)return false;
    }
    const TCHAR* Path=Mounted?TEXT("QA/Hulls.bin"):TEXT("QA/Sockets.bin");
    if(!FFileHelper::LoadFileToArray(Storage,*(FPaths::ProjectSavedDir()/Path)))return false;
    if(Storage.Num()<124 || FMemory::Memcmp(Storage.GetData(),"PND2",4))return false;
    int Cursor=4;
    for(auto& Gun:Axes)for(auto& Axis:Gun)
    {
        FMemory::Memcpy(&Axis,Storage.GetData()+Cursor,12);
        if(Axis.ContainsNaN() || Axis.Size()>16.f)return false;
        Cursor+=12;
    }
    for(auto& S:Field)
    {
        if(Cursor+28>Storage.Num())return false;
        const uint8* Src=Storage.GetData()+Cursor;
        FMemory::Memcpy(&S.X,Src,4);
        FMemory::Memcpy(&S.Y,Src+4,4);
        FMemory::Memcpy(&S.Z,Src+8,4);
        FMemory::Memcpy(&S.Step,Src+12,4);
        FMemory::Memcpy(&S.Origin,Src+16,12);
        Cursor+=28;
        if(S.Step<=0 || S.Origin.ContainsNaN() || !FMath::IsFinite(S.Step))return false;
        if(S.X<2 || S.X>768 || S.Y<2 || S.Y>512 || S.Z<2 || S.Z>512)return false;
        S.Extent=S.Origin+FVector3f(S.X-1,S.Y-1,S.Z-1)*S.Step;
        S.Data=reinterpret_cast<const int8*>(Storage.GetData()+Cursor);
        if(Storage.Num()-Cursor<S.X*S.Y*S.Z)return false;
        if(Mounted || (&S-Field)%3)
        {
            // Part() depends on each grid wall being outside the model.
            for(int I=0;I<S.X;++I)for(int J=0;J<S.Y;++J)
            {
                const int8* A=S.Data+(I*S.Y+J)*S.Z;
                if(A[0]<=0 || A[S.Z-1]<=0)return false;
                if(I==0 || J==0 || I==S.X-1 || J==S.Y-1)
                    for(int K=1;K<S.Z-1;++K)if(A[K]<=0)return false;
            }
        }
        Cursor+=S.X*S.Y*S.Z;
    }
    if(Storage.Num()!=Cursor)return false;
    const auto& Mesh=Rig.Surface;
    if(Mounted)
    {
        for(int I=0;I<Rig.Rest.Num();++I)Weights.Add(I);
        Seen.SetNumZeroed(Mesh.Vertices.Num());
        Hands.Init(false,Mesh.Vertices.Num());
        if(Rig.Harness.Base<0)
        {
            // Audit everything outside the active grasp, including the
            // sleeve and supporting shoulder. Contact at a stock is expected.
            TSet<int> Allowed;
            for(int K=0;K<2;++K)
            {
                if(Rig.IsHuman())
                {
                    Allowed.Add(Rig.Bone(K?"wristL":"wristR"));
                    const int Palm=Rig.Bone(K?"palmL":"palmR");
                    Allowed.Add(Palm);
                    for(int J:Rig.HandLinks(K,Palm))Allowed.Add(J);
                }
                if(Rig.IsOctopus())for(int I=6;I<10;++I)
                    Allowed.Add(Rig.Bone(FName(*FString::Printf(TEXT("t%d_%d"),Rig.Arms[K],I))));
            }
            for(int J=0;J<Mesh.Vertices.Num();++J)
            {
                const auto& V=Mesh.Vertices[J];
                int Total=0;
                for(int B=0;B<4;++B)if(Allowed.Contains(V.Joint[B]))Total+=V.Weight[B];
                Hands[J]=Total>124;
            }
        }
        Report=TEXT("skin,hz,profile,gun,frame,visible,scale,cell,slide,lower_cm,vertices,inner,deepest,part,x,y,z,clip,rig_mm,link,link_side,bearing_x,bearing_y,bearing_z,link_part\n");
        return true;
    }
    TArray<float> Areas;
    Areas.SetNumZeroed(Mesh.Vertices.Num());
    for(int F=0;F+2<Mesh.Indices.Num();F+=3)
    {
        const uint32* Triangle=Mesh.Indices.GetData()+F;
        const FVector3f A=Mesh.Vertices[Triangle[0]].Bind;
        const FVector3f B=Mesh.Vertices[Triangle[1]].Bind;
        const FVector3f C=Mesh.Vertices[Triangle[2]].Bind;
        const float Area=((B-A)^(C-A)).Size()/6.f;
        for(int I=0;I<3;++I)Areas[Triangle[I]]+=Area;
    }
    for(int K=0;K<2;++K)
    {
        TArray<int> Mask;
        if(Rig.IsHuman())
        {
            const int Palm=Rig.Bone(K?"palmL":"palmR");
            Mask={Rig.Bone(K?"wristL":"wristR"),Palm};
            Mask.Append(Rig.HandLinks(K,Palm));
        }
        if(Rig.IsOctopus())for(int I=6;I<10;++I)
            Mask.Add(Rig.Bone(FName(*FString::Printf(TEXT("t%d_%d"),Rig.Arms[K],I))));
        for(int I=0;I<Mesh.Vertices.Num();++I)
        {
            const auto& V=Mesh.Vertices[I];
            int W=0;
            for(int J=0;J<4;++J)if(Mask.Contains(V.Joint[J]))W+=V.Weight[J];
            if(W<=.49f*255 || Areas[I]<=.00001f)continue;
            auto& Site=Sites[K].AddDefaulted_GetRef();
            Site.Area=Areas[I];
            Site.Id=I;
            for(int J=0;J<4;++J)
            {
                Site.Joint[J]=V.Joint[J];
                Site.Weight[J]=V.Weight[J];
                Site.Offset[J]=V.Bind-Rig.Rest[V.Joint[J]];
                if(V.Weight[J])Weights.AddUnique(V.Joint[J]);
            }
        }
        if(Sites[K].IsEmpty())return false;
    }
    Report=TEXT("skin,hz,profile,gun,frame,visible,release,hand,count,min_cm,touch_cm2,deep_cm2,scale,cell,slide,cell_gap_cm,cell_cm2\n");
    return true;
}

void FNightTouch::Observe(TConstArrayView<FVector3f> P,TConstArrayView<FQuat4f> R,const FNightFrame& Pose,
                          int Profile,int Gun,int Weapon,int Hz,int Index,float Free)
{
    if(Weapon<0 || Weapon>=5 || Pose.PropScale<.01f)return;
    const auto* Parts=Field+3*Weapon;
    const FVector3f Cell=Axes[Weapon][0]*Pose.Mechanism.X;
    const FVector3f Slide=Axes[Weapon][1]*Pose.Mechanism.Y;
    // Express each influencing joint in prop coordinates once per frame.
    // The acceptance test still visits every measured skin vertex.
    const float InvScale=1.f/Pose.PropScale;
    struct FBasis{FVector3f O,X,Y,Z;};
    FBasis Basis[256];
    for(int I:Weights)
    {
        const auto Mat=Pose.PropRotation.Inverse()*R[I];
        Basis[I]={Pose.PropRotation.UnrotateVector(P[I]-Pose.Prop)*InvScale,
                  Mat.GetAxisX()*InvScale,Mat.GetAxisY()*InvScale,Mat.GetAxisZ()*InvScale};
    }
    if(Mounted)
    {
        // Independent of the support-plane solver. Reject whole blocks by
        // conservative bounds for all four joint contributions. Skin each
        // remaining vertex once and test against the three moving parts.
        ++Epoch;
        const auto& Mesh=Mounted->Surface;
        const float Limit=3.5f*InvScale;
        float Gap=Limit;
        FBox3f Area(Parts[0].Origin,Parts[0].Extent);
        Area+=Parts[1].Origin+Cell;
        Area+=Parts[1].Extent+Cell;
        Area+=Parts[2].Origin+Slide;
        Area+=Parts[2].Extent+Slide;
        Area=Area.ExpandBy(Limit);
        int N=0,Count=0,Bone=-1,Part=-1,Deep=-1;
        FVector3f Near=FVector3f::ZeroVector;
        for(const auto& G:Mesh.Groups)
        {
            FBox3f Box(ForceInit);
            for(int K=G.From;K<G.From+G.Links;++K)
            {
                const auto& Link=Mesh.Bounds[K];
                const FBasis& A=Basis[Link.Joint];
                const auto& O=Link.Offset;
                const auto Center=A.O+O.X*A.X+O.Y*A.Y+O.Z*A.Z;
                const FVector3f Radius(Link.Radius*InvScale);
                Box+=Center+Radius;
                Box+=Center-Radius;
            }
            if(!Box.Intersect(Area))continue;
            for(int K=G.Start;K<G.Start+G.Count;++K)
            {
                const int Id=Mesh.Indices[K];
                if(Seen[Id]==Epoch || Hands[Id])continue;
                Seen[Id]=Epoch;
                const auto& V=Mesh.Vertices[Id];
                FVector3f Value=FVector3f::ZeroVector;
                for(int J=0;J<4;++J)if(V.Weight[J])
                {
                    const int B=V.Joint[J];
                    const FBasis& A=Basis[B];
                    const auto O=V.Bind-Mounted->Rest[B];
                    Value+=(A.O+A.X*O.X+A.Y*O.Y+A.Z*O.Z)*float(V.Weight[J]);
                }
                const auto Local=Value*(1.f/255.f);
                if(!Area.IsInsideOrOn(Local))continue;
                ++N;
                const float Margin=FMath::Max(0.f,Gap);
                const float D0=Parts[0].Part(Local,Margin);
                const float D1=Parts[1].Part(Local-Cell,Margin);
                const float D2=Parts[2].Part(Local-Slide,Margin);
                const float D=FMath::Min3(D0,D1,D2);
                if(D<-.1f)++Count;
                if(D<Gap)
                {
                    Gap=D;
                    Deep=Id;
                    Bone=V.Joint[0];
                    Part=D==D0?0:D==D1?1:2;
                    Near=Local;
                }
            }
        }
        if(Deep>=0 && Gap<=0.f && FParse::Param(FCommandLine::Get(),TEXT("NightReadShell")))
        {
            const auto& Vertex=Mesh.Vertices[Deep];
            FString Line;
            for(int J=0;J<4 && Vertex.Weight[J];++J)
                Line+=FString::Printf(TEXT("%s.%d "),*Mounted->Names[Vertex.Joint[J]].ToString(),Vertex.Weight[J]);
            if(Mounted->IsOctopus())for(int H=0;H<5;++H)
            {
                const int B=Mounted->Belly.Free[Mounted->Arms[0]].Bones[H];
                const auto& O=Basis[B].O;
                Line+=FString::Printf(TEXT("s%d(%.1f %.1f %.1f) "),H,O.X,O.Y,O.Z);
            }
            UE_LOG(LogTemp,Display,TEXT("Shell %s %d/%d/%d v%d %s"),*Name,Profile,Gun,Index,Deep,*Line);
        }
        // Sample the moving rods separately from the receiver bearings,
        // which must seat in the case. Measure each capsule against all
        // three parts at the same time as the deformed body.
        FString Hardware;
        if(Mounted->IsRay())
        {
            double Closest=BIG_NUMBER;
            FVector Endpoint(0.);
            int Link=-1,Side=-1,Object=-1;
            for(int H=0;H<2;++H)
            {
                int Id=Mounted->Harness.Pin[H];
                if(!Mesh.Vertices.IsValidIndex(Id))continue;
                const auto& V=Mesh.Vertices[Id];
                FVector3f Pin(0.f);
                for(int J=0;J<4;++J)if(V.Weight[J])
                {
                    const int K=V.Joint[J];
                    const auto& A=Basis[K];
                    const auto U=V.Bind-Mounted->Rest[K];
                    Pin+=(A.O+A.X*U.X+A.Y*U.Y+A.Z*U.Z)*(float(V.Weight[J])/255.f);
                }
                FNightHarness::FArm L(Weapon,H,FVector(Pin));
                auto SampleLink=[&](int Where,FVector A,FVector B,double Radius)
                {
                    const int Taps=FMath::Clamp(FMath::CeilToInt((A-B).Size()/.53),1,256);
                    for(int I=0;I<=Taps;++I)
                    {
                        const FVector3f Point(FMath::Lerp(A,B,double(I)/Taps));
                        const float Values[]={Parts[0].Sample(Point),Parts[1].Sample(Point-Cell),Parts[2].Sample(Point-Slide)};
                        for(int K=0;K<3;++K)if(Values[K]-Radius<Closest)
                        {
                            Closest=Values[K]-Radius;Link=Where;Side=H;Endpoint=L.Foot;Object=K;
                        }
                    }
                };
                const FVector Out(0.,H?1.:-1.,0.);
                SampleLink(0,L.Pivot,L.Bend,1.85);
                SampleLink(1,L.Bend,L.Foot,1.66);
                SampleLink(2,L.Foot-Out*3.46,L.Foot+Out*3.78,2.04);
                SampleLink(3,L.Bend-Out*1.96,L.Bend+Out*2.28,2.14);
            }
            Hardware=FString::Printf(TEXT("%.3f,%d,%d,%.2f,%.2f,%.2f,%d"),Closest*10.*Pose.PropScale,Link,Side,
                                      Endpoint.X,Endpoint.Y,Endpoint.Z,Object);
        }
        Report+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%.5f,%.5f,%.5f,%.4f,%d,%d,%s,%d,%.3f,%.3f,%.3f,%s,%s\n"),
            *Name,Hz,Profile,Gun,Index,Weapon,Pose.PropScale,Pose.Mechanism.X,Pose.Mechanism.Y,Gap*Pose.PropScale,
            N,Count,Bone<0?TEXT("-"):*Mounted->Names[Bone].ToString(),Part,Near.X,Near.Y,Near.Z,Profile<0?*Cue:TEXT("-"),*Hardware);
        return;
    }
    for(int K=0;K<2;++K)
    {
        float Gap=BIG_NUMBER,Contact=0,Deep=0,Closest=BIG_NUMBER,Patch=0;
        FVector3f Most=FVector3f::ZeroVector;
        int Worst=-1;
        for(const FSite& V:Sites[K])
        {
            FVector3f Z=FVector3f::ZeroVector;
            for(int I=0;I<4;++I)if(V.Weight[I])
            {
                const FBasis& A=Basis[V.Joint[I]];
                const FVector3f& B=V.Offset[I];
                Z+=(A.O+A.X*B.X+A.Y*B.Y+A.Z*B.Z)*float(V.Weight[I]);
            }
            const FVector3f Local=Z*(1.f/255.f);
            const float Limit=FMath::Max(.62f,Gap)*InvScale;
            const float Column=Parts[1].Part(Local-Cell,FMath::Max(.62f,Closest)*InvScale);
            const float D=FMath::Min3(Parts[0].Sample(Local),Column,Parts[2].Part(Local-Slide,Limit))*Pose.PropScale;
            Closest=FMath::Min(Closest,Column*Pose.PropScale);
            if(FMath::Abs(Column*Pose.PropScale)<.62f)Patch+=V.Area;
            if(D<Gap){Gap=D;Most=Local;Worst=V.Id;}
            if(FMath::Abs(D)<.62f)Contact+=V.Area;
            if(D<-1.f)Deep+=V.Area;
        }
        Report+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%.4f,%d,%d,%.4f,%.3f,%.3f,%.4f,%.5f,%.5f,%.4f,%.3f\n"),
            *Name,Hz,Profile,Gun,Index,Weapon,Free,K,Sites[K].Num(),Gap,Contact,Deep,Pose.PropScale,
            Pose.Mechanism.X,Pose.Mechanism.Y,Closest,Patch);
        if(Trace && Worst>=0)
        {
            int W=Wrist[K],T=Tip[K],E=Character->Parents[W];
            const auto& Skin=Character->Surface.Vertices[Worst];
            const auto O=Pose.PropRotation.Inverse();
            const auto ELocal=O*R[E],WLocal=O*R[W];
            const auto Q=WLocal.Rotator();
            const auto B=O.RotateVector(P[W]-Pose.Prop)*InvScale;
            const auto A=O.RotateVector(P[T]-Pose.Prop)*InvScale;
            Detail+=FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%.5f,%.5f,%d,%.4f,%.4f,%.4f,%s,%d,%s,%d,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n"),
                Hz,Profile,Gun,Index,Weapon,K,Free,Gap,Worst,Most.X,Most.Y,Most.Z,*Character->Names[Skin.Joint[0]].ToString(),Skin.Weight[0],
                *Character->Names[Skin.Joint[1]].ToString(),Skin.Weight[1],Q.Roll,Q.Pitch,Q.Yaw,B.X,B.Y,B.Z,A.X,A.Y,A.Z,R[W].AngularDistance(R[E])*57.29578,
                ELocal.X,ELocal.Y,ELocal.Z,ELocal.W,WLocal.X,WLocal.Y,WLocal.Z,WLocal.W);
        }
    }
}

bool FNightTouch::Finish(const FString& FileName) const
{
    if(Trace && !FFileHelper::SaveStringToFile(Detail,
        *(FPaths::ProjectSavedDir()/TEXT("QA")/(FileName+TEXT("-")+Name+TEXT("-patch.csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
    return FFileHelper::SaveStringToFile(Report,
        *(FPaths::ProjectSavedDir()/TEXT("QA")/(FileName+TEXT("-")+Name+(Mounted?TEXT("-hull.csv"):TEXT("-touch.csv")))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
#endif
