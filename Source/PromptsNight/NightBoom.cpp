#include "NightBoom.h"
#include "NightBuggy.h"
#include "NightTile.h"
#include "Components/BoxComponent.h"
#include "Engine/OverlapResult.h"

// The soft boom shortens when its *edge* skims a fence. The centre
// may still have several metres of space. Slide the shoulder toward the
// body and recover that length before deciding the lens is inside the rig.
// Both the fire ray and the local player derive the same position.
FVector NightBoom::KeepFrame(const ANightFighter& Hero,FRotator Look,const FNightView& Plan,FVector Eye,float Ads)
{
    if(Hero.Gliding || !Hero.Alive() || Hero.Winner || !Hero.Body || !Hero.Body->Rig)return Eye;
    const FVector Forward=Look.Vector();
    const FVector Right=FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
    const FVector Up=FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
    const FVector Top=Hero.GetMesh()->GetComponentLocation()+FVector(0,0,Plan.Height);
    const double Depth=(Top-Eye)|Forward;
    const double Offset=(Eye-Top)|Right;
    const bool Vault=Hero.PullPose()>=0.f || Hero.RailView>.02f || Hero.ReachView>.02f;
    const double Squeezed=(1.-FMath::SmoothStep(.24,.74,Depth/Plan.Arm))*
        (1.-FMath::SmoothStep(.83,1.,Offset/Plan.Offset));
    if(Squeezed<.001 && Offset>=Plan.Offset-1. && !Vault)return Eye;
    const bool Occluded=Hero.ClipsWearer(Eye,Look);
    if(!Occluded && Depth>122.)return Eye;
    const FCollisionQueryParams Q(SCENE_QUERY_STAT(ShoulderRescue),false,&Hero);
    auto Clear=[&](FVector From,FVector To,double Margin)
    {
        FHitResult Hit;
        if(From.Equals(To,.01) || !Hero.GetWorld()->SweepSingleByChannel(Hit,From,To,FQuat::Identity,ECC_Camera,
            FCollisionShape::MakeSphere(float(Margin)),Q))return To;
        if(Hit.bStartPenetrating)return From;
        return FMath::Lerp(From,To,FMath::Max(0.,double(Hit.Time)-.002));
    };
    const double Room=(Clear(Top,Top+Right*Plan.Offset,17.)-Top)|Right;
    const double Tuck=1.-FMath::SmoothStep(.31,.95,Room/Plan.Offset);
    const double Head=Hero.Body->Rig->Dimensions.Z+Hero.Body->Rig->NaturalLift()-Plan.Height;
    const double Lift=FMath::Clamp(Head+20.,45.,86.);
    const FVector Shoulder=Right*Room+FVector(0,0,Plan.Raise);
    // A clear diagonal through a door can disappear in a fraction of
    // a turn. Recover enough arm for framing without immediately pushing
    // the camera to the far side of the jamb.
    const double Reach=Vault || Hero.UsingTool()?.88:FMath::Lerp(.58,.88,FMath::SmoothStep(0.,1.,double(Ads)));
    const double Length=FMath::Min(Plan.Arm,FMath::Max(Depth,Plan.Arm*Reach));
    auto Result=[&](FVector Shift,double Arm)
    {
        const FVector Start=Clear(Top,Top+Shift,15.);
        return Clear(Top,Clear(Start,Start-Forward*Arm,15.),14.);
    };
    // Near the side of a wall, start lifting before the sightline would
    // intersect a shoulder. A real roof always wins over the lift.
    const FVector Shift=Shoulder+Up*(Tuck*Lift);
    const FVector Back=Result(Shift,Length);
    const double Gain=FMath::SmoothStep(0.,74.,(Eye-Back)|Forward);
    const FVector Full=Clear(Top,FMath::Lerp(Eye,Back,Squeezed*Gain),14.);
    if(!Hero.ClipsWearer(Full,Look) && (!Vault || ((Top-Full)|Forward)>98.))return Full;
    if(!Hero.ClipsWearer(Back,Look) && (!Vault || ((Top-Back)|Forward)>98.))return Back;
    // A jamb can block the diagonal from the pivot. Search on its near
    // side with the camera lifted in screen space, shortening the arm
    // only as far as it has to go. Keep weapon zoom and direction intact.
    for(double Side:{1.,.5,0.})
    for(double High:{.67,1.,1.32})
    {
        const FVector Raised=Result(Right*(Room*Side)+Up*(Lift*High),Length);
        if(((Top-Raised)|Forward)>57. && !Hero.ClipsWearer(Raised,Look))return Raised;
    }
    if(!Occluded)return Eye;
    // Tails, tentacles and broad wings at steep pitch can be wider in
    // image space than in the standing pose. Centre along the longer
    // axis instead of retracting into the mesh.
    for(double Scale:{.28,.35,.42})
    {
        const FVector Above=Result(Up*(Plan.Arm*Scale),Plan.Arm);
        if(((Top-Above)|Forward)>.69*Plan.Arm && !Hero.ClipsWearer(Above,Look))return Above;
    }
    // At a sharp inside corner there may be no legal backwards path.
    // Sweep a final, close path parallel to the wall beside the face.
    for(double High:{0.,.48,1.,1.48})
    {
        const FVector Start=Clear(Top,Top+Shoulder+Up*(High*Lift),14.);
        const FVector Near=Clear(Top,Clear(Start,Start-Forward*FMath::Min(119.,Length),14.),14.);
        if(!Hero.ClipsWearer(Near,Look))return Near;
    }
    return Eye;
}

