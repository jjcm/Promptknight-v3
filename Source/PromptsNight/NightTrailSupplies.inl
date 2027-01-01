// Included in NightWayside.cpp next to the obstacle index. These are sockets,
// not actors. They share the normal per-match chest roll and are appended after
// buildings so no room's roll, guarantees, chest salt or rarity sequence changes.
static void Provisions(FNightLandscape& Site,FScout& Scout)
{
    TArray<uint8> Data;
    const FString Path=FPaths::ProjectContentDir()/TEXT("Archipelago/LanternSupplies.pni");
    if(!FFileHelper::LoadFileToArray(Data,*Path))
    {
        UE_LOG(LogTemp,Fatal,TEXT("Missing Lantern supplies"));
        return;
    }
    FMemoryReader File(Data);
    uint32 Magic=0,Source=0,Rows=0,Digest=0;
    File<<Magic<<Source<<Rows<<Digest;
    if(File.IsError() || Magic!=0x31434e50u || Source!=NightReach::IslandStamp() || Rows>100000 ||
        Data.Num()!=int(16+6*Rows) || FCrc::MemCrc32(Data.GetData()+16,Data.Num()-16)!=Digest)
    {
        UE_LOG(LogTemp,Fatal,TEXT("Invalid Lantern supply survey"));
        return;
    }
    Scout.Sort(); // Include every wayside scene, too.
    auto& Works=Site.Architecture;
    const int Old=Works.Rooms.Num();
    int Nooks=0,Cliffs=0,Landings=0;
    bool Stocked[NightLines::Count]{};
    const auto Started=FPlatformTime::Seconds();
    struct FOffer { V Foot; int Facing,Landing; bool Backed,Cliff,Coastal=false; };
    TArray<FOffer> Offers;
    for(uint32 I=0;I<Rows;++I)
    {
        uint32 Cell=0;
        uint8 Direction=0,Backed=0;
        File<<Cell<<Direction<<Backed;
        const uint32 X=Cell%(NightReach::Grid+1),Y=Cell/(NightReach::Grid+1);
        if(X>=NightReach::Grid || Y>=NightReach::Grid || Direction>=16 || Backed>=2+NightLines::Count)
        {
            UE_LOG(LogTemp,Fatal,TEXT("Invalid supply site %u"),I);
            return;
        }
        const V Foot=Site.At(X*NightReach::Pitch-NightReach::Half+250.,Y*NightReach::Pitch-NightReach::Half+125.);
        // Back against a rock face first, then the edge of a grove, then
        // fill the longest stretches of plain. Never place inside cover.
        const double Gap=Scout.Gap(V2(Foot),970.,false);
        if(Gap<212.)continue;
        Offers.Add({Foot,int(Direction),int(Backed)-2,Backed!=0 || Gap<955.,Backed!=0});
    }
    // Finish the original survey first so every existing socket keeps its
    // index and seed. On a second pass, a chest across a ridge only counts
    // as nearby if the direct approach doesn't involve a substantial climb.
    // Reuse dry clearings from the wayside scout on low coastal ground.
    // Run these last, with the same bedding and six-metre approach checks.
    for(const auto& Seat:Scout.Seats)
    {
        if(Seat.P.SizeSquared()<FMath::Square(130000.))continue;
        const V Foot=Site.At(Seat.P.X,Seat.P.Y);
        if(Foot.Z>550. || Scout.Gap(Seat.P,220.,false)<212.)continue;
        const int Facing=FMath::RoundToInt(atan2(-Foot.Y,-Foot.X)*16./Lap);
        Offers.Add({Foot,Facing,INDEX_NONE,false,false,true});
    }
    // Open chests take priority over boarding on E. Reserve both ends before
    // spacing the sockets so an alternate can still stock the same hillside.
    // The six-metre apron covers both interaction radii and the post. Keep
    // the full length of the upper deck clear, including the return trolley.
    Offers.RemoveAll([](const FOffer& Place)
    {
        const V2 Here(Place.Foot);
        if(NightBrooks::BankDistance(Here,95.,true)<95.)return true;
        for(const auto& Line:NightLines::Routes)
            if(V2::DistSquared(Here,V2(Line.AX,Line.AY))<=FMath::Square(600.) ||
               V2::DistSquared(Here,V2(Line.BX,Line.BY))<=FMath::Square(Line.Deck+500.))return true;
        return false;
    });
    // Append mountain stops after the coastal roll, one per landing.
    // Reuse the same physical bedding test and six metre approach walk.
    for(int Pass=0;Pass<4;++Pass)
    for(bool Shelter:{true,false})for(const FOffer& Place:Offers)
    {
        const bool Beach=Pass==2;
        const bool Upper=Place.Landing>=0;
        if(Beach!=Place.Coastal || Upper!=(Pass==3) || Shelter!=Place.Backed)continue;
        if(Upper && Stocked[Place.Landing])continue;
        const V Foot=Place.Foot;
        bool Crowded=false;
        for(int J=0;J<Works.Rooms.Num();++J)
        {
            const double Limit=Upper?2900.:Beach?7500.:J<Old?5800.:10700.;
            const V Other=Works.Rooms[J].Foot;
            const double Range=V::DistSquared2D(Other,Foot);
            if(Range>=Limit*Limit)continue;
            if(Upper && FMath::Abs(Other.Z-Foot.Z)>1950.)continue;
            if(Pass==1 && J>=Old && Range>=FMath::Square(6800.))
            {
                double Low=Foot.Z,High=Foot.Z;
                for(int Sample=1;Sample<=10;++Sample)
                {
                    const V P=FMath::Lerp(Foot,Other,Sample*.1);
                    const double Z=Site.Height(P.X,P.Y);
                    Low=FMath::Min(Low,Z);
                    High=FMath::Max(High,Z);
                }
                if(High-Low>=1800.)continue;
            }
            Crowded=true;
            break;
        }
        if(Crowded || Site.Normal(Foot.X,Foot.Y).Z<.982)continue;
        const V2 Here(Foot);
        for(int Step:{0,1,-1,2,-2})
        {
            const double Yaw=(Place.Facing+Step)*(Lap/16.);
            const Q Face(V::UpVector,Yaw);
            const V Front=Face.GetAxisX(),Across=Face.GetAxisY();
            bool Clear=true;
            double Crest=Foot.Z;
            for(double F:{-46.,-23.,0.,23.,46.})for(double D:{-53.,-26.5,0.,26.5,53.})
            {
                const V Corner=Foot+Front*F+Across*D;
                const double Bed=Site.Height(Corner.X,Corner.Y);
                Crest=FMath::Max(Crest,Bed);
                if(FMath::Abs(Bed-Foot.Z)>6.15)Clear=false;
            }
            if(!Clear)continue;
            TArray<V> Walk;
            Walk.Reserve(13);
            // A six-metre walk, including the normal open-and-collect
            // position, tested with both the soil and drifts in place.
            for(int J=12;J>=0;--J)
            {
                const V2 XY=Here+V2(Front)*(136.+50.*J);
                const V P=Site.At(XY.X,XY.Y);
                if(P.Z<83. || (!Walk.IsEmpty() && FMath::Abs(Walk.Last().Z-P.Z)>14.) ||
                    (!J && FMath::Abs(Foot.Z-P.Z)>15.) || Site.Normal(XY.X,XY.Y).Z<.923 ||
                    Scout.Gap(XY,100.,false)<98. || NightBrooks::BankDistance(XY,50.)<50.)
                {
                    Clear=false;
                    break;
                }
                Walk.Add(P);
            }
            if(!Clear)continue;
            const double Lift=FMath::Max(0.,Crest-Foot.Z-3.);
            const auto Climate=NightReach::Climate(Here);
            FNightBuild Kit(Site,Foot,Yaw);
            FScene Bedroll(Kit,Climate.Region(),0,440.,Works.Rooms.Num(),Climate.Paint);
            if(Bedroll.Painting)Bedroll.Cushion(V(0.,0.,Lift),0.);
            Works.Rooms.Add({Foot+V(0.,0.,Lift),Face,INDEX_NONE,true,FName(TEXT("TrailSupply"))});
            Works.Walks.Add(MoveTemp(Walk));
            if(Shelter)++Nooks;
            if(Place.Cliff)++Cliffs;
            if(Upper){Stocked[Place.Landing]=true;++Landings;}
            break;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Night trail supplies: %d locations (%d sheltered, %d beside cliffs, %d by lifts), %d candidates, %.1f ms"),
        Works.Rooms.Num()-Old,Nooks,Cliffs,Landings,Offers.Num(),(FPlatformTime::Seconds()-Started)*1000.);
}
