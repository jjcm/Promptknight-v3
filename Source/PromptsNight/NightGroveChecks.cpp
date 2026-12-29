#include "NightPilot.h"
#if !UE_BUILD_SHIPPING
#include "NightMode.h"
#include "NightIsland.h"
#include "NightEcology.h"
#include "NightStage.h"
#include "NightSound.h"
#include "NightBook.h"
#include "Wardrobe.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/HUD.h"
#include "UnrealClient.h"

// Replay the two stages of damage on a living instance from the real map.
// Each cut exercises panel visibility, foliage, collision and local debris.
void ANightPilot::TestGrove(float Dt,const FString& Cast)
{
    struct FView
    {
        int Index=0,Block=-1,Frame=0,Every=3,Count=0,Tail=0;
        TArray<FString> Choices;
        FVector Eye,Target,Hit,Blow;
        float Seconds=0;
        FString Dir;
        bool HitOnce=false,Cut=false;
    };
    static FView Run;
    const auto* Cmd=FCommandLine::Get();
    auto* Host=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Host || !Host->Match || !Stage || !Stage->Camera)return;
    const bool Sound=FParse::Param(Cmd,TEXT("DeterministicAudio"));
    if(Run.Tail)
    {
        if(++Run.Tail>90)FPlatformMisc::RequestExit(false);
        return;
    }
    auto Fail=[](const TCHAR* Where)
    {
        UE_LOG(LogTemp,Error,TEXT("Grove test failed at %s"),Where);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    ANightState& State=*Host->Match;
    if(Run.Choices.IsEmpty())
    {
        if(!FParse::Param(Cmd,TEXT("NightSandbox")) || GetNetMode()!=NM_Standalone)return Fail(TEXT("sandbox"));
        FString Tag;
        if(!FParse::Value(Cmd,TEXT("NightOut="),Tag) || !UWardrobe::IsKey(Tag))return Fail(TEXT("tag"));
        FParse::Value(Cmd,TEXT("NightStride="),Run.Every);
        Run.Every=FMath::Clamp(Run.Every,1,100);
        Cast.ParseIntoArray(Run.Choices,TEXT("+"),true);
        if(!Run.Choices.Num())return Fail(TEXT("cast"));
        Run.Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Tag);
        IFileManager::Get().MakeDirectory(*Run.Dir,true);
        Stage->Show(false);
        if(auto* H=GetHUD())H->bShowHUD=false;
        State.Phase=ENightPhase::Battle;
        State.Match=TEXT("Grove");
        State.Seed=4259;
        State.BattleStart=State.Started=NightRules::Now(GetWorld());
        auto* Site=State.Prepare(true);
        if(!Site || !Site->Ready())return Fail(TEXT("island"));
        if(Sound && Book && Book->Temporary)Book->Music=0;
    }
    auto& Site=*State.Island.Get();
    auto* Camera=Stage->Camera.Get();
    if(GetViewTarget()!=Camera)SetViewTarget(Camera);
    if(Run.Block<0)
    {
        const auto& Label=Run.Choices[Run.Index];
        if(Label.Len()!=2 || !Label.IsNumeric())return Fail(TEXT("choice"));
        const int GroveRole=FCString::Atoi(*Label);
        const FString Name=NightNature::Asset(NightNature::EFamily::Canopy,GroveRole/10,GroveRole%10);
        double Grade=-1;
        for(int J=0;J<Site.Obstacles.Num();++J)
        {
            const auto& B=Site.Obstacles[J];
            if(B.Gone || !Site.Architecture.Panels.IsValidIndex(B.Panel))continue;
            const auto& Piece=Site.Architecture.Panels[B.Panel];
            if(!Piece.Wild || Piece.Type!=ENightPart::Timber || !Piece.Group.IsValid())continue;
            const UStaticMesh* Mesh=Piece.Group->GetStaticMesh();
            if(!Mesh || Mesh->GetName()!=Name)continue;
            const double Height=B.Extent.Z/NightNature::StemHalf(GroveRole/10,GroveRole%10);
            const auto* Shapes=Piece.Group.Get();
            const auto Bounds=Mesh->GetBoundingBox();
            const double Crown=FMath::Max(256.,Bounds.Max.Z*Height);
            const FVector Base=B.Center-FVector(0,0,B.Extent.Z-NightNature::StemRoot*Height);
            const double Score=ANightIsland::Normal(Base.X,Base.Y).Z-.174*FMath::Abs(1.05-Height);
            if(Score<Grade)continue;
            const bool Close=FParse::Param(Cmd,TEXT("NightTrunk"));
            const double Lift=Close?154.:Crown*.466;
            double Back=Close?692.:Crown*1.535;
            FParse::Value(Cmd,TEXT("NightGroveRange="),Back);
            const FVector Center=Base+FVector(0,0,Lift);
            FCollisionQueryParams Query(SCENE_QUERY_STAT(GroveCamera),false);
            Query.AddIgnoredComponent(Shapes);
            for(int Sector=0;Sector<9;++Sector)
            {
                const FVector Side=FRotator(0,36.+Sector*40.,0).Vector();
                const FVector Eye=Base+Side*Back+FVector(0,0,Close?137.:Crown*.295);
                // Stop short of the subject's trunk collider when filming bark
                // close up. The foliage component is separate from that box.
                const FVector Front=Center+Side*FMath::Min(Back*.51,88.+1.42*B.Extent.X);
                if(GetWorld()->SweepTestByChannel(Eye,Front,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(72.f),Query))continue;
                if(GetWorld()->LineTraceTestByChannel(Eye,B.Center+Side*92.,ECC_Visibility,Query))continue;
                if(GetWorld()->LineTraceTestByChannel(Eye,Base+FVector(0,0,40)+Side*72.,ECC_Visibility,Query))continue;
                // The trunks block the camera, but the canopies have no collision.
                // Reject a clear line of sight that crosses another crown.
                bool InsideLeaves=false;
                for(const auto& Other:Site.Obstacles)
                {
                    if(Other.Panel==B.Panel || Other.Gone || FVector::DistSquared2D(Other.Center,Eye)>FMath::Square(Back+530.) ||
                       !Site.Architecture.Panels.IsValidIndex(Other.Panel))continue;
                    const auto& Tree=Site.Architecture.Panels[Other.Panel];
                    if(!Tree.Wild || Tree.Type!=ENightPart::Timber || !Tree.Group.IsValid())continue;
                    const UStaticMesh* CrownMesh=Tree.Group->GetStaticMesh();
                    if(!CrownMesh)continue;
                    const FVector Foot=ANightIsland::At(Other.Center.X,Other.Center.Y);
                    const double Scale=(Foot.Z-Other.Center.Z+Other.Extent.Z)/NightNature::StemRoot;
                    const auto Box=CrownMesh->GetBoundingBox();
                    const double Span=Scale*FMath::Max(Box.GetExtent().X,Box.GetExtent().Y);
                    const double H=Scale*Box.Max.Z;
                    const FVector Near=FMath::ClosestPointOnSegment(Foot+FVector(0,0,.68*H),Eye,Center);
                    if(Near.Z<Foot.Z+.31*H || Near.Z>Foot.Z+H+40.)continue;
                    if(FVector::DistSquared2D(Near,Foot)<FMath::Square(Span+122.)){InsideLeaves=true;break;}
                }
                if(InsideLeaves)continue;
                Run.Eye=Eye;
                Run.Target=Center;
                Run.Blow=FRotator(0,61.,0).RotateVector(Side);
                Run.Hit=Base+FVector(0,0,103.)+Run.Blow*B.Extent.X;
                Run.Block=J;
                Grade=Score;
                break;
            }
            if(Grade>.995)break;
        }
        if(Run.Block<0)return Fail(*Name);
        Run.HitOnce=Run.Cut=false;
        Run.Seconds=-.63f;
        UE_LOG(LogTemp,Display,TEXT("Grove framing %s, block %d at %.0f cm frame %d"),
            *Name,Run.Block,FVector::Dist(Run.Eye,Run.Target),Run.Frame);
    }
    const FRotator Face=(Run.Target-Run.Eye).Rotation();
    Camera->SetActorLocationAndRotation(Run.Eye,Face);
    Camera->GetCameraComponent()->SetFieldOfView(68.f);
    Site.PlantNear(Run.Eye,Face.Vector(),Dt);
    Run.Seconds+=Dt;
    if(Run.Seconds<0)return;
    auto& Block=Site.Obstacles[Run.Block];
    auto& Panel=Site.Architecture.Panels[Block.Panel];
    if(!Run.HitOnce && Run.Seconds>=1.32f)
    {
        const int HP=Panel.Remaining;
        if(!Site.Strike(Block.Panel,92,Run.Hit,Run.Blow) || Panel.Remaining!=HP-92 || Block.Gone)return Fail(TEXT("chip"));
        Run.HitOnce=true;
    }
    if(!Run.Cut && Run.Seconds>=2.16f)
    {
        if(!Site.Strike(Block.Panel,Panel.Remaining,Run.Hit,Run.Blow) || Panel.Remaining || !Block.Gone)return Fail(TEXT("fall"));
        UE_LOG(LogTemp,Display,TEXT("Grove cut %s at %d, hp %d collision %d"),*Run.Choices[Run.Index],Run.Frame,Panel.Remaining,!Block.Gone);
        Run.Cut=true;
    }
    if(!(Run.Frame%Run.Every) && !FParse::Param(Cmd,TEXT("NightNoFrames")))
        FScreenshotRequest::RequestScreenshot(Run.Dir/FString::Printf(TEXT("f%06d.png"),Run.Frame),false,false);
    ++Run.Frame;
    if(Run.Seconds<5.94f)return;
    Run.Block=INDEX_NONE;
    if(++Run.Index<Run.Choices.Num())return;
    UE_LOG(LogTemp,Display,TEXT("Grove passed %d species, %d frames"),Run.Index,Run.Frame);
    if(Sound){GetWorld()->GetSubsystem<UNightSound>()->FinishBounce();Run.Tail=1;}
    else FPlatformMisc::RequestExit(false);
}
#endif