// Smooth a shoulder passing a post without steering the player's aim.
// All candidates obey the same 14 cm physical sweep as the main boom.
FVector NightBoom::Dolly(const ANightFighter& Hero,FRotator Look,const FNightView& Plan,
    FVector Prior,FVector Goal,double Dt)
{
    const FVector Top=Hero.GetMesh()->GetComponentLocation()+FVector(0,0,Plan.Height);
    const FVector Forward=Look.Vector();
    const auto* Movement=Hero.GetCharacterMovement();
    const bool Landing=Dt>0. && Hero.LocalZoom>.08f && Movement && Movement->IsFalling() && Movement->Velocity.Z<=0.;
    const bool Scoped=Hero.Scoped();
    // Slow the return through gaps between pillars. Clear and Usable
    // can still exceed this step to clear a wall or the wearer's head.
    const bool Hip=Hero.LocalZoom==0.f && !Hero.UsingTool() &&
        Hero.RailView<=0.f && Hero.ReachView<=0.f;
    const double Step=Dt*(Hip?550.:749.);
    // Keep space for the silhouette as the lens opens back up. Trying
    // to squeeze the entire rig into the magnified optic can push the
    // camera several metres off its shoulder. The actual FOV is unchanged.
    const float Framing=Hero.Gun==NightRules::Sniper?FMath::Min(Hero.LocalZoom,.68f):Hero.LocalZoom;
    const double HalfWidth=Framing<=.001f?.82:.93*FMath::Tan(FMath::DegreesToRadians(
        .5*FMath::Lerp(83.f,Hero.WeaponStats().Lens,Framing)));
    const double SafeDepth=251.*(.82/HalfWidth);
    if(!Landing && ((Top-Goal)|Forward)>SafeDepth && (Prior-Goal).SizeSquared()<=Step*Step)return Goal;
    const FVector Right=FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
    const FVector Up=FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
    const FCollisionQueryParams Q(SCENE_QUERY_STAT(ShoulderDolly),false,&Hero);
    // Keep the raised sightline used by Position while clearing a rail.
    // Sweeping from the unraised head on the way down can clip the bar
    // behind a low rig, even if the entire upper route is still open.
    FVector Pivot=Top;
    if(Plan.Height<123. && (Hero.RailView>0.f || Hero.ReachView>0.f))
    {
        const double Duck=FMath::SmoothStep(0.,1.,double(Hero.RailView));
        const double Lift=(123.-Plan.Height)*FMath::SmoothStep(0.,.82,FMath::Max(double(Hero.ReachView),Duck));
        const FVector Raised=Top+FVector(0,0,Lift);
        if(Lift>.01 && !Hero.GetWorld()->SweepTestByChannel(Top,Raised,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(14.f),Q))
            Pivot=Raised;
    }
    auto Clear=[&](FVector To)
    {
        const FCollisionShape Ball=FCollisionShape::MakeSphere(14.f);
        FHitResult H;
        if(!Hero.GetWorld()->SweepSingleByChannel(H,Pivot,To,FQuat::Identity,ECC_Camera,Ball,Q))return To;
        if(H.bStartPenetrating)return Pivot;
        // A shallow graze can cut metres off a long arm. Slide the
        // camera parallel to the wall before conceding any distance.
        const FVector Skim=To+H.Normal*(2.+((H.Location-To)|H.Normal));
        if(!Hero.GetWorld()->SweepSingleByChannel(H,Pivot,Skim,FQuat::Identity,ECC_Camera,Ball,Q))return Skim;
        return FMath::Lerp(Pivot,Skim,FMath::Max(0.,double(H.Time)-.002));
    };
    // Even the best close-up can have less than a seventh of the
    // body on screen. Keep it if a wall leaves no wider, safe angle.
    // A tiny gain in silhouette should not cause a shoulder switch.
    FVector Best=Goal;
    double Quality=-1.;
    bool Folding=false,OpenOptic=false;
    const double SoftLimit=FMath::Max(6.,Step)+2.;
    auto Usable=[&](FVector At)
    {
        // Give the shoulder space to skim past the top edge as it
        // retracts. Holding out for a wider shot here delays the move
        // until the parapet forces an abrupt correction.
        const double Target=Folding?.75:1.;
        const double Visible=OpenOptic || ((Top-At)|Forward)>SafeDepth?1.:
            FMath::Min(1.,Hero.Body->FrameFill(At,Look,HalfWidth)/Target);
        // The overlay covers the wearer. Prefer to keep their shoulder
        // in the wider frame, but do not snap across a column to do so.
        const double Fill=Scoped?.78+.22*Visible:Visible;
        if(Fill<=0.)return false;
        const double Travel=Dt>0.?FVector::Dist(Prior,At):0.;
        const double Excess=FMath::Max(0.,Travel-SoftLimit);
        const double Penalty=Scoped?.42*FMath::SmoothStep(0.,47.,Excess):
            .51*FMath::SmoothStep(0.,33.,Excess)+.30*FMath::SmoothStep(19.,41.,Excess);
        const double Score=Fill*(1.-Penalty)-.00038*Excess;
        if(Score<=Quality || Hero.ClipsWearer(At,Look))return false;
        Quality=Score;
        Best=At;
        return (Fill>=1. || (Scoped && Visible>=.4)) && Excess<.01;
    };
    // Look one short fall ahead. A wide shoulder can be clear above a
    // parapet until the final few centimetres of a drop, then need to
    // retract by metres. Start that move while there is room to turn.
    if(Landing)
    {
        const FVector Velocity=Movement->Velocity;
        const FVector Horizontal(Velocity.X,Velocity.Y,0.);
        const FVector Foot=Top-FVector(0.,0.,Plan.Height);
        const FVector Ahead=Foot+Horizontal*.19;
        FHitResult Ground;
        if(Hero.GetWorld()->LineTraceSingleByChannel(Ground,Ahead+FVector(0,0,8.),Ahead-FVector(0,0,Scoped?216.:152.),
            ECC_Camera,Q) && !Ground.bStartPenetrating && Ground.Normal.Z>.52 && Ground.Location.Z<Foot.Z)
        {
            const double Gap=Foot.Z-Ground.Location.Z;
            const double Gravity=FMath::Max(1.,-double(Movement->GetGravityZ()));
            const double Time=(FMath::Sqrt(Velocity.Z*Velocity.Z+2.*Gravity*Gap)+Velocity.Z)/Gravity;
            const FVector Land=Top+Horizontal*FMath::Min(Time,.33)-FVector(0,0,Gap);
            const FVector Arm=Right*Plan.Offset+FVector(0,0,Plan.Raise)-Forward*Plan.Arm;
            FHitResult Wall;
            if(Hero.GetWorld()->SweepSingleByChannel(Wall,Land,Land+Arm,FQuat::Identity,ECC_Camera,
                FCollisionShape::MakeSphere(14.f),Q) && !Wall.bStartPenetrating && Wall.Time<.82f)
            {
                const double Reach=FMath::Max(54.,Wall.Time*Plan.Arm-5.);
                // As the lens approaches the wearer the same raised
                // pivot would put their head below the sight cone. Pivot
                // toward the shoulder, holding the near guard clear.
                const double Ratio=FMath::Min(Reach/Plan.Arm,1.);
                const double Rise=Plan.Raise*Ratio-Plan.Height*.32*(1.-Ratio);
                const double Shoulder=Plan.Offset*Ratio+FMath::Min(28.,Plan.Offset*.24)*(1.-Ratio);
                const double Center=Scoped?Shoulder:FMath::Min(Shoulder,HalfWidth*Reach+.10*Plan.Offset);
                const FVector Profile=Top-Forward*Reach+Up*Rise+Right*Center;
                Folding=true;
                if(((Top-Goal)|Forward)>Reach)Goal=Clear(Profile);
            }
        }
    }
    // Anticipate a lip along the current boom as well as the nominal
    // shoulder. On a broad rig these can be on opposite sides of a post.
    if(Landing && !Scoped)
    {
        const FVector V=Movement->Velocity;
        const FVector Ray=Prior-Pivot;
        const double Time=.156;
        const double Fall=FMath::Clamp(-V.Z*Time-.5*Movement->GetGravityZ()*Time*Time,0.,119.);
        const FVector Ahead=Pivot+FVector(V.X*Time,V.Y*Time,-Fall);
        const double Depth=-(Ray|Forward);
        FHitResult Rim;
        if(Depth>94. && Hero.GetWorld()->SweepSingleByChannel(Rim,Ahead,Ahead+Ray,FQuat::Identity,ECC_Camera,
            FCollisionShape::MakeSphere(15.f),Q) && !Rim.bStartPenetrating && Rim.Time<.95f)
        {
            const double Reach=FMath::Max(66.,Depth*Rim.Time-7.);
            if(((Top-Goal)|Forward)>Reach)
            {
                const double Ratio=FMath::Clamp(Reach/Depth,.23,1.);
                const double Shoulder=FMath::Lerp(FMath::Min(29.,Plan.Offset*.28),(Prior-Top)|Right,Ratio);
                const double Rise=FMath::Lerp(-Plan.Height*.36,(Prior-Top)|Up,Ratio);
                Goal=Clear(Top-Forward*Reach+Right*Shoulder+Up*Rise);
            }
            Folding=true;
        }
    }
    // As the rig approaches the top of a wall, a short arm cannot
    // keep the ordinary wide shoulder offset. Aim the retraction toward
    // a shoulder inside the narrower cone well before reaching the rim.
    if(Landing && !Scoped && (Folding || ((Top-Goal)|Forward)<.85*Plan.Arm))
    {
        const double Close=FMath::Clamp((Top-Goal)|Forward,64.,Plan.Arm);
        const double Ratio=FMath::Min(1.,Close/Plan.Arm);
        const double Across=FMath::Min(Plan.Offset,.85*HalfWidth*Close);
        const double Elevation=Plan.Raise*Ratio*.6-Plan.Height*.34*(1.-Ratio);
        Goal=Clear(Top-Forward*Close+Right*Across+Up*Elevation);
    }
    // Aiming over a low wall frames the gun at the edge of the lens.
    // Bring the shoulder in while the runner reaches for the lip. The
    // hands leave the frame quickly once the pull begins.
    if(!Scoped && Hero.ReachView>0.f && Hero.LocalZoom>.05f)
    {
        const double Depth=(Top-Goal)|Forward;
        const double Edge=(Goal-Top)|Right;
        const double Room=FMath::Max(38.,.73*HalfWidth*Depth);
        if(Edge>Room)
        {
            const double Catch=FMath::SmoothStep(.06,.78,double(Hero.ReachView))*
                FMath::SmoothStep(.05,.77,double(Hero.LocalZoom));
            Goal=Clear(Goal-Right*(Edge-Room)*Catch);
        }
    }
    // A rail can move the soft cushion sideways by a metre during a
    // short zoom. Keep the current sight line while standing by a rail.
    // Moving off it restores the usual shoulder. Preserve all three sweeps.
    const FVector Planned=Top+Right*Plan.Offset+FVector(0.,0.,Plan.Raise)-Forward*Plan.Arm;
    const bool Zooming=Hero.LocalZoom>0.f && !Landing && !Folding && Hero.SlideProgress()<0.f &&
        Hero.ReachView<=0.f && Hero.RailView<=0.f && Hero.PullPose()<0.f;
    if(Zooming && Dt>0. && !Goal.Equals(Planned,.1))
    {
        const FVector Across=FVector::VectorPlaneProject(Planned-Prior,Forward);
        const double Recovery=FMath::Min(24.,.10*Hero.GetVelocity().Size2D());
        const FVector Target=Planned-Across+Across.GetClampedToMaxSize(Recovery*Dt);
        const FVector Shoulder=Target+Forward*Plan.Arm;
        const auto Probe=FCollisionShape::MakeSphere(14.f);
        if(Across.SizeSquared()<FMath::Square(36.) &&
           !Hero.GetWorld()->SweepTestByChannel(Top,Shoulder,FQuat::Identity,ECC_Camera,Probe,Q) &&
           !Hero.GetWorld()->SweepTestByChannel(Shoulder,Target,FQuat::Identity,ECC_Camera,Probe,Q) &&
           !Hero.GetWorld()->SweepTestByChannel(Top,Target,FQuat::Identity,ECC_Camera,Probe,Q) &&
           !Hero.ClipsWearer(Target,Look))
            Goal=Target;
    }
    // A deep tuck can move the shoulder beyond the soft correction
    // above. Do not chase the silhouette through a narrowing optic.
    // Keep the physical sweeps and the self-clipping test in Usable.
    OpenOptic=Hero.ScopeProgress()>0.f && !Folding && Hero.RailView<=0.f &&
        Hero.PullPose()<0.f && (Zooming || Goal.Equals(Planned,.1));
    if(Dt<=0. && Usable(Goal))return Goal;
    const FVector Move=(Goal-Prior).GetClampedToMaxSize(Step);
    const FVector Lead=Prior+Move;
    const FVector Drift=Dt>0. && !Goal.Equals(Lead,.01)?Clear(Lead):Goal;
    // Grazing the rim of a post can send the surface projection to the
    // far end of its plane. Try nearby unobstructed rays around the
    // previous shoulder before accepting a sudden lateral displacement.
    if(Dt>0. && FVector::DistSquared(Lead,Drift)>FMath::Square(24.))
    {
        const FVector Toward=FVector::DotProduct(Drift-Lead,Right)<0.?-Right:Right;
        const double Limit=FMath::Min((Lead-Drift).Size(),66.);
        for(double Radius:{6.,13.,23.,37.,54.})
        {
            if(Radius>=Limit)break;
            for(FVector D:{Up,Toward,-Toward,-Up,Forward,(Up+Toward)*.7071,(Up-Toward)*.7071})
            {
                const FVector Test=Clear(Lead+D*Radius);
                if((Test-Lead).SizeSquared()<=FMath::Square(Radius+3.) && Usable(Test))return Test;
            }
        }
    }
    if(Usable(Drift))return Drift;
    // The desired direction can pass through a raised arm or clip a
    // pillar as the performer turns. Look for a short detour before
    // switching shoulders. Progress toward the target breaks ties.
    if(Dt>0.)
    {
        // A changing pose or pitch can briefly push the reticle
        // through a backpack. Try a shorter move on the same side.
        if(FVector::DistSquared(Drift,Prior)>FMath::Square(4.))
        {
            for(double Part:{.54,.21})
            {
                const FVector Ease=Clear(FMath::Lerp(Prior,Drift,Part));
                if(Usable(Ease))return Ease;
            }
        }
        const double Bias=((Goal-Drift)|Right)>=0.?1.:-1.;
        for(double Radius:{5.,11.,20.,33.,49.,66.,91.})
        {
            for(FVector Dir:{Up,Right*Bias,-Up,-Right*Bias,-Forward,Forward,(Up+Right)*.7071,(Up-Right)*.7071,
                (Right-Up)*.7071,(-Up-Right)*.7071})
            {
                const FVector Test=Clear(Drift+Dir*Radius);
                if(Usable(Test))return Test;
            }
        }
        if(Usable(Goal))return Goal;
    }
    const FVector Eye=Goal;
    const double Depth=(Top-Eye)|Forward;
    // Backed into a corner. Use the *posed* silhouette to lower the
    // lens beside the head, preserving sight of both the rig and target.
    const double Side=(Eye-Top)|Right;
    const FVector Near=Top-Forward*FMath::Clamp(Depth+22.,62.,168.);
    for(double Drop:{0.,-16.,-34.,14.,32.,-52.})
    for(double Across:{FMath::Clamp(Side,-47.,47.),34.,-34.,47.,-47.,21.,-21.})
    {
        const FVector Test=Clear(Near+Right*Across+Up*Drop);
        if(Usable(Test))return Test;
    }
    // An aimed player can stand virtually flush against a wall. With
    // a 14 cm sphere there may be only 20-30 cm behind the pivot.
    // Slide along its face and look past the temple through a tangent
    // to the head, keeping the camera on the player's side of the wall.
    const FVector Back=Clear(Top-Forward*105.);
    for(double H:{-24.,-40.,-7.,11.,29.,-58.})
    for(double W:{25.,-25.,16.,-16.,39.,-39.})
    {
        const FVector Test=Clear(Back+Up*H+Right*W);
        if(Usable(Test))return Test;
    }
    // Sometimes the closest point on a wall is on the far side
    // of the shoulder. Exhaust the small neighbourhood around the
    // last clear ray before switching to that side.
    if(Dt>0. && (Quality<0. || FVector::DistSquared(Prior,Best)>FMath::Square(SoftLimit+11.)))
    {
        for(double Radius:{6.,13.,22.,33.})
        for(double H:{0.,1.,-1.})
        for(double W:{0.,1.,-1.})
        {
            if(H==0. && W==0.)continue;
            const FVector Offset=(Up*H+Right*W).GetSafeNormal()*Radius;
            const FVector Test=Clear(Prior+Offset);
            if(Usable(Test))return Test;
        }
    }
    // Usable can move Best even when it cannot accept a full view.
    // Retest the remaining travel after each set of closer candidates.
    auto NeedDetour=[&]()
    {
        return Dt>0. && !Scoped && FVector::DistSquared(Prior,Best)>FMath::Square(SoftLimit+19.);
    };
    // If a paw crosses the reticle, the best framed fallback can be on
    // the opposite shoulder. Keep a partial view of the rig while the
    // current side is still clear. Probe along the arm too. On landing,
    // the wall moves diagonally relative to the wearer's sight line.
    if(NeedDetour())
    {
        const double Budget=FMath::Clamp(SoftLimit+13.,19.,41.);
        const FVector Direction=(Best-Prior).GetSafeNormal();
        const FVector Bias=((Best-Prior)|Right)>=0.?Right:-Right;
        const FVector Elevation=((Best-Prior)|Up)>=0.?Up:-Up;
        for(double Reach:{Budget*.42,Budget})
        {
            for(FVector Along:{Direction,Forward,-Forward,Elevation,Bias,-Elevation,-Bias,
                (Forward+Elevation)*.7071,(Forward-Elevation)*.7071,
                (Forward+Bias)*.7071,(Forward-Bias)*.7071,
                (Elevation+Bias)*.7071,(Elevation-Bias)*.7071})
            {
                const FVector Ray=Clear(Prior+Along*Reach);
                if(FVector::DistSquared(Prior,Ray)>FMath::Square(Budget+3.))continue;
                if(Usable(Ray))return Ray;
            }
        }
    }
    // If the nearest clear ray still asks for a shoulder switch, walk
    // the chord back from it. A broad torso can momentarily leave the
    // framing samples on the far side of both the horizontal and vertical
    // search axes when the wearer reaches over a tall wall.
    if(NeedDetour())
    {
        const FVector Chord=Best-Prior;
        for(double W:{.38,.52,.65,.78,.26})
        {
            const FVector Ray=Clear(Prior+Chord*W);
            if(Usable(Ray))return Ray;
        }
    }
    return Best;
}

