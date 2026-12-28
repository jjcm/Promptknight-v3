// The pedestrian chart is static. A stopped buggy, a bridge support or
// another dynamic obstacle may now occupy the path. Only a stalled traveller
// pays for these capsule sweeps. A successful detour never moves the pawn
// directly, and has no privileges over collisions or the tide.
struct FBypass
{
    FVector Anchor=FVector::ZeroVector,Around=FVector::ZeroVector;
    FVector District=FVector::ZeroVector;
    float Since=-1.f,Retry=0.f,Until=0.f,KeepSide=0.f;
    float ProgressAt=-1.f,WideUntil=0.f;
    int Side=1;
#if !UE_BUILD_SHIPPING
    int Attempts=0;
    int Reroutes=0;
#endif

    bool Moving(float T) const {return Until>T;}
    void Stop()
    {
        Since=-1.f;
        Until=0.f;
    }
    // A few short sidesteps can look like progress even in a dead end.
    // Check a longer interval across consecutive local steering attempts.
    bool Stranded(FVector Here,float T,bool Trying)
    {
        if(!Trying || ProgressAt<0.f || FVector::DistSquared2D(Here,District)>FMath::Square(910.) ||
           FMath::Abs(Here.Z-District.Z)>430.)
        {
            District=Here;
            ProgressAt=T;
            return false;
        }
        if(T-ProgressAt<9.f)return false;
        Stop();
        ProgressAt=T;
        Retry=KeepSide=0;
        // A normal short detour may return straight to the same ridge.
        // Look farther along the contour when that happens.
        WideUntil=T+2.f;
#if !UE_BUILD_SHIPPING
        ++Reroutes;
#endif
        return true;
    }

    bool Step(ANightFighter& Who,FVector Direction,FVector Destination,float T)
    {
        auto* Movement=Who.GetCharacterMovement();
        const FVector Here=Who.GetActorLocation(),Feet=Movement->GetActorFeetLocation();
        if(Moving(T))
        {
            if(FVector::DistSquared2D(Here,Around)>FMath::Square(71.))return true;
            Stop();
        }
        const bool Wide=T<WideUntil;
        if(!Wide && (Since<0 || FVector::DistSquared2D(Here,Anchor)>FMath::Square(180.)))
        {
            Anchor=Here;
            Since=T;
            return false;
        }
        if(T<Retry || (!Wide && T<Since+1.86f) || !Movement->IsMovingOnGround() || Who.bIsCrouched ||
           Who.PullProgress()>=0.f || Who.SlideProgress()>=0.f)return false;
        Retry=T+1.24f;
        auto* World=Who.GetWorld();
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(RivalBypass),false,&Who);
        const FVector Heading=Direction.GetSafeNormal2D(UE_SMALL_NUMBER,(Destination-Here).GetSafeNormal2D());
        const FVector Goal=(Destination-Here).GetSafeNormal2D(UE_SMALL_NUMBER,Heading);
        const auto Shape=FCollisionShape::MakeCapsule(35.f,77.f);
        const FVector Raise(0,0,96.);
        const FVector Start=Feet+Raise;
        FHitResult Obstacle;
        FVector Away=-Heading;
        if(World->SweepSingleByChannel(Obstacle,Start,Start+Heading*142.,FQuat::Identity,ECC_Pawn,Shape,Q) &&
           !Obstacle.bStartPenetrating)Away=Obstacle.ImpactNormal.GetSafeNormal2D(UE_SMALL_NUMBER,Away);
        const FVector Tangent(-Away.Y,Away.X,0);
        if(T>=KeepSide)
        {
            Side=FMath::Abs(Tangent|Goal)>.18?((Tangent|Goal)>0.?1:-1):((Traits(Who.RoamSeed)&512)?1:-1);
        }
        // Keep following one face instead of ping-ponging between two
        // equally good sides each time a long wall comes back into view.
        double Best=0.;
        int Chosen=Side;
        for(int Sign:{Side,-Side})
        {
            for(double Lift:{.11,.54,1.4,5.2})
            {
                const FVector Way=(Tangent*Sign+Away*Lift).GetSafeNormal2D();
                FVector From=Start;
                double Run=0.;
                const int Steps=Wide?14:5;
                for(int K=0;K<Steps;++K)
                {
                    const auto Next=From+Way*114.;
                    FHitResult Ground;
                    if(!World->LineTraceSingleByChannel(Ground,Next,Next-FVector(0,0,188.),ECC_Pawn,Q) ||
                       Ground.bStartPenetrating || !Movement->IsWalkable(Ground) || Ground.ImpactPoint.Z<45. ||
                       Cast<APawn>(Ground.GetActor()))break;
                    const auto To=Ground.ImpactPoint+Raise;
                    if(To.Z-From.Z>65. || World->SweepTestByChannel(From,To,FQuat::Identity,ECC_Pawn,Shape,Q))break;
                    From=To;
                    Run+=114.;
                }
                if(Run<114.)continue;
                const double Score=Run+.32*Run*(Goal|Way)+(Side==Sign?182.:0.)-31.*Lift;
                if(Score<=Best)continue;
                Chosen=Sign;
                Best=Score;
                Around=From;
                if(Run>=Steps*114.)break;
            }
        }
        if(Best<=0.)return false;
        KeepSide=T+8.7f;
        Side=Chosen;
        Since=T;
        Anchor=Here;
        Until=T+(Wide?3.35f:1.65f);
        WideUntil=0.f;
#if !UE_BUILD_SHIPPING
        ++Attempts;
#endif
        return true;
    }
};
