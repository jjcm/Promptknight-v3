// Included by the isolated online rehearsal only. Use a real remote player's
// E key, including an interrupted hold and a complete second channel.
{
    static int Drill=0;
    static float AtDrill=0;
    static TWeakObjectPtr<ANightAmbulance> Bay;
    static TWeakObjectPtr<ANightFighter> FirstLife;
    static int AliveAtStart=0;
    static float FirstKnock=0.f;
    const float T=NightRules::Now(P.GetWorld()),Age=T-AtDrill;
    auto NextDrill=[&]()
    {
        UE_LOG(LogTemp,Display,TEXT("Night rescue step %d at %.2f"),Drill,T);
        ++Drill;AtDrill=T;
    };
    if(Time-Since>78. && !Settled){Fail(TEXT("rescue timeout"));return true;}
    if(Count!=2 || Members!=2 || Step<12){Fail(TEXT("rescue needs two squad members"));return true;}
    auto Key=[&](bool Press)
    {
        FInputKeyEventArgs Args{};
        Args.Key=EKeys::E;
        Args.Event=Press?IE_Pressed:IE_Released;
        Args.AmountDepressed=Press?1.f:0.f;
        P.InputKey(Args);
    };
    #include "NightHarvestNet.inl"
    if(Net.Slot!=0)
    {
        ANightAmbulance* Van=ANightAmbulance::Nearby(*F);
        if(Van && Drill==0 && F->ReviveTarget())
        {
            Bay=Van;
            P.SetControlRotation((Van->GetActorLocation()+FVector(0,0,117)-F->GetActorLocation()).Rotation());
            P.Signal(FVector2D(F->GetActorLocation()+Van->GetActorRightVector()*-2300));
            NextDrill();
        }
        else if(Drill==1 && Age>.6){Shot(TEXT("Reach"));NextDrill();}
        else if(Drill==2 && Age>1.1)
        {
            static int Try=0;
            static float Pressed=0;
            if(!Try){Key(true);Pressed=T;++Try;}
            else if(Try==1 && T-Pressed>1.2)
            {
                if(!F->Helping || !F->Raising || !F->Raising->Downed){Fail(TEXT("missing ground hold"));return true;}
                Shot(TEXT("FirstAid"));
                Key(false);Pressed=T;++Try;
            }
            else if(Try==2 && T-Pressed>1.2)
            {
                if(F->Helping || !F->ReviveTarget()){Fail(TEXT("early release revived teammate"));return true;}
                Key(true);Pressed=T;++Try;
            }
            else if(Try==3 && T-Pressed>3.3)
            {
                if(!F->Raising || !F->Raising->Downed || F->Raising->ReviveProgress()>=.9f)
                {Fail(TEXT("premature ground revive"));return true;}
                ++Try;
            }
            else if(Try==4 && T-Pressed>5.2){Key(false);NextDrill();}
        }
        else if(Drill==3 && Van && !ANightAmbulance::PatientFor(*F))
        {
            static double SeenAt=0.;
            static bool Captured=false;
            for(TActorIterator<ANightToken> It(P.GetWorld());It;++It)
            {
                if(!It->ForSquad(F->User))continue;
                if(!SeenAt)SeenAt=Time;
                if(!Captured)
                {
                    P.SetControlRotation((It->Position()+FVector(0.,0.,20.)-F->GetActorLocation()).Rotation());
                    if(Time-SeenAt>.58){Shot(TEXT("Token"));Captured=true;}
                }
            }
        }
        else if(Drill==3 && Van && ANightAmbulance::PatientFor(*F))
        {
            Shot(TEXT("Ambulance"));NextDrill();
        }
        else if(Drill==4 && Age>1.){Key(true);NextDrill();}
        else if(Drill==5 && Age>1.58)
        {
            if(!Van || !Van->Active() || !F->Helping){Fail(TEXT("remote channel never began"));return true;}
            Key(false);NextDrill();
        }
        else if(Drill==6 && Age>1.4)
        {
            if(!Van || Van->Active() || F->Helping || Van->Wait()>0){Fail(TEXT("E release failed"));return true;}
            Key(true);NextDrill();
        }
        else if(Drill==7 && Age>5.)
        {
            if(!Van || !Van->Active() || !F->Helping){Fail(TEXT("missing beacon"));return true;}
            Shot(TEXT("Holding"));NextDrill();
        }
        else if(Drill==8 && Van && Van->Wait()>0)
        {
            Key(false);NextDrill();
        }
        else if(Drill==9 && Age>.8)
        {
            if(!Van || Van->Active() || Van->Wait()<54 || F->Helping){Fail(TEXT("cooldown replication"));return true;}
            Shot(TEXT("Returned"));NextDrill();
        }
        return true;
    }
    auto* GM=P.GetWorld()->GetAuthGameMode<ANightMode>();
    ANightFighter* Partner=nullptr;
    ANightFighter* Threat=nullptr;
    for(ANightFighter* Other:GM->Fighters)
    {
        if(Other->Bot && Other->Alive())Threat=Other;
        else if(Other!=F && !Other->Bot && Other->Standing())Partner=Other;
    }
    if(!Partner || !Threat){Fail(TEXT("lost actors in ambulance drill"));return true;}
    if(!Drill)
    {
        if(GM->Ambulances.IsEmpty()){Fail(TEXT("no ambulance"));return true;}
        double Best=TNumericLimits<double>::Max();
        for(ANightAmbulance* Candidate:GM->Ambulances)
        {
            const double Dist=FVector::DistSquared2D(F->GetActorLocation(),Candidate->GetActorLocation());
            if(Dist<Best){Bay=Candidate;Best=Dist;}
        }
        for(ANightFighter* Bot:GM->Fighters)if(Bot->Bot)Bot->SetActorTickEnabled(false);
        auto* Station=Bay.Get();
        for(auto* Guest:{F,Partner})
        {
            auto AtBay=Station->GetActorTransform().TransformPosition(FVector(Guest==F?94:-51,245,113));
            Guest->Gliding=false;
            Guest->GetCharacterMovement()->Velocity=FVector::ZeroVector;
            Guest->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
            Guest->SetActorLocation(AtBay,false,nullptr,ETeleportType::TeleportPhysics);
            const auto R=(Station->GetActorLocation()+FVector(0,0,120)-AtBay).Rotation();
            Guest->Pilot->SetControlRotation(R);
            Guest->Pilot->ClientSetLocation(AtBay,R);
            Guest->ForceNetUpdate();
        }
        AliveAtStart=State->Alive;
        FirstLife=F;
        NextDrill();
    }
    else if(Drill==1 && Age>1.3)
    {
        if(!Bay->Reachable(*Partner) || !Bay->Reachable(*F)){Fail(TEXT("no clear space at bay"));return true;}
        F->Hurt(500,Partner,NightRules::Pistol);
        if(F->Health!=100 || F->Downed){Fail(TEXT("friendly knock"));return true;}
        F->Hurt(500,Threat,NightRules::Pistol);
        if(!F->Downed || F->Health!=100 || F->Shield || F->ReadyToFire() || !F->HandsBusy() || State->Alive!=AliveAtStart)
        {Fail(TEXT("downed pool"));return true;}
        FirstKnock=T;
        F->Hurt(26,Threat,NightRules::Pistol);
        if(F->Health!=74 || Partner->ReviveTarget()!=F){Fail(TEXT("finish damage or range"));return true;}
        NextDrill();
    }
    else if(Drill==2 && Age>.64){Shot(TEXT("Downed"));NextDrill();}
    else if(Drill==3 && F->Downed)
    {
        // Host exercises a canceled E hold and a complete one. The first
        // one-point tick is due two seconds after the knock, even on hold.
        const float Elapsed=T-FirstKnock;
        const int Expected=74-FMath::FloorToInt(Elapsed/2.f);
        if(F->Health!=Expected && !(F->Health==Expected+1 && FMath::Fmod(Elapsed,2.f)<.25f))
        {Fail(TEXT("downed bleed cadence"));return true;}
    }
    else if(Drill==3 && F->Standing())
    {
        if(Age<7.4 || F->Rescuer || Partner->Raising || F->Health!=35 || Partner->Performance.Revives!=1){Fail(TEXT("direct revive"));return true;}
        NextDrill();
    }
    else if(Drill==4 && Age>2.2)
    {
        if(F->Health!=35){Fail(TEXT("bleed after revive"));return true;}
        Shot(TEXT("Revived"));
        NextDrill();
    }
    else if(Drill==5 && Age>.7)
    {
        static float SecondKnock=-1.f;
        static int PreviousKills=0,PreviousDamage=0;
        if(SecondKnock<0)
        {
            SecondKnock=T;
            PreviousKills=Threat->Takedowns;
            const auto TokenPoint=Bay->GetActorTransform().TransformPosition(FVector(299,260,137));
            F->SetActorLocation(TokenPoint,false,nullptr,ETeleportType::TeleportPhysics);
            F->Hurt(500,Threat,NightRules::Pistol);
            F->Hurt(99,Threat,NightRules::Pistol);
            PreviousDamage=Threat->Performance.Damage;
        }
        if(T-SecondKnock<2.f)
        {
            if(!F->Downed || F->Health!=1){Fail(TEXT("premature bleed out"));return true;}
            return true;
        }
        if(F->Alive() && T-SecondKnock<2.3f)return true;
        if(Threat->Takedowns!=PreviousKills+1 || Threat->Performance.Damage!=PreviousDamage)
        {Fail(TEXT("bleed out credit"));return true;}
        if(F->Alive() || State->Alive!=AliveAtStart-1 || ANightAmbulance::PatientFor(*Partner) ||
           Bay->Start(*Partner,830) || F->TokenRecovered)
        {Fail(TEXT("ambulance accepted missing token"));return true;}
        const FVector2D Pin(Bay->GetActorLocation());
        P.Signal(Pin);
        if(!P.SquadWatching || !P.HasMark || !P.Mark.Equals(Pin,1.))
        {Fail(TEXT("eliminated squadmate could not ping"));return true;}
        UE_LOG(LogTemp,Display,TEXT("Night rescue verified a ping after elimination"));
        NextDrill();
    }
    else if(Drill==6 && Age>1.5 && !F->TokenRecovered)
    {
        static float MovedAt=-1.f;
        if(MovedAt>0 && T-MovedAt>3.){Fail(TEXT("no token pickup"));return true;}
        if(MovedAt<0)
        {
            ANightToken* Tag=nullptr;
            for(TActorIterator<ANightToken> It(P.GetWorld());It;++It)if(It->Patient==F)Tag=*It;
            if(!Tag || Tag->CanTake(*F) || Tag->ForSquad(Threat->User) || !Tag->ForSquad(Partner->User) ||
               Tag->CanTake(*Partner) || Tag->CanTake(*Threat) || ANightAmbulance::PatientFor(*Partner))
            {Fail(TEXT("token visibility, squad or distance gate"));return true;}
            const auto TokenPoint=Bay->GetActorTransform().TransformPosition(FVector(207,245,113));
            Partner->SetActorLocation(TokenPoint,false,nullptr,ETeleportType::TeleportPhysics);
            Partner->Pilot->ClientSetLocation(TokenPoint,Partner->Pilot->GetControlRotation());
            Partner->ForceNetUpdate();
            MovedAt=T;
        }
    }
    else if(Drill==6 && Bay->Active())
    {
        if(!F->TokenRecovered || Bay->Patient!=F || !ANightAmbulance::PatientFor(*Partner))
        {Fail(TEXT("token not associated with teammate"));return true;}
        NextDrill();
    }
    else if(Drill==7 && !Bay->Active())
    {
        if(Age>3. || Bay->Wait()>0 || F->Alive() || !F->TokenRecovered){Fail(TEXT("interruption charged or ignored"));return true;}
        NextDrill();
    }
    else if(Drill==8 && Bay->Active()){NextDrill();}
    else if(Drill==9 && Age>3.)
    {
        if(!P.SquadWatching || !Bay->Active()){Fail(TEXT("spectator or beacon lost"));return true;}
        // Occupy all six old walk-out positions. The medic can stay beside
        // the truck, and no ground-space probe can accidentally pass.
        for(const FVector& Exit:{FVector(-408,0,0),FVector(-390,135,0),FVector(-390,-135,0),
                                FVector(-130,261,0),FVector(-130,-261,0),FVector(412,0,0)})
        {
            auto* Obstacle=NewObject<UBoxComponent>(Bay.Get());
            Obstacle->SetBoxExtent(FVector(19,19,110));
            Obstacle->SetWorldLocation(Bay->GetActorTransform().TransformPosition(Exit+FVector(0,0,35)));
            Obstacle->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Obstacle->SetCollisionResponseToAllChannels(ECR_Ignore);
            Obstacle->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
            Obstacle->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
            Obstacle->RegisterComponent();
        }
        Shot(TEXT("Beacon"));NextDrill();
    }
    else if(Drill==10 && F->Standing())
    {
        if(!F->Gliding || F->Staged || F->GetActorLocation().Z-Bay->GetActorLocation().Z<NightRules::DropHeight-500. ||
           FVector::DistSquared2D(F->GetActorLocation(),Bay->GetActorLocation())>500.*500.)
        {Fail(TEXT("did not redeploy over the obstructed ambulance"));return true;}
        UE_LOG(LogTemp,Display,TEXT("Night rescue verified glider above blocked doors"));
        if(Age<6.7f || F->TokenRecovered || F==FirstLife.Get() || F->Health!=100 || F->Shield || P.SquadWatching ||
           F->Gear.ContainsByPredicate([](const auto& Item){return Item.Equipped;}) ||
           Partner->Performance.Recalls!=1 || State->Alive!=AliveAtStart || Partner->Helping ||
           Bay->Wait()<59.f || Bay->Wait()>60.f || Bay->Start(*Partner,505))
        {Fail(TEXT("return status, loadout, hold or cooldown"));return true;}
        UE_LOG(LogTemp,Display,TEXT("Night rescue verified 100 HP, revive, interruption, hold, possession and %.2fs recovery"),Bay->Wait());
        NextDrill();
    }
    else if(Drill==11 && Age>1.5)
    {
        Shot(TEXT("Rejoined"));
        for(ANightFighter* Other:GM->Fighters)if(Other->Bot && Other!=Threat && Other->Alive())
            GM->Death(Other,F,NightRules::Pistol);
        NextDrill();
    }
    else if(Drill==12 && Age>4.6)
    {
        GM->Death(Threat,F,NightRules::Pistol);
        Verified=Settled=true;
        NextDrill();
    }
    return true;
}
