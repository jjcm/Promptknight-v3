#pragma once
// Development-only survey cameras. Coordinates in the shot list are cm
// relative to the actual playable ground unless the final field is "water".
#include "NightAtlas.h"
#include "NightIsland.h"
#include "NightFacade.h"
#include "Materials/MaterialInterface.h"
#include "Wardrobe.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

struct FNightLook
{
    FString Label;
    FVector Eye;
    FRotator Aim;
    float Lens;

    // Offscreen renderer comparison only. Vary the visibility masks of
    // real registered building components without injecting damage into a
    // game. Alternate middle sections, whole batches, and matching fabric
    // sections. The final view must recover the entire exterior.
    static void CompareSections(ANightIsland& Land,const FString& Name)
    {
        const int Pass=Name.EndsWith(TEXT("Holes"))?1:Name.EndsWith(TEXT("Gaps"))?2:0;
        const auto& Pieces=Land.Architecture.Panels;
        int Hidden=0,Cloth=0,Count=0;
        for(int Id=0;Id<Pieces.Num();++Id)
        {
            const auto& Piece=Pieces[Id];
            auto* Model=Cast<UNightFacade>(Piece.Model.Get());
            if(!Model)continue;
            const bool Remove=Pass==1?(Piece.Section%3==1 || Piece.ClothSection>=0):Pass==2 && Piece.Section%5!=2;
            auto Set=[&](int Slot)
            {
                Model->RevealSection(Slot,!Remove);
                check(Model->IsMeshSectionVisible(Slot)!=Remove);
                ++Count;
                if(Remove)++Hidden;
            };
            Set(Piece.Section);
            if(Piece.FireSection>=0)Set(Piece.FireSection);
            if(Piece.ClothSection>=0)
            {
                Set(Piece.ClothSection);
                if(Remove)++Cloth;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Night wall sample %s. %d hidden of %d including %d cloth"),*Name,Hidden,Count,Cloth);
    }

    // Inspect the built hotel a storey at a time. Keep the original
    // batched sections and floor positions. Reconstruct visibility for
    // every view so the operator can request the floors in any order.
    // Roof and interior photographs restore the entire skyline.
    static void FloorPlate(ANightIsland& Land,const FString& Name)
    {
        const auto* Hotel=NightReach::Lots().FindByPredicate([](const auto& Lot){return Lot.Kind==68;});
        if(!Hotel)return;
        const FVector Base=Hotel->Origin+FVector(0.,0.,9.);
        const FString Digits=Name.Mid(4,2);
        const int Level=(Name.StartsWith(TEXT("Deck")) && Digits.Len()==2 &&
            FChar::IsDigit(Digits[0]) && FChar::IsDigit(Digits[1]))?FCString::Atoi(*Digits):0;
        const bool Whole=(Level<1 || Level>=12);
        const double Bottom=Base.Z+(Level-1)*380.;
        const FBox Range(Base-FVector(3350.,1820.,100.),Base+FVector(3350.,1820.,6500.));
        int Kept=0,Hidden=0;
        for(const auto& Piece:Land.Architecture.Panels)
        {
            auto* Model=Cast<UNightFacade>(Piece.Model.Get());
            if(!Model || Piece.Section<0)continue;
            const auto* Mesh=Model->GetProcMeshSection(Piece.Section);
            if(!Mesh || !Mesh->SectionLocalBox.IsValid)continue;
            const FBox Box=Mesh->SectionLocalBox.TransformBy(Model->GetComponentTransform());
            if(!Range.IsInside(Box.GetCenter()))continue;
            // The gallery slab includes a lamp that hangs 48 cm below
            // the next floor. Cut below it or the next runner covers ours.
            const bool Hide=!Whole && (Box.Min.Z>Bottom+312. || Box.Max.Z>Bottom+492. ||
                (Piece.Type==ENightPart::Prop && Box.Min.Z>Bottom+190.));
            for(int Section:{Piece.Section,Piece.ClothSection,Piece.FireSection})
                if(Section>=0)
                {
                    Model->RevealSection(Section,!Hide);
                    check(Model->IsMeshSectionVisible(Section)!=Hide);
                    if(Hide)++Hidden;else ++Kept;
                }
        }
        UE_LOG(LogTemp,Display,TEXT("Sunspire section %s. %d visible, %d hidden"),*Name,Kept,Hidden);
    }

    static void InspectFires(ANightIsland& Land)
    {
        int Count=0,Volumes=0,Lamps=0;
        for(int Id=0;Id<Land.Architecture.Panels.Num();++Id)
        {
            const auto& Piece=Land.Architecture.Panels[Id];
            if(Piece.FireSection<0)continue;
            auto* Model=CastChecked<UNightFacade>(Piece.Model.Get());
            const auto* Mesh=Model->GetProcMeshSection(Piece.FireSection);
            check(Mesh && !Mesh->bEnableCollision && Mesh->ProcVertexBuffer.Num()%24==0);
            check(Mesh->ProcIndexBuffer.Num()*2==Mesh->ProcVertexBuffer.Num()*3);
            check(Model->GetMaterial(Piece.FireSection));
            check(GetNameSafe(Model->GetMaterial(Piece.FireSection))==TEXT("M_Fire"));
            check(Model->IsMeshSectionVisible(Piece.FireSection)==Model->IsMeshSectionVisible(Piece.Section));
            const auto* Lamp=Land.Architecture.Lamps.FindByPredicate([Id](const FNightLantern& L)
            {
                return L.Panel==Id && L.Flicker>0.f;
            });
            // Candles share ambient light. Hearths with a spill light must flicker.
            if(Lamp)++Lamps;
            ++Count;
            for(int J=0;J<Mesh->ProcVertexBuffer.Num();J+=24)
            {
                const auto& Corner=Mesh->ProcVertexBuffer[J];
                FVector Low=Corner.Position;
                FVector High=Corner.Position;
                for(int K=0;K<24;++K)
                {
                    const auto& P=Mesh->ProcVertexBuffer[J+K];
                    check(P.UV0==Corner.UV0 && P.Color.A==Corner.Color.A);
                    Low=Low.ComponentMin(P.Position);
                    High=High.ComponentMax(P.Position);
                }
                const auto Span=High-Low;
                check(FMath::Abs(Span.X-2.*Corner.UV0.X)<.1 && FMath::Abs(Span.Y-Span.X)<.1 &&
                      FMath::Abs(Span.Z-Corner.UV0.Y)<.1);
                const FVector Foot=Low+FVector(Span.X,Span.Y,0)*.5;
                UE_LOG(LogTemp,Display,TEXT("Night hearth %d/%d %.2f %.2f %.2f radius %.2f height %.2f toward %.1f"),
                    Id,J/24,Foot.X,Foot.Y,Foot.Z,Corner.UV0.X,Corner.UV0.Y,Lamp?(Lamp->Center-Foot).Rotation().Yaw:0.);
                ++Volumes;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Night hearth check %d panels, %d volumes, %d local lights"),Count,Volumes,Lamps);
        check(Lamps>=80 && Count>=Lamps && Volumes>=141);
    }
    static TArray<FNightLook> Survey()
    {
        TArray<FNightLook> Result;
        FString Reel;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightViews="),Reel) && UWardrobe::IsKey(Reel))
        {
            TArray<FString> Lines;
            FFileHelper::LoadFileToStringArray(Lines,*(FPaths::ProjectSavedDir()/TEXT("Views")/(Reel+TEXT(".csv"))));
            for(const FString& Row:Lines)
            {
                TArray<FString> Args;
                if(Row.StartsWith(TEXT("#")) || Row.ParseIntoArray(Args,TEXT(","),false)<7 || !UWardrobe::IsKey(Args[0].ToLower()))continue;
                FVector P(FCString::Atod(*Args[1]),FCString::Atod(*Args[2]),FCString::Atod(*Args[3]));
                if(!Args.IsValidIndex(7) || Args[7]!=TEXT("water"))P.Z+=ANightIsland::Height(P.X,P.Y);
                Result.Add({Args[0],P,FRotator(FCString::Atod(*Args[4]),FCString::Atod(*Args[5]),0),FCString::Atof(*Args[6])});
            }
            if(Result.Num())return Result;
            UE_LOG(LogTemp,Warning,TEXT("Empty survey %s"),*Reel);
        }

        auto View=[&](const TCHAR* Label,double X,double Y,double Z,double Pitch,double Yaw,float Fov=76.f)
        {
            Result.Add({Label,ANightIsland::At(X,Y,Z),FRotator(Pitch,Yaw,0),Fov});
        };
        auto Orbit=[&](const TCHAR* Label,int Site,double Yaw,double Back,double Rise,double Target,float Fov=75.f)
        {
            FVector P=NightReach::Lots()[Site].Origin;
            FVector Eye=P-FRotator(0,Yaw,0).Vector()*Back;
            Eye.Z=FMath::Max(P.Z+Rise,ANightIsland::Height(Eye.X,Eye.Y)+152.);
            Result.Add({Label,Eye,(P+FVector(0,0,Target)-Eye).Rotation(),Fov});
        };
        Result.Add({TEXT("Dawn"),FVector(-142800,-161000,239000),FRotator(-49,48,0),98});
        Orbit(TEXT("Plaza"),0,-32,3910,2240,410);
        Orbit(TEXT("Beacon"),1,144,4890,1950,975);
        Orbit(TEXT("Koi"),2,36,4240,1730,462);
        Orbit(TEXT("Market"),3,-83,4500,2150,620);
        Orbit(TEXT("Sunwash"),4,18,4010,1630,445);
        Orbit(TEXT("Mill"),5,135,4330,1740,861);
        Orbit(TEXT("Salt"),6,-23,5360,1850,450);
        Orbit(TEXT("Moon"),7,169,5020,2330,500);
        Orbit(TEXT("Pearl"),8,43,9410,4130,1100);
        Orbit(TEXT("Citadel"),9,-142,9430,4110,970);
        View(TEXT("Dunes"),73520,-56160,287,2,-38);
        View(TEXT("Hill"),-47150,48350,3310,-21,132);
        View(TEXT("Meadow"),-20010,1500,143,-11,-71);
        View(TEXT("Skyline"),-86510,81590,26710,-14,-21,58);
        View(TEXT("Alpine"),-77230,26900,163,-4,89);
        View(TEXT("Path"),39100,-43332,203,-11,-32,79);
        View(TEXT("Sunset"),155230,-48900,580,-3,0,80);
        View(TEXT("Heath"),-27700,36940,10310,-47,62);
        View(TEXT("Grass"),-29150,39070,241,-41,22);
        Result.Add({TEXT("Foyer"),FVector::ZeroVector,FRotator::ZeroRotator,84});
        return Result;
    }
};