// Filter shoulder displacement relative to the current view. Turning the
// mouse or moving the pivot is immediate, even when rounding an obstruction.
FVector NightBoom::EaseContact(const ANightFighter& Hero,FRotator Look,const FNightView& Plan,
    FVector Previous,FVector Solved,double Dt,double ZoomChange,double Turn)
{
    if(Dt<=0.)return Solved;
    const bool Hip=Hero.LocalZoom==0.f && ZoomChange==0. && !Hero.UsingTool() &&
        Hero.RailView<=0.f && Hero.ReachView<=0.f;
    const double Lead=Hip?FMath::Clamp(Turn*.085/Dt,-18.,18.):0.;
    const bool Turning=FMath::Abs(Lead)>1. && FMath::Abs(Turn)<14.;
    if(!Turning && Previous.Equals(Solved,.22))return Solved;
    const FVector Top=Hero.GetMesh()->GetComponentLocation()+FVector(0,0,Plan.Height);
    const FVector Forward=Look.Vector();
    const FVector Delta=Solved-Previous;
    const double Inward=Delta|Forward;
    // A fast entry keeps the near plane ahead of a wall. Returning to full
    // length is deliberately slower to bridge small gaps in a row of posts.
    const double Zoom=FMath::SmoothStep(0.,2.5,ZoomChange/Dt);
    const double Speed=FMath::Lerp(10.5+9.*FMath::SmoothStep(1.,36.,Inward),55.,Zoom);
    // A wall behind the player must be cleared immediately. It should
    // not also accelerate the shoulder sideways or lift it over a jamb.
    const double Along=FMath::Max(Inward*(1.-FMath::Exp(-Speed*Dt)),Inward-7.);
    const FVector Across=Delta-Forward*Inward;
    // Follow the physical arm more closely when squeezed. A long
    // trailing offset has to be paid back in one frame at the next wall.
    const double Tight=1.-FMath::SmoothStep(.55,1.,((Top-Solved)|Forward)/FMath::Max(1.,Plan.Arm));
    const double Response=Hip?10.5+7.*Tight:Speed;
    const double Budget=Dt*255.;
    const FVector Drift=Across*(1.-FMath::Exp(-Response*Dt));
    const FVector Step=Hip?Drift.GetClampedToMaxSize(Budget):Drift;
    const FVector Wanted=Previous+Forward*Along+Step;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(ShoulderEase),false,&Hero);
    const FCollisionShape Room=FCollisionShape::MakeSphere(11.f);
    FVector Pivot=Top;
    if(Plan.Height<123. && (Hero.RailView>0.f || Hero.ReachView>0.f))
    {
        const double Duck=FMath::SmoothStep(0.,1.,double(Hero.RailView));
        const double Lift=(123.-Plan.Height)*FMath::SmoothStep(0.,.82,FMath::Max(double(Hero.ReachView),Duck));
        const FVector Raised=Top+FVector(0,0,Lift);
        if(!Hero.GetWorld()->SweepTestByChannel(Top,Raised,FQuat::Identity,ECC_Camera,Room,Query))
            Pivot=Raised;
    }
    auto Safe=[&](const FVector& To,FHitResult* Contact=nullptr)
    {
        FHitResult Hit;
        if(Hero.GetWorld()->SweepSingleByChannel(Hit,Pivot,To,FQuat::Identity,ECC_Camera,Room,Query))
        {
            // Only the outer edge of a grazing lens can enter the dithered
            // near-wall region. Keep the optical centre, roof and floor clear.
            if(Hit.bStartPenetrating || FMath::Abs(Hit.ImpactNormal.Z)>.72 ||
                FMath::Abs(Hit.ImpactNormal|Forward)>.72 ||
                Hero.GetWorld()->SweepTestByChannel(Pivot,To,FQuat::Identity,ECC_Camera,
                    FCollisionShape::MakeSphere(3.5f),Query))
            {
                if(Contact)*Contact=Hit;
                return false;
            }
        }
        return !Hero.ClipsWearer(To,Look);
    };
    // As the player turns, the outside end of the boom travels much
    // faster than the pivot. Look a fraction of a turn ahead and start
    // sliding away from a jamb before it cuts through the camera arm.
    // This never rotates the view. A quick reversal cancels the lead.
    if(Turning)
    {
        const FQuat Orbit(FVector::UpVector,FMath::DegreesToRadians(Lead));
        const FVector Ahead=Pivot+Orbit.RotateVector(Wanted-Pivot);
        FHitResult Wall;
        if(Hero.GetWorld()->SweepSingleByChannel(Wall,Pivot,Ahead,FQuat::Identity,ECC_Camera,Room,Query) &&
            !Wall.bStartPenetrating && Wall.Time>.18f)
        {
            const FVector Away=Orbit.UnrotateVector(Wall.Normal);
            const double Closing=(Wanted-Ahead)|Wall.Normal;
            const double Depth=((Wall.Location-Ahead)|Wall.Normal)+2.;
            const double RoomNeeded=FMath::Min(Closing,Depth)/FMath::Max(.4,double(Wall.Time));
            if(RoomNeeded>0.)
            {
                const double Push=FMath::Min(RoomNeeded*(1.-FMath::Exp(-17.*Dt)),470.*Dt);
                const FVector Offset=Step+FVector::VectorPlaneProject(Away,Forward)*Push;
                const double Limit=Budget+Dt*230.*FMath::SmoothStep(22.,76.,RoomNeeded);
                const FVector Early=Previous+Offset.GetClampedToMaxSize(Limit)+Forward*(Along+(Away|Forward)*Push);
                if(Safe(Early))return Early;
            }
        }
    }
    // While walking uphill, clear the lintel first. Taking a diagonal
    // shortcut can drive the sightline through the rising shoulder.
    // Leave pure vertical compression and player turns alone.
    const auto* Movement=Hero.GetCharacterMovement();
    if(Hip && !Turning && Tight>.5 && Across.Z<0. && Movement && Movement->IsMovingOnGround())
    {
        const FVector Floor=Movement->CurrentFloor.HitResult.ImpactNormal;
        const double Climb=-(Floor|Movement->Velocity.GetSafeNormal2D());
        const FVector Right=FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
        const double Lateral=FMath::Abs(Across|Right);
        if(Climb>.1 && Lateral>4.)
        {
            const FVector Down=Right^Forward;
            const double Fall=Across|Down;
            const double Ease=FMath::SmoothStep(4.,13.,Fall)*FMath::SmoothStep(4.,12.,Lateral);
            const FVector Sink=Down*FMath::Min(Fall,Budget*1.45);
            const FVector Low=Previous+Forward*Along+FMath::Lerp(Step,Sink,Ease);
            if(Ease>0. && Safe(Low))return Low;
        }
    }
    FHitResult Hit;
    if(Safe(Wanted,&Hit))return Wanted;
    // A paw can cross the filtered ray for a single frame. Stay
    // on this side of it while the two shoulders are still close.
    // Preserve the depth step, so the boom can keep retracting.
    if(Hip && !Hit.bBlockingHit && Tight>.5 && Across.SizeSquared()<FMath::Square(18.))
    {
        const FVector Base=Previous+Forward*Along;
        if(Safe(Base))return Base;
        const FVector Up=FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
        const FVector Right=FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
        for(FVector Direction:{Up,-Up,Right,-Right})
        {
            const FVector Near=Base+Direction*(Budget*1.35);
            if(Safe(Near))return Near;
        }
    }
    // At a grazing contact the path to Solved may run nearly parallel
    // to the wall. Clear its normal first. Safe still tests the full arm
    // and the animated wearer, even at the edge of the lens.
    if(Hip && FVector::DistSquared(Solved,Wanted)>FMath::Square(4.))
    {
        if(Hit.IsValidBlockingHit())
        {
            const double Gap=1.+((Hit.Location-Wanted)|Hit.Normal);
            const double Margin=FMath::Abs(Hit.Normal|Forward)<.72?6.:0.;
            const FVector Slide=Wanted+Hit.Normal*FMath::Max(1.,Gap-Margin);
            // A grazing wall normal can put the slide far across the
            // screen. Prefer a shorter step up or down the stairwell.
            if(Gap<28. && FVector::DistSquared(Previous,Slide)<FVector::DistSquared(Previous,Solved) &&
                Safe(Slide))
            {
                const FVector Up=FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
                if(FVector::VectorPlaneProject(Slide-Previous,Forward).Size()>2.*Budget)
                    for(double Sign:{-1.,1.})
                    {
                        const FVector Near=Wanted+Up*(Sign*Budget);
                        if(Safe(Near))return Near;
                    }
                // At speed a diagonal slide can overcorrect. Keep
                // only the component needed to skim the jamb.
                if(Turning && FVector::DistSquared(Slide,Wanted)>FMath::Square(2.*Budget))
                {
                    const FVector Skim=FMath::Lerp(Wanted,Slide,.65);
                    if(Safe(Skim))return Skim;
                }
                return Slide;
            }
        }
        // The straight path can cut a corner of the animated shoulder.
        // Try a short detour around it before giving up the entire offset.
        if(Across.SizeSquared()>FMath::Square(12.))
        {
            const FVector Side=(Forward^Across).GetSafeNormal();
            const double Radius=FMath::Min(6.,Budget*1.4);
            for(FVector Direction:{Forward,Side,-Side,-Forward})
            {
                const FVector Near=Wanted+Direction*Radius;
                if(FMath::Abs((Near-Previous)|Forward)<Dt*950. && Safe(Near))return Near;
            }
        }
    }
    // Keep as much of the filter as can fit on the near side of a corner.
    // Never trade a clipped fighter or a blind shot for a slower correction.
    FVector Best=Solved,Blocked=Wanted;
    for(int I=0;I<3 && FVector::DistSquared(Best,Blocked)>4.;++I)
    {
        const FVector Mid=(Best+Blocked)*.5;
        if(Safe(Mid))Best=Mid;
        else Blocked=Mid;
    }
    return Best;
}

