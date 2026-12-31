// Isolated loopback game. Both guests press E on real input paths and
// must see the same downed host, a shared bar, and one credited pickup.
{
    static int Stage=0;
    static float AtStage=0.f,Due=0.f,FirstSeen=0.f;
    const float T=NightRules::Now(P.GetWorld()),Elapsed=T-AtStage;
    auto Advance=[&](){++Stage;AtStage=T;};
    if(Count!=3 || Members!=3 || Step<12 || Time-Since>28.)
    {Fail(TEXT("expected two remote rescuers"));return true;}
    if(Net.Slot)
    {
        static TWeakObjectPtr<ANightFighter> Patient;
        auto Key=[&](bool Pressed)
        {
            FInputKeyEventArgs Args{};
            Args.Key=EKeys::E;
            Args.Event=Pressed?IE_Pressed:IE_Released;
            Args.AmountDepressed=Pressed?1.f:0.f;
            P.InputKey(Args);
        };
        if(Stage==0 && F->ReviveTarget())
        {
            Patient=F->ReviveTarget();
            Key(true);
            Advance();
        }
        else if(Stage==1 && Patient.IsValid() && F->Helping && F->Raising==Patient.Get() &&
                Patient->RescueCount==2 && Patient->ReviveProgress()>.15f && Patient->ReviveProgress()<.86f)
        {
            Shot(TEXT("RevivingTogether"));
            Advance();
        }
        else if(Stage==2 && Patient.IsValid() && Patient->Standing() && !F->Helping && !F->Raising)
        {
            Key(false);
            if(Patient->Health!=ANightFighter::ReviveHealth || Patient->RescueCount)
            {Fail(TEXT("revive status on guest"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night shared rescue verified guest %d"),Net.Slot);
            Advance();
        }
        return true;
    }
    auto* GM=P.GetWorld()->GetAuthGameMode<ANightMode>();
    ANightFighter* Threat=nullptr;
    TArray<ANightFighter*> Team{F};
    for(ANightFighter* Other:GM->Fighters)
    {
        if(Other->Bot && Other->Alive())Threat=Other;
        else if(Other!=F && !Other->Bot && Other->Standing())Team.Add(Other);
    }
    if(Team.Num()!=3 || !Threat || GM->Ambulances.IsEmpty())
    {Fail(TEXT("shared aid actors"));return true;}
    if(Stage==0)
    {
        for(ANightFighter* Bot:GM->Fighters)if(Bot->Bot)Bot->SetActorTickEnabled(false);
        auto* Station=GM->Ambulances[0].Get();
        for(const auto& Candidate:GM->Ambulances)
            if(FVector::DistSquared2D(F->GetActorLocation(),Candidate->GetActorLocation())<
               FVector::DistSquared2D(F->GetActorLocation(),Station->GetActorLocation()))Station=Candidate.Get();
        for(int I=0;I<Team.Num();++I)
        {
            auto* Guest=Team[I];
            const auto AtBay=Station->GetActorTransform().TransformPosition(FVector(I==0?0:I==1?132:-132,245,113));
            const auto R=(Station->GetActorLocation()+FVector(0,0,120)-AtBay).Rotation();
            Guest->Gliding=false;
            Guest->GetCharacterMovement()->Velocity=FVector::ZeroVector;
            Guest->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
            Guest->SetActorLocation(AtBay,false,nullptr,ETeleportType::TeleportPhysics);
            Guest->Pilot->SetControlRotation(R);
            Guest->Pilot->ClientSetLocation(AtBay,R);
            Guest->ForceNetUpdate();
        }
        Advance();
    }
    else if(Stage==1 && Elapsed>1.25f)
    {
        F->Hurt(500,Threat,NightRules::Pistol);
        if(!F->Downed || Team[1]->ReviveTarget()!=F || Team[2]->ReviveTarget()!=F)
        {Fail(TEXT("two helpers could not reach patient"));return true;}
        Advance();
    }
    else if(Stage==2 && F->RescueCount)
    {
        if(!FirstSeen)FirstSeen=T;
        if(F->RescueCount==2)
        {
            Due=F->RescueDue;
            // A little work might already have been done by the first guest.
            if(FMath::Abs(Due-T+.5f*(T-FirstSeen)-2.5f)>.18f)
            {Fail(TEXT("shared aid did not double the rate"));return true;}
            Advance();
        }
    }
    else if(Stage==3 && !F->Downed)
    {
        if(T<Due-.02f || T>Due+.85f || F->Health!=ANightFighter::ReviveHealth || F->RescueCount ||
           Team[1]->Helping || Team[2]->Helping || Team[1]->Performance.Revives+Team[2]->Performance.Revives!=1)
        {Fail(TEXT("shared rescue timing or credit"));return true;}
        UE_LOG(LogTemp,Display,TEXT("Night shared rescue verified host %.3fs with %.3fs confirmation"),T-FirstSeen,T-Due);
        Advance();
    }
    else if(Stage==4 && Elapsed>1.8f)
    {
        for(ANightFighter* Other:GM->Fighters)if(Other->Bot && Other!=Threat && Other->Alive())
            GM->Death(Other,F,NightRules::Pistol);
        Advance();
    }
    else if(Stage==5 && Elapsed>4.f)
    {
        GM->Death(Threat,F,NightRules::Pistol);
        Verified=Settled=true;
        Advance();
    }
    return true;
}
