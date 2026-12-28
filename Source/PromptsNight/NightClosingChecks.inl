// Two private duos plus two remaining bots. Exercise an actual down,
// a wipe, the last two music cues and the round reports on every peer.
{
    if(Count!=4 || Members!=2 || Step<12){Fail(TEXT("closing requires two duos"));return true;}
    static int Stage=0;
    static double Start=0.;
    static TWeakObjectPtr<ANightFighter> Rival,Partner,Penultimate,Final;
    if(!Net.Slot)
    {
        auto* GM=P.GetWorld()->GetAuthGameMode<ANightMode>();
        if(!GM || GM->Pilots.Num()!=4){Fail(TEXT("missing closing host"));return true;}
        if(!Stage)
        {
            for(ANightFighter* Other:GM->Fighters)
            {
                if(Other->Bot)
                {
                    Other->SetActorTickEnabled(false);
                    if(!Penultimate.IsValid())Penultimate=Other;
                    else if(!Final.IsValid())Final=Other;
                    else GM->Death(Other,nullptr,NightRules::StormElimination);
                }
                else if(!State->Squad(F->User,Other->User))
                {
                    if(!Rival.IsValid())Rival=Other;
                    else Partner=Other;
                    Other->Gliding=false;
                }
            }
            if(!Rival.IsValid() || !Partner.IsValid() || !Final.IsValid() || State->Alive!=6 ||
               !State->Squad(Rival->User,Partner->User)){Fail(TEXT("invalid closing roster"));return true;}
            Rival->Hurt(399.f,F,NightRules::Pistol);
            if(!Rival->Downed || Rival->Health!=100 || !Partner->Standing() || State->Alive!=6)
                {Fail(TEXT("first rival was not downed"));return true;}
            Start=Time;
            ++Stage;
        }
        else if(Stage==1 && Time-Start>2.5)
        {
            Partner->Hurt(399.f,F,NightRules::Pistol);
            if(Rival->Alive() || Partner->Alive() || State->Alive!=4 || F->Takedowns!=2 ||
               F->Performance.Knockdowns!=1 || F->Performance.Damage<=0)
                {Fail(TEXT("team wipe or credit"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night closing verified knockdown, wipe and credit"));
            Start=Time;
            ++Stage;
        }
        else if(Stage==2 && Time-Start>3.4)
        {
            Shot(TEXT("TwoLeft"));
            GM->Death(Penultimate.Get(),nullptr,NightRules::StormElimination);
            ++Stage;
            Start=Time;
        }
        else if(Stage==3 && Time-Start>3.)
        {
            Shot(TEXT("LastRival"));
            ++Stage;
        }
        else if(Stage==4 && Time-Start>9.)
        {
            GM->Death(Final.Get(),nullptr,NightRules::StormElimination);
            Verified=Settled=true;
            ++Stage;
        }
    }
    else if(!Stage && Time-Since>1.70)
    {
        Shot(TEXT("Closing"));
        ++Stage;
    }
    return true;
}
