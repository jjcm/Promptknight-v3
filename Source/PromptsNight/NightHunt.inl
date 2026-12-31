// Coordinates are local to the island root, like the other landscape meshes.
static void RelayDish(ANightIsland& Island,FVector At,bool West)
{
    using namespace Reef;
    FReefMesh M;
    const FPaint Ivory(0xf4ead0),Iron(0x28334d),Trim(West?0xee663e:0x269caf),Lamp(0x9af7ff,.3f,0,2);
    const V Hub=ANightIsland::At(At.X+900,At.Y+710,1510);
    const V Base=Hub-V(0,0,1510);
    M.Box(Base+V(0,0,44),V(138,127,99),Iron);
    M.Box(Base+V(0,0,136),V(142,131,10),Trim);
    M.Drum(Base+V(0,0,825),66,1380,Iron,12);
    for(int J:{-1,1})
    {
        M.Rod(Base+V(0,J*100,140),Hub+V(0,J*22,0),13,Trim);
        M.Box(Base+V(-139,J*71,71),V(4,29,32),Ivory);
        for(int K=-2;K<=2;++K)M.Box(Base+V(-145,J*71,70+K*11),V(3,23,3),Iron);
    }
    const int BowlStart=M.P.Num();
    const V Axis=V(-.75,-.32,.68).GetSafeNormal();
    const auto Rotation=FQuat::FindBetweenNormals(V::UpVector,Axis);
    for(int I=0;I<6;++I)
    {
        const double A=I/6.,B=(I+1)/6.;
        M.Lathe(Hub,75*A*A,75*B*B,199*A,199*B,I==5?Trim:Ivory,48,0,2*PI,Rotation);
        M.Lathe(Hub,75*B*B-2,75*A*A-2,199*B,199*A,I==5?Trim:Ivory,48,0,2*PI,Rotation);
    }
    M.Hoop(Hub+Axis*75,199,6,Trim,48,7,Rotation);
    for(int I=0;I<3;++I)
    {
        const double Angle=2*PI*I/3.;
        M.Rod(Hub+Rotation.RotateVector(V(189*cos(Angle),189*sin(Angle),69)),Hub+Axis*210,4,Iron);
    }
    M.Globe(Hub+Axis*210,V(21),Lamp);
    // 23.9 m aperture, including the rim, spars and receiver.
    for(int J=BowlStart;J<M.P.Num();++J)M.P[J]=Hub+(M.P[J]-Hub)*6.;
    const V Mast=At+V(380,-395,0);
    M.Box(Mast+V(0,0,70),V(103,130,116),Iron);
    M.Box(Mast+V(0,0,185),V(112,139,11),Trim);
    for(int I=0;I<6;++I)
    {
        M.Rod(Mast+V(0,0,195+I*79),Mast+V(0,0,275+I*79),11,I%2?Trim:Ivory);
        M.Rod(Mast+V(0,-74,230+I*79),Mast+V(0,74,230+I*79),5,Iron);
    }
    M.Globe(Mast+V(0,0,683),V(13),Lamp);
    if(FApp::CanEverRender())M.Render(Island.GetRootComponent());
    for(auto Pad:{Base,Mast})
    {
        auto* Block=Make<UBoxComponent>(Island.GetRootComponent());
        Block->SetBoxExtent(Pad==Base?V(138,127,105):V(103,130,126));
        Block->SetWorldLocation(Pad+V(0,0,Pad==Base?38:60));
        Block->SetCollisionProfileName(TEXT("BlockAll"));
    }
}

// The seed decides the roster independently of spawn order and camera choice.
static TArray<int> DrawHunt(int Seed,const TArray<FVector>& Pool)
{
    FRandomStream Stream(Seed ^ 0x62af43);
    TArray<int> Ordinary={1,2,3,4,5},Draw;
    auto Take=[&](TArray<int>& Bag)
    {
        const int Index=Stream.RandHelper(Bag.Num());
        Draw.Add(Bag[Index]);
        Bag.RemoveAtSwap(Index);
    };
    for(int I=0;I<3;++I)Take(Ordinary);
    const auto Ring=NightRules::Tide(0,Seed);
    TArray<int> Safe,Reserve;
    for(int I=0;I<Pool.Num();++I)
        ((FVector2D(Pool[I])-Ring.Next).Size()<Ring.NextRadius-2500.?Safe:Reserve).Add(I);
    for(int I=0;I<2;++I)Take(Safe.Num()?Safe:Reserve);
    return Draw;
}

