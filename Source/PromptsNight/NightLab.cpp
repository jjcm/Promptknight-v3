#include "NightCanvas.h"
#include "NightRangePlate.h"
#include "NightPilot.h"
#include "NightTravelLab.h"
#include "NightFracture.h"
#include "NightAnimator.h"
#include "NightBook.h"
#include "NightStage.h"
#include "Performer.h"

namespace Ink
{
// Perspective targets for the lab only. The surface and the rehearsed
// tool pose are both measured in the performer's own coordinates.
void FUI::StrikePlane()
{
    if(!P.Stage || !P.Stage->Hero || !P.MalletTarget || P.Zones || P.Joints)return;
    const auto Input=FNightDrive::Rehearsal(P.StudioTime,0,FNightDrive::MalletPractice+P.MalletTarget);
    if(!Input.ToolPoint.IsSet())return;
    const FVector N(Input.ToolNormal),Aim(Input.ToolPoint.GetValue());
    const FVector Across=(N^FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    const FVector Up=(Across^N).GetSafeNormal();
    UPerformer* Viewers[]={P.Stage->Hero.Get(),P.Stage->Twin.Get()};
    const bool Dual=P.TwoUp && UWardrobe::HasPair(P.StudioKey) && Viewers[1];
    const bool Full=P.FullStage;
    const double Bottom=Full?Y1-86:752.;
    for(int I=0;I<(Dual?2:1);++I)
    {
        const auto* Model=Viewers[I];
        if(!Model->Rig || Model->PropId()!=FNightSwing::VisualId)continue;
        const auto& Pose=Model->CurrentPose();
        const FVector Tip=FVector(Pose.Prop)+FVector(Pose.PropRotation.GetAxisZ())*((65.+Pose.Mechanism.X)*Pose.PropScale);
        const auto Local=Pose.PropRotation.UnrotateVector(Input.ToolNormal);
        const double Size=Pose.PropScale*(20.8*FMath::Abs(Local.X)+12.25*FMath::Sqrt(Local.Y*Local.Y+Local.Z*Local.Z));
        const double Dist=Input.ToolDepth-(Tip|N);
        const double Clearance=Dist-Size;
        const FVector End=Tip+N*Dist;
#if !UE_BUILD_SHIPPING
        if(P.CleanPlate)
        {
            auto Screen=[&](FVector Location)
            {
                Point Pixel(-1.,-1.);
                P.ProjectWorldLocationToScreen(Model->GetComponentTransform().TransformPosition(Location),Pixel,true);
                return (Pixel-Base)/S;
            };
            FNightRangePlate::Session().Sample(Model->Rig->Id,P.MalletTarget,P.StudioTime,Input.Stroke,
                Input.Swing,Clearance,Aim,Across,Up,Tip,End,FVector(Pose.Prop),Screen);
            continue;
        }
#endif
        const bool Touch=FMath::Abs(Clearance)<=.5;
        const bool Hit=Touch && FMath::Abs(Input.Swing-FNightSwing::Impact)<.058;
        const C Tone=Hit?Lime:Touch?Sun:Sea;
        auto Project=[&](FVector Where,Point& Pos)
        {
            const auto World=Model->GetComponentTransform().TransformPosition(Where);
            Point Pixel;
            if(!P.ProjectWorldLocationToScreen(World,Pixel,true))return false;
            Pos=(Pixel-Base)/S;
            return Pos.X>(Full?L+14:376) && Pos.X<(Full?R-14:1478) &&
                Pos.Y>(Full?Y0+42:153) && Pos.Y<Bottom;
        };
        auto Stroke=[&](FVector A,FVector B,double Width,C Color)
        {
            Point From,To;
            if(Project(A,From) && Project(B,To))Line(From,To,Width,Color);
        };
        // Corner brackets show the plane without covering the grip.
        for(double X:{-1.,1.})for(double Y:{-1.,1.})
        {
            const FVector Corner=Aim+(Across*X+Up*Y)*41.;
            Stroke(Corner,Corner-Across*(X*13.),2.4,Tint(Tone,.82));
            Stroke(Corner,Corner-Up*(Y*13.),2.4,Tint(Tone,.82));
            Stroke(Corner-Across*(X*13.),Corner-Across*(X*41.),1.,Tint(Tone,.25));
            Stroke(Corner-Up*(Y*13.),Corner-Up*(Y*41.),1.,Tint(Tone,.25));
        }
        constexpr int Segments=48;
        auto Rim=[&](int Index)
        {
            const double A=Index*2.*UE_DOUBLE_PI/Segments;
            return Aim+(Across*FMath::Cos(A)+Up*FMath::Sin(A))*(Hit?25.:19.);
        };
        for(int K=0;K<Segments;++K)
            Stroke(Rim(K),Rim(K+1),Hit?2.6:1.6,Tint(Tone,Hit?.92f:.66f));
        Point Center;
        if(Project(Aim,Center))
        {
            Disk(Center.X,Center.Y,5,Tint(Night,.84));
            Disk(Center.X,Center.Y,2.7,Tone);
        }
        TArray<FVector> Trail;
        if(Model->JointTrail(-2,TEXT("swing"),P.StudioTime,12.f,Trail))
        {
            for(int Step=1;Step<Trail.Num();++Step)
            {
                const float Power=1.f-float(Step-1)/Trail.Num();
                Stroke(Trail[Step-1],Trail[Step],Power*3.4+.55,Tint(Sun,.78f*Power*Power));
            }
        }
        if(Touch)
        {
            Stroke(Aim,End,1.6,Tint(Tone,.78));
            Point Mark;
            if(Project(End,Mark))
            {
                Arc(Mark.X,Mark.Y,8.,Tint(Night,.75),0,1,5.);
                Arc(Mark.X,Mark.Y,8.,Tone,0,1,2.7);
            }
        }
        const double X=Full?(Dual?(I?1172.:428.):800.):Dual?(I?1192.:660.):926.;
        const double Y=Full?Y1-(P.Showreel?98.:145.):710.;
        FString Status;
        if(Hit)Status=TEXT("Impact");
        else if(Touch)Status=TEXT("Contact");
        else if(Clearance<0.)Status=FString::Printf(TEXT("%.1f cm inside"),-Clearance);
        else Status=FString::Printf(TEXT("%.1f cm clear"),Clearance);
        const FString Surface=FNightDrive::MalletLabel(P.MalletTarget);
        const FString Label=Dual && !Full?(I?TEXT("Meshy   /   "):TEXT("Trellis.2   /   "))+Surface:Surface;
        const double W=FMath::Max(244.,Measure(Label,17,Bold).X+Measure(Status,17,Bold).X+70.);
        Box(X-W*.5,Y-17,W,34,Tint(Night,.89),12);
        Disk(X-W*.5+16,Y,4,Tone);
        Text(Label,X-W*.5+30,Y,17,Paper,Bold);
        Text(Status,X+W*.5-15,Y,17,Clearance<-.5?Red:Tone,Bold,Right);
    }
}

void FUI::Studio()
{
    auto* Hero=P.Stage?P.Stage->Hero.Get():nullptr;
    if(!Hero || !Hero->Rig)return;
    const auto& Rig=*Hero->Rig;
    const bool Pair=P.TwoUp && UWardrobe::HasPair(P.StudioKey);
    const bool Meshy=Rig.Id.EndsWith(TEXT("_meshy"));
    const int Trip=NightTravelLab::Kind(*P.StudioClip);
    const bool Mallet=P.StudioClip==TEXT("swing");
    const bool Broken=P.StudioClip==TEXT("fracture");
    auto TargetButton=[&](double X,double Y)
    {
        Tap(TEXT("surface"),X,Y-20,288,41);
        Box(X,Y-20,288,41,Hot(TEXT("surface"))?Hue(0x445683):Tint(Night,.82),9);
        Key(TEXT("V"),X+23,Y,29,26);
        Text(FNightDrive::MalletLabel(P.MalletTarget),X+52,Y,19,Lime,Bold,Left,165);
        Text(FString::Printf(TEXT("%d / %d"),P.MalletTarget+1,FNightDrive::MalletTargets),X+265,Y,17,Soft,Bold,Right);
    };
    if(Mallet)StrikePlane();
    P.NearestJoint=NAME_None;
    if(P.Joints && !P.Zones)Skeleton();
    auto ShowArea=[&](const FNightRig& Actor,double X,double Y,bool Dual)
    {
        const auto& Scale=Actor.Balance;
        const bool External=Actor.Id.EndsWith(TEXT("_meshy"));
        const double W=Dual?438.:497.;
        const double LeftOf=X-W*.5;
        Box(LeftOf,Y,W,97,Tint(Night,.9),15);
        Text(External?TEXT("MESHY 7.5"):TEXT("TRELLIS.2"),LeftOf+18,Y+23,21,External?Lilac:Paper,Tall);
        Text(TEXT("Avg. target area   /   Damage taken"),LeftOf+W-17,Y+23,16,Soft,Bold,Right,W-144);
        auto Stat=[&](double U,const TCHAR* Name,float Cm,float Amount,C Tone)
        {
            Disk(U+5,Y+64,6.5,Tone);
            Text(Name,U+20,Y+52,18,Tone,Bold);
            Text(FString::Printf(TEXT("%.3f m²"),Cm*.0001f),U+20,Y+76,17,Paper,Normal);
            Text(FString::Printf(TEXT("%.2f×"),Amount),U+W*.5-39,Y+64,37,Tone,Tall,Right,74);
        };
        Rect(X-.6,Y+43,1.2,42,Tint(Soft,.36));
        Stat(LeftOf+19,TEXT("Body"),Scale.BodyArea,Scale.Body,Sea);
        Stat(X+19,TEXT("Critical"),Scale.HeadArea,Scale.Critical,Lime);
    };
    auto Zones=[&](double CenterX,double HalfGap,double Y)
    {
        if(Pair && P.Stage->Twin && P.Stage->Twin->Rig)
        {
            ShowArea(Rig,CenterX-HalfGap,Y,true);
            ShowArea(*P.Stage->Twin->Rig,CenterX+HalfGap,Y,true);
        }
        else ShowArea(Rig,CenterX,Y,false);
    };
    auto Toggle=[&](double X,double Y)
    {
        const double JointX=P.FullStage?X-133.:587.;
        Tap(TEXT("joints"),JointX,Y,121,43);
        Box(JointX,Y,121,43,P.Joints?Lime:Hot(TEXT("joints"))?Hue(0x43508f):Tint(Night,.78),10);
        Key(TEXT("J"),JointX+23,Y+22,26,26);
        Text(TEXT("Joints"),JointX+45,Y+22,18,P.Joints?Night:Paper,Bold);
        Tap(TEXT("zones"),X,Y,118,43);
        Box(X,Y,118,43,P.Zones?Lime:Hot(TEXT("zones"))?Hue(0x43508f):Tint(Night,.78),10);
        Key(TEXT("H"),X+23,Y+22,26,26);
        Text(TEXT("Zones"),X+45,Y+22,18,P.Zones?Night:Paper,Bold);
    };
    auto Probe=[&](double Top,double Bottom,double Near,double Far)
    {
        if(P.Showreel || !P.Zones || ReadOnly || P.Modal!=ENightPopup::None)return;
        const auto& Arm=NightRules::Gun(P.InspectGun);
        if(!P.FullStage)
        {
            Text(TEXT("Hover to test a shot"),578,864,17,Paper,Bold,Center);
            const C Tone=Hue(Arm.Color);
            Box(723,843,383,43,Tint(Night,.84),10);
            Tap(TEXT("probe_prev"),723,843,62,43);
            Tap(TEXT("probe_next"),1044,843,62,43);
            Key(TEXT("Q"),747,865,27,26);
            Key(TEXT("E"),1081,865,27,26);
            Sign(Prev,773,865,Hot(TEXT("probe_prev"))?18:14,Tone);
            Sign(Next,1057,865,Hot(TEXT("probe_next"))?18:14,Tone);
            Pic(TEXT("gear")+FString::FromInt(P.InspectGun),792,843,86,43);
            Text(FString::Printf(TEXT("%s   ·   %.1f"),Arm.Class,Arm.Damage),892,864,18,Tone,Bold,Left,140);
            Text(Arm.Pellets>1?TEXT("One pellet   ·   No falloff"):TEXT("One shot   ·   No falloff"),1304,864,17,Soft,Normal,Center,337);
        }
        if(M.X<Near || M.X>Far || M.Y<Top || M.Y>Bottom || P.MouseHold ||
            H.Target(H.Mouse)!=TEXT("rotate"))return;
        FVector Origin,Direction;
        Canvas.Deproject(H.Mouse,Origin,Direction);
        if(!Direction.Normalize())return;
        FNightContact Hit;
        Hit.Distance=40000.;
        UPerformer* Struck=nullptr;
        auto Visit=[&](UPerformer* Actor)
        {
            if(Actor && Actor->TraceBody(Origin,Direction,Hit))Struck=Actor;
        };
        Visit(Hero);
        if(Pair)Visit(P.Stage->Twin);
        if(!Struck)return;
        const auto& TargetRig=*Struck->Rig;
        const float Scale=TargetRig.Balance.Damage(Hit.Critical);
        const float HitDamage=Arm.Impact(Scale);
        // Place the label outboard of the selected performer. The cursor can
        // move across the face without covering the point under inspection.
        const double X=M.X,Y=M.Y;
        const C Dye=Hit.Critical?Lime:Sea;
        const bool RightSide=Pair?Struck!=Hero:X>(Near+Far)*.5;
        const bool SendRight=(RightSide && X<Far-251) || X<Near+251;
        const double A=SendRight?X+52:X-252;
        const double V=FMath::Clamp(Y-99,Top+6,Bottom-86);
        const double SignX=SendRight?1.:-1.;
        const Point Start(X+SignX*10,Y-7),End(SendRight?A:A+200,V+39);
        Line(Start,End,4.1,Tint(Night,.91));
        Line(Start,End,1.9,Dye);
        Disk(X,Y,13,Tint(Night,.68));
        Arc(X,Y,11,Dye,0,1,2.5);
        Disk(X,Y,3.2,Paper);
        Box(A-1,V-1,202,80,Dye,13);
        Box(A,V,200,78,Night,12);
        Text(Hit.Critical?TEXT("CRITICAL"):TEXT("BODY"),A+13,V+21,23,Dye,Tall);
        Text(Arm.Pellets>1?TEXT("PER PELLET"):FString(Arm.Class).ToUpper(),A+13,V+52,17,Soft,Tall,Left,88);
        Text(FString::Printf(TEXT("%.1f"),HitDamage),A+185,V+36,46,Dye,Tall,Right,92);
#if !UE_BUILD_SHIPPING
        static const bool Report=FParse::Param(FCommandLine::Get(),TEXT("NightProbe"));
        if(Report)UE_LOG(LogTemp,Display,TEXT("Inspect hit %s %s %s %.3f"),*TargetRig.Id,Arm.Class,
            Hit.Critical?TEXT("head"):TEXT("body"),HitDamage);
#endif
    };
    auto Lenses=[&](double X,double Y)
    {
        const TCHAR* Hands=P.StudioClip==TEXT("glide") && P.LabGlider?TEXT("Harness"):(Rig.IsHound() || Rig.IsCrawler() || Rig.IsRay() || Rig.SideMount())?TEXT("Mount"):TEXT("Grip");
        const TCHAR* Feet=Rig.IsSerpent()?TEXT("Tail"):Rig.IsHover()?TEXT("Bank"):Rig.IsOctopus()?TEXT("Arms"):Rig.IsRay()?TEXT("Wings"):Rig.IsHound()?TEXT("Paws"):TEXT("Steps");
        const TCHAR* Labels[]={TEXT("Full"),TEXT("Face"),Hands,Feet};
        Key(TEXT("G"),X,Y,31,28);
        for(int I=0;I<4;++I)
        {
            const double LeftX=X+26.+I*91.;
            const FString Tag=FString::Printf(TEXT("lens.%d"),I);
            const bool Selected=P.StudioLens==I;
            Tap(Tag,LeftX,Y-17,86,34);
            Box(LeftX,Y-17,86,34,Selected?Sea:Hot(Tag)?Blue:Tint(Night,.74),8);
            Text(Labels[I],LeftX+43,Y,17,Selected?Night:Paper,Bold,Center);
        }
    };
    if(P.FullStage)
    {
        Tap(TEXT("rotate"),L,Y0,R-L,Y1-Y0);
        const double Header=Y0+59;
        Pic(TEXT("Brand"),44,Header-31,64,62);
        Text(P.LabTitle(P.StudioKey).ToUpper(),124,Header-9,42,Paper,Tall,Left,405);
        Text(FString::Printf(TEXT("%d bones   /   %d clips"),Rig.Names.Num(),Rig.Tracks.Num()),
             125,Header+25,17,Soft,Bold);
        FString Label=P.StudioClip.Replace(TEXT("_"),TEXT(" ")).ToUpper();
        if(Label==TEXT("DRIVE"))Label=TEXT("GAMEPLAY TEST");
        else if(Label==TEXT("DOWN"))Label=TEXT("KNOCKOUT");
        else if(Label==TEXT("WIN"))Label=TEXT("VICTORY");
        else if(Label==TEXT("LEFT"))Label=TEXT("STRAFE LEFT");
        else if(Label==TEXT("RIGHT"))Label=TEXT("STRAFE RIGHT");
        else if(Label==TEXT("RELOAD"))Label=TEXT("RELOAD RIFLE");
        if(P.StudioClip==TEXT("swing"))Label=TEXT("TIDEBREAKER");
        if(Broken)Label=TEXT("ELIMINATION");
        if(Trip>=0)Label=FString(NightTravelLab::Label(Trip)).ToUpper();
        const auto* Take=Rig.Find(FName(*P.StudioClip));
        if(Take && Take->Weapon>=0)
            Pic(TEXT("gear")+FString::FromInt(Take->Weapon),122,Header+39,92,46);
        Text(Label,Take && Take->Weapon>=0?229:125,Header+63,26,Lime,Tall,Left,342);
        if(!P.Showreel)
        {
            if(Mallet)TargetButton(45,Y1-114);
            Toggle(1194,Header-22);
            if(!Pair && !P.Zones)Lenses(619,Header);
            Tap(TEXT("fullstage"),1330,Header-26,221,52);
            Box(1330,Header-26,221,52,Hot(TEXT("fullstage"))?Blue:Tint(Night,.66),13);
            Key(TEXT("F"),1363,Header);
            Text(TEXT("Show controls"),1394,Header,19);
        }
        else
        {
            Text(TEXT("MOTION LAB"),1546,Header-9,29,Paper,Tall,Right);
            Text(TEXT("Sabin    /    Unreal Engine"),1546,Header+21,18,Soft,Normal,Right);
        }
        auto Signature=[&](double X,bool External)
        {
            const C Mark=External?Lilac:Sea;
            FString Platform=External?TEXT("MESHY 7.5"):TEXT("TRELLIS.2");
            double Y=Y1-(P.Showreel?42:92);
            double Width=Measure(Platform,25,Tall).X+48.;
            Cut(X-Width*.5,Y-20,Width,41,Mark,7.,6.);
            Text(Platform,X,Y,25,Night,Tall,Center);
        };
        if(P.Zones)Zones(800,372,Y1-(P.Showreel?128:180));
        else if(Pair){Signature(428,false);Signature(1172,true);}
        else Signature(800,Meshy);
        const float Total=Broken?NightFracture::Duration:Trip>=0?NightTravelLab::Duration(Trip):Take?Take->Duration:12.f;
        const float Progress=FMath::Clamp(P.StudioTime/Total,0.f,1.f);
        if(!P.Showreel)
        {
            const double Y=Y1-43;
            Small(TEXT("pause"),P.Frozen?Play:Pause,79,Y,47,true);
            Small(TEXT("restart"),Replay,139,Y,43);
            Rect(190,Y-2,1124,4,Tint(Paper,.32));
            Rect(190,Y-2,1124*Progress,4,Lime);
            Disk(190+1124*Progress,Y,Hot(TEXT("scrub"))?11.:8.,Paper);
            Tap(TEXT("scrub"),190,Y-20,1124,40);
            Text(FString::Printf(TEXT("%.2f   /   %.2f"),P.StudioTime,Total),1550,Y,21,Paper,Bold,Right);
            Probe(Header+31,Y1-190,L+22,R-22);
        }
        return;
    }
    Fade(L,Y0,495-L,Y1-Y0,Hue(0x0a102f,.76),Hue(0x0e1436,0),true);
    Tap(TEXT("rotate"),376,91,1108,661);
    const double A=46,W=310;
    Text(TEXT("MOTION LAB"),A,152,59,Paper,Tall);
    Small(TEXT("prev"),Prev,A+20,218,40);
    Small(TEXT("next"),Next,A+W-20,218,40);
    Text(P.LabTitle(P.StudioKey),A+.5*W,218,29,Paper,Bold,Center,W-93);
    auto GroupTab=[&](int I,const TCHAR* Name)
    {
        const double X=A+I*(W+6)/4.;
        FString Tag=FString::Printf(TEXT("group.%d"),I);
        bool On=I==P.StudioGroup;
        double TabW=(W-18)/4.;
        Tap(Tag,X,264,TabW,43);
        Cut(X,264,TabW,43,On?Lime:Hot(Tag)?Hue(0x43508f):Tint(Night,.78),6,4);
        Text(Name,X+.5*TabW,285,21,On?Night:Paper,Tall,Center,TabW-7);
    };
    GroupTab(0,TEXT("MOVE"));GroupTab(1,TEXT("GEAR"));GroupTab(2,TEXT("ACTS"));GroupTab(3,TEXT("TRAVEL"));
    Box(A-2,316,W+4,433,Tint(Night,.82),13);
    auto Entry=[&](int Row,FString Key,FString Name)
    {
        FString Tag=TEXT("clip.")+Key;
        const bool Travel=P.StudioGroup==3;
        const double Y=Travel?338.+Row*33.:343.+Row*(P.StudioGroup==2?34.4:38.);
        const double Half=Travel?15.75:P.StudioGroup==2?16.5:18.;
        bool On=P.StudioClip==Key;
        if(On && P.Frozen && Key==TEXT("swing"))
            for(int I=0;I<7;++I)if(FMath::Abs(P.StudioTime-FNightDrive::MalletMark(I))<.008f)On=false;
        auto* Clip=Rig.Find(FName(*Key));
        const int Style=NightTravelLab::Kind(*Key);
        bool CanPlay=Style>=0 || Clip || Key==TEXT("fracture") || Key==TEXT("drive") || (Key==TEXT("swing") && !Rig.Swing.Takes.IsEmpty());
        if(CanPlay)Tap(Tag,A+6,Y-Half,W-12,Half*2);
        if(On || Hot(Tag))Box(A+6,Y-Half,W-12,Half*2,On?Tint(Sea,.17):Tint(Paper,.09),7);
        if(On)Sign(P.Frozen?Pause:Play,A+25,Y,17,Sea);
        else Disk(A+25,Y,2.55,CanPlay?Soft:Tint(Soft,.33));
        Text(Name,A+47,Y,20,On?Sea:CanPlay?Paper:Tint(Soft,.45),On?Bold:Normal,Left,W-129);
        if(CanPlay)
        {
            FString Duration=FString::Printf(TEXT("%.2fs"),Key==TEXT("fracture")?NightFracture::Duration:Style>=0?NightTravelLab::Duration(Style):Clip?Clip->Duration:12.f);
            Text(Duration,A+W-18,Y,16,On?Sea:Soft,Normal,Right);
        }
    };
    if(P.StudioGroup==0)
    {
        Entry(0,TEXT("idle"),TEXT("Idle"));
        Entry(1,TEXT("walk"),TEXT("Walk"));
        Entry(2,TEXT("run"),TEXT("Run"));
        Entry(3,TEXT("sprint"),TEXT("Sprint"));
        Entry(4,TEXT("start"),TEXT("Start"));
        Entry(5,TEXT("stop"),TEXT("Stop"));
        Entry(6,TEXT("left"),TEXT("Strafe left"));
        Entry(7,TEXT("right"),TEXT("Strafe right"));
        Entry(8,TEXT("reverse"),TEXT("Back up"));
        Entry(9,TEXT("turn"),TEXT("Turn"));
        Entry(10,TEXT("crouch_walk"),TEXT("Crouch walk"));
    }
    if(P.StudioGroup==2)
    {
        Entry(0,TEXT("jump"),TEXT("Jump"));
        Entry(1,TEXT("glide"),TEXT("Glide"));
        Entry(2,TEXT("fall"),TEXT("Fall"));
        Entry(3,TEXT("landing"),TEXT("Land"));
        Entry(4,TEXT("crouch"),TEXT("Crouch"));
        Entry(5,TEXT("hit"),TEXT("Hit reaction"));
        Entry(6,TEXT("heal"),TEXT("Heal"));
        Entry(7,TEXT("swap"),TEXT("Swap weapon"));
        Entry(8,TEXT("down"),TEXT("Knockout"));
        Entry(9,TEXT("fracture"),TEXT("Elimination"));
        Entry(10,TEXT("win"),TEXT("Victory"));
        Entry(11,TEXT("drive"),TEXT("Gameplay test"));
    }
    if(P.StudioGroup==3)
    {
        for(int I=NightTravelLab::Slide;I<=NightTravelLab::Recovery;++I)
            Entry(I-NightTravelLab::Slide,NightTravelLab::Key(I),NightTravelLab::Label(I));
        Rect(A+19,557,W-38,1,Tint(Paper,.18));
        Text(TEXT("SLIDE LOADOUT"),A+17,584,21,Sea,Tall);
        Text(TEXT("1 – 5    /    X"),A+W-18,584,17,Soft,Normal,Right);
        for(int I=0;I<6;++I)
        {
            const bool Tool=I==5;
            const bool Chosen=Tool?Trip==NightTravelLab::Hammer:Trip==NightTravelLab::Slide && I==P.StudioGun;
            const FString Id=FString::FromInt(I);
            const FString Tag=Tool?FString(TEXT("skidtool")):TEXT("gun.")+Id;
            const double X=A+11+48.5*I;
            Tap(Tag,X,607,45.5,51);
            const C Color=Tool?Sea:Hue(NightRules::Gun(I).Color);
            Box(X,607,45.5,51,Chosen?Color:Hot(Tag)?Tint(Paper,.25):Tint(Paper,.09),8);
            if(Tool)HammerGlyph(*this,X+22,632,33.);
            else Pic(NightRules::WeaponIcon(I,P.StudioTier),X+.25,621,45,22.5);
            if(Chosen)Rect(X+6,653,33.5,3,Night);
        }
        if(Trip>=0)
        {
            for(int CueIndex=0;CueIndex<3;++CueIndex)
            {
                const double X=A+12.+96.5*CueIndex;
                const float Mark=NightTravelLab::Mark(Trip,CueIndex);
                const FString Tag=TEXT("tripmark.")+FString::FromInt(CueIndex);
                const bool Here=P.Frozen && FMath::Abs(P.StudioTime-Mark)<.008f;
                Tap(Tag,X,678,92,54);
                Box(X,678,92,54,Here?Tint(Sea,.21):Hot(Tag)?Tint(Paper,.17):Tint(Paper,.06),8);
                Text(NightTravelLab::Event(Trip,CueIndex),X+46,694,17,Here?Sea:Paper,Bold,Center,86);
                Text(FString::Printf(TEXT("%.2fs"),Mark),X+46,716,16,Here?Sea:Soft,Normal,Center);
            }
        }
        else Text(TEXT("Choose a motion to inspect"),A+W*.5,704,18,Soft,Normal,Center);
    }
    if(P.StudioGroup==1)
    {
        const bool Hammer=P.StudioClip==TEXT("swing");
        const int Gun=P.StudioGun;
        const bool HasHammer=!Rig.Swing.Takes.IsEmpty();
        for(int I=0;I<6;++I)
        {
            const bool Tool=I==5;
            const bool Chosen=Tool?Hammer:!Hammer && Gun==I;
            const FString Id=FString::FromInt(I);
            const FString Tag=Tool?FString(TEXT("mallet")):TEXT("gun.")+Id;
            const double X=A+11+48.5*I;
            if(!Tool || HasHammer)Tap(Tag,X,331,45.5,54);
            const C Color=Tool?Sea:Hue(NightRules::Gun(I).Color);
            const C Trim=Tool || !P.StudioTier?Color:Hue(NightRules::TierColor(P.StudioTier));
            if(Chosen)Box(X-1,330,47.5,56,Trim,9);
            Box(X,331,45.5,54,Chosen?Hue(0x2b355c):Hot(Tag)?Tint(Paper,.25):Tint(Paper,.09),8);
            if(Tool)HammerGlyph(*this,X+22,358,33.);
            else Pic(NightRules::WeaponIcon(I,P.StudioTier),X+.25,346,45,22.5);
            if(Chosen)Rect(X+6,380,33.5,3,Trim);
        }
        if(Hammer)
        {
            Text(TEXT("Tidebreaker"),A+17,411,23,Sea);
            Text(TEXT("MELEE"),A+W-19,411,22,Paper,Tall,Right);
            Entry(3,TEXT("swing"),TEXT("Full take"));
            const TCHAR* Marks[]={TEXT("First wind-up"),TEXT("First impact"),TEXT("First recovery"),
                TEXT("Second wind-up"),TEXT("Second impact"),TEXT("Second recovery"),TEXT("Running impact")};
            for(int I=0;I<UE_ARRAY_COUNT(Marks);++I)
            {
                const FString Tag=TEXT("strike.")+FString::FromInt(I);
                const float At=FNightDrive::MalletMark(I);
                const bool Here=P.Frozen && FMath::Abs(P.StudioTime-At)<.008f;
                const bool Impact=I%3==1 || I==6;
                const double Y=343+(I+4)*38.;
                Tap(Tag,A+6,Y-18,W-12,36);
                if(Here || Hot(Tag))Box(A+6,Y-18,W-12,36,Here?Tint(Sea,.17):Tint(Paper,.09),7);
                if(Here)Sign(Pause,A+25,Y,16,Sea);
                else Disk(A+25,Y,Impact?3.7:2.5,Impact?Sun:Soft);
                Text(Marks[I],A+47,Y,19,Here?Sea:Paper,Here?Bold:Normal,Left,W-125);
                Text(FString::Printf(TEXT("%.2fs"),At),A+W-18,Y,16,Here?Sea:Soft,Normal,Right);
            }
        }
        else
        {
            const FString K=NightRules::GunKey(Gun);
            const auto& Gear=NightRules::Gun(Gun);
            Text(Gear.Name,A+17,411,23,Hue(P.StudioTier?NightRules::TierColor(P.StudioTier):Gear.Color));
            Text(FString(Gear.Class).ToUpper(),A+W-19,411,22,Paper,Tall,Right);
            Entry(3,K,TEXT("Full take"));
            Entry(4,TEXT("ready_")+K,TEXT("Ready"));
            Entry(5,TEXT("carry_")+K,TEXT("Run with weapon"));
            Entry(6,TEXT("aim_")+K,TEXT("Aim"));
            Entry(7,TEXT("fire_")+K,TEXT("Fire"));
            Entry(8,Gun==2?TEXT("reload"):TEXT("reload_")+K,TEXT("Reload"));
            Entry(9,TEXT("drive"),TEXT("Gameplay test"));
            Entry(10,TEXT("swing"),TEXT("Tidebreaker swing"));

            Box(A-2,760,W+4,80,Tint(Night,.89),13);
            Text(TEXT("FINISH"),A+14,780,21,Soft,Tall);
            Text(FString(NightRules::Rarity(P.StudioTier)).ToUpper(),A+W-14,780,22,
                 Hue(NightRules::TierColor(P.StudioTier)),Tall,Right);
            for(int I=0;I<=NightRules::MaxTier;++I)
            {
                const FString Tag=FString::Printf(TEXT("finish.%d"),I);
                const C TintOfTier=Hue(NightRules::TierColor(I));
                const bool On=I==P.StudioTier;
                const double X=A+12.+58.*I;
                Tap(Tag,X-2.,797.,56.,37.);
                if(On || Hot(Tag))Cut(X-2.,797.,56.,34.,On?Paper:Tint(Paper,.47),4,5);
                Cut(X,799.,52.,30.,TintOfTier,4,4);
                const double Total=I*7.+4.;
                for(int Pip=0;Pip<=I;++Pip)
                    Cut(X+26.-Total*.5+Pip*7.,808.,4.5,12.,On?Night:Tint(Night,.69),1,1);
                if(On)Rect(X+11.,834.,30.,2.,Paper);
            }
        }

    }

    if(UWardrobe::HasPair(P.StudioKey))
    {
        auto Mode=[&](FString Tag,FString Label,int I,bool Active)
        {
            double X=730+137*I;
            Tap(Tag,X,106,133,42);
            Box(X,106,133,42,Active?Paper:Hot(Tag)?Hue(0x49537b):Tint(Night,.77),10);
            Text(Label,X+66.5,127,20,Active?Night:Paper,Bold,Center);
        };
        Mode(TEXT("local"),TEXT("Local"),0,!Pair && !Meshy);
        Mode(TEXT("meshy"),TEXT("Meshy"),1,!Pair && Meshy);
        Mode(TEXT("compare"),TEXT("Compare"),2,Pair);
        if(Pair && !P.Zones && !(Mallet && P.MalletTarget && !P.Joints))
        {
            Pill(TEXT("TRELLIS.2"),606,714,Night,Sea);
            Pill(TEXT("MESHY"),1145,714,Night,Lilac);
        }
    }
    const auto Cast=P.LabCast();
    const FString Catalog=TEXT("catalog");
    Tap(Catalog,1393,168,164,44);
    Box(1393,168,164,44,Hot(Catalog)?Paper:Tint(Night,.86),11);
    Sign(List,1420,190,21,Hot(Catalog)?Night:Sea);
    Text(TEXT("ALL SKINS"),1441,190,22,Hot(Catalog)?Night:Paper,Tall);
    const int Count=FMath::Min(7,Cast.Num());
    const int Slot=FMath::Max(0,Cast.Find(P.StudioKey));
    const int Start=FMath::Clamp(Slot-Count/2,0,Cast.Num()-Count);
    const double Size=Count>6?53.:67.;
    const double Advance=Count>6?64.:Count>5?75.:89.;
    for(int I=0;I<Count;++I)
    {
        const auto& Id=Cast[I+Start];
        Portrait(Id,1522-Size*.5,234+I*Advance,Size,Id==P.StudioKey,TEXT("star.")+Id);
    }
    if(Cast.Num()>Count)
        Text(FString::Printf(TEXT("%d / %d"),Slot+1,Cast.Num()),1452,715,15,Soft,Bold,Center);
    Small(TEXT("resetcam"),Replay,1522,Count>6?716:691,46);
    Tap(TEXT("fullstage"),379,104,195,46);
    Box(379,104,195,46,Hot(TEXT("fullstage"))?Hue(0x43508f):Tint(Night,.64),11);
    Key(TEXT("F"),405,127,29,27);
    Text(TEXT("Hide controls"),431,127,18,Paper,Bold,Left,132);
    auto View=[&](const TCHAR* Name,const TCHAR* Label,int J,float Angle)
    {
        bool Look=FMath::Abs(FMath::FindDeltaAngleDegrees(Angle,P.Orbit))<2.f;
        double X=1209+J*80.;
        Tap(Name,X,105,75,43);
        Box(X,105,75,43,Hot(Name)?Tint(Paper,.25):Tint(Night,.56),10);
        Text(Label,X+37.5,126,17,Look?Lime:Paper,Bold,Center);
    };
    View(TEXT("front"),TEXT("Front"),0,0);
    View(TEXT("side"),TEXT("Side"),1,90);
    View(TEXT("rear"),TEXT("Back"),2,180);
    Toggle(1453,105);
    if(P.Zones)Zones(926,266,647);
    const bool ShowFinish=P.StudioGroup==1 && P.StudioClip!=TEXT("swing");
    if(!ShowFinish)Text(FString::Printf(TEXT("%d BONES    /    %d CLIPS"),Rig.Names.Num(),Rig.Tracks.Num()),45,779,22,Sea,Tall);
    FString Type=Rig.IsHover()?(Rig.IsRigid()?TEXT("Rigid hover"):TEXT("Floating")):Rig.IsSerpent()?TEXT("Serpent"):Rig.IsHuman()?TEXT("Biped"):Rig.IsOctopus()?TEXT("Eight arms"):Rig.IsHound()?TEXT("Quadruped"):Rig.IsCrawler()?(Rig.Feet.Num()==10?TEXT("Ten legs"):Rig.Feet.Num()==8?TEXT("Eight legs"):TEXT("Six legs")):TEXT("Wings and tail");
    if(!ShowFinish)Text(Type,45,813,19,Paper,Normal);
    else if(P.StudioClip!=TEXT("drive") && P.StudioClip!=TEXT("glide"))
        Text(FString::Printf(TEXT("%s   ·   %d bones   ·   %d clips"),*Type,Rig.Names.Num(),Rig.Tracks.Num()),46,866,17,Soft,Normal,Left,310);
    if(Broken && !ShowFinish && !P.Zones)
    {
        constexpr const TCHAR* Labels[]={TEXT("Cracks"),TEXT("Split"),TEXT("Scatter")};
        for(int I=0;I<3;++I)
        {
            const FString Tag=FString::Printf(TEXT("fracture.%d"),I);
            const double X=45+I*99.;
            const bool Chosen=P.Frozen && FMath::Abs(P.StudioTime-NightFracture::Marks[I])<.009f;
            Tap(Tag,X,845,93,41);
            Box(X,845,93,41,Chosen?Sea:Hot(Tag)?Hue(0x445683):Tint(Night,.82),9);
            Text(Labels[I],X+46.5,865,18,Chosen?Night:Paper,Bold,Center);
        }
    }
    if(Mallet)TargetButton(45,865);
    if(P.StudioClip==TEXT("drive"))
    {
        static const TCHAR* Routines[]={TEXT("Match"),TEXT("Steep aim"),TEXT("Hillside"),
            TEXT("Quick swap"),TEXT("Glide to win"),TEXT("Strafe"),TEXT("Last stand"),TEXT("Cancel reload")};
        Tap(TEXT("routine"),45,845,288,41);
        Box(45,845,288,41,Hot(TEXT("routine"))?Hue(0x445683):Tint(Night,.82),9);
        Key(TEXT("V"),68,865,29,26);
        Text(Routines[FMath::Clamp(P.StudioRoutine,0,7)],97,865,19,Lime,Bold,Left,156);
        Text(FString::Printf(TEXT("%d / 8"),P.StudioRoutine+1),310,865,17,Soft,Bold,Right);
    }
    if(P.StudioClip==TEXT("glide") && !P.Zones)
    {
        Tap(TEXT("canopy"),45,845,239,41);
        Box(45,845,239,41,Hot(TEXT("canopy"))?Hue(0x445683):Tint(Night,.78),9);
        Key(TEXT("V"),68,865,29,26);
        Text(P.LabGlider?TEXT("Hide glider"):TEXT("Show glider"),97,865,19,P.LabGlider?Lime:Paper,Bold);
    }
    if(!P.Zones)
    {
        if(!P.Joints)
        {
            if(!Pair)Lenses(414,869);
            Text(TEXT("Drag to orbit    ·    Scroll to zoom    ·    ,  .  Step frames"),Pair?937.:1194.,869,18,Soft,Normal,Center);
        }
        else if(!Pair)
        {
            Key(TEXT("G"),431,869,31,28);
            Text(TEXT("Cycle camera"),458,869,17,Soft,Bold);
            Text(TEXT(",  .  Step frames"),1433,869,17,Soft,Bold,Right);
        }
    }
    auto* Clip=Rig.Find(FName(*P.StudioClip));
    double Time=P.StudioTime;
    double Total=Broken?NightFracture::Duration:Trip>=0?NightTravelLab::Duration(Trip):Clip?Clip->Duration:12.;
    double U=FMath::Clamp(Time/Total,0.,1.);
    Box(394,760,1157,80,Tint(Night,.89),17);
    Small(TEXT("pause"),P.Frozen?Play:Pause,437,800,53,true);
    Small(TEXT("restart"),Replay,496,800,43);
    double X=547,D=686;
    Rect(X,797,D,6,Tint(Paper,.27));
    Rect(X,797,D*U,6,Sea);
    for(int J=1;J<Total*4;++J)Rect(X+J*.25*D/Total,812,1,J%4?3:7,Tint(Paper,.46));
    if(Trip>=0)
        for(int CueIndex=0;CueIndex<3;++CueIndex)Disk(X+D*NightTravelLab::Mark(Trip,CueIndex)/Total,800,4.,Sun);
    if(Broken)for(float Mark:NightFracture::Marks)Disk(X+D*Mark/Total,800,4.,Sun);
    Tap(TEXT("scrub"),X,776,D,50);
    Disk(X+U*D,800,Hot(TEXT("scrub"))?12.:9.,Paper);
    Text(FString::Printf(TEXT("%.2f / %.2f"),Time,Total),1336,800,21,Paper,Bold,Center,163);
    const FString Rate=P.StudioRate==1?TEXT("1×"):P.StudioRate==.5f?TEXT("0.5×"):TEXT("0.25×");
    Button(TEXT("rate"),Rate,1435,775,93,48);
    Probe(157,640,391,1463);
}
}
