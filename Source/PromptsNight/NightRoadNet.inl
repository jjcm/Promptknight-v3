// Two disposable opponents on loopback. Let the normal server choose
// placement, apply launch physics and replicate pickup and damage.
{
    constexpr int Rifle=NightRules::Rifle, Variant=1, Rank=3;
    static int Phase=0,Loss=0;
    static FVector Mark;
    static double Moved=0.,AtPhase=0.;
    static float Before=0.f;
    static TWeakObjectPtr<ANightBuggy> Van;
    const double Age=Time-AtPhase;
    auto Next=[&]()
    {
        UE_LOG(LogTemp,Display,TEXT("Night road %d step %d"),Net.Slot,Phase);
        AtPhase=Time;
        ++Phase;
    };
    P.AimOffset.X=0.;
    if(Count!=2 || Members!=1 || Step<12){Fail(TEXT("need two deployed opponents"));return true;}
    if(Time-Since>55.){Fail(TEXT("road test timeout"));return true;}
    if(!State->Island || !State->Island->Ready() || !F->Gear.IsValidIndex(Rifle))return true;
    auto& Slot=F->Gear[Rifle];
    if(Net.Slot!=0)
    {
        auto Press=[&](FKey Key)
        {
            FInputKeyEventArgs E{};
            E.Key=Key;E.Event=IE_Pressed;E.AmountDepressed=1.f;P.InputKey(E);
            E.Event=IE_Released;E.AmountDepressed=0.f;P.InputKey(E);
        };
        if(Phase==0 && Slot.Matches(Variant) && F->Shield==100 && !F->UsingTool() && !F->Gliding)
        {
            P.SetControlRotation(FRotator::ZeroRotator);
            Next();
        }
        else if(Phase==1 && Age>.8 && !F->GetCharacterMovement()->IsFalling())
        {
            Mark=F->GetActorLocation();
            Press(EKeys::X);
            Next();
        }
        else if(Phase==2 && Age>.8 && Slot.Spare==0)
        {
            auto* Item=F->ClosestSupply();
            if(!Item || Item->InFlight())return true;
            if(Item->Kind!=NightRules::Ammo || Item->Cargo.AmmoFor!=Rifle || Item->Cargo.Reserve!=11 ||
               !Slot.Matches(Variant) || Slot.Loaded!=5){Fail(TEXT("remote reserve mismatch"));return true;}
            Shot(TEXT("Transfer"));
            Press(EKeys::Z);
            Next();
        }
        else if(Phase==3 && !Slot.Equipped)
        {
            if(!F->UsingTool() || Slot.Loaded || Slot.Spare){Fail(TEXT("guest weapon retained"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night transfer verified guest"));
            Next();
        }
        else if(Phase==4 && F->Shield<100)
        {
            Moved=FMath::Max(Moved,F->GetActorLocation().X-Mark.X);
            if(Moved>160.)
            {
                UE_LOG(LogTemp,Display,TEXT("Night road verified guest %.0f cm, damage %d"),Moved,200-F->Health-F->Shield);
                Shot(TEXT("Launch"));
                Next();
            }
        }
        else if(Phase==5 && F->Ride && F->Ride->Driver==F && F->DriveTicket)
        {
            Press(EKeys::LeftMouseButton);
            Next();
        }
        else if(Phase==6 && Age>.9)
        {
            UE_LOG(LogTemp,Display,TEXT("Night horn verified guest tap"));
            Next();
        }
        if(Phase<7)return true;
    }
    else if(Phase<9)
    {
        auto* Host=P.GetWorld()->GetAuthGameMode<ANightMode>();
        if(!Host){Fail(TEXT("road authority missing"));return true;}
        ANightFighter* Walker=nullptr;
        for(ANightFighter* Other:Host->Fighters)
        {
            if(Other->Bot)Other->SetActorTickEnabled(false);
            else if(Other!=F && Other->Standing())Walker=Other;
        }
        if(!Walker || !Walker->Pilot){Fail(TEXT("missing walker"));return true;}
        auto Place=[&](ANightFighter& Who,FVector Ground)
        {
            Who.Gliding=false;
            Who.GetCharacterMovement()->StopMovementImmediately();
            Who.GetCharacterMovement()->SetMovementMode(MOVE_Falling);
            const FVector AtFoot=Ground+FVector(0,0,95);
            Who.SetActorLocation(AtFoot,false,nullptr,ETeleportType::TeleportPhysics);
            Who.Pilot->ClientSetLocation(AtFoot,FRotator::ZeroRotator);
            Who.ForceNetUpdate();
        };
        if(Phase==0)
        {
            for(const auto& Root:State->Island->Orchard.Beds)
            {
                if(Root.Id<0)continue;
                const FVector Base=Root.At.GetLocation();
                const auto Ground=ANightIsland::At(Base.X,Base.Y+540.);
                if(Ground.Z<100.)continue;
                bool Clear=true;
                for(int I=-9;I<=6 && Clear;++I)
                {
                    const auto Floor=ANightIsland::At(Ground.X+200.*I,Ground.Y);
                    Clear=FMath::Abs(Floor.Z-Ground.Z)<75. && ANightIsland::Normal(Floor.X,Floor.Y).Z>.99 &&
                          State->Island->Room(Floor,215.);
                }
                if(!Clear)continue;
                Mark=Ground;
                break;
            }
            if(Mark.IsZero()){Fail(TEXT("no level road test strip"));return true;}
            Place(*F,ANightIsland::At(Mark.X+155.,Mark.Y+118.));
            auto& Load=Walker->Gear[Rifle];
            Load.Equipped=true;Load.Type=Rifle;Load.Variant=Variant;Load.Tier=Rank;Load.Loaded=5;Load.Spare=11;
            Walker->Gun=Rifle;Walker->Mallet=false;Walker->Health=Walker->Shield=100;
            Place(*Walker,Mark);
            Next();
        }
        else if(Phase==1 && !Walker->Gear[Rifle].Equipped)
        {
            // Start the pickup deadline at the guest's actual drop. On a
            // cold map the client can still be loading at the grant, and
            // the rifle isn't collectible while it is in the air.
            static const double TossAt=Time;
            if(auto* Nearest=F->ClosestSupply())
            {
                UE_LOG(LogTemp,Display,TEXT("Night road pickup %d at %.1f cm"),Nearest->Kind,
                    FVector::Distance(F->GetActorLocation(),Nearest->GetActorLocation()));
                F->Pickup(Nearest);
            }
            if(Slot.Equipped)Next();
            else if(Time-TossAt>5.)
            {
                for(ANightSupply* Item:Host->Items)
                    if(IsValid(Item) && Item->Kind==Rifle && Item->Cargo.Loaded==5 && Item->Cargo.Tier==Rank)
                        UE_LOG(LogTemp,Warning,TEXT("Test rifle %.1f cm from recipient, airborne %d, collectible %d"),
                            FVector::Distance(F->GetActorLocation(),Item->GetActorLocation()),Item->InFlight(),F->CanTake(*Item));
                Fail(TEXT("dropped rifle outside pickup radius"));return true;
            }
        }
        else if(Phase==2 && Age>.8)
        {
            if(auto* Item=F->ClosestSupply())F->Pickup(Item);
            if(!Slot.Spare)return true;
            if(!Slot.Matches(Variant) || Slot.Loaded!=5 || Slot.Spare!=11 || Slot.Tier!=Rank)
            {Fail(TEXT("weapon transfer changed model, rank or ammo"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night transfer verified host"));
            Place(*F,ANightIsland::At(Mark.X-1600.,Mark.Y+163.));
            Next();
        }
        else if(Phase==3 && Age>.55 && !F->GetCharacterMovement()->IsFalling())
        {
            const auto Origin=ANightIsland::At(Mark.X-1600.,Mark.Y);
            Van=P.GetWorld()->SpawnActor<ANightBuggy>(Origin,FRotator::ZeroRotator);
            if(!Van.IsValid()){Fail(TEXT("test car missing"));return true;}
            Van->SetLayout(4);
            if(!Van->Board(*F)){Fail(TEXT("board road test car"));return true;}
            Next();
        }
        else if(Phase==4 && Van.IsValid())
        {
            const float Speed=Van->Speed();
            Loss=200-Walker->Health-Walker->Shield;
            if(Loss>0)
            {
                UE_LOG(LogTemp,Display,TEXT("Night road contact %.1f -> %.1f, lost %d"),Before,Speed,Loss);
                if(Loss<18 || Speed<=Before*.65f || Speed>=Before){Fail(TEXT("lost momentum at contact"));return true;}
                Shot(TEXT("Contact"));
                Next();
            }
            else
            {
                Before=Speed;
                Van->SetPedals(ANightBuggy::Gas);
            }
        }
        else if(Phase==5 && Van.IsValid())
        {
            Van->SetPedals(ANightBuggy::Brake);
            Moved=FMath::Max(Moved,Walker->GetActorLocation().X-Mark.X);
            if(Age>1.8)
            {
                if(Moved<200. || Loss!=200-Walker->Health-Walker->Shield)
                {Fail(TEXT("missing launch or repeated hit"));return true;}
                UE_LOG(LogTemp,Display,TEXT("Night road verified host %.0f cm, damage %d"),Moved,Loss);
                Place(*Walker,ANightIsland::At(Mark.X-1600.,Mark.Y+163.));
                Next();
            }
        }
        else if(Phase==6 && Age>.75 && !Walker->GetCharacterMovement()->IsFalling())
        {
            // Put the remote player at the wheel of a second car. A click
            // must reach the host over the real drive ticket and then stop.
            const FVector Origin=ANightIsland::At(Mark.X-1600.,Mark.Y);
            Van=P.GetWorld()->SpawnActor<ANightBuggy>(Origin,FRotator::ZeroRotator);
            if(!Van.IsValid()){Fail(TEXT("missing guest car"));return true;}
            Van->SetLayout(2);
            if(!Van->Board(*Walker)){Fail(TEXT("guest driver seat"));return true;}
            Next();
        }
        else if(Phase==7 && Van.IsValid() && (Van->Motor.Keys&ANightBuggy::Horn))
        {
            if(Van->Driver!=Walker){Fail(TEXT("wrong horn origin"));return true;}
            Next();
        }
        else if(Phase==8 && Van.IsValid() && Age>1.)
        {
            if(Van->Motor.Keys&ANightBuggy::Horn){Fail(TEXT("horn stuck after tap"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night horn verified host press and release"));
            Next();
        }
        return true;
    }
}
