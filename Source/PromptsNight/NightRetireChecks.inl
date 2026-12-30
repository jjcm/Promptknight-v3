// Two QA clients, in both departure orders. Use Esc and the confirmation
// for a recoverable casualty, and the normal results button for the last KO.
{
    if(Count!=2 || Members!=2 || Step<12){Fail(TEXT("need a deployed duo"));return true;}
    const int First=FParse::Param(Cmd,TEXT("NightRetireGuest"))?1:0;
    static double EndedAt=0,LeftAt=0;
    static TWeakObjectPtr<ANightFighter> Casualty;
    if(Time-Since>42.){Fail(TEXT("departure timeout"));return true;}
    if(Net.Slot==0)
    {
        auto* Mode=P.GetWorld()->GetAuthGameMode<ANightMode>();
        if(!Mode){Fail(TEXT("no authority"));return true;}
        if(!Verified)
        {
            if(Mode->Pilots.Num()!=2 || Mode->Fighters.Num()!=NightRules::FieldSize || P.CanLeaveEarly() ||
               Mode->Retire(&P,State->Match))
            {Fail(TEXT("accepted a living departure"));return true;}
            Casualty=First?Mode->Pilots[1]->Fighter():F;
            if(!Casualty.IsValid() || !State->Squad(Casualty->User,F->User))
            {Fail(TEXT("missing first member"));return true;}
            Mode->Death(Casualty.Get(),nullptr,NightRules::StormElimination);
            if(Mode->Retire(Casualty->Pilot.Get(),TEXT("earlier")) || Casualty->ScoreIssued)
            {Fail(TEXT("stale ticket or instant score"));return true;}
            Verified=true;
        }
        if(!Settled && (First?(Mode->Pilots.Num()==1 || Mode->Pilots[1]->Retired):P.HostingOnly))
        {
            if(!Casualty.IsValid() || !Casualty->ScoreIssued || Casualty->TokenRecovered)
            {Fail(TEXT("retained revival eligibility"));return true;}
            if(!LeftAt)
            {
                LeftAt=Time;
                if(First && GEngine)GEngine->ForceGarbageCollection(true);
            }
            if(!First && Time-LeftAt>1.45 && !EndedAt)
            {
                if(P.Screen!=ENightScreen::Network || !P.HostingOnly || P.CanTravel())
                {Fail(TEXT("host view stayed in play"));return true;}
                Shot(TEXT("Hosting"));
                EndedAt=Time;
            }
            if(Time-LeftAt>3.2)
            {
                auto* Other=First?F:Mode->Pilots.Num()==2?Mode->Pilots[1]->Fighter():nullptr;
                if(!Other || !Other->Standing() || !Other->Pilot || !Other->Pilot->ActiveRound)
                {Fail(TEXT("remaining player was disconnected"));return true;}
                for(TActorIterator<ANightToken> Token(P.GetWorld());Token;++Token)
                    if(IsValid(*Token)){Fail(TEXT("stale token"));return true;}
                UE_LOG(LogTemp,Display,TEXT("Night verified live teammate after retirement, first %d"),First);
                Settled=true;
                Mode->Death(Other,nullptr,NightRules::StormElimination);
            }
        }
    }
    if(Net.Slot==First && P.SquadWatching && Step==12)
    {
        if(!P.CanLeaveEarly() || P.Position!=0){Fail(TEXT("spectator trapped"));return true;}
        P.Invoke(TEXT("back"));
        if(P.Modal!=ENightPopup::Depart){Fail(TEXT("no leave prompt"));return true;}
        P.Invoke(TEXT("back"));
        if(!P.Watching || P.Modal!=ENightPopup::None){Fail(TEXT("cancel changed mode"));return true;}
        P.Invoke(TEXT("back"));
        Shot(TEXT("Leave"));
        Step=13;
        At=Time;
    }
    if(Step==13 && Time-At>.82)
    {
        Step=14;
        P.Invoke(TEXT("quitround"));
    }
    if(P.Position>1 && Step==12 && Net.Slot!=First)
    {
        if(!P.CanLeaveEarly() || P.Book->Committed()){Fail(TEXT("results trapped"));return true;}
        UE_LOG(LogTemp,Display,TEXT("Night online verified result #%d, field %d"),P.Position,P.FieldSize);
        Step=14;
        P.Invoke(TEXT("home"));
    }
    return true;
}
