#include "NightBotCrew.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightIsland.h"

namespace NightBots
{
    // 1..99 are ordinary bot parties. Human teams are a separate namespace.
    constexpr uint8 GuardUnit=255;

    static int PartySize(const ANightMode& Host)
    {
        // A solo drop (including an ungrouped online match) has no allied
        // bot pairs. In mixed lobbies, never exceed the largest human party.
        if(!Host.Online || Host.Match->Practice || Host.Match->Field==NightRules::SoloSize)return 1;
        int Largest=1;
        for(const FNightSeat& Member:Host.Match->Roster)
        {
            if(!Member.Team)continue;
            int Count=0;
            for(const FNightSeat& Other:Host.Match->Roster)Count+=Other.Team==Member.Team;
            Largest=FMath::Max(Count,Largest);
        }
        return FMath::Min(Largest,4);
    }

    void Form(ANightMode& Host)
    {
        if(!Host.Match || !Host.HasAuthority())return;
        const int Party=PartySize(Host);
        if(Party==1)return;
        FRandomStream Dice(int32(uint32(Host.Match->Seed)^0x5a11c17du));
        int Member=0;
        uint8 Unit=0;
        FVector Hub=FVector::ZeroVector;
        double Yaw=0.;
        for(auto& F:Host.Fighters)
        {
            if(!IsValid(F) || !F->Bot || F->IsGuard() || !F->Staged)continue;
            if(Member==0)
            {
                ++Unit;
                Hub=F->GetActorLocation();
                Yaw=F->GetActorRotation().Yaw;
            }
            else
            {
                // Place the wing in the same district with room for each
                // bot to choose a different door and start gliding freely.
                const double Angle=Yaw+180.+75.*(Member-Party*.5);
                FVector Start=Hub+FRotator(0,Angle,0).Vector()*Dice.FRandRange(1420.f,2860.f);
                Start.Z=FMath::Max(Hub.Z,NightRules::DropHeight+ANightIsland::Height(Start.X,Start.Y));
                F->BotLook=FRotator(0,Yaw,0);
                F->SetActorLocationAndRotation(Start,F->BotLook,false,nullptr,ETeleportType::TeleportPhysics);
            }
            F->BotSquad=Unit;
            Member=(Member+1)%Party;
        }
    }

    void Disband(ANightMode& Host)
    {
        if(!Host.HasAuthority())return;
        for(ANightFighter* F:Host.Fighters)
        {
            if(!IsValid(F) || !F->IsGuard())continue;
            F->GuardPost=0;
            F->BotSquad=0;
            F->GuardSpot=FVector::ZeroVector;
            F->ForceNetUpdate();
        }
    }

    static void StartWatch(ANightFighter& F,uint8 Post,FVector Place)
    {
        F.GuardPost=Post;
        F.WasGuard=true;
        F.BotSquad=GuardUnit;
        if(F.Staged)
        {
            // A guard carries one common escort weapon checked out of the
            // caravan. The wagon's reward chest stays sealed. Death returns
            // the same gun and the actual remaining rounds to the field.
            const int Kind=Post==3?NightRules::Shotgun:Post==2?NightRules::SMG:NightRules::Rifle;
            auto& Slot=F.Gear[Kind];
            Slot.Equipped=true;
            Slot.Loaded=Slot.Spare=NightRules::Gun(Kind).Magazine;
            F.Mallet=false;
            F.Gun=Kind;
            const FVector Start=Place+FVector(0,0,NightRules::DropHeight);
            F.SetActorLocation(Start,false,nullptr,ETeleportType::TeleportPhysics);
        }
        F.ForceNetUpdate();
    }

    void Escort(ANightMode& Host,FVector Wagon,FVector Forward,bool Active)
    {
        if(!Host.Match || !Host.HasAuthority())return;
        if(!Active || Host.Match->Practice || Host.Match->Alive<=8)
        {
            Disband(Host);
            return;
        }
        bool Chosen=false;
        for(const ANightFighter* F:Host.Fighters)
            if(IsValid(F) && F->WasGuard){Chosen=true;break;}
        if(!Chosen)
        {
            struct FOffer { ANightFighter* Fighter; double Cost; };
            TArray<FOffer,TInlineAllocator<NightRules::SoloSize>> Pool;
            for(int I=Host.Fighters.Num()-1;I>=0;--I)
            {
                auto* F=Host.Fighters[I].Get();
                if(!IsValid(F) || !F->Bot || !F->Standing() || !F->Gear.IsValidIndex(F->Gun))continue;
                if(F->Staged){Pool.Add(FOffer{F,double(Host.Fighters.Num()-I)});continue;}
                if(F->Gliding || !F->Gear[F->Gun].Equipped || F->Ride || F->HandsBusy() ||
                    F->Gear[F->Gun].Loaded+F->Gear[F->Gun].Spare<=0)continue;
                const double D=FVector::DistSquared2D(Wagon,F->GetActorLocation());
                if(D>FMath::Square(28600.))continue;
                // Don't strand a downed teammate by recruiting their medic.
                if(F->BotSquad && Host.Fighters.ContainsByPredicate([&](const auto& Mate)
                    {return IsValid(Mate) && Mate->Downed && Mate->Alive() && F->SameSide(*Mate,*Host.Match);}))continue;
                Pool.Add(FOffer{F,D});
            }
            if(Pool.IsEmpty())return;
            Pool.Sort([](const FOffer& A,const FOffer& B){return A.Cost<B.Cost;});
            for(int I=0;I<FMath::Min(Pool.Num(),3);++I)
            {
                FVector Place=Wagon+FRotator(0,I*120.,0).Vector()*930.;
                Place.Z=ANightIsland::Height(Place.X,Place.Y);
                StartWatch(*Pool[I].Fighter,uint8(I+1),Place);
            }
        }
        const FVector Heading=Forward.GetSafeNormal2D(UE_SMALL_NUMBER,FVector::ForwardVector);
        const FVector Side(-Heading.Y,Heading.X,0);
        for(ANightFighter* F:Host.Fighters)
        {
            if(!IsValid(F) || !F->IsGuard() || !F->Alive())continue;
            const int Post=F->GuardPost;
            const FVector Next=Wagon+Heading*(Post==3?-675.:Post==1?398.:95.)+
                Side*(Post==3?0.:Post==1?-490.:490.);
            F->GuardSpot=ANightIsland::At(Next.X,Next.Y);
        }
    }
}
