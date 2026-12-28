// Included by the isolated online rehearsal only. Use a real remote player's
// E key, including an interrupted hold and a complete second channel.
{
    static int Drill=0;
    static float AtDrill=0;
    static TWeakObjectPtr<ANightAmbulance> Bay;
    static TWeakObjectPtr<ANightFighter> FirstLife;
    static int AliveAtStart=0;
    const float T=NightRules::Now(P.GetWorld()),Age=T-AtDrill;
    auto NextDrill=[&]()
    {
        UE_LOG(LogTemp,Display,TEXT("Night rescue step %d at %.2f"),Drill,T);
        ++Drill;AtDrill=T;
    };
    if(Time-Since>53. && !Settled){Fail(TEXT("rescue timeout"));return true;}
    if(Count!=2 || Members!=2 || Step<12){Fail(TEXT("rescue needs two squad members"));return true;}
    auto Key=[&](bool Press)
    {
        FInputKeyEventArgs Args{};
        Args.Key=EKeys::E;
        Args.Event=Press?IE_Pressed:IE_Released;
        Args.AmountDepressed=Press?1.f:0.f;
        P.InputKey(Args);
    };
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
        else if(Drill==2 && Age>1.1){Key(true);Key(false);NextDrill();}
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
        F->Hurt(26,Threat,NightRules::Pistol);
        if(F->Health!=74 || Partner->ReviveTarget()!=F){Fail(TEXT("finish damage or range"));return true;}
        NextDrill();
    }
    else if(Drill==2 && Age>.64){Shot(TEXT("Downed"));NextDrill();}
    else if(Drill==3 && F->Standing())
    {
        if(F->Health!=35 || Partner->Performance.Revives!=1){Fail(TEXT("direct revive"));return true;}
        NextDrill();
    }
    else if(Drill==4 && Age>1.)
    {
        Shot(TEXT("Revived"));
        NextDrill();
    }
    else if(Drill==5 && Age>.7)
    {
        F->Hurt(500,Threat,NightRules::Pistol);
        F->Hurt(100,Threat,NightRules::Pistol);
        if(F->Alive() || State->Alive!=AliveAtStart-1 || ANightAmbulance::PatientFor(*Partner)!=F)
        {Fail(TEXT("spectator missing from queue"));return true;}
        NextDrill();
    }
    else if(Drill==6 && Bay->Active()){NextDrill();}
    else if(Drill==7 && !Bay->Active())
    {
        if(Age>3. || Bay->Wait()>0 || F->Alive()){Fail(TEXT("interruption charged or ignored"));return true;}
        NextDrill();
    }
    else if(Drill==8 && Bay->Active()){NextDrill();}
    else if(Drill==9 && Age>3.)
    {
        if(!P.SquadWatching || !Bay->Active()){Fail(TEXT("spectator or beacon lost"));return true;}
        Shot(TEXT("Beacon"));NextDrill();
    }
    else if(Drill==10 && F->Standing())
    {
        if(Age<6.7f || F==FirstLife.Get() || F->Health!=100 || F->Shield || P.SquadWatching ||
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