static FVector HuntSite(UWorld* World,int Region,int Key,bool Relay)
{
    FRandomStream Rand(772+Key);
    FVector End{};
    double Best=-1.e9;
    for(int K=0;K<12000;++K)
    {
        const double X=Rand.FRandRange(-145000.f,145000.f);
        const double Y=Rand.FRandRange(-145000.f,145000.f);
        const auto A=ANightIsland::At(X,Y);
        if(A.Z<220 || A.Size2D()>149000 || NightReach::Climate(FVector2D(A)).Region()!=Region)continue;
        const auto B=ANightIsland::At(A.X+1450,A.Y);
        const auto Mid=ANightIsland::At(A.X+725,A.Y);
        if(B.Z<180 || FMath::Abs(B.Z-A.Z)>125 || FMath::Abs(Mid.Z-(A.Z+B.Z)*.5)>35)continue;
        const double Score=-FMath::Abs(NightReach::Clearance(FVector2D(B))-(Relay?3400.:700.))-FMath::Abs(B.Z-A.Z);
        if(Score<=Best)continue;
        if(World->SweepTestByChannel(A+FVector(0,0,105),B+FVector(0,0,105),FQuat::Identity,
            ECC_Visibility,FCollisionShape::MakeSphere(60)))continue;
        if(Relay)
        {
            const FVector Base=ANightIsland::At(B.X+900,B.Y+710);
            if(FMath::Abs(Base.Z-B.Z)>145 || World->SweepTestByChannel(B+FVector(0,0,140),
                B+FVector(0,0,6500),FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(92)))continue;
        }
        End=B;Best=Score;
    }
    return End;
}

static bool SpawnGuardian(ANightMode& Mode,FNightHunt& H)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Enemy=Mode.GetWorld()->SpawnActor<ANightFighter>(H.Home+FVector(0,0,H.Stealth()?5800.:0.),FRotator(0,180,0),Params);
    if(!Enemy)return false;
    const auto& Stock=UWardrobe::Starters();
    Enemy->Enter(FString::Printf(TEXT("guardian%d"),H.Id),H.Name,Stock[H.Id%Stock.Num()],true,473+H.Id);
    Enemy->Guardian=H.Id;
    if(!FParse::Param(FCommandLine::Get(),TEXT("NightLifeSize")))
        Enemy->Body->SetRelativeScale3D(FVector(1.25));
    Enemy->Gliding=false;
    Enemy->Mallet=false;
    Enemy->Gun=H.Kind;
    Enemy->Health=H.Power;
    Enemy->Shield=0;
    auto& S=Enemy->Gear[H.Kind];
    S.Equipped=true;S.Tier=NightRules::MaxTier;S.Signature=H.Id;S.Spare=160;
    S.Loaded=Enemy->WeaponStats().Magazine;
    H.Prize=Enemy->WeaponStats().Name;
    H.Boss=Enemy;
    Mode.Fighters.Add(Enemy);
    if(H.Stealth())
    {
        H.Flight=0;Enemy->Arriving=true;
        Enemy->GetCharacterMovement()->DisableMovement();
        if(FApp::CanEverRender())
        {
            Reef::FReefMesh Jets;
            for(int Side:{-1,1})
            {
                const FVector Nozzle(0,Side*24,-71);
                Jets.Lathe(Nozzle,-240,0,2,21,Reef::FPaint(0x42ceff,.3f,0,3),12);
                Jets.Lathe(Nozzle,-133,0,13,24,Reef::FPaint(0xe9ffff,.3f,0,4),12);
            }
            // Tapered streaks behind the falling suit, separate from the boot jets.
            for(int I=0;I<7;++I)
            {
                const double A=I*2.*PI/7.;
                Jets.Lathe(FVector(48*cos(A),48*sin(A),42),0,540+130*(I%4),7,0,
                    Reef::FPaint(I%2?0x45dbff:0xc4ffff,.25f,0,3),8);
            }
            H.Exhaust=Jets.Render(Enemy->GetRootComponent(),TEXT("Enamel"),false);
        }
    }
    return true;
}

