// An isolated, fixed-step exercise under the existing temporary sights
// profile. No online match or real locker is ever modified by these cases.
const bool CrewTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotCrew"));
const bool ShopTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotShop"));
const bool MillTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotMill"));
const bool ParkingTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotParking"));
const bool CarTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotDrive"));
const bool RamTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotRam"));
const bool TravelTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotTraverse"));
const bool BypassTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotBypass"));
const bool Parcels=FParse::Param(FCommandLine::Get(),TEXT("NightBotParcels"));
const bool CargoTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotCargo"));
const bool TrainTest=FParse::Param(FCommandLine::Get(),TEXT("NightBotTrain"));
if(FParse::Param(FCommandLine::Get(),TEXT("NightBotScrim")))
{
    // Exercise party movement and rescues over an ordinary island. Keep
    // all 99 rivals alive at launch. The host spectates outside the field.
    // This extra density stresses cooperative planning more than the online
    // field limit. No network connections or fake online results.
    auto* MatchHost=GetWorld()->GetAuthGameMode<ANightMode>();
    if(GetNetMode()!=NM_Standalone || !FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) ||
       !MatchHost || !MatchHost->Match || MatchHost->Online)return Fail(TEXT("scrim requires offline sandbox"));
    auto& State=*MatchHost->Match;
    static float Kickoff=0.f;
    static int Party=4;
    if(!Frame)
    {
        if(State.Alive!=100 || MatchHost->Fighters.Num()!=100)return Fail(TEXT("scrim lineup"));
        FParse::Value(FCommandLine::Get(),TEXT("NightBotParty="),Party);
        if(Party<2 || Party>4)return Fail(TEXT("scrim party size"));
        Kickoff=Now();
        State.BattleStart=Now();
        Shooter.Gliding=true;
        Shooter.SetActorTickEnabled(false);
        Shooter.SetActorEnableCollision(false);
        Shooter.GetCharacterMovement()->DisableMovement();
        Shooter.SetActorLocation(FVector(0,0,81000),false,nullptr,ETeleportType::TeleportPhysics);
        for(auto& F:MatchHost->Fighters)if(F->Bot)
            F->Gliding=F->Staged=true;
        {
            const auto OldRoster=State.Roster;
            const auto OldField=State.Field;
            TGuardValue<bool> Pretend(MatchHost->Online,true);
            State.Field=NightRules::FieldSize;
            State.Roster.SetNum(Party);
            for(auto& Seat:State.Roster)Seat.Team=1;
            Form(*MatchHost);
            State.Field=OldField;
            State.Roster=OldRoster;
        }
        for(auto& F:MatchHost->Fighters)if(F->Bot)
        {
            if(!F->BotSquad)return Fail(TEXT("missing squad"));
            F->SetActorTickEnabled(true);
            F->SetActorHiddenInGame(false);
            F->SetActorEnableCollision(true);
            F->LaunchFromSky();
        }
        return false;
    }
    const float Age=Now()-Kickoff;
    if(Frame%15 && Age<162.f)return false;
    int KOs=0,Revived=0,Shared=0,Assisted=0,Rode=0,Living=0;
    for(const auto& F:MatchHost->Fighters)if(F->Bot)
    {
        KOs+=F->Performance.Knockdowns;
        Revived+=F->Performance.Revives;
        if(F->BotNotes)
        {
            const auto& Notes=*F->BotNotes;
            Shared+=Notes.SharedAt>Kickoff;
            Assisted+=(Notes.Observed&(uint64(1)<<25))!=0;
            Rode+=(Notes.Observed&(uint64(1)<<18))!=0;
        }
        if(!F->Alive())continue;
        ++Living;
        if(F->Quarry.IsValid() && F->SameSide(*F->Quarry.Get(),State))return Fail(TEXT("aimed at ally"));
        if(F->Downed && !MatchHost->Fighters.ContainsByPredicate([&](const auto& Other)
            {return IsValid(Other) && Other->Standing() && F->SameSide(*Other,State);}))
            return Fail(TEXT("orphan knockdown"));
    }
    if(Living+1!=State.Alive)return Fail(TEXT("scrim credit"));
    if(Age<162.f)return false;
    UE_LOG(LogTemp,Display,TEXT("Night bot scrim %d per squad, %d living, %d downs, %d revives, %d rescuers, %d reports, %d passengers"),
        Party,Living,KOs,Revived,Assisted,Shared,Rode);
    if(!Shared || !KOs || !Revived || Revived>KOs)return Fail(TEXT("scrim cooperation"));
    UE_LOG(LogTemp,Display,TEXT("Night bot scrim passed: no friendly targeting or stranded downs"));
    return true;
}
if(CrewTest || CarTest || ParkingTest || MillTest || ShopTest || RamTest || TravelTest || BypassTest || CargoTest || TrainTest || Parcels)
{
    if(GetNetMode()!=NM_Standalone || !FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
        return Fail(TEXT("Bot exercise requires the offline sandbox"));
    auto* Game=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Game || !Game->Match || Game->Fighters.Num()!=NightRules::SoloSize || Game->Fighters[1]!=this)
        return Fail(TEXT("Expected a 100-player solo rehearsal"));
    auto* Board=Game->Match.Get();
    auto* Mate=Game->Fighters[2].Get();
    using V=FVector;
    static float Since=0;
    static int Stage=0;
    static TWeakObjectPtr<ANightBuggy> Vehicle;
    static TWeakObjectPtr<ANightEvent> Signal;
    static bool LinesClear=false;
    static V Origin=V::ZeroVector,Axis=V::ForwardVector,Destination=V::ZeroVector;
    const auto Foot=[](V P){return ANightIsland::At(P.X,P.Y,96.);};
    auto Set=[&](ANightFighter& F,V At,bool Tick)
    {
        F.Bot=true;
        F.BotSquad=41;
        F.Gliding=F.Staged=false;
        F.GuardPost=0;
        F.Mallet=false;
        F.Gun=NightRules::Rifle;
        auto& Slot=F.Gear[F.Gun];
        Slot.Equipped=true;
        Slot.Loaded=NightRules::Gun(F.Gun).Magazine;
        Slot.Spare=NightRules::Gun(F.Gun).Supply;
        F.Health=100;
        F.Shield=0;
        F.SetActorHiddenInGame(false);
        F.SetActorEnableCollision(true);
        F.GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        F.SetActorTickEnabled(Tick);
        F.BotLook=FRotator(0,Axis.Rotation().Yaw,0);
        F.SetActorLocationAndRotation(Foot(At),F.BotLook,false,nullptr,ETeleportType::TeleportPhysics);
        F.GetCharacterMovement()->StopMovementImmediately();
        F.GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        F.GetCharacterMovement()->GravityScale=1.31f;
        F.BotNotes.Reset();
        F.PlanIn=0.f;
        F.Quarry.Reset();
        F.Threat.Reset();
        F.Memory=V::ZeroVector;
        F.AlertUntil=F.FlinchUntil=-20.f;
        auto& State=F.RecallPlans();
        State.Head(Destination,At,Now(),Board->Circle().Stage,false);
        F.Goal=Destination;
        F.LastSpot=At;
    };

    if(!Frame)
    {
        Stage=0;
        Since=Now();
        if(Parcels)
        {
            // After every placeable (including later structures) is present,
            // a crate must have a clear final descent and several usable sides.
            int Count=0,BlockedPaths=0,Total=0;
            for(const auto& Weak:Game->BotSignals)
            {
                const auto* Parcel=Weak.Get();
                if(!Parcel || Parcel->Kind!=ENightEvent::Airdrop)continue;
                ++Count;
                int Free=0;
                const V At=Parcel->Origin;
                FHitResult Stop;
                const FCollisionQueryParams Q(SCENE_QUERY_STAT(NightParcelCheck),false,Parcel);
                const bool Obstacle=GetWorld()->SweepSingleByChannel(Stop,At+V(0,0,136),At+V(0,0,18600),
                    FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(98.),Q);
                const auto* Event=Cast<ANightEvent>(Stop.GetActor());
                for(int I=0;I<8;++I)
                {
                    const V Facing=FRotator(0,45.*I,0).Vector();
                    const V Spot=Foot(At+Facing*176.)+V(0,0,14);
                    if(V::DistSquared(Spot,At+V(0,0,55))>FMath::Square(224.) ||
                       GetWorld()->OverlapBlockingTestByChannel(Spot,FQuat::Identity,ECC_Pawn,
                           FCollisionShape::MakeCapsule(38.f,87.f),Q) ||
                       GetWorld()->LineTraceTestByChannel(Spot,At+V(0,0,55),ECC_Visibility,Q))continue;
                    ++Free;
                }
                Total+=Free;
                UE_LOG(LogTemp,Display,TEXT("Night parcel %d at %.0f %.0f %.0f free %d/8 obstacle %s event %d"),
                    Parcel->Number,At.X,At.Y,At.Z,Free,*GetNameSafe(Stop.GetActor()),Event?int(Event->Kind):INDEX_NONE);
                if(Obstacle || Free<6)++BlockedPaths;
            }
            if(Count<5 || BlockedPaths>0)return Fail(TEXT("parcel clearance or access"));
            UE_LOG(LogTemp,Display,TEXT("Night bot parcels passed: %d deliveries, %d reachable positions"),Count,Total);
            return true;
        }
        if(!CargoTest && !TrainTest)Game->BotSignals.Reset();
        int Roles[int(ERole::Count)]{};
        for(int I=0;I<10000;++I)++Roles[int(NightBots::Role(I))];
        for(int K=0;K<int(ERole::Count);++K)if(Roles[K]<800 || Roles[K]>2300)return Fail(TEXT("role balance"));
        int Right=0;
        for(auto& F:Game->Fighters)if(F->Bot && (Traits(F->RoamSeed)&256))++Right;
        if(Right<20 || Right>80)return Fail(TEXT("flank distribution"));
        FBypass Ridge;
        for(int I=0;I<=45;++I)
            if(Ridge.Stranded(V(521.*FMath::Sin(I*.74),0.,177.*FMath::Cos(I*.74)),I*.2f,true)!=(I==45))
                return Fail(TEXT("switchback progress"));
        FNotes Observer;
        FNightSky Sky;
        Observer.Weather(Sky,false);
        if(Observer.Horizon!=1.f || Observer.Audibility!=1.f)return Fail(TEXT("clear sky"));
        Sky.Daylight=0.f;
        Sky.Mist=Sky.Rain=Sky.Thunder=1.f;
        Observer.Weather(Sky,false);
        const float Dim=Observer.Horizon,Muffled=Observer.Audibility;
        Observer.Weather(Sky,true);
        if(Dim>=1.f || Muffled>=1.f || Observer.Horizon>=Dim || Observer.Audibility>=Muffled)
            return Fail(TEXT("storm perception"));
        const int Starting=Board->Alive;
        if(Starting!=NightRules::SoloSize || !Game->Motors.Num())return Fail(TEXT("missing vehicles or field"));
        // The office of escort is temporary. Do not count event guards
        // as an ordinary solo alliance.
        for(ANightFighter* F:Game->Fighters)
            if(F->Bot && F->BotSquad && !F->IsGuard())return Fail(TEXT("squad in Solo"));
        Disband(*Game);
        for(ANightFighter* F:Game->Fighters)if(F->Bot)
        {
            F->Staged=F->Gliding=true;
            F->BotSquad=0;
            F->WasGuard=false;
        }
        const auto Loop=NightPaving::CaravanLoop();
        if(Loop.Num()<500)return Fail(TEXT("missing caravan road"));
        double Gap=0.,Kink=0.,Total=0.;
        for(int I=0;I<Loop.Num();++I)
        {
            const auto P=Loop[I],Q=Loop[(I+1)%Loop.Num()],R=Loop[(I+2)%Loop.Num()];
            const auto Length=FVector2D::Distance(P,Q);
            Total+=Length;
            if(Length<8. || Length>325. || NightReach::Paved(P)<.95f)return Fail(TEXT("broken caravan route"));
            Gap=FMath::Max(Gap,NightPaving::Stray(P,410.));
            Kink=FMath::Max(Kink,1.-((Q-P).GetSafeNormal()|(R-Q).GetSafeNormal()));
        }
        if(Kink>.11 || Gap>270.)return Fail(TEXT("caravan turnaround"));
        UE_LOG(LogTemp,Display,TEXT("Night bot route %d points %.2f m, maximum centre offset %.1f cm, turn cosine loss %.3f"),
            Loop.Num(),Total*.01,Gap,Kink);
        // Long nearly level section halfway down the first inward leg.
        const int Start=Loop.Num()/5;
        Origin=Foot(V(Loop[Start],0.));
        Axis=V((Loop[Start+1]-Loop[Start]).GetSafeNormal(),0.);
        Destination=Foot(V(Loop[Start+56],0.));
        if(MillTest || ShopTest)
        {
            // Start where a traveller lost its route beside the ground-floor
            // stairs. There is no scripted path or movement after placement.
            Shooter.Gliding=true;
            Shooter.GetCharacterMovement()->DisableMovement();
            Origin=ShopTest?V(-42558,123824,3064):V(-5620,4759,2646);
            int Angle=0;
            FParse::Value(FCommandLine::Get(),TEXT("NightMillHeading="),Angle);
            Axis=FRotator(0,Angle,0).Vector();
            Destination=ShopTest?V(-46202,128963,2238):Foot(Origin+Axis*8500.);
            Axis=(Destination-Origin).GetSafeNormal2D();
            Set(*this,Origin,true);
            SetActorLocation(Origin,false,nullptr,ETeleportType::TeleportPhysics);
            BotSquad=0;
            auto& Mind=RecallPlans();
            Mind.Style=ShopTest?ERole::Sniper:ERole::Daredevil;
            if(ShopTest)
            {
                Gear[Gun].Equipped=false;
                for(int I=0;I<16;++I)
                {
                    FHitResult Contact;
                    const V Bearing=FRotator(0,22.5*I,0).Vector();
                    if(Blocked(*this,Bearing,220.,0.,Contact))
                        UE_LOG(LogTemp,Display,TEXT("Night shop fence %.1f distance %.0f %s part %d normal %.2f %.2f"),
                            22.5*I,Contact.Distance,*GetNameSafe(Contact.GetActor()),Board->Island->Breakable(Contact),
                            Contact.ImpactNormal.X,Contact.ImpactNormal.Y);
                }
            }
            Mind.NextSlide=NextRoom=Mind.Trip.NextCheck=Now()+34.f;
            return false;
        }
        if(CargoTest || TrainTest)
        {
            Signal.Reset();
            float Clock=0;
            if(CargoTest)
            {
                for(auto& Entry:Game->BotSignals)
                    if(Entry.IsValid() && Entry->Kind==ENightEvent::Airdrop && (!Signal.IsValid() || Entry->Start<Signal->Start))
                        Signal=Entry;
                if(!Signal.IsValid())return Fail(TEXT("missing drop"));
                Clock=(Signal->Start-1.f)/Board->Tempo;
                Game->BotSignals={Signal};
                Origin=Signal->Origin;
            }
            else
            {
                // Check the entire swept capsule in both directions, including
                // the larger first step onto the trolley from a standing pose.
                // The first stop alone does not cover every grade or angle.
                int Lines=0,Stops=0;
                const auto Shape=FCollisionShape::MakeCapsule(38.f,88.f);
                const auto Filter=FCollisionQueryParams(SCENE_QUERY_STAT(BotCable),false,this);
                for(auto& Entry:Game->BotSignals)
                {
                    if(!Entry.IsValid() || Entry->Kind!=ENightEvent::Cable)continue;
                    ++Lines;
                    for(bool Descending:{false,true})
                    {
                        // Find the actual capsule rest distance. In sloped
                        // terrain the centre is higher than floor + half-height,
                        // and the collision tessellation can differ from Height.
                        const V FootOfLine=Descending?Entry->End:Entry->Origin;
                        FHitResult Base;
                        if(!GetWorld()->SweepSingleByChannel(Base,FootOfLine+V(0,0,185),FootOfLine+V(0,0,45),
                           FQuat::Identity,ECC_Pawn,Shape,Filter) || Base.bStartPenetrating ||
                           !GetCharacterMovement()->IsWalkable(Base))
                        {
                            UE_LOG(LogTemp,Display,TEXT("Night bot inaccessible cable %d descending %d"),Entry->Number,int(Descending));
                            ++Stops;
                            continue;
                        }
                        V From=Base.Location+V(0,0,2.3);
                        const int Steps=FMath::Max(30,FMath::CeilToInt(V::Dist(Entry->End,Entry->Origin)*24./(Descending?2130.:1670.)));
                        for(int I=1;I<=Steps;++I)
                        {
                            const double U=double(I)/Steps;
                            const auto Point=NightEvents::CableSpot(Entry->Origin,Entry->End,Descending?1.-U:U);
                            const V To=Point+V(0,0,88.);
                            FHitResult Stop;
                            if(GetWorld()->SweepSingleByChannel(Stop,From,To,FQuat::Identity,ECC_Pawn,Shape,Filter))
                            {
                                UE_LOG(LogTemp,Display,TEXT("Night bot blocked cable %d descending %d %.4f / %s at %.0f %.0f %.0f"),
                                    Entry->Number,int(Descending),U,*GetNameSafe(Stop.GetActor()),To.X,To.Y,To.Z);
                                ++Stops;
                                break;
                            }
                            From=To;
                        }
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("Night bot cable clearance %d routes, %d obstructions"),Lines*2,Stops);
                LinesClear=Lines==8 && !Stops;
                // Find the first complete station with a lift. Use its
                // real stop time, with the storm slowed for this exercise.
                for(int Second=0;Second<780 && !Signal.IsValid();++Second)
                {
                    float Speed=0,After=0;
                    const auto Pose=NightEvents::TrainPose(Board->Seed,Second,1,&Speed);
                    NightEvents::TrainPose(Board->Seed,Second+10.,1,&After);
                    if(Speed>1 || After>1)continue;
                    for(auto& Entry:Game->BotSignals)
                    {
                        if(!Entry.IsValid() || Entry->Kind!=ENightEvent::Cable ||
                           V::Dist2D(Pose.GetLocation(),Entry->End)>1060.)continue;
                        Signal=Entry;
                        Clock=Second;
                        break;
                    }
                }
                if(!Signal.IsValid())return Fail(TEXT("missing train stop"));
                Board->Tempo=.03f;
                Game->BotSignals.RemoveAll([](auto& Entry)
                {
                    return !Entry.IsValid() || (Entry->Kind!=ENightEvent::Coach &&
                        Entry->Kind!=ENightEvent::Station && Entry->Kind!=ENightEvent::Cable);
                });
                Origin=Signal->Origin;
                Axis=(Signal->End-Origin).GetSafeNormal2D();
            }
            Board->BattleStart=Now()-Clock;
            Shooter.Gliding=true;
            Shooter.GetCharacterMovement()->DisableMovement();
            Destination=Foot(Origin+Axis*8100.);
            Set(*this,Origin-Axis*(TrainTest?135.:2260.),true);
            BotSquad=0;
            auto& Mind=RecallPlans();
            Mind.Style=ERole::Collector;
            NextRoom=Mind.Trip.NextCheck=Now()+62.f;
            HitAt=-20;
            Mind.NextSlide=Now()+41.f;
            for(int Seed=1;Seed<50;++Seed)
            {
                Mind.Temper.Initialize(Seed);
                auto Sample=Mind.Temper;
                Sample.FRand();
                if(Sample.FRand()<.80f)break;
            }
            return false;
        }
        if(TravelTest || BypassTest)
        {
            // A solid obstacle absent from the static island chart. No
            // direct traversal inputs here. The planner must raise Reach
            // and jump, land, and later react to a near miss on its own.
            auto* Screen=GetWorld()->SpawnActor<AActor>();
            auto* Wall=NewObject<UBoxComponent>(Screen);
            Screen->SetRootComponent(Wall);
            Wall->SetMobility(EComponentMobility::Static);
            Wall->SetBoxExtent(BypassTest?V(280,403,655):V(280,1060,180));
            Wall->SetWorldLocationAndRotation(Foot(Origin+Axis*1590.)+Axis*280.-V(0,0,57.),Axis.Rotation());
            Wall->SetCollisionProfileName(TEXT("BlockAll"));
            Wall->SetGenerateOverlapEvents(false);
            Wall->RegisterComponent();
            Shooter.Gliding=true;
            Shooter.GetCharacterMovement()->DisableMovement();
            Destination=Foot(Origin+Axis*8770.);
            Set(*this,Origin,true);
            BotSquad=0;
            auto& Mind=RecallPlans();
            Mind.Style=ERole::Collector;
            NextRoom=Mind.Trip.NextCheck=Now()+25.f;
            Mind.NextSlide=Now()+5.f;
            return false;
        }
        if(CrewTest)
        {
            // Build temporary parties and then restore the solo roster.
            {
                TGuardValue<bool> Allow(Game->Online,true);
                const auto OldRoster=Board->Roster;
                const auto OldField=Board->Field;
                Board->Field=NightRules::FieldSize;
                for(int Count=2;Count<=4;++Count)
                {
                    Board->Roster.SetNum(Count);
                    for(auto& Seat:Board->Roster)Seat.Team=1;
                    Form(*Game);
                    for(int I=1;I<Game->Fighters.Num();++I)
                        if(Game->Fighters[I]->BotSquad!=(I-1)/Count+1)return Fail(TEXT("incorrect bot squad size"));
                }
                Board->Field=OldField;
                Board->Roster=OldRoster;
            }
            for(auto& F:Game->Fighters)F->BotSquad=0;
            Escort(*Game,Origin,Axis,true);
            int Posts=0;
            for(ANightFighter* F:Game->Fighters)
            {
                if(!F->IsGuard())continue;
                if(!F->Bot || !F->BotSquad || F->GuardPost>3 || !F->Gear[F->Gun].Equipped ||
                   FVector::Dist2D(Origin,F->GuardSpot)>800.)return Fail(TEXT("escort assignment"));
                Posts|=1<<F->GuardPost;
            }
            if(Posts!=14 || Board->Alive!=Starting)return Fail(TEXT("escort count"));
            Escort(*Game,Origin,Axis,false);
            Escort(*Game,Origin,Axis,true);
            for(auto& F:Game->Fighters)if(F->IsGuard())return Fail(TEXT("guards must not respawn"));
            // All remaining checks use this isolated portion of pavement.
            Set(*this,Origin,false);
            Set(*Mate,Origin-Axis*1740.,false);
            Shooter.SetActorLocation(Foot(Origin-Axis*2220.),false,nullptr,ETeleportType::TeleportPhysics);
            Shooter.LastShot=Now()-.03f;
            auto& Profile=RecallPlans();
            Profile.Style=ERole::Hunter;
            const auto Heard=Scan(*this,*Game,Profile,Now(),false,false,false);
            if(Heard.Enemy || AlertUntil<=Now() || (AlertAt-Shooter.GetActorLocation()).Size2D()<2.)
                return Fail(TEXT("rear shot gives uncertain location but no target"));
            BotLook.Yaw+=180.;
            if(Scan(*this,*Game,Profile,Now(),false,false,false).Enemy!=&Shooter)
                return Fail(TEXT("visible hostile was not detected"));
            Shooter.Gliding=true;
            Shooter.GetCharacterMovement()->DisableMovement();
            BotLook.Yaw-=180.;
            AlertUntil=-10;
            Mate->Hurt(99.f,this,NightRules::Rifle);
            if(Mate->Health!=100 || Performance.Damage)return Fail(TEXT("friendly damage"));
            Mate->Hurt(151.f,&Shooter,NightRules::Rifle);
            if(!Mate->Downed || Mate->Health!=DownPool || Revive(Mate) || Shooter.Revive(Mate))
                return Fail(TEXT("knockdown or revive gate"));
            SetActorTickEnabled(true);
            Mate->SetActorTickEnabled(true);
            UE_LOG(LogTemp,Display,TEXT("Night bot crew 7 roles, Solo/2/3/4, guard dissolution and rear hearing passed"));
        }
        else
        {
            const auto At=ANightIsland::At(Origin.X,Origin.Y,2.);
            const auto Facing=FRotationMatrix::MakeFromZX(ANightIsland::Normal(At.X,At.Y),Axis).Rotator();
            Vehicle=GetWorld()->SpawnActor<ANightBuggy>(At,Facing);
            if(!Vehicle.IsValid())return Fail(TEXT("failed spawn"));
            Vehicle->SetLayout(4);
            Game->Motors.Add(Vehicle.Get());
            const V Side(-Axis.Y,Axis.X,0);
            Shooter.Gliding=true;
            Shooter.GetCharacterMovement()->DisableMovement();
            Set(*this,Origin+Side*370.-Axis*680.,true);
            if(ParkingTest)
            {
                // One parked car behind a solid obstruction. Use the usual
                // chart, seat reach and movement. Never board through a wall.
                Game->Motors.Reset();
                Game->Motors.Add(Vehicle.Get());
                Vehicle->SetActorTickEnabled(false);
                auto* Screen=GetWorld()->SpawnActor<AActor>();
                auto* Wall=NewObject<UBoxComponent>(Screen);
                Screen->SetRootComponent(Wall);
                Wall->SetMobility(EComponentMobility::Static);
                Wall->SetBoxExtent(V(465,267,520));
                Wall->SetWorldLocationAndRotation(At+V(0,0,240),Axis.Rotation());
                Wall->SetCollisionProfileName(TEXT("BlockAll"));
                Wall->SetGenerateOverlapEvents(false);
                Wall->RegisterComponent();
                BotSquad=0;
                auto& Mind=RecallPlans();
                Mind.Style=ERole::Daredevil;
                Mind.NextSlide=NextRoom=Now()+32.f;
                return false;
            }
            if(!RamTest)Set(*Mate,Origin-Side*560.-Axis*880.,false);
            RecallPlans().Style=ERole::Daredevil;
            if(!RamTest)Mate->RecallPlans().Style=ERole::Hunter;
            UE_LOG(LogTemp,Display,TEXT("Night bot road start %.0f %.0f bearing %.2f destination %.0f %.0f"),
                Origin.X,Origin.Y,Axis.Rotation().Yaw,Destination.X,Destination.Y);
        }
        return false;
    }

    const float Age=Now()-Since;
    if(MillTest || ShopTest)
    {
        if(!(Frame%30))
            UE_LOG(LogTemp,Display,TEXT("Night bot mill %.2f s at %.0f %.0f %.0f room %d exit %d speed %.0f"),
                Age,GetActorLocation().X,GetActorLocation().Y,GetActorLocation().Z,RoomTrip.Target(),
                int(RoomTrip.Returning()),GetVelocity().Size2D());
        if(V::DistSquared2D(GetActorLocation(),Origin)>FMath::Square(2240.))
        {
            if(ShopTest)
            {
                UE_LOG(LogTemp,Display,TEXT("Night bot shop passed: cleared market wall in %.2f s"),Age);
                return true;
            }
            UE_LOG(LogTemp,Display,TEXT("Night bot mill passed: cleared tea mill and reached the street in %.2f s"),Age);
            return true;
        }
        if(Age>15.f)return Fail(TEXT("market exit timeout"));
        return false;
    }
    if(ParkingTest)
    {
        auto& Trip=RecallPlans().Trip;
        if(!Vehicle.IsValid() || Ride || Trip.Boards)return Fail(TEXT("inaccessible seat"));
        if(Trip.Attempts>1)return Fail(TEXT("retried blocked car"));
        if(Trip.Approaching())Stage=1;
        if(Stage==1 && !Trip.Approaching())Stage=2;
        if(!(Frame%30))UE_LOG(LogTemp,Display,TEXT("Night bot car %.2f s stage %d gap %.0f cm along %.0f tries %d"),
            Age,Stage,V::Dist2D(GetActorLocation(),Origin),(GetActorLocation()-Origin)|Axis,Trip.Attempts);
        if(Stage==2 && V::Dist2D(GetActorLocation(),Origin)>3200.)
        {
            const auto TestTime=Now()+3.f;
            V Check=Foot(GetActorLocation()+Axis*15600.);
            auto Control=FBotTrip();
            if(!Control.Approach(*this,*Game,Board->Circle(),ERole::Daredevil,Check,TestTime,false,false))
                return Fail(TEXT("parked car was not a viable candidate"));
            Check=Foot(GetActorLocation()+Axis*15600.);
            if(Trip.Approach(*this,*Game,Board->Circle(),ERole::Daredevil,Check,TestTime,false,false))
                return Fail(TEXT("looped back to parked car"));
            Vehicle->SetActorLocation(Foot(GetActorLocation()+Axis*980.),false,nullptr,ETeleportType::TeleportPhysics);
            if(!Trip.Approach(*this,*Game,Board->Circle(),ERole::Daredevil,Check,TestTime+3.f,false,false))
                return Fail(TEXT("ignored car after it moved"));
            UE_LOG(LogTemp,Display,TEXT("Night bot parking passed: skipped blocked door, resumed on foot and reconsidered moved car in %.2f s"),Age);
            return true;
        }
        if(Age>19.f)return Fail(TEXT("parking recovery timeout"));
        return false;
    }
    if(CargoTest || TrainTest)
    {
        auto& Visit=RecallPlans().Detour;
        if(!Signal.IsValid())return Fail(TEXT("lost public signal"));
        if(!(Frame%24))
            UE_LOG(LogTemp,Display,TEXT("Night bot event %.2f s distance %.1f z %.1f busy %d local %d hold %d cable %d board %d open %d"),
                Age,V::Dist2D(GetActorLocation(),Origin),GetActorLocation().Z-Origin.Z,int(Visit.Busy()),int(Visit.Local),
                int(Visit.Wait),int(Zipline()),int(Visit.OnTrain),int(Visit.Opened));
        if(CargoTest)
        {
            if((Signal->IsHidden() || Board->BattleSeconds()<Signal->Start) && Visit.Contested)
                return Fail(TEXT("acted on hidden signal"));
            if(Board->BattleSeconds()<Signal->Start+23.f && Visit.Opened)return Fail(TEXT("opened in flight"));
            if(Visit.Opened && Visit.Contested && Performance.Chests==1 && RoomItems>0)
            {
                UE_LOG(LogTemp,Display,TEXT("Night bot cargo passed: noticed visible canopy, approached and looted one grounded chest %.2f s"),Age);
                return true;
            }
        }
        else if(Visit.Opened && Visit.OnTrain && Visit.CableRide && !Zipline() && !Visit.Busy() &&
            V::Dist(GetActorLocation(),Origin)<370. && Performance.Chests==1)
        {
            if(!LinesClear)return Fail(TEXT("cable clearance"));
            UE_LOG(LogTemp,Display,TEXT("Night bot train passed: lift up, platform, coach chest, lift down in %.2f s"),Age);
            return true;
        }
        if(Age>43.f)return Fail(TEXT("public signal timeout"));
        return false;
    }
    if(TravelTest || BypassTest)
    {
        const double Along=(GetActorLocation()-Origin)|Axis;
        if(!(Frame%24))
            UE_LOG(LogTemp,Display,TEXT("Night bot traverse %.2f s stage %d along %.1f cm height %.0f speed %.1f pull %.2f slide %.2f"),
                Age,Stage,Along,GetActorLocation().Z-Foot(GetActorLocation()).Z,GetVelocity().Size2D(),PullProgress(),SlideProgress());
        if(BypassTest)
        {
            const double Cross=FMath::Abs((GetActorLocation()-Origin)|V(-Axis.Y,Axis.X,0));
            if(Along>1590. && Along<2150. && Cross>=435.)Stage=1;
            if(Stage && Along>3400. && RecallPlans().Bypass.Attempts)
            {
                UE_LOG(LogTemp,Display,TEXT("Night bot bypass passed: cleared uncharted wall in %.2f s after %d detour(s)"),
                    Age,RecallPlans().Bypass.Attempts);
                return true;
            }
            if(Age>18.f)return Fail(TEXT("uncharted wall timeout"));
            return false;
        }
        if(!Stage && PullProgress()>=0)++Stage;
        if(Stage==1 && Along>2980. && GetCharacterMovement()->IsMovingOnGround() &&
            GetVelocity().Size2D()>380. && Travel()->Motion.Lockout<=0.f)
        {
            RecallPlans().NextSlide=0.f;
            Investigate(Destination,2.4f,true);
            ++Stage;
        }
        if(Stage==2 && SlideProgress()>=0 && bIsCrouched)++Stage;
        if(Stage==3 && SlideProgress()<0 && !bIsCrouched && Along>4050.)
        {
            UE_LOG(LogTemp,Display,TEXT("Night bot traverse passed: mantle over 219 cm wall, near miss, evasive slide and recovery %.2f s"),Age);
            return true;
        }
        if(Age>16.f)return Fail(TEXT("traversal timeout"));
        return false;
    }
    if(CrewTest)
    {
        if(!Mate->Downed)
        {
            if(!Mate->Standing() || Mate->Health!=ReviveHealth || Performance.Revives!=1 ||
               V::Dist(GetActorLocation(),Mate->GetActorLocation())>295.)return Fail(TEXT("aid recovery"));
            Mate->Hurt(129.f,&Shooter,NightRules::Rifle);
            if(!Mate->Downed)return Fail(TEXT("second knock"));
            Hurt(199.f,&Shooter,NightRules::Rifle);
            if(Alive() || Mate->Alive() || Shooter.Takedowns!=2 || Board->Alive!=98 ||
               Shooter.Performance.Knockdowns!=2)return Fail(TEXT("wipe or credit"));
            UE_LOG(LogTemp,Display,TEXT("Night bot crew passed: crossed 17.4 m gap in %.2f s, 35 HP, 2 downs, 1 revive, 2 eliminations"),Age);
            return true;
        }
        if(Age>15.f)return Fail(TEXT("rescue timeout"));
        return false;
    }
    if(!Vehicle.IsValid())return Fail(TEXT("destroyed on unobstructed road"));
    const auto& Trip=RecallPlans().Trip;
    if(!(Frame%30))
        UE_LOG(LogTemp,Display,TEXT("Night bot road %.2f s stage %d seats %d delta %.2f m speed %.1f km/h destination %.2f m driver offset %.2f m tries %d"),
            Age,Stage,Vehicle->Riders(),V::Dist2D(Vehicle->GetActorLocation(),Origin)*.01,
            Vehicle->Speed()*.036,V::Dist2D(Vehicle->GetActorLocation(),Destination)*.01,
            V::Dist2D(GetActorLocation(),Vehicle->GetActorLocation())*.01,Trip.Attempts);
    if(!Stage && Ride)
    {
        if(Ride!=Vehicle.Get() || Vehicle->Driver!=this)return Fail(TEXT("wrong driver"));
        if(RamTest)
        {
            Shooter.Gliding=false;
            Shooter.Health=Shooter.Shield=100;
            Shooter.SetActorLocation(Foot(Origin+Axis*5280.+V(-Axis.Y,Axis.X,0)*275.),false,nullptr,ETeleportType::TeleportPhysics);
        }
        else Mate->SetActorTickEnabled(true);
        ++Stage;
    }
    if(RamTest)
    {
        if(Stage==1 && Performance.Damage>0)
        {
            if(!Trip.Rams || Trip.Top<1250.f || Performance.Shots || Shooter.Health+Shooter.Shield>=200)
                return Fail(TEXT("unverified collision"));
            UE_LOG(LogTemp,Display,TEXT("Night bot ram passed: visible target, steered off centre, %.2f km/h peak, %d impact damage"),
                Trip.Top*.036,Performance.Damage);
            return true;
        }
        if(Age>13.f || (Stage==1 && !Ride))return Fail(TEXT("missed intercept"));
        return false;
    }
    if(Stage==1 && Mate->Ride)
    {
        if(Mate->Ride!=Ride || !Mate->Passenger())return Fail(TEXT("incorrect passenger"));
        Shooter.Gliding=false;
        const V Side(-Axis.Y,Axis.X,0);
        Shooter.SetActorLocation(Foot(Origin+Side*3180.+Axis*930.),false,nullptr,ETeleportType::TeleportPhysics);
        ++Stage;
    }
    if(Stage==2)
    {
        if(Mate->Performance.Shots>0){Shooter.Gliding=true;++Stage;}
        if(!Ride || Vehicle->Driver!=this)return Fail(TEXT("premature exit"));
    }
    if(Stage==3 && !Ride && !Mate->Ride)
    {
        const auto Gap=V::Dist2D(Vehicle->GetActorLocation(),Destination);
        if(Trip.Top<1600.f || Gap>2350. || !Trip.Boosts || Trip.Boards!=1 || Trip.Exits!=1 ||
           Mate->RecallPlans().Trip.Exits!=1 || Vehicle->HP<ANightBuggy::MaxHP*.8)return Fail(TEXT("drive objective"));
        UE_LOG(LogTemp,Display,TEXT("Night bot drive passed: driver, passenger, fire, boost, %.2f km/h, %.2f m covered, stopped %.2f m from destination, %d HP"),
            Trip.Top*.036,V::Dist2D(Vehicle->GetActorLocation(),Origin)*.01,Gap*.01,Vehicle->HP);
        return true;
    }
    if(Age>24.f)return Fail(TEXT("drive timeout"));
    return false;
}
