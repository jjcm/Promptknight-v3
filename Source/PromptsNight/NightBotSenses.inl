// Included in the NightBots namespace. Only Scan can produce a live target.
// An audible shot or a call from a teammate leaves a short-lived map point.
struct FScan
{
    ANightFighter* Enemy=nullptr;
    ANightFighter* Lead=nullptr;
    ANightFighter* Casualty=nullptr;
    double Range=MAX_dbl;
};

static void Listen(ANightFighter& Who,FNotes& Notes,ANightFighter& Shooter,float T)
{
    const FVector Here=Who.GetActorLocation();
    const FVector Source=Shooter.GetActorLocation();
    const double D=FVector::Dist2D(Here,Source);
    const bool Hidden=!Clear(&Who,Who.AimOrigin(),Shooter.AimOrigin(),&Shooter);
    const double Reach=Notes.Profile().Hearing*Notes.Audibility*(Hidden?.56:1.);
    if(D>Reach)return;
    auto& R=Notes.Temper;
    // Never snap the aim to the sound source. Occluded sounds have
    // coarser bearings. Sustained automatic fire gives one cue per burst.
    const float Error=Hidden?19.f:10.f;
    const auto Way=MoveTo(Here,Source).RotateAngleAxis(R.FRandRange(-Error,Error),FVector::UpVector);
    const double Radius=D*R.FRandRange(.71f,1.07f);
    const FVector Point=Here+Way*Radius;
    const bool Duel=Notes.Voice.IsValid() && Notes.Voice.Get()!=&Shooter && T-Notes.HeardAt<2.4f &&
        FVector::DistSquared2D(Notes.Heard,Point)<FMath::Square(7500.);
    Notes.Heard=ANightIsland::At(Point.X,Point.Y,85.);
    Notes.HeardAt=Shooter.LastShot;
    Notes.Voice=&Shooter;
    Notes.ListenAfter=T+R.FRandRange(.29f,.62f);
    if(Duel)Notes.HotUntil=T+6.f;
    if(Who.Quarry.IsValid() || T<Who.FlinchUntil || Who.IsGuard())return;
    if(Notes.Style==ERole::Opportunist && Duel)
    {
        if(Notes.HoldUntil<T-3.f)Notes.HoldUntil=T+R.FRandRange(.45f,1.17f);
    }
    else if(Notes.Style==ERole::Sniper || Notes.Style==ERole::Rat || Notes.Style==ERole::Collector)
    {
        if(D>=2600.)return;
    }
    else if(Notes.Style!=ERole::Hunter && Notes.Style!=ERole::Coward &&
            (D>4800. || R.FRand()>.45f))return;
    if(Notes.Style==ERole::Coward)
    {
        // Stay outside the line between two shooters instead of sprinting
        // into the middle of their exchange.
        const FVector Retreat=Here-Way.RotateAngleAxis(R.FRandRange(-48.f,48.f),FVector::UpVector)*2300.;
        Who.AlertAt=ANightIsland::At(Retreat.X,Retreat.Y,80.);
        Who.AlertUntil=T+3.5f;
        return;
    }
    Who.AlertAt=Notes.Heard;
    Who.AlertUntil=T+(Duel?7.f:Notes.Style==ERole::Hunter?5.3f:2.4f);
}

