#include "NightStage.h"

#if !UE_BUILD_SHIPPING
#include "Performer.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "ReefGeometry.h"
#include "Misc/CommandLine.h"

// Render the Mac launch art on the same set as the playable menu. The five
// named poses come directly from the local wardrobe, including their weapons.
void ANightStage::Poster(int Style)
{
    using namespace Reef;
    if(!Camera || !Harbor)return;
    if(!Ensemble.Num())
    {
        Ensemble.Add(Hero);
        for(int I=1;I<5;++I)Ensemble.Add(Make<UPerformer>(RootComponent));
        const TCHAR* Roles[]={TEXT("sol"),TEXT("kiko"),TEXT("dash"),TEXT("sumi"),TEXT("kite")};
        for(int I=0;I<5;++I)
            if(!Ensemble[I]->Dress(Roles[I]))
            {
                UE_LOG(LogTemp,Error,TEXT("Missing role on launch print"));
                FPlatformMisc::RequestExitWithStatus(false,14);
                return;
            }
    }
    for(auto Pad:Pedestals)Pad->SetHiddenInGame(true,true);
    const double Yaw=18.25,Fov=35.,Depth=810.;
    Backdrop(false,Depth,4.2+Style*.51);
    Look(Yaw,1.2,Depth,V(0,0,108),Fov);
    auto& FX=Camera->GetCameraComponent()->PostProcessSettings;
    FX.DepthOfFieldFstop=8.;
    FX.DepthOfFieldFocalDistance=605.;
    FX.AutoExposureBias=-.18;
    const auto& Transform=Camera->GetActorTransform();
    auto Place=[&](int I,FName Clip,double Cursor,double X,double Y,double D,double Azimuth,double Roll,double Pitch)
    {
        const double Unit=D*tan(Fov*PI/360.)/800.;
        auto* Actor=Ensemble[I].Get();
        const FVector Position=Transform.TransformPosition(V(D,(X-800.)*Unit,(450.-Y)*Unit));
        Actor->SetWorldLocationAndRotation(Position,FRotator(Pitch,Yaw+Azimuth,Roll));
        // Sol is the face of PromptKnight. Show the real gleaming
        // Legendary finish on the cover and the cast's original paint.
        if(I==0)for(auto& Tier:Actor->Ranks)Tier=4;
        Actor->Pose(Clip,Cursor);
        Actor->SetWorldLocation(Position+(Position-Actor->Center("head")));
    };
    const double Offset=(Style%3)*.24;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightPosterBare")))
    {
        // Leave room at the left for the responsive wordmark and along
        // the bottom for the prompt form without covering any faces.
        Place(0,Style<3?"rifle":"shotgun",.29+Offset,935,220,610,24,3,-5);
        Place(1,Style<3?"pistol":"smg",.27+Offset,1260,332,656,-39,-4,1);
        Place(2,Style<3?"sprint":"run",.17+Offset,782,632,493,38,2,5);
        Place(3,Style<3?"smg":"pistol",.20+Offset,1190,633,475,-14,2,2);
        Place(4,Style<3?"run":"sprint",.25+Offset,601,154,1885,43,11,-5);
        return;
    }
    Place(0,Style<3?"rifle":"shotgun",.29+Offset,929,212,610,24,3,-5);
    Place(1,Style<3?"pistol":"smg",.27+Offset,1245,355,656,-39,-4,1);
    Place(2,Style<3?"sprint":"run",.17+Offset,757,703,485,38,2,5);
    Place(3,Style<3?"smg":"pistol",.20+Offset,1191,704,467,-14,2,2);
    Place(4,Style<3?"run":"sprint",.25+Offset,503,131,1583,43,11,-5);
}
#endif
