#pragma once
#include "NightView.h"
#include "Performer.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

namespace NightBoom
{
FVector Dolly(const ANightFighter& Hero,FRotator Look,const FNightView& Plan,FVector Prior,FVector Goal,double Dt);
FVector KeepFrame(const ANightFighter& Hero,FRotator Look,const FNightView& Plan,FVector Eye);
FVector EaseContact(const ANightFighter& Hero,FRotator Look,const FNightView& Plan,
    FVector Previous,FVector Solved,double Dt,double ZoomChange,double Turn);
double Chassis(const ANightFighter& Hero,FVector Top,FVector Arm,FRotator Look,const FNightView& Plan,
    double Ads,FVector& Shift,double& CabArm);

struct FLimits
{
    double Across=39.,Arm=120.,Sight=39.;
    int Steps=17;
    double Height=233.,Start=667.,Width=1.43,Radius=119.,Distance=295.,MaxRise=0.;
    bool Adaptive=true;
    double Inside=49.,Center=1.17,Sink=11.;
};

// For a short, wide rig the weapon origin may sit a good way above its
// mass. On the stairs an octopus also tips the mantle back and down.
// Bound the correction using the supporting plane, never the vertical
// bounce of the animated mesh, so a stationary camera stays put.
inline double Silhouette(const ANightFighter& Hero,FRotator Look)
{
    const auto* Rig=Hero.Body?Hero.Body->Rig.Get():nullptr;
    if(!Rig)return 0.;
    if(Rig->IsRay())return 26.;
    if(Rig->IsCrawler())return 41.;
    if(!Rig->IsOctopus())return 0.;
    const auto* Movement=Hero.GetCharacterMovement();
    const auto& Floor=Movement->CurrentFloor;
    const FVector Normal=Floor.IsWalkableFloor()?FVector(Floor.HitResult.ImpactNormal):FVector::UpVector;
    const FVector Heading=FRotator(0,Look.Yaw,0).Vector();
    double Grade=-(Normal|Heading);
    // A capsule changes floor normal in a single step at the lip of a
    // ramp. Measure the rise across the trailing arms instead. The last
    // metre of tread eases the camera onto the landing with the wearer.
    if(Floor.IsWalkableFloor() && Hero.GetMesh())
    {
        const FVector Heel=Hero.GetMesh()->GetComponentLocation();
        auto Surface=[&](FVector P,double& Z)
        {
            FHitResult Hit;
            if(!Hero.GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,28.),P-FVector(0,0,94.),
                FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(ShoulderGrade),false,&Hero))
                || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.69)return false;
            Z=Hit.ImpactPoint.Z;
            return true;
        };
        double Front=0.,Rear=0.;
        constexpr double Base=82.;
        if(Surface(Heel,Front) && Surface(Heel-Heading*Base,Rear) && FMath::Abs(Front-Rear)<Base*.93)
            Grade=(Front-Rear)/FMath::Sqrt(Base*Base+FMath::Square(Front-Rear));
    }
    return 22.+53.*FMath::SmoothStep(.055,.487,Grade);
}

inline double SlideWeight(double Phase)
{
    return FMath::SmoothStep(0.,.155,Phase)*(1.-FMath::SmoothStep(.75,1.,Phase));
}