static void Descend(FNightHunt& H,ANightMode& Mode,float Dt)
{
    auto* Boss=H.Boss.Get();
    if(auto* Wave=H.Wave.Get())
    {
        H.Impact+=Dt;
        const double U=FMath::Min(1.,H.Impact/.38);
        Wave->SetWorldScale3D(FVector(.08+.92*U,.08+.92*U,1.-U));
        if(U>=1.){Wave->DestroyComponent();H.Wave.Reset();}
    }
    if(!Boss || H.Flight<0)return;
    if(H.Probe && H.Flight==0)
    {
        Boss->Hurt(10,nullptr,NightRules::Rifle);
        UE_LOG(LogTemp,Display,TEXT("Arrival air hp=%d max=%d"),Boss->Health,H.Power);
    }
    H.Flight+=Dt;
    const double U=FMath::Min(1.,H.Flight/2.65);
    // Accelerate all the way to impact, keeping the original warning window.
    const double Height=5800.*(1.-U*U);
    Boss->SetActorLocation(H.Home+FVector(0,0,Height),false,nullptr,ETeleportType::TeleportPhysics);
    if(auto* Flame=H.Exhaust.Get())Flame->SetRelativeScale3D(FVector(1,1,.25+.75*U));
    if(U<1.)return;
    if(auto* Flame=H.Exhaust.Get())Flame->DestroyComponent();
    Boss->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Boss->Crouch();
    H.Flight=-1;
    Boss->Arriving=false;
    if(H.Probe)
    {
        Boss->Hurt(10,nullptr,NightRules::Rifle);
        UE_LOG(LogTemp,Display,TEXT("Arrival active hp=%d shots=%d"),Boss->Health,H.Shots);
    }
    if(FApp::CanEverRender())
    {
        Reef::FReefMesh Ring;
        Ring.Hoop(FVector::ZeroVector,980,17,Reef::FPaint(0x62eaff,.3f,0,3));
        Ring.Hoop(FVector::ZeroVector,895,6,Reef::FPaint(0xeaffff,.3f,0,2));
        H.Wave=Ring.Render(Boss->GetRootComponent(),TEXT("Enamel"),false);
        if(auto* Wave=H.Wave.Get())
        {
            Wave->SetAbsolute(true,true,true);
            Wave->SetWorldLocation(H.Home-FVector(0,0,58));
            Wave->SetWorldScale3D(FVector(.08,.08,1));
            H.Impact=0;
        }
    }
    for(ANightFighter* Other:Mode.Fighters)
    {
        if(!IsValid(Other) || Other->Guardian>0 || !Other->Standing() || Other->Ride.Get() || Other->Gliding)continue;
        const FVector Offset=Other->GetActorLocation()-H.Home;
        const double Distance=Offset.Size();
        if(Distance>=1000. || Mode.GetWorld()->LineTraceTestByChannel(H.Home,Other->GetActorLocation(),
            ECC_Visibility,FCollisionQueryParams(NAME_None,false,Boss)))continue;
        const double Force=1.-Distance/1000.;
        const FVector Away=Offset.SizeSquared2D()>1.?Offset.GetSafeNormal2D():FVector::ForwardVector;
        Other->LaunchCharacter((Away*950.+FVector(0,0,430))*Force,false,false);
        UE_LOG(LogTemp,Display,TEXT("Arrival push id=%d cm=%.0f force=%.2f"),H.Id,Distance,Force);
    }
    H.Action.Empty();
    UE_LOG(LogTemp,Display,TEXT("Hunt landed %d"),H.Id);
}


static void TrackCarrier(FNightHunt& H,ANightFighter& Player,ANightMode& Mode,float T,float Dt)
{
    const auto Here=Player.GetActorLocation();
    const int Id=H.Id;
    if(T>=H.Reveal)
    {
        H.Reveal=T+10;
        H.Broadcast=Here.GridSnap(6000.);
        H.Broadcast.Z=ANightIsland::Height(H.Broadcast.X,H.Broadcast.Y)+90.;
        UE_LOG(LogTemp,Display,TEXT("Hunt broadcast %s"),*H.Broadcast.ToString());
    }
    // A pursuer gets only the coarse, stale broadcast, never the carrier's position.
    if(auto* Scout=H.Seeker.Get();Scout && Scout->Alive())
    {
        const FVector Delta=H.Broadcast-Scout->GetActorLocation();
        const FVector Heading=Delta.GetSafeNormal2D();
        Scout->BotLook=Heading.Rotation();
        Scout->SetActorRotation(Scout->BotLook);
        Scout->AddMovementInput(Heading,1,true);
        int Range=0;
        if(H.Manual && Scout->Body->Rig && Scout->ReadyToFire() && Delta.Size2D()<4200 &&
            Scout->SightTarget(Scout->AimOrigin(),Heading,Range)==&Player)Scout->Fire();
    }
    if(Id==1)
    {
        if(FVector::Dist(Here,H.Last)>5 || Player.GetVelocity().Size()>4){H.Still=0;H.Last=Here;}
        else H.Still+=Dt;
        if(H.Still>=15)
        {
            H.Still=0;H.Pulse=T+3;H.Echoes.Reset();
            for(const auto& Other:Mode.Fighters)
                if(IsValid(Other) && Other->Bot && Other->Standing() && !Other->IsHidden() &&
                    Other->GetVelocity().Size2D()>40 && FVector::Dist(Here,Other->GetActorLocation())<10000)
                    H.Echoes.Add(Other->GetActorLocation());
            UE_LOG(LogTemp,Display,TEXT("Hunt Owl pulse %d"),H.Echoes.Num());
        }
    }
}

