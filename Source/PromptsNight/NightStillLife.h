#pragma once
#if !UE_BUILD_SHIPPING
#include "NightBuggy.h"
#include "Wardrobe.h"
#include "NightFighter.h"
#include "NightMaul.h"
#include "NightSupply.h"
#include "NightRules.h"
#include "NightChestArt.h"
#include "NightIsland.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Serialization/Archive.h"

// Development survey only. Use the actual parked buggy, equipment meshes
// and timed coffer parts. Give each its own camera origin on the same bank.
// The same shot list can be used on both revisions, even if the underlying
// details change. Collectible samples are frozen at the middle of their hover.
struct FNightStillLife
{
    FVector Motor,Tool,Box;
    ShoalArt::FChestArt Chest;
    TWeakObjectPtr<USceneComponent> CarRoot,GripRoot,ChestRoot;
    int32 Sampled=0;
    TWeakObjectPtr<ANightSupply> Drop;
    FVector Shelf;

    static int32 Sample(const FString& Name)
    {
        if(Name==TEXT("ammo"))return NightRules::Ammo;
        if(Name==TEXT("tonic"))return NightRules::Tonic;
        if(Name==TEXT("armor"))return NightRules::Armor;
        return INDEX_NONE;
    }

    // Read registered procedural sections after each prop has been dressed.
    // Store local-space geometry in the same format as NightModelTrace so
    // the island's crease detector can check the parts at their real size.
    void Study(const FString& Label)
    {
        FString Name,View,Tag;
        if(!Label.Split(TEXT("_"),&Name,&View))return;
        if(Name==TEXT("hinge") || Name==TEXT("prelude"))return;
        if(Name==TEXT("axle") && CarRoot.IsValid())
        {
            TArray<USceneComponent*> Children;
            CarRoot->GetChildrenComponents(false,Children);
            int32 Min=MAX_int32,Count=0;
            for(auto* Child:Children)
            {
                auto* Rim=Cast<UProceduralMeshComponent>(Child);
                if(!Rim || !Rim->IsVisible() || !Rim->GetNumSections())continue;
                auto* Part=Rim->GetProcMeshSection(0);
                if(!Part || !Part->bSectionVisible)continue;
                const int32 Faces=Part->ProcIndexBuffer.Num()/3;
                if(Faces<Min){Min=Faces;Count=0;}
                if(Faces==Min)++Count;
            }
            UE_LOG(LogTemp,Display,TEXT("Rim check %s %d tyres %d triangles"),*View,Count,Min);
            return;
        }
        const int32 Item=Sample(Name);
        const int32 ID=Item>=0?Item:Name==TEXT("buggy")?0:Name==TEXT("maul")?1:Name==TEXT("coffer")?2:3;
        if((Sampled & (1<<ID)) || !FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Tag) ||
           Tag.IsEmpty() || Tag.Len()>40)return;
        for(auto C:Tag)if(!FChar::IsAlnum(C) && C!='_')return;
        USceneComponent* Root=ID==0?CarRoot.Get():ID==1?GripRoot.Get():ChestRoot.Get();
        if(Item>=0)
        {
            if(!Drop.IsValid() || Drop->Kind!=Item || !Drop->Item)return;
            Root=Drop->GetRootComponent();
        }
        if(!Root)return;
        TArray<USceneComponent*> Children;
        Root->GetChildrenComponents(true,Children);
        int32 Count=0;
        for(auto* Child:Children)
            if(auto* Part=Cast<UProceduralMeshComponent>(Child))Count+=Part->GetNumSections();
        if(!Count)return;
        const FString Where=FPaths::ProjectSavedDir()/(Tag+TEXT("_")+Name+TEXT(".nmt"));
        TUniquePtr<FArchive> Dest(IFileManager::Get().CreateFileWriter(*Where));
        if(!Dest)return;
        int32 Magic=0x31544d4e,Number=0,Layer=0,Role=ID,Total=0;
        *Dest<<Magic<<Count;
        struct FSample {FVector3f Point,Normal;FLinearColor Ink;FVector2f Coat;};
        static_assert(sizeof(FSample)==48);
        TArray<FSample> Points;
        for(auto* Child:Children)
        {
            auto* Part=Cast<UProceduralMeshComponent>(Child);
            if(!Part)continue;
            for(int J=0;J<Part->GetNumSections();++J)
            {
                auto* Section=Part->GetProcMeshSection(J);
                if(!Section || !Section->bSectionVisible || !Part->IsVisible())continue;
                int32 N=Section->ProcVertexBuffer.Num(),M=Section->ProcIndexBuffer.Num();
                if(N<=0 || M<=0)continue;
                double X=0,Y=0,Z=0;
                *Dest<<Number<<Layer<<Role<<N<<M<<X<<Y<<Z;
                Points.Reset(N);
                for(const FProcMeshVertex& P:Section->ProcVertexBuffer)
                    Points.Add(FSample{FVector3f(P.Position),FVector3f(P.Normal),FLinearColor(P.Color),FVector2f(P.UV0)});
                Dest->Serialize(Points.GetData(),N*sizeof(FSample));
                Dest->Serialize(Section->ProcIndexBuffer.GetData(),M*sizeof(uint32));
                Total+=M/3;
                ++Number;
            }
        }
        int32 Marker=INDEX_NONE;
        *Dest<<Marker;
        if(!Dest->Close() || Dest->IsError())return;
        Sampled|=1<<ID;
        UE_LOG(LogTemp,Display,TEXT("Equipment model %s %d sections %d triangles"),*Name,Number,Total);
    }
    static FVector Bank(double X,double Y,double Width)
    {
        FVector Best=ANightIsland::At(X,Y);
        double Cost=BIG_NUMBER;
        for(int I=-14;I<=14;++I)for(int J=-14;J<=14;++J)
        {
            const FVector P=ANightIsland::At(X+I*101.,Y+J*101.);
            if(P.Z<500)continue;
            double Score=.001*(I*I+J*J);
            for(int A=-1;A<=1;++A)for(int B=-1;B<=1;++B)
                Score+=FMath::Abs(P.Z-ANightIsland::Height(P.X+A*Width,P.Y+B*Width));
            if(Score<Cost){Best=P;Cost=Score;}
        }
        return Best;
    }
    // Feed sight input to the same mounted passenger actors used in play.
    // The parked survey never fires a projectile or talks to a match server.
    int32 RiderWeapon=INDEX_NONE;
    void TurnPassengers(float Phase)
    {
        if(RiderWeapon<0 || !CarRoot.IsValid())return;
        auto* Car=Cast<ANightBuggy>(CarRoot->GetOwner());
        if(!Car)return;
        const float T=FMath::Clamp(Phase,0.f,1.f);
        for(int I=1;I<Car->Seats();++I)
        {
            auto* Rider=Car->Rider(I);
            if(!Rider || !Rider->Gear.IsValidIndex(RiderWeapon))continue;
            const float Side=(I&1)?1.f:-1.f;
            Rider->BotLook=FRotator(27.f*FMath::Sin(T*UE_TWO_PI*2),Side*360.f*T,0.f);
            Rider->SeatHeading=FRotator::CompressAxisToShort(Rider->BotLook.Yaw);
            Rider->Pitch=Rider->BotLook.Pitch;
            Rider->IsAiming=true;
        }
    }
    void Begin(ANightIsland& Island)
    {
        Shelf=Bank(-48840,80330,36.)+FVector(0,0,.8);
        Motor=Bank(-46800,88000,135.)+FVector(0,0,2.);
        Tool=Bank(-41850,80510,30.)+FVector(0,0,13.2);
        Box=Bank(-49820,82470,62.)+FVector(0,0,.8);
        UE_LOG(LogTemp,Display,TEXT("Showcase motor %s mallet %s coffer %s"),*Motor.ToString(),*Tool.ToString(),*Box.ToString());
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Car=Island.GetWorld()->SpawnActor<ANightBuggy>(Motor,FRotator::ZeroRotator,Args);
        if(Car)
        {
            int Seats=1,Board=0,Livery=1;
            FParse::Value(FCommandLine::Get(),TEXT("NightSeats="),Seats);
            FParse::Value(FCommandLine::Get(),TEXT("NightCrew="),Board);
            FParse::Value(FCommandLine::Get(),TEXT("NightPaint="),Livery);
            FParse::Value(FCommandLine::Get(),TEXT("NightRiderWeapon="),RiderWeapon);
            if(RiderWeapon<0 || RiderWeapon>4)RiderWeapon=INDEX_NONE;
            Car->Livery=FMath::Clamp(Livery,0,7);
            Car->SetLayout(Seats);
            CarRoot=Car->GetRootComponent();
            FString Riders[]={TEXT("kiko"),TEXT("sol"),TEXT("dash"),TEXT("sumi")};
            FString Costumes;
            if(FParse::Value(FCommandLine::Get(),TEXT("NightRiders="),Costumes))
            {
                TArray<FString> Cast;
                Costumes.ParseIntoArray(Cast,TEXT("+"),true);
                for(int I=0;I<FMath::Min(4,Cast.Num());++I)if(UWardrobe::IsKey(Cast[I]))Riders[I]=Cast[I];
            }
            for(int K=0;K<FMath::Min(Car->Seats(),Board);++K)
            {
                auto* Rider=Island.GetWorld()->SpawnActor<ANightFighter>(Motor+FVector(0,-230.,90.),FRotator::ZeroRotator,Args);
                Rider->Enter(FString::Printf(TEXT("rider%d"),K),Riders[K],Riders[K],true,445+K);
                Rider->Gliding=false;
                Rider->Travel()->StopMovementImmediately();
                Rider->Travel()->SetMovementMode(MOVE_Walking);
                if(!Car->Board(*Rider))
                {
                    UE_LOG(LogTemp,Error,TEXT("Rider %d failed to board"),K);
                }
                else if(K && Rider->Gear.IsValidIndex(RiderWeapon))
                {
                    Rider->Mallet=false;
                    Rider->Gun=RiderWeapon;
                    auto& Slot=Rider->Gear[RiderWeapon];
                    Slot.Equipped=true;
                    Slot.Loaded=NightRules::Gun(RiderWeapon).Magazine;
                    Slot.Spare=NightRules::Gun(RiderWeapon).Supply;
                }
            }
        }
        auto Stand=[&Island](FVector Point)
        {
            auto* Mount=NewObject<USceneComponent>(&Island);
            Mount->SetupAttachment(Island.GetRootComponent());
            Mount->RegisterComponent();
            Mount->SetWorldLocation(Point);
            return Mount;
        };
        auto* Mount=Stand(Tool);
        Reef::FReefMesh Cap,Grip,Shaft;
        ShoalArt::Tidebreaker(Cap,0x43d3d5,Grip,Shaft);
        Cap.Render(Mount,TEXT("Lacquer"));
        Grip.Render(Mount,TEXT("Lacquer"));
        Shaft.Render(Mount,TEXT("Lacquer"))->SetRelativeLocation(FVector(0,0,34.9));
        GripRoot=Mount;
        ChestRoot=Stand(Box);
        Chest.Begin(ChestRoot.Get(),FParse::Param(FCommandLine::Get(),TEXT("NightGoldChest")));
    }
    FVector Aim(const FString& Label)
    {
        FString Name,View;
        if(Label.Split(TEXT("_"),&Name,&View) && Sample(Name)>=0 && ChestRoot.IsValid())
        {
            const int32 Code=Sample(Name);
            if(Drop.IsValid() && Drop->Kind!=Code)Drop->Destroy();
            if(!Drop.IsValid())
            {
                const FTransform Here(Shelf);
                auto* Pack=ChestRoot->GetWorld()->SpawnActorDeferred<ANightSupply>(
                    ANightSupply::StaticClass(),Here,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                if(Pack)
                {
                    Pack->Kind=Code;
                    Pack->FinishSpawning(Here);
                    Pack->SetActorTickEnabled(false);
                    Drop=Pack;
                }
            }
            if(Drop.IsValid())
            {
                if(!Drop->Item)Drop->Assemble();
                if(Drop->Item)Drop->Item->SetRelativeLocationAndRotation(FVector(0,0,50),FRotator::ZeroRotator);
            }
            return Shelf;
        }
        // Time in milliseconds from the press, for a fixed-clock sweep
        // through the same moving lid, lock, tray and sparks used in play.
        const bool Closed=Name==TEXT("prelude");
        if((Closed || Name==TEXT("hinge")) && View.Len()<=5 && View.IsNumeric())
        {
            const float At=FCString::Atoi(*View)*.001f;
            Chest.Pose(Closed?-1.f:At,5.f+(Closed?-At:At));
        }
        else Chest.Pose(Label.StartsWith(TEXT("open_"))?2.25f:-1.f,2.f);
        return (Label.StartsWith(TEXT("buggy_")) || Label.StartsWith(TEXT("axle_")))?Motor:Label.StartsWith(TEXT("maul_"))?Tool:Box;
    }
};
#endif