inline FVector Position(const ANightFighter& Hero,FRotator R,const FNightView& Plan,const FLimits& Limit={},double Ads=0.)
{
    FVector Top=Hero.GetActorLocation()+FVector(0,0,Plan.Height-Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    if(Hero.GetMesh())Top=Hero.GetMesh()->GetComponentLocation()+FVector(0,0,Plan.Height);
    const double Duck=Limit.Adaptive?FMath::SmoothStep(0.,1.,double(Hero.RailView)):0.;
    const double Short=Limit.Adaptive?FMath::Max(0.,123.-Plan.Height)*FMath::SmoothStep(0.,.82,FMath::Max(double(Hero.ReachView),Duck)):0.;
    Top.Z+=Short;
    const FVector Right=FRotationMatrix(R).GetUnitAxis(EAxis::Y);
    // The hard limit keeps the camera inside collision. A single ray at a
    // door jamb can lose several metres of boom in one frame. Integrate the
    // available travel over increasingly generous clearances instead. All
    // samples can only shorten the hard result, including an initial overlap.
    // This is a function of pose and scene alone so the server uses the same
    // aim ray on a shot as the player does when framing it.
    FCollisionQueryParams Q(SCENE_QUERY_STAT(Shoulder),false,&Hero);
    auto Reach=[&](const FVector& From,const FVector& Step,double Margin,int Count)
    {
        auto Test=[&](double Radius)
        {
            FHitResult Wall;
            if(!Hero.GetWorld()->SweepSingleByChannel(Wall,From,From+Step,FQuat::Identity,ECC_Camera,
                FCollisionShape::MakeSphere(float(Radius)),Q))return 1.;
            return Wall.bStartPenetrating?0.:double(Wall.Time);
        };
        const double Widest=Test(Margin);
        if(Widest>=1.)return 1.;
        const double Hard=Test(14.);
        if(Hard<=0.)return 0.;
        double Total=Hard+Widest;
        for(int I=1;I<Count-1;++I)
            Total+=Test(FMath::Lerp(14.,Margin,double(I)/double(Count-1)));
        return FMath::Min(Hard,Total/Count);
    };
    // Keep the wingtip below the crosshair on a banked slide. The
    // lowered capsule can bring the whole arm of the boom almost level
    // with the ground. Retain the standing clearance over the slope.
    const double Bank=Limit.Adaptive && Hero.UsingTool() && Hero.Body && Hero.Body->Rig && Hero.Body->Rig->IsRay()?
        FMath::SmoothStep(0.,26.,FNightView::Eye(Hero.Body->Rig.Get(),0.f)-Plan.Height)*(1.-Ads):0.;
    const FVector Across=Right*Plan.Offset+FVector(0,0,Plan.Raise+Bank*42.);
    // Tuck the shoulder up over a broad silhouette when the space at its
    // side narrows. Do this around the actor before backing up. Sliding the
    // endpoint alone would allow a diagonal to cut through a door frame.
    // Ease back out of tree cover over the same few metres on a
    // downhill run as on level ground, even at full slide speed.
    const double Phase=Hero.SlideProgress();
    const double Skid=Limit.Adaptive&&Phase>=0.?SlideWeight(Phase):0.;
    bool OnIsland=false;
    double Tuck=0.,Brush=0.,Ledge=0.;
    if(Limit.Height>0. && !Hero.Gliding)
    {
        const auto* State=Hero.GetWorld()->GetGameState<ANightState>();
        if(State && IsValid(State->Island))
        {
            OnIsland=true;
            // The rear of the boom is still high after the slide ends.
            // As the player runs downhill keep measuring the trunk above
            // the wearer, otherwise it disappears in one or two ticks.
            const double Downslope=Limit.Adaptive && Hero.UsingTool()?
                FMath::SmoothStep(0.,18.,-FRotator::NormalizeAxis(R.Pitch))*(1.-FMath::SmoothStep(0.,.34,Ads)):0.;
            const double Space=State->Island->CameraSpace(Top+FVector(0.,0.,29.),Right,Plan.Offset,Plan.Arm,Brush,Ledge,
                FMath::Max3(Skid,Downslope,Limit.Adaptive?double(Hero.SlideView):0.));
            // Unfolding a tucked shoulder as the scope closes can move the
            // sight from above a rail to the opposite side of the wearer.
            // Retain the cover correction through zoom in both directions.
            // Blend back to the moving boom while reaching for or
            // crossing the lip. Its landing path anticipates the drop.
            const double Traverse=Hero.Gun==NightRules::Sniper && !Hero.UsingTool()?
                FMath::Max(double(Hero.ReachView),Duck):1.;
            Tuck=(1.-FMath::SmoothStep(.46*Limit.Start,Limit.Start,Space))*
                (1.-FMath::SmoothStep(27.,65.,FMath::Abs(FRotator::NormalizeAxis(R.Pitch))))*
                (1.-Traverse*FMath::SmoothStep(0.,.95,Ads));
        }
    }
    // A nearby building can be entirely in front of us. Keep the
    // ordinary firing line until the actual shoulder path needs room.
    // The eye still has all three hard sweeps below, including the
    // diagonal. Keep the traversal solver in charge during a climb.
    const double NearbyWall=Tuck;
    const double Combat=Limit.Adaptive && !Hero.Gliding && !Hero.UsingTool()?
        1.-FMath::SmoothStep(0.,.6,FMath::Max(double(Hero.ReachView),Duck)):0.;
    if(Combat>0. && Tuck>0.)
    {
        const FVector Arm=Across-R.Vector()*Plan.Arm;
        const double Side=Reach(Top,Across,44.,5);
        const double Back=Reach(Top,Arm,55.,6);
        const double Pressure=1.-FMath::SmoothStep(.18,1.,FMath::Min(Side,Back));
        Tuck*=1.-Combat*(1.-Pressure);
    }
    // Keep the same shoulder as we cross the rail. The distance
    // measured at eye level can grow and shrink by a storey here.
    const double Wall=Tuck;
    if(Limit.Adaptive)
    {
        const double Leaf=Brush*(1.-FMath::SmoothStep(.08,.79,Ads))*
            (1.-FMath::SmoothStep(31.,61.,FMath::Abs(FRotator::NormalizeAxis(R.Pitch))));
        Tuck=FMath::Max3(Tuck,Duck,Leaf);
    }
    // A short corgi on stairs needs less upward travel than a tall knight.
    // A little travel past centre puts the raised hammer on the right.
    const double Cap=Limit.MaxRise>0. ? Limit.MaxRise : 53.+22.*FMath::SmoothStep(90.,132.,Plan.Height);
    // Clear the shield or coil early on the way up. The parabolic lift
    // vanishes at either end of the boom's travel.
    const bool Long=Limit.Adaptive && Hero.Body && Hero.Body->Rig && Hero.Body->Rig->IsSerpent();
    // When the boom passes over a trunk the camera sits directly
    // behind the player. Clear the standing silhouette throughout the
    // crouch release, even while the paws are still in the skid pose.
    double Stand=0.,Seated=0.;
    if(Limit.Adaptive && Brush>0. && Hero.Body && Hero.Body->Rig)
    {
        const double Upright=FNightView::Eye(Hero.Body->Rig.Get(),0.f);
        const double Room=FMath::Max(0.,Upright-Plan.Height);
        Stand=Brush*(Room+FMath::Clamp(.20*Upright,23.,29.));
        // Crouch can outlast the slide timer, particularly on a direct
        // impact. Return the arm to standing length as the wearer rises.
        if(Hero.UsingTool())Seated=FMath::SmoothStep(.015,.217,Room/Upright);
    }
    const double Rise=FMath::Clamp(Limit.Height-Plan.Height,0.,Cap+(Long?38.:0.)+Stand);
    // A wing can cross the sightline halfway between shoulder and
    // overhead, especially with a hammer carried on the opposite side.
    const bool Wings=Limit.Adaptive && Hero.Body && Hero.Body->Rig && Hero.Body->Rig->IsRay();
    // A long ear can cross the centre of the view just as the camera
    // returns from a tree. Give it more room on the shoulder arc only.
    const bool Ears=Limit.Adaptive && Brush>0. && Hero.Body && Hero.Body->Rig && Hero.Body->Rig->IsHound();
    const double Bow=Wings?139.:88.+(Ears?34.*FMath::SmoothStep(0.,.21,Brush):0.);
    const double ShoulderRise=Tuck*Rise+(Limit.Adaptive?Bow*Tuck*(1.-Tuck):0.);
    // Give tall heads a little more room under a low ceiling when
    // looking level. Blend it out as the player aims up or down.
    const double Angle=FMath::Abs(FRotator::NormalizeAxis(R.Pitch));
    const double Settle=Limit.Adaptive?11.*FMath::SmoothStep(.57,1.,Tuck)*FMath::SmoothStep(100.,133.,Plan.Height)
        *(1.-FMath::SmoothStep(8.,18.,Angle)):0.;
    const double Extra=Limit.Adaptive?Limit.Width-1.30:0.;
    // At a doorway a full shoulder offset catches on the jamb while the
    // character passes through the centre. Use the space above the body,
    // relax the soft buffer and leave the full hard sphere in place.
    const double Door=Limit.Adaptive && Limit.Inside<119. && Hero.UsingTool()?
        FMath::SmoothStep(.53,.985,Tuck)*(1.-FMath::SmoothStep(.01,.69,FMath::Max(double(Hero.ReachView),Duck)))*
        (1.-FMath::SmoothStep(2.,17.,FRotator::NormalizeAxis(R.Pitch))):0.;
    // Use the extra lateral clearance only near built walls. A tree
    // alone must not shift the aim line on a passing slide.
    const double Hall=Wall*Door*(1.-Skid)*(1.-FMath::SmoothStep(.01,.20,Ads));
    const double Center=FMath::Lerp(Limit.Center,(Ears || Long)?1.35:1.17,Hall);
    const double Fold=FMath::Lerp(Limit.Width-Extra*(1.-FMath::SmoothStep(.58,.975,Tuck)),Center,Door);
    const double Width=FMath::Lerp(Fold,.62,Combat*Wall);
    // A floating or low-slung head can sit well below the high point
    // of its shell. Spend less vertical clearance inside a stairwell.
    const bool Low=Door>0. && Hero.Body && Hero.Body->Rig &&
        (Hero.Body->Rig->IsHover() || Hero.Body->Rig->IsOctopus() || Hero.Body->Rig->IsCrawler());
    const double Sink=Limit.Sink+(Low?(Hero.Body->Rig->IsOctopus()?0.:22.):0.);
    const double Lower=FMath::Max(0.,FMath::Min(Sink,ShoulderRise+Settle-39.))*Door;
    // While climbing we are pushing a capsule toward the wall. The
    // broad camera probe starts inside that wall even though the camera
    // is going the other way. Narrow the cushion in this pose. Every
    // segment retains its hard sweep, including the corner over the rail.
    const double LookUp=Hero.UsingTool()?FMath::SmoothStep(4.,20.,FRotator::NormalizeAxis(R.Pitch))*.82:0.;
    const double Closer=Limit.Adaptive?FMath::Max3(LookUp,.575*Duck,FMath::SmoothStep(.05,1.,double(Hero.ReachView)))*
        FMath::SmoothStep(.07,.93,Tuck):0.;
    // The capsule crosses a lintel feet-first. Follow the chest as
    // it clears the lip, then spring back up as the feet touch down.
    // This keeps the camera below low beams on the far side.
    const double LandingRoom=Limit.Adaptive?31.*FMath::SmoothStep(.01,.41,1.-double(Hero.RailView)):0.;
    FVector Shift=Across*((1.-Width*Tuck)*(1.-.86*Closer)*(1.-FMath::SmoothStep(.35,1.,Duck)))+
        FVector(0,0,FMath::Lerp(ShoulderRise+Settle-Lower,126.+LandingRoom-Plan.Height-Short,Duck));
    // Pass under the branches with clearance above the head but leave
    // the lower half of a seated pose in frame. The wall tuck still
    // wins inside a building.
    const double Foliage=FMath::SmoothStep(.005,.77,Brush)*(1.-FMath::Max(Wall,Duck));
    const double LowCover=FMath::Max(Skid,Seated)*Foliage;
    // Rising out of the crouch beside a tree should not pull the lens
    // straight into the wearer's back. Retain the distance, but clear
    // their head before lowering the shoulder. Never widen weapon aim.
    const double Walking=Hero.UsingTool() && Limit.Adaptive && !Hero.Gliding?
        (1.-FMath::SmoothStep(0.,.34,Ads))*(1.-FMath::SmoothStep(-1.,14.,FRotator::NormalizeAxis(R.Pitch))):0.;
    const double Grove=FMath::Max(LowCover,Walking*Foliage*(1.-.56*Ledge));
    const double RunArm=FMath::Lerp(Plan.Arm,FMath::Max(Plan.Arm,391.),Grove);
    Shift.Z=FMath::Lerp(Shift.Z,FMath::Min(Shift.Z,RunArm*.232),LowCover);
    // A tilted mantle reaches high into the path of a tucked sightline.
    // Leave space for the crown as the wearer drops over a steep edge.
    const double Down=FMath::SmoothStep(11.,26.,-FRotator::NormalizeAxis(R.Pitch));
    if(Down>0. && Hero.Body && Hero.Body->Rig)
    {
        const double Crown=Hero.Body->Rig->IsOctopus()?32.:0.;
        // Keep a vertical reserve while passing a trunk. At this angle
        // the view can cross the hammer on the very last tucked frame.
        // Start the lift before the shoulder reaches the centreline.
        // Match its end height and both end slopes so it settles in place.
        const double Lead=Foliage+.75*Foliage*(1.-Foliage);
        Shift.Z+=Down*FMath::Max(Crown*Grove,Walking*Lead*38.);
    }
    double CabArm=0.;
    const double Cab=Limit.Adaptive && !Hero.Gliding?
        Chassis(Hero,Top,Across-R.Vector()*Plan.Arm,R,Plan,Ads,Shift,CabArm):0.;
    const double Open=OnIsland && Limit.Adaptive?
        (1.-FMath::SmoothStep(.09,.74,Tuck))*(1.-FMath::SmoothStep(.03,.78,Ads))*
        (1.-FMath::SmoothStep(2.,26.,FRotator::NormalizeAxis(R.Pitch))):0.;
    // On a cross-slope the ground under a broad shoulder can be
    // half a metre higher than it is at the player's feet. Give the
    // pivot clearance before backing away, or every soft sweep which
    // starts under the bank rejects the entire boom at once.
    if(Open>.001)
    {
        const FVector Over=Top+Shift;
        // The vertical gap has to contain a sphere, even when the
        // surface under the shoulder is steeper than under the boots.
        const double Gap=75.+Skid*FMath::SmoothStep(16.,36.,-FRotator::NormalizeAxis(R.Pitch))*24.;
        const double Shortage=ANightIsland::Height(Over.X,Over.Y)+Gap-Over.Z;
        Shift.Z+=Open*FMath::Clamp(Shortage,0.,78.);
    }
    // A tree can touch the outside of the character's 38 cm capsule
    // without intersecting either line of sight. Starting a 39 cm soft
    // sweep there used to take 1/5 of the shoulder and then 1/6 of the
    // arm away instantly, even when backing away from the tree. Keep
    // both sweeps that start at the player inside that capsule. Retain
    // the broad probes at the pivot and the interior corner treatment.
    const double SkinRadius=FMath::Max(14.,Hero.GetCapsuleComponent()->GetScaledCapsuleRadius()-1.5);
    auto FromBody=[&](double Margin)
    {
        // The ceiling above a narrow landing can touch a 39 cm soft
        // probe several frames before it reaches the physical camera.
        // Taper the extra clearance along with the lateral offset.
        const double Interior=Limit.Adaptive?22.:Margin;
        return FMath::Lerp(FMath::Min(SkinRadius,Margin),Interior,Tuck);
    };
    const FVector Pivot=Top+Shift*Reach(Top,Shift,FromBody(Limit.Across),5);
    // A tree only folds the shoulder in. Keep enough distance to see
    // the boots below the lowered pose. Walls, doors and the physical
    // sweep can all still shorten the arm normally.
    // Leave room below the mantle as the trailing arms spread out.
    // This is the requested length. The sweeps can still fold it back.
    const double Spread=Door*Walking*(Low && Hero.Body->Rig->IsOctopus()?40.:23.*FMath::SmoothStep(112.,141.,Plan.Height))
        +(Long?32.*Walking*Foliage*Ledge:0.);
    const double Length=FMath::Lerp(RunArm,FMath::Min(Limit.Distance+Spread,Plan.Arm),Tuck*(1.-Grove));
    const double Mounted=FMath::Lerp(Length,FMath::Max(Length,380.),Closer);
    FVector Back=-R.Vector()*FMath::Lerp(FMath::Lerp(Mounted,CabArm,Cab),FMath::Min(Mounted,247.),Duck);
    Back.Z=FMath::Lerp(Back.Z,FMath::Clamp(Back.Z,-16.,1.),Duck);
    const double Cushion=FMath::Lerp(FMath::Lerp(FMath::Clamp(Plan.Height*.95,42.,Limit.Arm),Limit.Radius,Tuck),Low?(Hero.Body->Rig->IsOctopus()?49.:41.):Limit.Inside,Door);
    // The trunk may be directly ahead when the character comes to
    // rest against it. The hard sweep still covers the whole arm, but
    // keep its extra cushion inside the radius of the player here.
    const double Trunk=Limit.Adaptive?FMath::SmoothStep(.06,.51,Brush)*(1.-FMath::Max(Wall,Duck))*(1.-Ads):0.;
    const double Buffer=FMath::Lerp(Cushion,FMath::Min(55.,Cushion*.60),Open);
    // A metre-wide cushion catches the opposite jamb and collapses
    // the camera even when the entire lens is clear. Tighten it indoors.
    const double Guarded=FMath::Lerp(Buffer,FMath::Min(Buffer,42.),Combat*NearbyWall);
    const double Shell=FMath::Lerp(FMath::Lerp(Guarded,FMath::Min(SkinRadius,Guarded),Trunk),18.,Cab);
    // A downward look can run almost parallel to a hillside. In that
    // case a few centimetres of crouch can remove metres of boom in a
    // single frame. Follow rising land behind the shoulder, then sweep
    // the adjusted arm normally. A wall or a branch still stops it.
    if(Open>.001)
    {
        // The sphere sweeps normal to the ground. Its required vertical
        // clearance grows as the camera runs parallel to a steep bank.
        // Spread the extra clearance through the crouch. A step in the
        // closest probe's gap is amplified when projected to the lens.
        const double ExtraGap=Skid*.342*Shell*FMath::SmoothStep(14.,48.,-FRotator::NormalizeAxis(R.Pitch));
        double Lift=0.;
        for(double Part:{.38,.72,1.})
        {
            const FVector Sample=Pivot+Back*Part;
            const double Below=Sample.Z-ANightIsland::Height(Sample.X,Sample.Y);
            Lift=FMath::Max(Lift,(Shell+17.+ExtraGap-Below)/Part);
        }
        // As we run into a drop, the rear of the orbit is still up on
        // the approach. Let the arm arc over it before it can collapse.
        const double Arc=.16+.215*(1.-FMath::SmoothStep(19.,45.,FMath::Abs(FRotator::NormalizeAxis(R.Pitch))));
        // Blend the rising probe into the maximum lift across a short
        // band. Outside it this is exactly min(Lift, CapLift). At the
        // boundary both the value and the first derivative agree.
        const double CapLift=Length*Arc;
        const double Band=FMath::Min(32.,CapLift);
        const double Ease=FMath::Max(0.,Band-FMath::Abs(CapLift-Lift));
        Back.Z+=Open*(FMath::Min(Lift,CapLift)-Skid*Ease*Ease/(4.*FMath::Max(1.,Band)));
    }
    // Interpolate the distances, not the probe sizes. A run of
    // overlapping sweeps can all clear a jamb on the same tick.
    // Ease out past pillars at the start of the approach. As the
    // body rises alongside a wall, stay inside the capsule instead.
    const double Margin=FMath::Lerp(27.,SkinRadius,FMath::SmoothStep(.05,.8,double(Hero.ReachView))*(1.-Duck));
    const double Tight=Closer>0.?Reach(Pivot,Back,Margin,11):0.;
    const double Boom=Closer>=1.?Tight:FMath::Lerp(Reach(Pivot,Back,Shell,Limit.Steps),Tight,Closer);
    const FVector CameraGoal=Pivot+Back*Boom;
    // Allow the shoulder to tuck behind the character when the corner
    // sits between the wearer's face and an otherwise clear camera.
    // A grazing ledge can catch a soft probe and pull the camera
    // forward as the body rises. Keep the 14 cm hard sweep, taper
    // extra room near foliage and leave headroom for a raised coil.
    const double Cliff=Long?0.:Walking*Ledge*Foliage;
    const double Sight=FMath::Lerp(FMath::Lerp(FromBody(Limit.Sight),23.,Cliff),15.,Cab);
    const FVector Vertical=FRotationMatrix(R).GetUnitAxis(EAxis::Z);
    const FVector Entry=Top+(CameraGoal-Top)*Reach(Top,CameraGoal-Top,Sight,6);
    // A back wall or the lintel above a stair can cut most of the arm
    // off. Try a second path below it, keeping the full physical camera
    // sweep on the shoulder, arm and resulting line of sight.
    const bool Hover=Hero.Body && Hero.Body->Rig && Hero.Body->Rig->IsHover();
    FVector Original=Entry;
    const double Under=Hall*(1.-FMath::SmoothStep(122.,201.,(Top-Original)|R.Vector()));
    if(Under>.001)
    {
        const FVector Bottom=Right*(Right|Shift)+Vertical*(Hover?-12.:(Low || Wings)?0.:14.);
        const FVector Shoulder=Top+Bottom*Reach(Top,Bottom,16.,3);
        const FVector Tail=-R.Vector()*178.;
        const FVector Far=Shoulder+Tail*Reach(Shoulder,Tail,16.,5);
        const double Extend=Under*FMath::SmoothStep(4.,38.,(Original-Far)|R.Vector());
        if(Extend>.001)
        {
            const FVector To=FMath::Lerp(Original,Far,Extend)-Top;
            Original=Top+To*Reach(Top,To,16.,4);
        }
    }
    // A low ridge can rise behind the wearer as they step off it.
    // Keep the head and torso framed through the shortened orbit. Both
    // the vertical correction and the final sightline are swept below.
    // Long tails and low shells still need the lower edge of the frame
    // at steep angles. Keep the normal sight clearance above the head.
    const double Keep=Long ? 1. : Ears ? .54 : (Low && Hero.Body->Rig->IsCrawler() ? .43*Door : 0.);
    const double Ridge=Walking*Ledge*(1.-LowCover)*(1.-Duck)*(1.-Down*(1.-Keep));
    if(FMath::Max(Door,Ridge)<=.001)return Original;
    // On a short boom the bottom of the frame can lie above a short
    // wearer's head. Drop the lens in image space only when the boom
    // actually shortens. Sweep both paths from their safe endpoints.
    const double Focus=.75*Silhouette(Hero,R)+(Hover?48.*Hall:0.);
    const double Depth=(Top-Original)|R.Vector();
    const double Above=(Original-Top)|Vertical;
    const double Safe=FMath::Max(57.,.408*Depth);
    const double Correction=FMath::Max(Above-Safe,Focus>0.?Above+Focus-FMath::Max(49.,.36*Depth):0.);
    const double Lintel=Door*FMath::Clamp(Correction,0.,Focus>0.?76.:43.)*
        FMath::SmoothStep(Focus>0.?48.:80.,Focus>0.?78.:122.,Depth);
    const double Shore=Ridge*FMath::Clamp(Above-FMath::Max(65.,.214*Depth),0.,56.)*
        FMath::SmoothStep(68.,128.,Depth);
    const double Follow=FMath::Clamp(Above+Focus-FMath::Max(23.,.26*Depth),0.,98.);
    const double Deep=Hall*(1.-FMath::SmoothStep(106.,208.,Depth));
    const double Drop=(1.-Cab)*FMath::Max(FMath::Lerp(Lintel,Follow,Deep),Shore);
    const double Guard=FMath::Lerp(Focus>0.?18.:FMath::Lerp(SkinRadius,FMath::Max(27.,Sight),Ridge),14.,Deep);
    auto SlideLens=[&](const FVector& Move)
    {
        if(Move.SizeSquared()<.0001)return Original;
        const FVector Shifted=Original+Move*Reach(Original,Move,Guard,3);
        return Top+(Shifted-Top)*Reach(Top,Shifted-Top,Guard,3);
    };
    const FVector Target=SlideLens(-Vertical*Drop);
    if(Hall<.001 || Hero.Gliding || !Hero.ClipsWearer(Target,R))return Target;
    // If the weapon or the crown intersects the centre ray, follow
    // the rail upward just far enough to clear the posed surface.
    for(double Raise=6.;Raise<Drop+61.;Raise+=6.)
    {
        const FVector Higher=SlideLens(Vertical*(Raise-Drop));
        if(!Hero.ClipsWearer(Higher,R))return Higher;
    }
    if(Under>.001)
    {
        // A flat ceiling can touch the rear of the boom, leaving no
        // room to raise the lens in place. Retract while lifting.
        for(int Step=1;Step<=6;++Step)
        {
            const double T=.16*Step;
            const FVector Arc=FMath::Lerp(Target,Entry,T)+Vertical*(48.*T*(1.-T))-Top;
            const FVector CloserView=Top+Arc*Reach(Top,Arc,16.,3);
            if(!Hero.ClipsWearer(CloserView,R))return CloserView;
        }
    }
    return Target;
}
}