static void FightGuardian(FNightHunt& H,ANightFighter& Player)
{
    auto* B=H.Boss.Get();
    const auto Here=Player.GetActorLocation(),There=B->GetActorLocation();
    const float T=H.Age;
    const int Id=H.Id;
    B->BotLook=(Player.AimOrigin()-B->AimOrigin()-FVector(0,0,Id==4?60:24)).Rotation();
    B->SetActorRotation(FRotator(0,B->BotLook.Yaw,0));
    const bool Windup=T>H.Attack-.68f;
    H.Action=Windup?TEXT("TAKE COVER"):Id==3?TEXT("FRONT ARMOUR   /   FLANK"):TEXT("");
    if(T>=H.MoveAt)
    {
        const auto Side=B->GetActorRightVector()*(There.Y>H.Home.Y?1.:-1.);
        if(Id==5)B->LaunchCharacter(Side*220.+FVector(0,0,790),true,true);
        if(Id==1 || Id==2)B->LaunchCharacter(Side*(Id==1?315.:530.)+FVector(0,0,175),true,true);
        if(Id==3 && FVector::Dist2D(Here,There)>600)B->LaunchCharacter(B->GetActorForwardVector()*560.+FVector(0,0,145),true,true);
        H.MoveAt=T+(Id==2?1.65f:2.9f);
    }
    if(T>=H.Attack && (!H.Stealth() || FVector::Dist2D(Here,There)<6500))
    {
        if(!B->Gear[B->Gun].Loaded)B->Reload();
        if(B->ReadyToFire())
        {
            B->Fire();++H.Shots;
            H.Attack=T+(Id==2 && H.Shots%6?.075f:Id==5 && H.Shots%3?.17f:Id==4?(H.Paced?4.5f:3.5f):Id==5 && H.Paced?3.9f:2.6f);
            if(!B->Gear[B->Gun].Loaded)B->Reload();
        }
    }
}

// Optional solo QA trial. Form two temporary parties only once both stars
// become public. They retain their current inventory and normal combat AI.
static void OrderRelay(const TSharedPtr<FNightHunt>& Site,ANightMode& Mode)
{
    auto& H=*Site;
    if(!H.Ordered)
    {
        H.Ordered=true;
        for(int Seat=0;Seat<3 && Mode.Match->Alive>8;++Seat)
        {
            ANightFighter* Pick=nullptr;
            double Range=1.e9;
            for(ANightFighter* F:Mode.Fighters)
            {
                if(!IsValid(F) || !F->Bot || F->Guardian || F->BotSquad || !F->Standing() ||
                    F->Gliding || F->Ride.Get() || F->IsGuard() || !F->Gear.IsValidIndex(F->Gun) ||
                    !F->Gear[F->Gun].Equipped)continue;
                const double D=FVector::Dist2D(H.Home,F->GetActorLocation());
                if(D<Range){Pick=F;Range=D;}
            }
            if(!Pick)break;
            Pick->BotSquad=200+H.Id;
            Pick->RelayOrder=Site;
            H.Crew.Add(Pick);
            UE_LOG(LogTemp,Display,TEXT("Relay order %d seat=%d distance=%.1f"),H.Id,Seat,Range*.01);
        }
    }
    auto* Boss=H.Boss.Get();
    if(!Boss)return;
    if(!Boss->Alive() && H.Defeat<0)
    {
        H.Defeat=H.Age;H.Drop=Boss->GetActorLocation();
        UE_LOG(LogTemp,Display,TEXT("Relay down %d"),H.Id);
    }
    for(int I=0;I<H.Crew.Num();++I)
    {
        auto* F=H.Crew[I].Get();
        if(!F)continue;
        if(Mode.Match->Alive<=8 || H.Claim>=0)
        {
            if(F->BotSquad==200+H.Id)F->BotSquad=0;
            F->RelayOrder.Reset();
            continue;
        }
        if(!F->Standing())continue;
        if(!(H.Reached&(1<<I)) && FVector::Dist2D(F->GetActorLocation(),H.Home)<6500)
        {
            H.Reached|=1<<I;
            UE_LOG(LogTemp,Display,TEXT("Relay approach %d seat=%d"),H.Id,I);
        }
        if(H.Defeat>=0 && FVector::Dist(H.Drop,F->GetActorLocation())<230)
        {
            H.Claim=H.Age;
            F->Relic=H.Id;
            UE_LOG(LogTemp,Display,TEXT("Relay emblem %d seat=%d"),H.Id,I);
        }
    }
}