// Follow the fall line only while the player is leaving the look stick
// alone. Move actual input pitch before movement replication, never the
// render view alone. Aiming down sights or firing inherits the current
// pitch immediately and disables the assist through the rest of the skid.
double ANightFighter::FollowSlide(FRotator Look,float Dt,bool Manual)
{
    const double PitchIn=FRotator::NormalizeAxis(Look.Pitch);
    const bool Sliding=SlideProgress()>=0.f;
    // With the hammer out, a sprint over a steep lip can already put
    // the runner below the frame before they tap crouch. Ease into just
    // enough of the descent to see the path. Leave weapon aim alone.
    const auto* Move=GetCharacterMovement();
    // The input frame of a slide already has crouch set even though
    // the movement component is still on the last sprint step.
    const bool Sprint=UsingTool() && Bursting() && (CanBurst() || Move->bWantsToCrouch);
    if(!Sliding && !Sprint)SlideManual=false;
    if(Manual || SlideManual || Gliding || IsValid(Ride))
    {
        SlideManual=Sliding || Sprint;
        SlideLook=0.;
        return PitchIn;
    }
    if(!Sliding && !Sprint && SlideLook==0.)return PitchIn;
    const double Rest=PitchIn+SlideLook;
    double Needed=0.;
    // Falling past the edge of a rock can leave the character without
    // a floor for a few frames. A jump still releases the camera.
    const bool Dropping=!Sliding && !Sprint && Move->IsFalling() && Move->Velocity.Z<=0.;
    const auto& Floor=Move->CurrentFloor.HitResult;
    bool OnSlope=Move->IsMovingOnGround() && Cast<UNightTile>(Floor.GetComponent());
    // The top of a boulder can be a walkable step halfway down a
    // descent. Keep the view on the terrain beyond it while crossing
    // the crest, without treating roofs or balconies as open ground.
    if(!OnSlope && SlideLook>0. && Move->IsMovingOnGround())
    {
        if(const auto* Island=Cast<ANightIsland>(Floor.GetActor()))
        {
            const int Panel=Island->Breakable(Floor);
            if(Island->Architecture.Panels.IsValidIndex(Panel))
            {
                const auto& Part=Island->Architecture.Panels[Panel];
                OnSlope=Part.Wild && Part.Type==ENightPart::Masonry;
            }
        }
    }
    if(Rest<32. && (Dropping || OnSlope))
    {
        // A single triangle can give a violent change of pitch. Use the
        // height difference across the boom and the first few metres of
        // the runout. The far end starts to recover before the landing.
        const FVector Here=Move->GetActorFeetLocation();
        const FVector Forward=FRotator(0.,Look.Yaw,0.).Vector();
        const FVector A=Here-Forward*270.,B=Here+Forward*420.;
        const double Drop=ANightIsland::Height(A.X,A.Y)-ANightIsland::Height(B.X,B.Y);
        const double Descent=FMath::RadiansToDegrees(FMath::Atan2(Drop,690.));
        // At the foot of a bank the character can reach level ground
        // well before the lens does. Keep looking down until the ground
        // under the trailing end of the boom has levelled out as well.
        const FVector C=Here-Forward*498.;
        const double Rise=ANightIsland::Height(C.X,C.Y)-ANightIsland::Height(Here.X,Here.Y);
        const double Rear=FMath::RadiansToDegrees(FMath::Atan2(Rise,498.));
        const double PathLook=(Descent+1.5+Rest)*FMath::SmoothStep(16.,39.,Descent);
        const double RearLook=(Rear-4.+Rest)*FMath::SmoothStep(10.,32.,Rear);
        if(Sliding)
            Needed=FMath::Max3(0.,PathLook,RearLook)*(1.-FMath::SmoothStep(6.,32.,Rest));
        else if(Sprint)
        {
            const double Run=FMath::SmoothStep(390.,632.,Move->Velocity|Forward);
            const double Bank=FMath::Max(Rear,Descent);
            Needed=Run*FMath::Clamp(Bank-15.+Rest,0.,17.)*
                FMath::SmoothStep(21.,34.,Bank)*(1.-FMath::SmoothStep(-3.,12.,Rest));
        }
        // A rock or a landing can end the skid halfway down a slope.
        // Avoid snapping up to the skyline while the camera still sits
        // high above the runner. Only retain part of the tilt we already
        // have. This cannot start a new adjustment or pull a gun down.
        else
            Needed=FMath::Clamp((Rear-3.+Rest)*FMath::SmoothStep(4.,16.,Rear),0.,SlideLook);
    }
    const double Step=FMath::Clamp(double(Dt),0.,.05);
    const double Rate=Needed>SlideLook?(Sliding?109.:57.):102.;
    const double Delta=(Needed-SlideLook)*(1.-FMath::Exp(-Step*(Sliding && Needed>SlideLook?9.:12.)));
    SlideLook+=FMath::Clamp(Delta,-Rate*Step,Rate*Step);
    if(SlideLook<.015)SlideLook=0.;
    return FMath::Clamp(Rest-SlideLook,-82.,72.);
}

