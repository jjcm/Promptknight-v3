#include "NightChecks.h"

#if !UE_BUILD_SHIPPING
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Performer.h"

bool NightChecks::Wings(UWorld* World,const TArray<FString>& Keys,const FString& Report)
{
    if(!UWardrobe::IsKey(Report))return false;
    auto* Target=World->SpawnActor<AActor>();
    auto* Model=NewObject<UPerformer>(Target);
    Target->SetRootComponent(Model);
    Model->RegisterComponent();
    FString Rows=TEXT("skin,view,pose,side,span,height,seat_separation,canopy_gap,fastener_error,line_hit,line_depth\n");
    const bool BankTests=FParse::Param(FCommandLine::Get(),TEXT("NightWinds"));
    const bool RodTests=FParse::Param(FCommandLine::Get(),TEXT("NightRods"));
    int Probes=0,Struts=0;
    bool Ok=true;
    int Count=0;
    for(const auto& Id:Keys)
    {
        if(!Model->Dress(Id))return false;
        const auto& R=*Model->Rig;
        const auto& Sling=R.Riser;
        if(BankTests)UE_LOG(LogTemp,Display,TEXT("Wind fork %s %.2f rake %.2f reach %.2f"),*Id,Sling.ForkHeight,Sling.PackRake,Sling.PackReach);
        for(int K=0;K<2;K++)
        {
            const auto& Vertex=R.Surface.Vertices[Sling.Mount[K]];
            int Major=0,Wide=0;
            for(int I=0;I<4;++I)if(Vertex.Weight[I]>Wide){Major=Vertex.Joint[I];Wide=Vertex.Weight[I];}
            const FName Joint=R.Names[Major];
            bool Valid=true;
            if(R.IsHound() || R.IsHuman())Valid=Vertex.Vital<=127 && (Joint=="chest" || Joint=="waist" ||
                                   Joint=="pelvis" || Joint=="clavicleL" || Joint=="clavicleR");
            UE_LOG(LogTemp,Display,TEXT("Wing pin %s %d / %d %s %.2f %.2f %.2f %s"),*Id,K,Sling.Mount[K],
                   *Joint.ToString(),Vertex.Bind.X,Vertex.Bind.Y,Vertex.Bind.Z,Valid?TEXT("ok"):TEXT("CHECK"));
            if(!Valid)Ok=false;
        }
        FNightShape Surface;
        int Fail=0;
        double Closest=1.e6,Spacing=1.e6,Gap=0.;
        for(int Mode=0;Mode<2;Mode++)
        {
            Model->Motion.Reset(R);
            for(int J=0;J<96;++J)
            {
                const double Phase=J/96.;
                const double T=Phase*2.*PI/1.25;
                const FVector Air(FMath::Sin(T*2.5)*518.,FMath::Cos(T*1.25)*523.,-423.);
                if(!Mode)Model->Pose("glide",Phase);
                else
                {
                    FNightDrive D;
                    D.Gun=0;D.Airborne=true;D.Gliding=true;
                    D.Velocity=FVector3f(Air);
                    D.FloorDistance=J<86?600.:float(95-J)*11.f;
                    Model->Drive(D,1.f/24.f);
                }
                const auto Pose=Sling.Fly(R,Model->Skeleton(),T,Air);
                Surface.Update(R.Surface,Model->Skeleton());
                const double Width=FVector::Distance(Pose.Anchor[0],Pose.Anchor[1]);
                Spacing=FMath::Min(Spacing,Width);
                // Bound by a cross-section below both sides of the fabric,
                // including its ribs. Compare every skinned vertex.
                double Clearance=1.e6;
                for(int K=0;K<R.Surface.Vertices.Num();++K)
                {
                    const auto V=Pose.Wing.InverseTransformPosition(Surface.Vertex(K,R.Surface,R.Rest));
                    const double U=FMath::Abs(V.Y)/207.;
                    if(U>1.06)continue;
                    const double Roof=-9.-43.*U*U+7.2*cos(PI*U*2.);
                    Clearance=FMath::Min(Clearance,Roof-V.Z);
                }
                Closest=FMath::Min(Closest,Clearance);
                for(int K=0;K<2;++K)
                {
                    const FVector Anchor=Surface.Vertex(Sling.Mount[K],R.Surface,R.Rest);
                    double Drift=(Anchor-Pose.Anchor[K]).Size();
                    Gap=FMath::Max(Gap,Drift);
                    for(int L=-1;L<3;++L)
                    {
                        const bool Pin=L<0;
                        const auto A=Pin?Anchor:Pose.Bridle[K];
                        const auto B=Pin?Pose.Bridle[K]:Pose.End(K,L);
                        const auto D=(B-A).GetSafeNormal();
                        const double Socket=Pin?6.:0.;
                        FNightContact Hit;
                        Hit.Distance=(B-A).Size()-Socket;
                        const bool Crossed=Surface.Cast(R.Surface,R.Rest,A+D*Socket,D,Hit);
                        Rows.Appendf(TEXT("%s,%d,%d,%d,%d,%.2f,%.4f,%.4f,%.6f,%d,%.4f\n"),*Id,Mode,J,K,L,
                            Sling.Height,Width,Clearance,Drift,int(Crossed),Crossed?Hit.Distance+Socket:0.);
                        if(Crossed || Drift>.01 || Width<5. || Clearance<3.)++Fail;
                        if(Pin && RodTests)
                        {
                            FVector X,Y;
                            D.FindBestAxisVectors(X,Y);
                            for(int I=0;I<10;++I)
                            {
                                // Both the shaft (radius 2.60) and the
                                // slightly thicker luminous sleeve.
                                const double Angle=I*(PI/5.);
                                const FVector Offset=(X*FMath::Cos(Angle)+Y*FMath::Sin(Angle))*2.78;
                                FNightContact Edge;
                                Edge.Distance=(B-A).Size()-Socket;
                                Struts++;
                                if(Surface.Cast(R.Surface,R.Rest,A+D*Socket+Offset,D,Edge))
                                {
                                    if(Fail<6)
                                    {
                                        const auto& Tip=R.Surface.Vertices[R.Surface.Indices[3*Edge.Face]];
                                        const FVector At=A+D*(Edge.Distance+Socket)+Offset;
                                        UE_LOG(LogTemp,Display,TEXT("Post clip %s %d/%d %d ring %d along %.2f / %.2f on %s at %.1f %.1f %.1f"),
                                               *Id,Mode,J,K,I,Edge.Distance+Socket,(B-A).Size(),
                                               *R.Names[Tip.Joint[0]].ToString(),At.X,At.Y,At.Z);
                                    }
                                    Fail++;
                                }
                            }
                        }
                    }
                }
                if(BankTests)
                {
                    // Challenge the outer cords across full input corners,
                    // a neutral pitch/bank, and the first half of the release.
                    // Test their visible radius as well as their centreline.
                    for(int Bank=-1;Bank<=1;++Bank)
                    for(int Tilt=-1;Tilt<=1;++Tilt)
                    for(double Fold:{0.,.36})
                    {
                        const auto Alternate=Sling.Fly(R,Model->Skeleton(),T,FVector(520.*Tilt,520.*Bank,-423.),Fold);
                        for(int K=0;K<2;++K)
                        for(int L=0;L<3;++L)
                        {
                            const FVector A=Alternate.Bridle[K];
                            const FVector Vector=Alternate.End(K,L)-A;
                            const FVector D=Vector.GetSafeNormal();
                            FVector X,Y;
                            D.FindBestAxisVectors(X,Y);
                            for(int Corner=-1;Corner<6;++Corner)
                            {
                                const double Angle=Corner*(PI/3.);
                                const FVector Offset=Corner<0?FVector::ZeroVector:
                                    (X*FMath::Cos(Angle)+Y*FMath::Sin(Angle))*1.02;
                                FNightContact Hit;
                                Hit.Distance=Vector.Size();
                                Probes++;
                                if(Surface.Cast(R.Surface,R.Rest,A+Offset,D,Hit))
                                {
                                    if(Fail<12)UE_LOG(LogTemp,Display,TEXT("Wind clip %s %d/%d %d %d bank %d pitch %d fold %.2f ring %d along %.1f / %.1f"),
                                        *Id,Mode,J,K,L,Bank,Tilt,Fold,Corner,Hit.Distance,Vector.Size());
                                    Fail++;
                                }
                            }
                        }
                    }
                }
                Count++;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Wing test %s @ %.1f cm. Min span %.1f gap %.2f drift %.6f flags %d"),*Id,
               Sling.Height,Spacing,Closest,Gap,Fail);
        if(Fail)Ok=false;
    }
    if(RodTests)UE_LOG(LogTemp,Display,TEXT("Post probes %d"),Struts);
    if(BankTests)UE_LOG(LogTemp,Display,TEXT("Wind probes %d"),Probes);
    Target->Destroy();
    UE_LOG(LogTemp,Display,TEXT("Night bridles %s %d poses"),Ok?TEXT("passed"):TEXT("failed"),Count);
    return FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
                 FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Ok;
}
#endif