static void FieldTrial(FNightHunt& H,ANightMode& Mode,float Dt)
{
    auto* B=H.Boss.Get();
    if(!B || H.Flight>=0 || !B->Alive())return;
    ANightFighter* Target=nullptr;
    double Range=6500;
    for(const auto& Candidate:Mode.Fighters)
    {
        if(!IsValid(Candidate) || Candidate->Guardian || !Candidate->Standing() || Candidate->Gliding)continue;
        const double D=FVector::Dist(Candidate->GetActorLocation(),B->GetActorLocation());
        if(D>=Range)continue;
        if(Mode.GetWorld()->LineTraceTestByChannel(B->AimOrigin(),Candidate->AimOrigin(),ECC_Visibility,
            FCollisionQueryParams(NAME_None,false,B)))continue;
        Target=Candidate;
        Range=D;
    }
    if(!Target)return;
    H.Age+=Dt;
    FightGuardian(H,*Target);
}

static void HuntStep(ANightPilot& Pilot,ANightFighter& Player,ANightMode& Mode,int Id,float Dt,
    TFunctionRef<void(const TCHAR*)> Capture,bool Field=false)
{
    using namespace NightRules;
    auto* World=Player.GetWorld();
    if(!Player.Hunt)
    {
        struct FPost { const TCHAR *Name,*Charm; int Region,Kind,Life; };
        static const FPost Posts[]={
            {TEXT("Ranger"),TEXT("Owl"),2,Sniper,2300},
            {TEXT("Outrider"),TEXT("Hare"),5,SMG,2300},
            {TEXT("Warden"),TEXT("Tortoise"),1,Shotgun,2700},
            {TEXT("Captain"),TEXT("Stag"),6,Pistol,2400},
            {TEXT("Ascendant"),TEXT("Crane"),0,Rifle,2400},
            {TEXT("Signal Chief"),TEXT("Stealth"),3,SMG,2100},
            {TEXT("Watch Officer"),TEXT("Stealth"),4,Rifle,2100}};
        Player.Hunt=MakeShared<FNightHunt>();
        auto& Round=*Player.Hunt;
        TArray<FVector> Pool;
        for(int Region=0;Region<8;++Region)
        {
            const auto At=HuntSite(World,Region,100+Region,true);
            if(At.IsZero()){UE_LOG(LogTemp,Error,TEXT("Hunt missing dish %d"),Region);FPlatformMisc::RequestExitWithStatus(false,8);return;}
            Pool.Add(At);
        }
        const int Seed=Mode.Match->Seed;
        auto Draw=DrawHunt(Seed,Pool);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightDrawAudit")))
        {
            int Counts[8]={},Appearances[5]={};
            for(int N=0;N<10000;++N)
            {
                const auto Test=DrawHunt(N,Pool);
                if(Test[0]==Test[1] || Test[1]==Test[2] || Test[0]==Test[2] || Test[3]==Test[4] || Test!=DrawHunt(N,Pool))
                {FPlatformMisc::RequestExitWithStatus(false,12);return;}
                for(int J=0;J<3;++J)++Appearances[Test[J]-1];
                ++Counts[Test[3]];++Counts[Test[4]];
            }
            UE_LOG(LogTemp,Display,TEXT("Hunt ordinary %d %d %d %d %d"),
                Appearances[0],Appearances[1],Appearances[2],Appearances[3],Appearances[4]);
            UE_LOG(LogTemp,Display,TEXT("Hunt draws 10000 sites %d %d %d %d %d %d %d %d"),
                Counts[0],Counts[1],Counts[2],Counts[3],Counts[4],Counts[5],Counts[6],Counts[7]);
        }
        UE_LOG(LogTemp,Display,TEXT("Hunt seed=%d roster=%d,%d,%d relays=%d,%d"),Seed,Draw[0],Draw[1],Draw[2],Draw[3],Draw[4]);
        const int Requested=Draw.Find(Id);
        const int Entry=Id>=6?Id-3:Requested>=0 && Requested<3?Requested:0;
        Round.Manual=FParse::Param(FCommandLine::Get(),TEXT("NightManual"));
        Round.Film=FParse::Param(FCommandLine::Get(),TEXT("NightHuntFilm"));
        for(int Site=0;Site<5;++Site)
        {
            Id=Site<3?Draw[Site]:Site+3;
            const auto& Post=Posts[Id-1];
            const int Region=Site<3?Post.Region:Draw[Site];
            const auto End=Site<3?HuntSite(World,Region,Id,false):Pool[Region];
            if(End.IsZero()){FPlatformMisc::RequestExitWithStatus(false,8);return;}
            auto PostState=MakeShared<FNightHunt>();
            Round.Sites.Add(PostState);
            auto& H=*PostState;
            H.Id=Id;H.Name=Post.Name;H.Charm=Post.Charm;H.Region=NightReach::Region(Region);H.Kind=Post.Kind;
            H.Manual=Round.Manual;H.Film=Round.Film;
            H.Squad=!Field && Site==Entry && FParse::Param(FCommandLine::Get(),TEXT("NightFlank"));
            H.Paced=FParse::Param(FCommandLine::Get(),TEXT("NightPaced"));
            H.Mobile=!Field && H.Squad && FParse::Param(FCommandLine::Get(),TEXT("NightMobile"));
            H.Probe=!Field && Site==Entry && FParse::Param(FCommandLine::Get(),TEXT("NightImpactProbe"));
            H.Audit=FParse::Param(FCommandLine::Get(),TEXT("NightRelicAudit"));
            H.Power=Field || H.Manual || FParse::Param(FCommandLine::Get(),TEXT("NightFullBoss"))?Post.Life:Post.Life/3;
            H.Home=End+FVector(0,0,100);
            if(!H.Stealth() && !SpawnGuardian(Mode,H)){FPlatformMisc::RequestExitWithStatus(false,8);return;}
            if(H.Squad)
            {
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                const FVector Back=ANightIsland::At(End.X+850.,End.Y+330.,100.);
                auto* Mate=World->SpawnActor<ANightFighter>(Back,FRotator(0,180,0),Params);
                if(!Mate){FPlatformMisc::RequestExitWithStatus(false,8);return;}
                Mate->Enter(TEXT("partner"),TEXT("Partner"),TEXT("sol"),true,801);
                Mate->Guardian=-1;
                Mate->Gliding=false;Mate->Mallet=false;Mate->Gun=Rifle;
                auto& Arm=Mate->Gear[Rifle];
                Arm.Equipped=true;Arm.Loaded=Gun(Rifle).Magazine;Arm.Spare=300;
                Mode.Fighters.Add(Mate);H.Partner=Mate;
            }
            if(Site!=Entry)continue;
            Round.Focus=PostState;
            if(Field)continue;
            Mode.Match->Practice=false;
            const auto Start=ANightIsland::At(End.X-(H.Probe?450:1450),End.Y);
            if(!H.Manual || FParse::Param(FCommandLine::Get(),TEXT("NightAtBoss")))
            {
                Player.SetActorLocation(Start+FVector(0,0,100),false,nullptr,ETeleportType::TeleportPhysics);
                Pilot.SetControlRotation((End-Start).Rotation());
            }
            Player.GetCharacterMovement()->Velocity=FVector::ZeroVector;
            Player.Mallet=false;Player.Gun=Rifle;Player.Shield=100;
            Player.Gear[Rifle].Spare=300;
            if(!H.Manual && H.Stealth())
            {
                const float Close=Tide(0,Seed).UntilClosed;
                Mode.Match->BattleStart=float(Mode.Match->GetServerWorldTimeSeconds())-(Close-2.f)/Mode.Match->Tempo;
            }
        }
        for(int I=0;I<Pool.Num();++I)RelayDish(*Mode.Match->Island,Pool[I],I%2==0);
    }
    auto& Session=*Player.Hunt;
    Session.Age+=Dt;
    const auto Here=Player.GetActorLocation();
    if(Session.Carrier && !Session.Carrier->Stealth())
        TrackCarrier(*Session.Carrier,Player,Mode,Session.Age,Dt);
    const bool Online=Mode.Match->Circle().Stage>1;
    int Signals=0;
    double Nearest=6500;
    for(const auto& Site:Session.Sites)
    {
        if(Site->Stealth() && Online && !Site->Activated)
        {
            if(!SpawnGuardian(Mode,*Site)){FPlatformMisc::RequestExitWithStatus(false,8);return;}
            Site->Activated=true;
            UE_LOG(LogTemp,Display,TEXT("Hunt online %d %s stage %d"),Site->Id,*Site->Region,Mode.Match->Circle().Stage);
        }
        if(Site->Activated)++Signals;
        Descend(*Site,Mode,Dt);
        if(Field)
        {
            static const bool Orders=FParse::Param(FCommandLine::Get(),TEXT("NightRelayTeams"));
            if(Orders && Site->Activated && Site->Stealth())OrderRelay(Site,Mode);
            FieldTrial(*Site,Mode,Dt);
            continue;
        }
        const double Range=FVector::Dist2D(Here,Site->Home);
        if(Session.Manual && Site->Boss.IsValid() && Range<Nearest)
        {
            Nearest=Range;
            Session.Focus=Site;
        }
    }
    if(Signals!=(Online?2:0)){FPlatformMisc::RequestExitWithStatus(false,12);return;}
    if(Field)return;
    auto& H=*Session.Focus;
    Id=H.Id;
    auto* B=H.Boss.Get();
    if(Session.Film && Session.Frame%2==0 && Session.Age<38 && (H.Claim<0 || H.Age-H.Claim<(H.Stealth()?2.8f:2.f)))
        Capture(*FString::Printf(TEXT("fight%04d"),Session.Frame/2));
    ++Session.Frame;
    if(!Session.Manual && H.Stealth() && !H.Activated)
    {
        Pilot.InputMap=Session.Age<1.;
        if(!H.Film && Session.Frame==18)Capture(TEXT("SilentMap"));
        Pilot.SetControlRotation(FRotator(24.,10.,0));
    }
    if(!B)return;
    if(H.Flight>=0)
    {
        H.Action=TEXT("SUPERVISOR INBOUND");
        if(!H.Manual)
        {
            Pilot.InputMap=!H.Film && H.Flight<.5f;
            if(Pilot.InputMap && H.Flight> .2f && H.Flight<=.2f+Dt)Capture(TEXT("ActiveMap"));
            const auto Eye=Player.CameraPoint(Player.Sight(),Player.LocalZoom);
            Pilot.SetControlRotation((B->GetActorLocation()-Eye).Rotation());
        }
        return;
    }
    if(!Player.Alive()){UE_LOG(LogTemp,Error,TEXT("Hunt defeat"));FPlatformMisc::RequestExitWithStatus(false,8);return;}
    if(Session.Manual && Nearest>=6500)return;
    H.Age+=Dt;
    const float T=H.Age;
    const FVector There=B->GetActorLocation();
    if(H.Stealth() && T>.48f)B->UnCrouch();
    ++H.Frame;
    if(B->Alive())
    {
        if(H.Frame==45 && B->Body->Rig)
        {
            const auto Origin=B->Body->GetComponentLocation();
            const auto Axis=FVector::ForwardVector;
            int Hits=0,Blocked=0;
            for(int Y=-140;Y<=140;Y+=4)for(int Z=0;Z<=320;Z+=4)
            {
                const auto Ray=Origin+FVector(-500,Y,Z);
                FNightContact Hit;
                Hit.Distance=1000.;
                if(!B->Body->TraceBody(Ray,Axis,Hit))continue;
                ++Hits;
                FNightContact Cover;
                Cover.Distance=Hit.Distance-.5;
                if(B->Body->TraceBody(Ray,Axis,Cover))++Blocked;
            }
            UE_LOG(LogTemp,Display,TEXT("Hunt surface scale=%.2f cells=%d throughCover=%d"),
                B->Body->GetComponentScale().X,Hits,Blocked);
            if(!Hits || Blocked){FPlatformMisc::RequestExitWithStatus(false,10);return;}
        }
        if(H.Mobile)
        {
            const auto Away=(Here-There).GetSafeNormal2D();
            const double Gap=FVector::Dist2D(Here,There);
            const FVector Side(-Away.Y,Away.X,0);
            Player.AddMovementInput((Side*(FMath::Sin(T*1.8)>0?1.:-1.)+
                Away*(Gap<1600?2.:Gap>2300?-1.:0.)).GetSafeNormal2D(),1,true);
            if(auto* Rear=H.Partner.Get())
            {
                const auto To=(There-Rear->GetActorLocation()).GetSafeNormal2D();
                Rear->AddMovementInput(To,FVector::Dist2D(There,Rear->GetActorLocation())>1250?1.f:-.35f,true);
            }
        }
        FightGuardian(H,Player);
        if(auto* Mate=H.Partner.Get();Mate && T>2.2f && B->Body->Rig)
        {
            Mate->BotLook=(B->Body->CenterMass()-Mate->AimOrigin()).Rotation();
            Mate->SetActorRotation(FRotator(0,Mate->BotLook.Yaw,0));
            if(!Mate->Gear[Rifle].Loaded)Mate->Reload();
            else if(Mate->ReadyToFire())Mate->Fire();
        }
        if(!H.Manual)
        {
            const FVector Target=B->Body->Rig?B->Body->CenterMass():There;
            const FVector Eye=Player.CameraPoint(Player.Sight(),Player.LocalZoom);
            Pilot.SetControlRotation((Target-Eye).Rotation());
            Player.SetControls(true,false,false,false);
            if(T>2.2f && B->Body->Rig)
            {
                if(!Player.Gear[Rifle].Loaded)Player.Reload();
                else if(Player.ReadyToFire())Player.Fire();
            }
            if(T>46){UE_LOG(LogTemp,Error,TEXT("Hunt timeout hp=%d shots=%d"),B->Health,H.Shots);FPlatformMisc::RequestExitWithStatus(false,9);}
        }
        return;
    }
    if(H.Defeat<0)
    {
        if(auto* Mate=H.Partner.Get())UE_LOG(LogTemp,Display,TEXT("Hunt flank damage=%d"),int(Mate->Performance.Damage));
        H.Defeat=T;H.Drop=There;H.Action.Empty();
        Player.SetControls(false,false,false,false);
        UE_LOG(LogTemp,Display,TEXT("Hunt kill t=%.2f shots=%d hp=%d shield=%d"),T,H.Shots,Player.Health,Player.Shield);
    }
    if(H.Claim<0)
    {
        if(!H.Manual && T-H.Defeat>12){UE_LOG(LogTemp,Error,TEXT("Hunt reward unreachable"));FPlatformMisc::RequestExitWithStatus(false,11);return;}
        if(!H.Manual)
        {
            Pilot.SetControlRotation((H.Drop-Here-FVector(0,0,80)).Rotation());
            if(T>H.Defeat+.8f)Player.AddMovementInput((H.Drop-Here).GetSafeNormal2D(),1,true);
        }
        if(FVector::Dist(Here,H.Drop)<230 && (!H.Manual || Pilot.IsInputKeyDown(EKeys::E)))
        {
            H.Claim=T;H.Last=Here;H.Reveal=T;
            if(Session.Carrier && Session.Carrier->Seeker.IsValid())
            {
                Mode.Fighters.Remove(Session.Carrier->Seeker.Get());
                Session.Carrier->Seeker->Destroy();
            }
            Session.Carrier=Session.Focus;
            if(!H.Stealth())H.Reveal=Session.Age;
            Player.GetCharacterMovement()->JumpZVelocity=JumpLift;
            Player.Relic=Id;
            Player.ReloadAt=Player.SwapAt=-20.f;
            if(H.Audit && Id==3)Player.Shield=25;
            if(!H.Stealth())
            {
                FActorSpawnParameters Spawn;
                Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                const FVector Edge=ANightIsland::At(Here.X-7800,Here.Y,110);
                auto* Scout=World->SpawnActor<ANightFighter>(Edge,FRotator::ZeroRotator,Spawn);
                if(!Scout){FPlatformMisc::RequestExitWithStatus(false,8);return;}
                Scout->Enter(TEXT("scout"),TEXT("Tracker"),TEXT("sol"),true,634);
                Scout->Guardian=-1;Scout->Gliding=false;Scout->EquipRangePistol();
                Mode.Fighters.Add(Scout);H.Seeker=Scout;
            }
            Player.Gun=B->Gun;Player.Mallet=false;
            auto& Prize=Player.Gear[B->Gun];
            Prize=B->Gear[B->Gun];Prize.Loaded=Player.WeaponStats().Magazine;
            if(Id==5)Player.GetCharacterMovement()->JumpZVelocity=JumpLift*1.118f;
            UE_LOG(LogTemp,Display,TEXT("Hunt claim %s %s t=%.2f"),*H.Prize,*H.Charm,T);
        }
        return;
    }
    if(H.Stealth())
    {
        // Stealth never enters the scanner or scout path, even after multiple intervals.
        if(!H.Manual)
        {
            const float Age=T-H.Claim;
            if(Age>.65f)Pilot.InputMap=true;
            if(Age>1.55f && Age<1.59f && !H.Film)Capture(TEXT("Forecast"));
            if(Age>(H.Audit?21.f:2.8f))
            {
                const auto Zone=Mode.Match->Circle();
                const auto Early=Tide(Mode.Match->BattleSeconds()+Zone.UntilClosed+.01f,Mode.Match->Seed);
                if(Early.Stage!=Zone.Stage+1 || H.Seeker.IsValid() || H.Reveal!=H.Claim)
                {FPlatformMisc::RequestExitWithStatus(false,12);return;}
                UE_LOG(LogTemp,Display,TEXT("Hunt complete %d stealth %.1fs stage %d forecast %d radius %.0f"),
                    Id,Age,Zone.Stage,Early.Stage,Early.NextRadius);
                FPlatformMisc::RequestExit(false);
            }
        }
        return;
    }
    if(H.Audit)
    {
        const float Age=T-H.Claim;
        if(Id==2 || Id==4)
        {
            Player.SetControls(false,true,false,false);
            Player.AddMovementInput(FVector::ForwardVector,1,true);
            H.Peak=FMath::Max(H.Peak,float(Player.GetVelocity().Size2D()));
        }
        if(Id==5 && Age<.15f)Player.Jump();
        if(Id==5)H.Peak=FMath::Max(H.Peak,float(Player.GetVelocity().Z));
        if(Age<(Id==1?17.f:Id==3?36.f:5.f))return;
        const auto* Scout=H.Seeker.Get();
        UE_LOG(LogTemp,Display,TEXT("Hunt audit peak=%.1f stamina=%d shield=%d pings=%d tracker=%.1fm"),
            H.Peak,Player.Stamina(),Player.Shield,H.Echoes.Num(),Scout?FVector::Dist2D(Scout->GetActorLocation(),Here)*.01:-1.);
    }
    if(!H.Manual && T>H.Claim+2)
    {
        UE_LOG(LogTemp,Display,TEXT("Hunt complete %d"),Id);
        FPlatformMisc::RequestExit(false);
    }
}