double NightBoom::Chassis(const ANightFighter& Hero,FVector Top,FVector Arm,FRotator Look,const FNightView& Plan,
    double Ads,FVector& Shift,double& CabArm)
{
    // Predict the obstruction from the full arm before tucking the shoulder.
    TArray<FOverlapResult> Overlaps;
    if(!Hero.GetWorld()->OverlapMultiByObjectType(Overlaps,Top,FQuat::Identity,
        FCollisionObjectQueryParams(ECC_WorldDynamic),FCollisionShape::MakeSphere(float(FMath::Max(400.,Arm.Size())+380.)),
        FCollisionQueryParams(SCENE_QUERY_STAT(ChassisView),false,&Hero)))return 0.;
    const FVector Back=-Look.Vector().GetSafeNormal2D();
    double CabSpace=400.,Nearest=340.;
    for(const auto& Found:Overlaps)
    {
        const auto* Box=Cast<UBoxComponent>(Found.GetComponent());
        if(!Box || !Cast<ANightBuggy>(Found.GetActor()))continue;
        const auto& T=Box->GetComponentTransform();
        const FVector Size=Box->GetUnscaledBoxExtent();
        const FVector A=T.InverseTransformPosition(Top),B=T.InverseTransformVector(Arm);
        for(int J=0;J<=8;++J)
        {
            const FVector D=((A+B*(J*.125)).GetAbs()-Size).ComponentMax(FVector::ZeroVector);
            Nearest=FMath::Min(Nearest,D.Size());
        }
        // Use the plane of the near door to round the arc before a sweep
        // can snag the roof. The usual hard sphere still guards every ray.
        const FVector Center=Hero.GetActorLocation();
        const FVector Point=T.InverseTransformPosition(Center);
        const FVector Delta=T.TransformVector(Point-Point.BoundToBox(-Size,Size));
        const double Weight=1.-FMath::SmoothStep(99.,164.,FMath::Abs(Delta.Z));
        const double Gap=Delta.Size2D();
        const double Facing=FMath::Max(0.,-(Back|Delta.GetSafeNormal2D()));
        const double Allowed=FMath::Max(67.,Gap-19.);
        const double D=FMath::Sqrt(1.+Facing*Facing*(FMath::Max(1.,FMath::Square(370./Allowed))-1.));
        CabSpace=FMath::Min(CabSpace,FMath::Lerp(370.,370./D,Weight));
    }
    const double Cab=1.-FMath::SmoothStep(143.,340.,Nearest);
    if(Cab<=0.)return 0.;
    // A low camera should lift over the roof line before it swings back.
    const double Horizon=FMath::SmoothStep(-26.,-4.,FRotator::NormalizeAxis(Look.Pitch));
    const bool LowMask=Hero.Body && Hero.Body->Rig && (Hero.Body->Rig->IsOctopus() || Hero.Body->Rig->IsHound() || Hero.Body->Rig->IsRay());
    const double Wide=FMath::Lerp(349.,282.,Ads);
    CabArm=FMath::Lerp(Wide,FMath::Min(Wide,CabSpace),Horizon);
    const double RiseMin=LowMask?40.:FMath::Clamp(Plan.Height-68.,49.,65.);
    const double FocusHeight=!LowMask?RiseMin:Hero.Body->Rig->IsOctopus()?26.:Hero.Body->Rig->IsRay()?28.:34.;
    const double Clear=FMath::Lerp(RiseMin,FocusHeight,Ads)+FMath::SmoothStep(118.,335.,CabArm)*FMath::Lerp(46.,LowMask?35.:16.,Ads);
    Shift=FMath::Lerp(Shift,FVector(0.,0.,Clear),Cab);
    Shift.Z+=Cab*(1.-Cab)*104.;
    return Cab;
}
