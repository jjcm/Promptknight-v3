// The private medic rehearsal already runs a real remote pilot beside a
// listen server. Verify one replicated harvest before beginning the rescue.
{
    static int GatherStep=0,Picked=INDEX_NONE;
    static double PickedAt=0;
    if(GatherStep<3)
    {
        if(Time-Since>24.){Fail(TEXT("harvest replication timeout"));return true;}
        if(!State->Island || !State->Island->Ready())return true;
        auto& Grove=State->Island->Orchard;
        if(Net.Slot!=0)
        {
            if(GatherStep==0)
            {
                const auto Choice=FNightUse(*F).Fruit;
                if(F->Shield!=51 || Choice.Id<0 || !Choice.Blue)return true;
                Picked=Choice.Id;
                P.SetControlRotation((Grove.Beds[Picked].Reach()-F->GetActorLocation()).Rotation());
                PickedAt=Time;
                ++GatherStep;
            }
            else if(GatherStep==1 && Time-PickedAt>.65)
            {
                if(FNightUse(*F).Fruit.Id!=Picked){Fail(TEXT("network pickup moved"));return true;}
                Shot(TEXT("ShieldFruit"));
                P.ServerAction(NightKeys::Forage,Picked+1);
                // The current E binding packs the fruit. Use B to exercise
                // the immediate shield gain, then try to eat it twice.
                FInputKeyEventArgs Eat{};
                Eat.Key=EKeys::B;
                Eat.Event=IE_Pressed;
                P.InputKey(Eat);
                Eat.Event=IE_Released;
                P.InputKey(Eat);
                P.ServerAction(NightKeys::Forage,Picked);
                ++GatherStep;
                PickedAt=0.;
            }
            else if(GatherStep==2)
            {
                if(F->Shield>76){Fail(TEXT("duplicate remote fruit"));return true;}
                if(!PickedAt && F->Shield==76 && !Grove.Ripe(*State,Picked))
                {
                    if(FNightUse(*F).Fruit.Id==Picked){Fail(TEXT("depleted plant was usable"));return true;}
                    Shot(TEXT("PickedFruit"));
                    PickedAt=Time;
                }
                else if(PickedAt && Grove.Ripe(*State,Picked))
                {
                    if(F->Shield!=76 || FNightUse(*F).Fruit.Id!=Picked){Fail(TEXT("remote regrowth"));return true;}
                    UE_LOG(LogTemp,Display,TEXT("Night online verified client regrowth, one serving and a shared timer. Bed %d"),Picked);
                    ++GatherStep;
                }
            }
            return true;
        }
        auto* Host=P.GetWorld()->GetAuthGameMode<ANightMode>();
        ANightFighter* Guest=nullptr;
        for(ANightFighter* Other:Host->Fighters)
        {
            if(Other->Bot)Other->SetActorTickEnabled(false);
            else if(Other!=F && Other->Standing())Guest=Other;
        }
        if(!Guest){Fail(TEXT("harvest lost remote pilot"));return true;}
        if(GatherStep==0)
        {
            Guest->Gliding=false;
            Guest->Shield=51;
            Guest->GetCharacterMovement()->Velocity=FVector::ZeroVector;
            Guest->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
            for(const auto& Root:Grove.Beds)
            {
                if(Root.Id<0 || !Root.Blue || !Grove.Ripe(*State,Root.Id))continue;
                const auto Base=Root.At.GetLocation();
                const auto Soil=ANightIsland::At(Base.X-156.,Base.Y);
                if(!State->Island->Room(Soil,60.) || ANightIsland::Normal(Soil.X,Soil.Y).Z<.97)continue;
                const auto Where=Soil+FVector(0,0,96);
                Guest->SetActorLocation(Where,false,nullptr,ETeleportType::TeleportPhysics);
                if(FNightUse(*Guest).Fruit.Id!=Root.Id)continue;
                Picked=Root.Id;
                Guest->Pilot->ClientSetLocation(Where,(Root.Reach()-Where).Rotation());
                Guest->ForceNetUpdate();
                ++GatherStep;
                break;
            }
            if(Picked==INDEX_NONE)Fail(TEXT("harvest site missing"));
        }
        else if(GatherStep==1 && !Grove.Ripe(*State,Picked))
        {
            if(Guest->Shield!=76){Fail(TEXT("wrong remote shield value"));return true;}
            for(auto& Item:State->Harvest)if(Item.Id==Picked)
            {
                if(Item.Until-T<73.f){Fail(TEXT("initial fruit lifetime"));return true;}
                Item.Until=T+2.75f;
                State->ForceNetUpdate();
                break;
            }
            PickedAt=Time;
            ++GatherStep;
        }
        else if(GatherStep==2 && Time-PickedAt>4.6)
        {
            if(!Grove.Ripe(*State,Picked) || Guest->Shield!=76){Fail(TEXT("host regrowth or duplicate"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night online verified host regrowth and exactly 25 shield. Bed %d"),Picked);
            ++GatherStep;
        }
        return true;
    }
}