static FScan Scan(ANightFighter& Who,ANightMode& Host,FNotes& Notes,float T,bool NeedGun,bool Late,bool HeadedIn)
{
    FScan Seen;
    const FVector Here=Who.GetActorLocation(),Origin=Who.AimOrigin();
    const auto* State=Host.Match.Get();
    const auto& P=Notes.Profile();
    if(T>=Notes.NextSky)
    {
        Notes.NextSky=T+.86f+float(Traits(Who.RoamSeed)&15)*.016f;
        Notes.Weather(NightWeather::At(Who.GetWorld(),Here),!State->Circle().Contains(Here));
    }
    const FVector View=FRotator(0,Who.BotLook.Yaw,0).Vector();
    const bool Pressed=T-Who.HitAt<4.f;
    const bool Hunting=Notes.Style==ERole::Opportunist && T<Notes.HotUntil;
    double Vision=NeedGun && !Late?(HeadedIn?252.:535.):Late?FMath::Max(7330.,double(P.Sight)):P.Sight;
    if(Who.IsGuard())Vision=6600.;
    else if(Notes.Style==ERole::Coward && !Late && !Pressed)Vision=2180.;
    else if(Hunting)Vision*=1.15;
    if(Vision>1600.)Vision=1600.+(Vision-1600.)*Notes.Horizon;
    double Best=MAX_dbl,Hearing=MAX_dbl,Nearest=MAX_dbl;
    ANightFighter* Sound=nullptr;
    // One sweep of the authoritative field per planning step. Deformed
    // body queries and physics traces happen only for plausible candidates.
    for(ANightFighter* Other:Host.Fighters)
    {
        if(!IsValid(Other) || !Other->Alive())continue;
        if(Who.SameSide(*Other,*State))
        {
            if(Other->Standing() && !Seen.Lead)Seen.Lead=Other;
            if(Other==&Who || Who.IsGuard())continue;
            const double D2=FVector::DistSquared(Here,Other->GetActorLocation());
            if(Other->Downed && D2<Nearest){Nearest=D2;Seen.Casualty=Other;}
            continue;
        }
        if(Other->Gliding || (Who.Ride && Other->Ride==Who.Ride))continue;
        const FVector At=Other->GetActorLocation();
        const double D2=FVector::DistSquared(At,Here);
        if(T>=Notes.ListenAfter && Other->LastShot>Notes.HeardAt && T-Other->LastShot<.34f &&
           D2<FMath::Square(P.Hearing*Notes.Audibility))
        {
            const bool NewSource=Other!=Notes.Voice.Get();
            const double Loudness=D2*(NewSource?.72:1.);
            if(Loudness<Hearing){Hearing=Loudness;Sound=Other;}
        }
        const bool Retaliate=Pressed && Other==Who.Threat.Get();
        const bool Tracking=Other==Who.Quarry.Get();
        const double Limit=Vision*(Tracking?1.14:Retaliate?1.2:1.);
        if(D2>Limit*Limit)continue;
        const bool Flare=T-Other->LastShot<.41f;
        const double Front=View|MoveTo(Here,At);
        if(D2>FMath::Square(775.) && Front<(Retaliate?-.82:Tracking?-.6:Flare?-.47:-.26))continue;
        if(Other->bIsCrouched && !Flare && !Tracking && !Retaliate &&
           Other->GetVelocity().SizeSquared2D()<FMath::Square(145.) && D2>FMath::Square(.75*Vision))continue;
        double Score=D2*(Retaliate?.39:Tracking?.57:1.);
        if(Other->Downed)Score*=7.5;
        if(Hunting && T-Other->HitAt<2.3f)Score*=.74;
        if(Score>=Best)continue;
        if(!Clear(&Who,Origin,Other->Body->CenterMass(),Other))continue;
        Best=Score;
        Seen.Range=FMath::Sqrt(D2);
        Seen.Enemy=Other;
    }
    if(Sound)Listen(Who,Notes,*Sound,T);
    if(Seen.Enemy)
    {
        Notes.PostedAt=T;
        Notes.Sighting=Seen.Enemy->GetActorLocation();
    }
    return Seen;
}

// One available member makes the rescue. A teammate engaged at close
// quarters is a poor choice even if slightly nearer. The final revive still
// goes through the same reach, visibility and stance checks as a person.
static bool Medic(const ANightFighter& Who,const ANightMode& Host,const ANightFighter& Patient)
{
    const ANightFighter* Closest=nullptr;
    double Least=10400.;
    for(const ANightFighter* Other:Host.Fighters)
    {
        if(!IsValid(Other) || !Other->Bot || !Other->Standing() || Other->Gliding || Other->Ride ||
           !Who.SameSide(*Other,*Host.Match))continue;
        const double Distance=FVector::Dist(Other->GetActorLocation(),Patient.GetActorLocation());
        const double Busy=Other->Quarry.IsValid()?1690.:0.;
        const double Cost=Distance+Busy;
        if(Cost<Least){Least=Cost;Closest=Other;}
    }
    return Closest==&Who;
}

// A marksman samples usable high ground just ahead of a planned rotation.
// Never report a target from here, and give up a detour as the tide closes.
static bool Perch(FNotes& Notes,const ANightIsland& Land,const FNightCircle& Zone,FVector Feet,
                  FVector Way,float T,float Tempo,bool Balked,FVector& Goal)
{
    if(Notes.Style!=ERole::Sniper || Zone.Stage>=5)return false;
    if(Notes.Perching)
    {
        if(Balked || T>Notes.PostUntil || !Timely(Zone,Notes.Lookout,7.,Tempo))
        {
            Notes.Perching=false;
            return false;
        }
        Goal=Notes.Lookout;
        return true;
    }
    if(T<Notes.NextPerch)return false;
    auto& R=Notes.Temper;
    Notes.NextPerch=T+R.FRandRange(22.f,39.f);
    double Best=118.;
    for(const double Turn:{0.,35.,-35.,74.,-74.,121.,-121.})
    {
        const FVector Try=Feet+Way.RotateAngleAxis(Turn,FVector::UpVector)*R.FRandRange(2120.f,5750.f);
        const FVector2D Place=Land.Footpaths.Destination(FVector2D(Try));
        const FVector Here=ANightIsland::At(Place.X,Place.Y);
        const double Gain=Here.Z-Feet.Z;
        if(Gain<125. || !Timely(Zone,Here,20.,Tempo))continue;
        const double Score=Gain-.02*FVector::Dist2D(Here,Feet)-FMath::Abs(Turn)*1.1;
        if(Score<=Best)continue;
        Best=Score;
        Notes.Perching=true;
        Notes.Lookout=Here;
        Notes.PostUntil=T+float(FVector::Dist2D(Here,Feet)/390.)+R.FRandRange(5.f,10.5f);
    }
    if(Notes.Perching)Goal=Notes.Lookout;
    return Notes.Perching;
}
