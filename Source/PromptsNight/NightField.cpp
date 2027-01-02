#include "NightCanvas.h"
#include "NightHunt.h"
#include "NightBounce.h"
#include "NightWind.h"
#include "NightEvents.h"
#include "NightReticle.h"
#include "NightSquadLayout.h"
#include "NightCrests.h"
#include "NightSound.h"
#include "NightPilot.h"
#include "NightIsland.h"
#include "NightBook.h"
#include "NightOnline.h"
#include "NightFighter.h"
#include "NightSupply.h"
#include "NightUse.h"
#include "NightAmbulance.h"
#include "NightToken.h"
#include "NightChest.h"
#include "NightBuggy.h"
#include "Performer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Texture2D.h"
#include "SceneView.h"

namespace Ink
{
void FUI::Vitals(ANightFighter* Who)
{
    const double X=HudLeft()+45,Y=Y1-77,W=276;
    auto Meter=[&](double Top,int Value,C Color,ESign Icon,float At,int Old)
    {
        const float Age=P.Time()-At;
        const float Flash=1.f-FMath::SmoothStep(.03f,.23f,Age);
        const float Trail=1.f-FMath::SmoothStep(.17f,.63f,Age);
        const C Accent=Icon==Shield?Sea:Red;
        Cut(X,Top,328,34,Tint(Night,.79),6,6);
        Sign(Icon,X+22,Top+17,23+5*Flash,FMath::Lerp(Color,Paper,Flash));
        Cut(X+43,Top+5,W,24,Tint(Paper,.13),5,3);
        if(Trail>0 && Old>Value)
        {
            const C Lost=Tint(FMath::Lerp(Accent,Paper,Flash),.79f*Trail);
            Cut(X+43,Top+5,W*FMath::Lerp(float(Value),float(Old),Trail)/100.,24,Lost,5,3);
        }
        if(Value>0)Cut(X+43,Top+5,W*(FMath::Min(100,Value)/100.),24,FMath::Lerp(Color,Paper,.56f*Flash),5,3);
        if(Icon==Shield && Value==0 && P.Time()-Who->ShatterFlash<.62f)
        {
            const double AgeBreak=(P.Time()-Who->ShatterFlash)/.62;
            const Point Origin(X+22,Top+17);
            Line(Origin+Point(3,-11),Origin+Point(-2,0),2.4,Night);
            Line(Origin+Point(-2,0),Origin+Point(3,10),2.4,Night);
            for(int I=0;I<8;++I)
            {
                const Point Dir(cos(I*.785-.17),sin(I*.785-.17));
                const Point Side(-Dir.Y,Dir.X);
                const Point Tip=Origin+Dir*(15.+AgeBreak*(I%2?32.:20.));
                const C Cold=Tint(Sea,1.-AgeBreak);
                Tri(Tip+Dir*6.,Tip+Side*2.,Tip-Side*3.,Tint(Paper,1.-AgeBreak),Cold,Cold);
            }
        }
        for(int J=1;J<4;++J)Rect(X+43+W*.25*J,Top+5,2,24,Tint(Night,.41));
        Text(FString::FromInt(Value),X+336,Top+17,31,Paper,Tall,Left,65,2);
    };
    if(Who->Downed)
    {
        Cut(X,Y-41,242,36,Tint(Night,.88),6,6);
        Sign(Heal,X+22,Y-23,24,Red);
        Text(TEXT("DOWNED"),X+45,Y-23,26,Paper,Tall);
        Text(TEXT("HP"),X+205,Y-23,19,Red,Bold);
        Meter(Y,Who->Health,Red,Heart,Who->HealthFlash,Who->HealthEcho);
        return;
    }
    Meter(Y-37,Who->Shield,Sea,Shield,Who->WardFlash,Who->WardEcho);
    Meter(Y,Who->Health,Who->Health>30?Lime:Red,Heart,Who->HealthFlash,Who->HealthEcho);
    Cut(X,Y-97,87,46,Tint(Night,.75),6,8);
    if(!Who->Gliding && (Who->Stamina()<100 || Who->Bursting()))
    {
        const double LeftEdge=X+219;
        const C Energy=Who->Winded()?Sun:(Who->Bursting()?Lime:Paper);
        Cut(LeftEdge,Y-94,162,40,Tint(Night,.79),6,5);
        Text(Who->Winded()?TEXT("RECOVER"):TEXT("STAMINA"),LeftEdge+10,Y-81,15,Energy,Bold,Left,119);
        Cut(LeftEdge+10,Y-69,142,7,Tint(Paper,.2),2,2);
        if(Who->Stamina()>0)Cut(LeftEdge+10,Y-69,1.42*Who->Stamina(),7,Energy,2,2);
        if(Who->Winded())Rect(LeftEdge+80,Y-70,2,9,Paper);
    }
    const int Quick=Who->QuickToken();
    const bool Shell=Quick==Who->ShellToken;
    const bool BlueFruit=Shell || (Quick>0 && FNightFruit::FromToken(Quick).Blue);
    Sign(Quick<=0?Heal:BlueFruit?Shield:Heart,X+25,Y-74,28,Quick<0?Soft:BlueFruit?Sea:Lime);
    int Available=Who->Health<100?Who->Tonics:Who->Shells;
    Available+=Who->FruitCount(Who->Health>=100);
    Text(FString::FromInt(Quick<0?0:Available),X+60,Y-74,26,Paper,Tall,Center);
    if(Book.ShowHints && !P.Watching)
    {
        Key(TEXT("G"),X+113,Y-74,28,25);
        Text(Quick<0?TEXT("Quick use"):Quick==0?TEXT("Nectar"):Shell?TEXT("Shell"):BlueFruit?TEXT("Shield fruit"):TEXT("Fruit"),X+137,Y-74,18,Paper,Bold,Left,76,1.5);
    }
}
void FUI::HammerGlyph(FUI& UI,double X,double Y,double Size)
{
    const Point Grip(X,Y);
    const Point Up=Point(.64,-.768)*Size;
    const Point Across=Point(.768,.64)*Size;
    const Point Top=Grip+Up*.29;
    UI.Line(Grip-Up*.57,Top,Size*.197,Ink::Night);
    UI.Line(Grip-Up*.53,Top,Size*.122,Ink::Sun);
    UI.Line(Grip-Up*.47,Grip-Up*.16,Size*.149,Ink::Sea);
    UI.Line(Top-Across*.43,Top+Across*.43,Size*.45,Ink::Night);
    UI.Line(Top-Across*.39,Top+Across*.39,Size*.346,Ink::Sun);
    UI.Line(Top-Across*.27,Top+Across*.27,Size*.358,Ink::Sea);
    UI.Disk(Top.X,Top.Y,Size*.106,Ink::Night);
    UI.Disk(Top.X,Top.Y,Size*.062,Ink::Paper);
}

double FUI::UpgradeCard()
{
    if(P.Upgrades.IsEmpty() || P.Screen!=ENightScreen::Field || P.InputMap || P.InventoryOpen() ||
       P.Modal!=ENightPopup::None || P.Watching || P.SquadWatching)return 0.;
    const auto& Card=P.Upgrades[0];
    const double Age=Card.Seconds;
    const double TimeLeft=Card.Duration()-Age;
    const double Enter=FMath::SmoothStep(0.,.21,Age);
    const double Exit=1.-FMath::SmoothStep(0.,.25,TimeLeft);
    const double Alpha=(1.-Exit)*FMath::SmoothStep(0.,.095,Age);
    const int Levels=Card.Tier-Card.From;
    // Keep the entire sight picture open when a duplicate is picked up mid-aim.
    // In the narrow rail between the squad and health, wrap each benefit below its part.
    const auto* Who=P.Fighter();
    const bool Dock=Who && (Who->IsAiming || Who->LocalZoom>.1f);
    const double W=Dock?263.:418.,Height=86.+(Dock?44.:26.)*Levels;
    const double X=Dock?HudLeft()+11.:800.-W*.5;
    const double Y=(Dock?450.-Height*.5:Y0+130.)-12.*(1.-Enter)+7.*Exit;
    const C Rank=Hue(NightRules::TierColor(Card.Tier),Alpha);
    const C White=Tint(Paper,Alpha);
    const auto& Gun=NightRules::Gun(Card.Kind,Card.Model);
    Cut(X+1.,Y+4.,W,Height,Tint(Night,.34*Alpha),10,12);
    Cut(X,Y,W,Height,Tint(Night,.94*Alpha),10,12);
    if(!Dock)
    {
        Cut(X+7.,Y+6.,89.,44.,Tint(Rank,.15*Alpha),5,7);
        Cut(X+11.,Y+47.,80.,3.,Rank,1,1);
        Pic(NightRules::WeaponIcon(Card.Kind,Card.Tier,Card.Model),X+10.,Y+8.,84.,37.,Tint(C::White,Alpha));
    }
    const double TitleX=X+(Dock?17.:108.),DamageX=X+W-(Dock?18.:21.);
    const FString StateText=FString(NightRules::Rarity(Card.Tier)).ToUpper()+
        (Card.Found?TEXT("  PICKUP"):TEXT("  UPGRADE"));
    Text(FString(Gun.Name).ToUpper(),TitleX,Y+18.,Dock?24:26,White,Tall,Left,Dock?154.:172.);
    Text(StateText,TitleX,Y+41.,Dock?14:15,Rank,Bold,Left,Dock?149.:189.);
    Text(FString::Printf(TEXT("+%d%%"),Levels*NightRules::DamageStep),DamageX,Y+18.,Dock?23:25,Rank,Tall,Right,Dock?75.:107.);
    Text(TEXT("BASE DAMAGE"),DamageX,Y+40.,Dock?13:14,Tint(Soft,Alpha),Bold,Right,Dock?79.:105.);
    Text(Gun.Role,X+17.,Y+61.,17,White,Normal,Left,W-34.);
    Rect(X+15.,Y+76.,W-34.,1.,Tint(Paper,.16*Alpha));
    for(int I=1;I<=Levels;++I)
    {
        const int Level=Card.From+I;
        const auto Upgrade=NightRules::Part(Card.Kind,Level,Card.Model);
        const double At=Y+94.+(I-1)*(Dock?44.:26.);
        const C Tone=Hue(NightRules::TierColor(Level),Alpha);
        const double D=4.+FMath::Max(0.,1.-FMath::Abs(Age-.18*I)*6.)*3.;
        Quad({X+19.-D,At},{X+19.,At-D},{X+19.+D,At},{X+19.,At+D},Tone);
        Text(Upgrade.Name,X+33.,At,17,Tone,Bold,Left,Dock?208.:157.);
        if(Dock)Text(Upgrade.Benefit(),X+33.,At+19.,16,White,Normal,Left,208.);
        else Text(Upgrade.Benefit(),X+W-22.,At,17,White,Normal,Right,221.);
    }
    return Dock?0.:Y+Height;
}

void FUI::GunRack(ANightFighter* Who)
{
    const int Current=Who->Gun;
    if(!Who->Gear.IsValidIndex(Current))return;
    const auto& Held=Who->Gear[Current];
    const auto& Class=Who->Profile(Held);
    const auto Color=Hue(NightRules::TierColor(Held.Tier));
    const double X=HudRight()-493,Y=Y1-119;
    const bool Utility=Who->HoldingSupply() && Who->SwingPhase()<0;
    const bool Tool=Who->UsingTool() && !Utility;
    const double U0=X-94,V0=Y-(Tool?10.:0.);
    if(!Who->Ride)
    {
        SlotFrame(U0,V0,84,81,Hue(0x152343,.94),Tool);
        HammerGlyph(*this,U0+42,V0+40,44.);
        Text(TEXT("F"),U0+13,V0+14,15,Paper,Bold,Center);
    }
    for(int J=0;J<5;++J)
    {
        const auto* W=Who->AtKey(J);
        const bool On=!Tool && (Utility?Who->ActiveRow()==J:W==&Held);
        const bool Got=W!=nullptr;
        const int Stack=Who->SupplyAt(J);
        double U=X+J*92,V=On?Y-10:Y;
        const int Tier=Got?W->Tier:0;
        const C Fill=Got?Hue(0x152343):Stack?Hue(0x152343,.94):Tint(Night,.49);
        const C Label=SlotFrame(U,V,84,81,Fill,On,W);
        if(W)
        {
            Pic(NightRules::WeaponIcon(W->Type,Tier,W->Variant),U+2,V+25,79,35,C::White);
            AmmoGlyph(W->Type,U+68,V+66,15.);
        }
        if(Got && Tier==NightRules::MaxTier)
        {
            const double Shimmer=FMath::Frac(P.Time()*.64+J*.27);
            if(Shimmer<.39)
            {
                const double Sway=sin(PI*Shimmer/.39);
                const Point Gleam(U+48.,V+31.);
                const Point N(1.25*Sway,10.*Sway),E(7.5*Sway,-.83*Sway);
                const C Tip=Tint(Sun,Sway),Core=Tint(Paper,Sway);
                for(double A:{1.,-1.})for(double B:{1.,-1.})
                {
                    const Point Inner=Gleam+(N*A+E*B)*.22;
                    Tri(Gleam,Gleam+N*A,Inner,Core,Tip,Core);
                    Tri(Gleam,Inner,Gleam+E*B,Core,Core,Tip);
                }
            }
        }
        Text(FString::FromInt(J+1),U+13,V+14,15,Got || Stack?Paper:Soft,Bold,Center);
        if(Stack)
        {
            const int Family=Who->StackAt(J);
            const bool Bounce=Family==Who->BounceStack;
            Text(FString::Printf(TEXT("%d/%d"),FMath::Abs(Stack),Bounce?FNightFruit::Bunch:Who->PerStack),
                U+75,V+14,16,Paper,Bold,Right);
            SupplyGlyph(*Who,Family,0,U+42,V+47,Stack>0?44.:50.);
        }
        else if(W)Text(FString::FromInt(W->Loaded),U+75,V+14,16,Label,Bold,Right);
    }
    if(Utility)
    {
        const int Kind=Who->HeldKind;
        const bool Bounce=Kind==FNightFruit::BounceKind;
        const C Accent=Bounce?Lilac:Who->HeldStack>=Who->ShieldStack?Sea:Lime;
        Text(NightRules::ItemName(Kind).ToUpper(),X+255,Y-48,27,Accent,Tall,Right,251,2);
        const bool Aimed=P.AimingThrow() && Who->HealAt<0;
        const bool Boost=Bounce && !Aimed && ANightBounce::IsFootThrow(Who->Sight().Pitch);
        const TCHAR* Verb=Boost?TEXT("Click to boost"):Bounce?TEXT("Click to throw"):Kind==NightRules::Tonic?TEXT("Click to drink"):
            Kind==NightRules::Armor?TEXT("Click to apply"):TEXT("Click to eat");
        Text(Aimed?TEXT("Click to throw"):Who->CanUseNow(Kind)?Verb:Who->HealAt>=0?TEXT("Drinking…"):Who->HeldStack>=Who->ShieldStack?
            TEXT("Full shield"):TEXT("Full health"),X+277,Y-48,20,Paper,Bold,Left,171,2);
        if(Aimed || (!Bounce && Book.ShowHints))
        {
            const auto Tip=Aimed?(Bounce?TEXT("Knockback on impact"):Who->HeldStack>=Who->ShieldStack?
                TEXT("Shield splash"):TEXT("Health splash")):TEXT("Hold right mouse to aim a throw");
            Text(Tip,X+452,Y-76,17,Accent,Bold,Right,420,2);
        }
        else if(Bounce && Book.ShowHints)
        {
            FString Hint=Boost?TEXT("Move to steer   ·   Repeat in midair"):TEXT("Right mouse to aim   ·   Aim down to boost");
            const auto Breeze=NightWind::At(*Who->GetWorld(),FVector2D(Who->GetActorLocation()));
            const auto Heading=NightWind::Steering(*Who);
            if(Breeze.Strength>.12 && !Heading.IsNearlyZero())
            {
                const double Scale=Breeze.Carry(Heading);
                if(Scale<.05)Hint=Boost?TEXT("Headwind   ·   Vertical boost"):TEXT("Headwind   ·   Aim down for height");
                else if(FMath::Abs(Scale-1.)>.055)
                    Hint=FString::Printf(TEXT("%s   ·   %s×%.1f forward boost"),Scale>1.?TEXT("Tailwind"):TEXT("Headwind"),
                        Boost?TEXT(""):TEXT("Aim down for "),Scale);
            }
            Text(Hint,X+452,Y-76,17,Paper,Bold,Right,420,2);
        }
        return;
    }
    if(Tool)
    {
        Text(TEXT("TIDEBREAKER"),X+249,Y-47,29,Sea,Tall,Right,185,2);
        Text(TEXT("MELEE"),X+276,Y-46,23,Paper,Bold,Left,119,2);
        const float Phase=Who->SwingPhase();
        if(Phase>=0.f)
        {
            Rect(X+60,Y-26,328,5,Tint(Night,.74));
            Rect(X+60,Y-26,328*Phase,5,Sea);
        }
        return;
    }
    Text(FString(NightRules::Rarity(Held.Tier)).ToUpper(),X+249,Y-72,17,Color,Bold,Right,176,1.5);
    Text(FString(Class.Name).ToUpper(),X+249,Y-47,28,Paper,Tall,Right,192,2);
    Text(FString::FromInt(Held.Loaded),X+328,Y-55,58,Held.Loaded?Paper:Red,Tall,Right,68,3);
    Line({X+340,Y-32},{X+351,Y-72},2.7,Paper);
    AmmoGlyph(Current,X+379,Y-50,34);
    Text(FString::FromInt(Held.Spare),X+403,Y-47,27,Paper,Bold,Left,62,2);
}
void FUI::Reticle(ANightFighter* Who)
{
    if(Who->Gliding)return;
    if(Who==P.Fighter() && Who->HoldingSupply() && P.AimingThrow() && !Who->HandsBusy() && Who->HealAt<0.f)
    {
        TArray<FVector> Path;
        const bool HitGround=ANightBounce::Preview(*Who,P.GetControlRotation(),Path);
        const bool Berry=Who->HeldStack==Who->BounceStack;
        const C Dye=Berry?Lilac:Who->HeldStack>=Who->ShieldStack?Sea:Lime;
        auto Project=[&](FVector World,Point& Pixel)
        {
            if(!P.ProjectWorldLocationToScreen(World,Pixel,true))return false;
            Pixel=(Pixel-Base)/S;
            return Pixel.X>=L && Pixel.X<=R && Pixel.Y>=Y0 && Pixel.Y<=Y1;
        };
        auto Trace=[&](FVector A,FVector B)
        {
            Point Start,End;
            if(!Project(A,Start) || !Project(B,End))return;
            Line(Start,End,5.,Tint(Night,.62));
            Line(Start,End,2.5,Tint(Dye,.98));
        };
        for(int J=1;J<Path.Num();++J)
            Trace(Path[J-1],FMath::Lerp(Path[J-1],Path[J],.71));
        if(HitGround)
        {
            const FVector Center=Path.Last();
            const double Radius=Berry?ANightBounce::BerryRadius:ANightBounce::SplashRadius;
            Point Pin;
            if(Project(Center,Pin))
            {
                Arc(Pin.X,Pin.Y,8.,Tint(Night,.65),0,1,6);
                Arc(Pin.X,Pin.Y,8.,Dye,0,1,3);
            }
            auto Edge=[&](int K)
            {
                const double T=K*UE_DOUBLE_TWO_PI/48.;
                return Center+FVector(FMath::Cos(T)*Radius,FMath::Sin(T)*Radius,0);
            };
            for(int J=0;J<48;J+=2)Trace(Edge(J),Edge(J+1));
        }
        return;
    }
    const Point O(800,450);
    // Shade the edge as the lens crops the shoulder. The crosshair still
    // waits for the optic to settle. A vault keeps the magnified view
    // but occupies both hands, so leave the rim and omit all targeting.
    // Match the camera's fixed vertical field of view, even where a
    // narrow window scales down the menus. Keep the same angles from
    // the crosshair to the glass rim and to each tick on the reticle.
    const double LensScale=FMath::Min(R-L,Y1-Y0)/900.;
    const double D=392.*LensScale;
    const float Shade=NightHandling::ScopeShade(Who->ScopeProgress());
    if(Shade>0.f)
    {
        for(int I=0;I<128;++I)
        {
            double A=I*PI/64,B=(I+1)*PI/64;
            Point V1(cos(A),sin(A)),V2(cos(B),sin(B));
            Quad(O+V1*D,O+V2*D,O+V2*(R-L+Y1-Y0),O+V1*(R-L+Y1-Y0),Hue(0x05091c,.91*Shade));
        }
        Arc(800,450,D,Tint(Night,.93*Shade),0,1,19);
        Arc(800,450,D-11,Tint(Soft,Shade),0,1,2);
    }
    if(Who->PullProgress()>=0.f)return;
    const bool Glass=Who->ThroughGlass();
    const auto Class=Who->WeaponStats();
    const float Hit=P.Time()-P.HitTime;
    const bool SameGun=P.Hearing.Get()==Who && Who->Gear.IsValidIndex(Who->Gun) &&
        P.ShotModel==Who->Gun*NightRules::Variants+Who->Gear[Who->Gun].Variant;
    const double ShotAge=SameGun?FMath::Max(0.f,P.Time()-P.ShotTime):10.;
    const double Pulse=ShotAge<.23?exp(-24.*ShotAge)*FMath::Min(1.6,double(Class.Kick)):0.;
    const bool Cycling=SameGun && !Class.Repeating && ShotAge<Class.Interval && Who->Gear[Who->Gun].Loaded>0 &&
        Who->ReloadAt<0 && Who->SwapAt<0;
    const bool Tool=Who->UsingTool();
    FVector Eye;
    FRotator Look;
    P.GetPlayerViewPoint(Eye,Look);
    int RangeMetres=-1;
    bool Blocked=false;
    const ANightFighter* UnderAim=Who->SightTarget(Eye,Look.Vector(),RangeMetres,Blocked);
#if !UE_BUILD_SHIPPING
    // Compare the actual firing event with this view's non-jittered
    // projection. The model pose and the camera solver are not the oracle.
    if(Glass && Who->TestLaunchAt>=0. && Who->GetWorld()->GetTimeSeconds()-Who->TestLaunchAt<.035 && Canvas.SceneView)
    {
        Who->TestLaunchAt=-1.;
        const auto& Line=Who->TestLaunch;
        const auto& Matrices=Canvas.SceneView->ViewMatrices;
        const auto PointOnScreen=[&](double Cm)
        {
            const FVector Site=Line.Start+Cm*Line.Axis;
            const auto Clip=Matrices.GetViewToClipNoAA().TransformFVector4(
                Matrices.GetWorldToView().TransformFVector4(FVector4(Site,1.)));
            if(Clip.W<=0.)return 1.e6;
            return Point(Clip.X*(R-L),Clip.Y*(Y1-Y0)).Size()*.5/Clip.W;
        };
        UE_LOG(LogTemp,Display,TEXT("optic sample px %.5f %.5f %.5f %.5f blocked %d"),
            PointOnScreen(100.),PointOnScreen(500.),PointOnScreen(2000.),PointOnScreen(10000.),int(Blocked));
    }
#endif
    if(Blocked)
    {
        for(double X:{-1.,1.})
            Line(O+Point(X*9.,-9.),O+Point(-X*9.,9.),3.5,Sun);
        Cut(739,475,122,30,Tint(Night,.89),5,5);
        Text(TEXT("BLOCKED"),800,490,16,Sun,Bold,Center,104);
        return;
    }
    const C SightInk=UnderAim?(Who->SameSide(*UnderAim,State)?Hue(0x3aff87):Hue(0xff394c)):Paper;
    const int Target=Who->HoldingSupply()?INDEX_NONE:Who->ToolTarget();
    if(State.Island && State.Island->Architecture.IsLive(Target))
    {
        const auto& Group=State.Island->Architecture.Panels[Target];
        const double LeftNow=double(Group.Remaining)/FMath::Max(1,Group.Strength);
        const bool Finisher=Tool && Group.Remaining<=NightRules::HammerWallDamage;
        const C Condition=Finisher || (!Tool && LeftNow<.33)?Red:LeftNow<.66?Sun:Sea;
        Cut(720,369,160,43,Tint(Night,.85),6,6);
        Rect(732,401,136,4,Tint(Paper,.23));
        Rect(732,401,136*LeftNow,4,Condition);
        Text(FString::Printf(TEXT("%d / %d"),Group.Remaining,Group.Strength),738,386,16,Paper,Bold,Left,97);
        Text(Tool?TEXT("HP"):TEXT("V"),852,386,16,Condition,Bold,Center,31);
    }
    const bool Scoped=Who->Scoped();
    const bool Scatter=Who->Gun==NightRules::Shotgun;
    const double Lens=Who->CameraFov>1.f?Who->CameraFov:83.f;
    const double ProjectionY=Canvas.SceneView?Canvas.SceneView->ViewMatrices.GetViewToClip().M[1][1]:
        (16./9.)/tan(Lens*PI/360.);
    const double Step=Tool?0.:NightReticle::Gap(Y1-Y0,ProjectionY,
        FMath::DegreesToRadians(double(Who->FiringCone())),Scoped,Scatter);
    if(Tool)
    {
        Arc(O.X,O.Y,10.,Tint(Night,.82),0.,1.,4.);
        Arc(O.X,O.Y,10.,!UnderAim && Target>=0?Sea:SightInk,0.,1.,2.);
        Disk(O.X,O.Y,3.8,Tint(Night,.78));
        Disk(O.X,O.Y,2.6,SightInk);
    }
    else if(Scoped)
    {
        for(double J:{0.,.25,.5,.75})
        {
            Point D1(cos(J*2*PI),sin(J*2*PI));
            Point V(D1.Y,-D1.X);
            Line(O+D1*Step,O+D1*D,1.4,Night);
            if(UnderAim)
            {
                Line(O+D1*Step,O+D1*(Step+12.),4.,Tint(Night,.9));
                Line(O+D1*Step,O+D1*(Step+11.),2.4,SightInk);
            }
            for(int K=1;K<=10;++K)
            {
                const double HashDistance=K*32.*LensScale;
                if(!NightReticle::ShowHash(HashDistance,Step))continue;
                Point B=O+D1*HashDistance;
                Line(B-V*(K%2?4.:9.),B+V*(K%2?4.:9.),1.7,Night);
            }
            Line(O+D1*D*.67,O+D1*D,6,Night);
        }
        Disk(O.X,O.Y,4.6,Tint(Night,.83));
        Disk(O.X,O.Y,3,SightInk);
        if(Cycling)
        {
            // A short sweep below the sight records the bolt cycle, clear
            // of the vertical hash marks and the rangefinder.
            Arc(O.X,O.Y,22.,Tint(Night,.82),.395,.605,4.);
            Arc(O.X,O.Y,22.,Paper,.395,.395+.21*ShotAge/Class.Interval,2.);
        }
        const auto& Sway=P.ScopeSway;
        if(Who==P.Fighter() && P.Playing() && Sway.Active)
        {
            const bool Ready=Sway.Steady>=1.f;
            const TCHAR* Hint=!Sway.Held?TEXT("SHIFT   Steady aim"):!Sway.Planted?TEXT("Hold still"):
                Ready?TEXT("Steady"):TEXT("Focusing");
            Cut(852.,672.,174.,34.,Tint(Night,.80),4.,6.);
            Text(Hint,939.,688.,17.,Ready?Sea:Paper,Bold,Center,158.);
            if(Sway.Steady>0)Rect(859.,702.,160.*Sway.Steady,2.,Sea);
        }
        if(Class.Rangefinder)
        {
            const FString Value=RangeMetres<0?FString(TEXT("— m")):FString::Printf(TEXT("%d m"),RangeMetres);
            Cut(855.,488.,92.,33.,Tint(Night,.80),4.,6.);
            Rect(861.,495.,3.,19.,Sea);
            Text(Value,905.,504.,18.,Sea,Bold,Center,72.);
        }
    }
    else
    {
        // The inner ends show the cone. Send the firing impulse out through
        // the ends of the ticks, so it never pretends to be extra spread.
        const double Length=8.+Pulse*5.;
        if(Scatter)
        {
            for(double A:{.055,.305,.555,.805})
            {
                Arc(O.X,O.Y,Step,Tint(Night,.67),A,A+.14,3.6);
                Arc(O.X,O.Y,Step,Tint(SightInk,.95),A,A+.14,1.55);
            }
        }
        const bool Lit=Glass;
        const C Dot=UnderAim?SightInk:Hue(0xff6158);
        if(Lit && Hit>.075f)
        {
            const double RadiusAim=FMath::Max(15.,Step+6.);
            const double SightAlpha=FMath::SmoothStep(.075,.23,double(Hit));
            for(double A:{.045,.295,.545,.795})
            {
                Arc(O.X,O.Y,RadiusAim,Tint(Night,.7*SightAlpha),A,A+.16,3.8);
                Arc(O.X,O.Y,RadiusAim,Tint(Dot,.95*SightAlpha),A,A+.16,1.75);
            }
        }
        // Keep the lens clear while the action cycles. A short lower
        // arc gives the same timing cue as the sniper reload sweep.
        if(Lit && Cycling)
        {
            const double Radius=FMath::Max(24.,Step+8.);
            Arc(O.X,O.Y,Radius,Tint(Night,.72),.42,.58,3.6);
            Arc(O.X,O.Y,Radius,Dot,.42,.42+.16*ShotAge/Class.Interval,1.8);
        }
        if(!Lit)for(double A:{0.,.25,.5,.75})
        {
            Point V(cos(A*2*PI),sin(A*2*PI));
            Line(O+V*(Step-1.),O+V*(Step+Length+1.),4,Tint(Night,.77));
            Line(O+V*Step,O+V*(Step+Length),2.3,Cycling?Tint(SightInk,.56):SightInk);
            if(Cycling)
                Line(O+V*Step,O+V*(Step+Length*ShotAge/Class.Interval),2.3,SightInk);
        }
        Disk(O.X,O.Y,Lit || UnderAim?4.:3.3,Tint(Night,.80));
        Disk(O.X,O.Y,Lit || UnderAim?2.65:1.9,Lit?Dot:SightInk);
    }
    if(Hit>=0.f && Hit<.64f)
    {
        double Rise=FMath::SmoothStep(.0,.64,double(Hit));
        const double Opacity=1.-Rise*Rise;
        const C HueHit=P.KillFlag?Red:P.KnockFlag || P.CriticalFlag?Sun:!P.DamageNumber?Sea:Paper;
        const C Tone=Tint(HueHit,Opacity);
        const double Snap=1.-FMath::SmoothStep(0.,.083,double(Hit));
        const double Size=39+6*Snap-6*Rise,Y=393-23*Rise;
        double X=Target>=0?893.:841.;
        if(P.ShieldNumber)
        {
            const FString Number=FString::FromInt(P.ShieldNumber);
            X+=Text(Number,X,Y,Size,Tint(Sea,Opacity),Tall,Left,106,2)+5.;
        }
        if(P.DamageNumber)
        {
            const FString Number=FString::FromInt(P.DamageNumber);
            X+=Text(P.ShieldNumber?TEXT("+")+Number:Number,X,Y,Size,Tone,Tall,Left,106,2)+5.;
        }
        // A fresh hit snaps inward faster than a rifle cycles. The dark
        // edge survives both snow and the shield flash. A gap at the end
        // of each arm distinguishes a shield-only hit without relying on blue.
        if(Hit<.245f)for(double A:{.125,.375,.625,.875})
        {
            Point V(cos(A*2*PI),sin(A*2*PI));
            const double Alpha=1.-FMath::SmoothStep(.07,.245,double(Hit));
            const double Inner=9.+4.*Snap;
            const double Outer=Inner+9.+7.*Snap+(P.KillFlag?5.:0.);
            const double Width=2.6+.9*Snap+(P.KillFlag?1.:0.);
            const C Edge=Tint(Night,.91*Alpha),InkHit=Tint(HueHit,Alpha);
            Line(O+V*(Inner-1.),O+V*(Outer+1.),Width+2.,Edge);
            Line(O+V*Inner,O+V*Outer,Width,InkHit);
            if(!P.DamageNumber && P.ShieldNumber)
            {
                Line(O+V*(Outer+2.),O+V*(Outer+7.),Width+2.,Edge);
                Line(O+V*(Outer+3.),O+V*(Outer+6.),Width,InkHit);
            }
        }
        if(P.CriticalFlag && Hit<.36f)
        {
            // A small four-point glint beside the number also identifies
            // critical damage absorbed entirely by the shield.
            const Point CenterMark(X+9.,Y-6.);
            const double A=1.-FMath::SmoothStep(.21,.36,double(Hit));
            for(double XDir:{-1.,1.})for(double YDir:{-1.,1.})
            {
                const Point U(0.,YDir*(10.+3.*Snap)),V(XDir*(8.+2.*Snap),0.);
                const C Edge=Tint(Night,A),Core=Tint(Sun,A);
                Tri(CenterMark+U*1.28,CenterMark+V*1.28,CenterMark,Edge,Edge,Edge);
                Tri(CenterMark+U,CenterMark+V*.36,CenterMark,Core,Core,Core);
                Tri(CenterMark+U*.36,CenterMark+V,CenterMark,Core,Core,Core);
            }
        }
        if(P.KillFlag || P.KnockFlag)
        {
            const double Half=P.KillFlag?83.:66.;
            Cut(800.-Half,553,2.*Half,38,Tint(Night,.79*Opacity),6,6);
            Text(P.KillFlag?TEXT("ELIMINATED"):TEXT("DOWNED"),800,572,29,
                Tint(P.KillFlag?Red:Sun,Opacity),Tall,Center,2.*Half-20.);
        }
    }
    const double Broken=P.Time()-P.BreakTime;
    if(!P.KillFlag && Broken<.82)
    {
        const double Alpha=1.-FMath::SmoothStep(.45,.82,Broken);
        const double Y=(P.KnockFlag?618.:576.)-FMath::SmoothStep(0.,.46,Broken)*10.;
        Cut(719.5,Y-15,161,30,Tint(Night,.77*Alpha),5,5);
        Sign(Shield,737,Y,17,Tint(Sea,Alpha));
        Line(Point(740,Y-8),Point(734,Y+7),2,Tint(Night,Alpha));
        Text(TEXT("SHIELD BREAK"),754,Y,21,Tint(Sea,Alpha),Tall,Left,117);
    }
    float Reload=Who->ReloadPhase(),HealTime=Who->HealPhase();
    if(Reload>=0 || HealTime>=0)
    {
        double Fraction=FMath::Max(Reload,HealTime);
        Arc(O.X,O.Y,47,Tint(Night,.76),0,1,6);
        Arc(O.X,O.Y,47,HealTime>=0?Lime:Sea,0,Fraction,4);
        Text(HealTime>=0?TEXT("HEALING"):TEXT("RELOADING"),O.X,O.Y+76,22,Paper,Tall,Center,0,2);
    }
    else if(!Tool && Who->Gear.IsValidIndex(Who->Gun)&&Who->Gear[Who->Gun].Loaded==0)
    {
        Text(Who->Gear[Who->Gun].Spare?TEXT("R   RELOAD"):TEXT("OUT OF AMMO"),O.X,O.Y+75,24,Red,Tall,Center,0,2);
    }
}

void FUI::Compass(ANightFighter* Who)
{
    double Yaw=Who->Sight().Yaw;
    const double Y=Y0+44;
    const TCHAR* Names[]={TEXT("N"),TEXT("NE"),TEXT("E"),TEXT("SE"),TEXT("S"),TEXT("SW"),TEXT("W"),TEXT("NW")};
    for(int J=0;J<72;++J)
    {
        double Angle=FMath::FindDeltaAngleDegrees(Yaw,5.*J);
        if(FMath::Abs(Angle)>60.)continue;
        double U=800+Angle*5.6;
        double Opacity=1.-FMath::SmoothStep(43.,60.,FMath::Abs(Angle));
        C Mark=Tint(Paper,Opacity);
        if(J%9==0)Text(Names[J/9],U,Y,25,Mark,Tall,Center,0,2);
        else if(J%3==0)Text(FString::FromInt(5*J),U,Y,17,Mark,Bold,Center,0,1.5);
        else Rect(U-1,Y-(J%2?2:4),1.7,J%2?4:8,Mark);
    }
    Tri({793,Y+19},{807,Y+19},{800,Y+27},Lime,Lime,Lime);
    struct FPin {double Tip,At,Offset,Metres;int N;C Hue;};
    TArray<FPin,TInlineAllocator<4>> Pins;
    struct FLanding {Point Tip,Label; double Metres; int N; C Hue;};
    TArray<FLanding,TInlineAllocator<4>> Ground;
    const auto* Owner=State.FindSeat(P.CombatId());
    const Point Foot(Who->GetActorLocation());
    auto Project=[&](FVector World,Point& Pixel)
    {
        if(!P.ProjectWorldLocationToScreen(World,Pixel,true))return false;
        Pixel=(Pixel-Base)/S;
        return true;
    };
    if(Who->Hunt && Who->Hunt->Focus)
    {
        const auto& Hunt=*Who->Hunt->Focus;
        const auto* B=Hunt.Boss.Get();
        const bool Nearby=B && FVector::Dist2D(Who->GetActorLocation(),B->GetActorLocation())<6500;
        if(Nearby && B->Alive())
        {
            Cut(537,77,526,79,Tint(Night,.9),9,9);
            Text(Hunt.Name.ToUpper(),553,103,30,Sun,Tall);
            Text(Hunt.Region,1047,103,19,Paper,Bold,Right);
            Rect(554,130,492,10,Tint(Soft,.4));
            Rect(554,130,492.*B->Health/Hunt.Power,10,Sun);
            if(B->Arriving)Text(TEXT("IMMUNE   /   CLEAR 10 m"),800,177,20,Paper,Bold,Center,0,2);
            else if(!Hunt.Action.IsEmpty())Text(Hunt.Action,800,177,20,Paper,Bold,Center,0,2);
        }
        else if(Nearby && Hunt.Claim<0)
        {
            Point Q;
            if(Project(Hunt.Drop+FVector(0,0,83),Q) && Q.X>=0 && Q.X<=1600 && Q.Y<900)
            {
                const bool Reach=Who->NearbyPrize()==Hunt.Id;
                const double Metres=FVector::Dist(Hunt.Drop,Who->GetActorLocation())*.01;
                const double X=FMath::Clamp(Q.X,182.,1418.);
                const double Top=FMath::Clamp(Q.Y-88.,85.,730.);
                Cut(X-166,Top,332,67,Tint(Night,.90),8,8);
                Text(Hunt.Prize+TEXT("   +   ")+Hunt.Charm,X,Top+20,24,Sun,Tall,Center,307);
                if(Reach)
                {
                    Key(TEXT("E"),X-59,Top+48,26,22);
                    Text(TEXT("Collect both"),X+18,Top+48,17,Lime,Bold,Center);
                }
                else Text(FString::Printf(TEXT("Guardian reward   ·   %.0f m"),Metres),X,Top+48,16,Paper,Bold,Center);
            }
        }
        else if(Who->Hunt->Carrier)
        {
            const auto& HeldPost=*Who->Hunt->Carrier;
            Cut(540,78,520,82,Tint(Night,.93),9,9);
            Text(HeldPost.Charm.ToUpper()+TEXT("    /    ")+HeldPost.Prize,800,104,27,Sun,Tall,Center);
            Text(HeldPost.Stealth()?FString(TEXT("Silent   /   Map shows one extra circle")):
                FString::Printf(TEXT("Position broadcast in %.0f s"),HeldPost.Reveal-Who->Hunt->Age),800,138,19,Paper,Bold,Center);
            if(HeldPost.Id==1)Text(FString::Printf(TEXT("Still   %.0f / 15 s"),HeldPost.Still),800,183,20,Sea,Bold,Center,0,2);
            if(Who->Hunt->Age<HeldPost.Pulse)for(auto V:HeldPost.Echoes){Point Q;if(Project(V,Q))Sign(Star,Q.X,Q.Y,32,Red);}
        }
    }
    auto Bearing=[&](Point Location,const FString& Id)
    {
        const Point V=Location-Foot;
        const double Range=V.Size()*.01;
        if(NightRules::GroundMarker(Foot,Location))
        {
            // Drop selections and live pings share the same horizontal map
            // coordinates. Reconstruct the terrain (or water) under the tip.
            const double Height=ANightIsland::Height(Location.X,Location.Y);
            const auto* Beacon=P.Signals.Find(Id);
            const double Lift=Beacon?Beacon->Above:0.;
            const FVector CenterPoint(Location,FMath::Max(0.,Height)+Lift+4.);
            Point Dot;
            if(!Project(CenterPoint,Dot) || Dot.X<L || Dot.X>R || Dot.Y<Y0 || Dot.Y>Y1)return;
            const int N=SignalIndex(Id);
            const C Hue=SignalColor(Id);
            FVector ViewEye;
            FRotator ViewLook;
            P.GetPlayerViewPoint(ViewEye,ViewLook);
            const bool Occluded=ANightIsland::TerrainHorizon(ViewEye,Location)>CenterPoint.Z;
            const FVector Up=Height>0. && Lift<5.?ANightIsland::Normal(Location.X,Location.Y):FVector::UpVector;
            FVector U,W;
            Up.FindBestAxisVectors(U,W);
            Point A,B;
            // Project a tangent frame once. A gently pulsing ring follows
            // the slope, while the pointer stays legible even at grazing angles.
            if(!Occluded && Project(CenterPoint+U*62.,A) && Project(CenterPoint+W*62.,B))
            {
                A-=Dot;B-=Dot;
                const double Width=FMath::Max(A.Size(),B.Size());
                const double Scale=FMath::Clamp(Width,12.,48.)/FMath::Max(Width,.01)*(.96+.04*sin(T*4.));
                Point Last=Dot+A*Scale;
                for(int J=1;J<=24;++J)
                {
                    const double Phase=J*UE_DOUBLE_TWO_PI/24.;
                    const Point Next=Dot+(A*cos(Phase)+B*sin(Phase))*Scale;
                    Line(Last,Next,4.,Tint(Night,.5));
                    Line(Last,Next,2.,Tint(Hue,.9));
                    Last=Next;
                }
            }
            Ground.Add({Dot,Dot,Range,N,Hue});
            return;
        }
        const double Course=FMath::RadiansToDegrees(atan2(V.Y,V.X));
        const double Offset=FMath::FindDeltaAngleDegrees(Yaw,Course);
        const double HX=800+5.6*FMath::Clamp(Offset,-57.,57.);
        Pins.Add({HX,HX,Offset,V.Size()*.01,SignalIndex(Id),SignalColor(Id)});
    };
    if(P.HasMark)Bearing(P.Mark,P.CombatId());
    int SquadRows=0;
    for(const auto& Seat:State.Roster)
    {
        if(!State.Squad(P.CombatId(),Seat.User))continue;
        ++SquadRows;
        if(Seat.User==P.CombatId())continue;
        if(const auto* Mark=P.Signals.Find(Seat.User))Bearing(Mark->Spot,Seat.User);
    }
    // Preserve the actual bearings. Spread only the labels, keeping each
    // overlapping group centered over its mean bearing and inside the strip.
    Pins.Sort([](const FPin& A,const FPin& B){return A.Tip==B.Tip?A.N<B.N:A.Tip<B.Tip;});
    constexpr double Gap=108.;
    for(int I=0;I<Pins.Num();++I)
    {
        double Left=Pins[I].Tip;
        int First=I;
        while(First>0 && Pins[First-1].At+Gap>Left)
        {
            --First;
            Left=(Pins[First].Tip+(Left-Gap)*(I-First))/(I-First+1);
        }
        for(int J=First;J<=I;++J)Pins[J].At=Left+Gap*(J-First);
    }
    for(int I=0;I<Pins.Num();++I)
    {
        auto& PinSpot=Pins[I];
        PinSpot.At=FMath::Clamp(PinSpot.At,425.+Gap*I,1175.-Gap*(Pins.Num()-1-I));
        const Point Tip(PinSpot.Tip,Y+34.),Stem(PinSpot.At,Y+57.);
        Line(Tip,Stem,4.5,Tint(Night,.7));
        Line(Tip,Stem,2.,PinSpot.Hue);
        Disk(Tip.X,Tip.Y,4.8,Night);
        Disk(Tip.X,Tip.Y,3.,PinSpot.Hue);
    }
    // Keep living squadmates labelled at every range. Friend status alone
    // never discloses the position of a rival.
    struct FAlly {Point Tip,At; double Width; C Tone; int N; bool Down; FString Name;};
    TArray<FAlly,TInlineAllocator<3>> Allies;
    if(Owner && Owner->Team && !P.Watching)
    {
        for(TActorIterator<ANightFighter> It(P.GetWorld());It;++It)
        {
            if(*It==Who || It->Bot || !It->Alive() || !State.Squad(P.CombatId(),It->User))continue;
            const FVector Root=It->GetActorLocation();
            Point Label;
            if(!Project(Root+FVector(0,0,It->Ride?112.:134.),Label))continue;
            if(Label.X<L || Label.X>R || Label.Y>Y1)continue;
            if(Label.Y<Y0)
            {
                // At touching distance the head can be above the top of the view.
                // Keep its label visible as long as some of the body is on screen.
                Point Feet;
                if(!Project(Root-FVector(0,0,65.),Feet) || Feet.Y<Y0)continue;
            }
            Label.Y=FMath::Clamp(Label.Y,Y0+91.,Y1-19.);
            const C Tone=It->Downed?Red:SignalColor(It->User);
            const FString LabelText=It->Downed?TEXT("+  ")+It->Alias+TEXT("  ·  ")+FString::FromInt(It->Health):It->Alias;
            const double Width=FMath::Min(251.,Measure(LabelText,19,Bold).X+18.);
            Allies.Add({Label,Label,Width,Tone,SignalIndex(It->User),It->Downed,LabelText});
        }
    }
    // Give a downed teammate first choice of space. Ground pings can
    // move their badges without moving the projected terrain rings.
    Allies.Sort([](const FAlly& A,const FAlly& B)
    {
        if(A.Down!=B.Down)return A.Down;
        return A.Tip.Y==B.Tip.Y?A.N<B.N:A.Tip.Y>B.Tip.Y;
    });
    if(!Allies.IsEmpty() || !Ground.IsEmpty())
    {
        int FeedRows=0;
        const double Now=State.GetServerWorldTimeSeconds();
        for(const auto& Event:State.Feed)if(Now-Event.Time<=6.15)++FeedRows;
        using FSquadBounds=NightSquadLayout::FRect;
        NightSquadLayout::TLayout<TArray<FSquadBounds,TInlineAllocator<24>>> Layout(
            {L,Y0,R,Y1},HudLeft(),HudRight(),SquadRows,FeedRows,P.DisplayOptions.Current.Counter);
        for(const auto& Mark:Pins)
            Layout.Taken.Add({Mark.At-50.,Y+54.,Mark.At+50.,Y+84.});
        for(const auto& Ally:Allies)Layout.Tip(Ally.Tip.X,Ally.Tip.Y);
        for(const auto& Spot:Ground)Layout.Tip(Spot.Tip.X,Spot.Tip.Y);
        for(auto& Ally:Allies)
        {
            const auto Bounds=Layout.Place(Ally.Tip.X,Ally.Tip.Y-26.,Ally.Width,false);
            Ally.At=Point(Bounds.X(),Bounds.Y());
        }
        for(auto& Spot:Ground)
        {
            const auto Bounds=Layout.Place(Spot.Tip.X,Spot.Tip.Y-65.,86.,true);
            Spot.Label=Point(Bounds.X(),Bounds.Y());
        }
    }
    for(const FLanding& Spot:Ground)
    {
        Line(Spot.Tip,Spot.Label,4.5,Tint(Night,.8));
        Line(Spot.Tip,Spot.Label,2.,Spot.Hue);
        Disk(Spot.Tip.X,Spot.Tip.Y,6.,Night);
        Disk(Spot.Tip.X,Spot.Tip.Y,4.,Spot.Hue);
    }
    // Draw all leaders under the type, including leaders displaced sideways.
    for(const FAlly& Ally:Allies)
    {
        const Point Axis=(Ally.Tip-Ally.At).GetSafeNormal();
        const Point Head=Ally.Tip-Axis*8.,Wing(Axis.Y*5.5,-Axis.X*5.5);
        Line(Ally.At,Head,1.5,Ally.Tone);
        Tri(Head-Wing,Head+Wing,Ally.Tip,Ally.Tone,Ally.Tone,Ally.Tone);
    }
    for(const FLanding& Spot:Ground)
    {
        const double X=Spot.Label.X,At=Spot.Label.Y;
        Box(X-43.,At-15.,86.,30.,Tint(Night,.9),11.);
        if(Owner && Owner->Team)
        {
            Disk(X-26.,At,10.6,Spot.Hue);
            Text(FString::FromInt(Spot.N+1),X-26.,At,17,Night,Tall,Center,14.);
        }
        else Sign(Pin,X-26.,At,21.,Spot.Hue);
        Text(FString::Printf(TEXT("%.0f m"),Spot.Metres),X+11.,At,18,Spot.Hue,Bold,Center,51.);
    }
    for(const FPin& Mark:Pins)
    {
        const double At=Y+69.,HX=Mark.At;
        Box(HX-50.,At-15.,100.,30.,Tint(Night,.82),10.);
        if(Owner && Owner->Team)
        {
            Disk(HX-33.,At,10.6,Mark.Hue);
            Text(FString::FromInt(Mark.N+1),HX-33.,At,17,Night,Tall,Center,14.);
        }
        else Sign(Pin,HX-33.,At,21.,Mark.Hue);
        if(FMath::Abs(Mark.Offset)>57.)
        {
            const double Dir=Mark.Offset<0.?-1.:1.;
            const double AX=HX+Dir*47.;
            Tri({AX+Dir*4.,At},{AX-Dir*3.,At-5.},{AX-Dir*3.,At+5.},Mark.Hue,Mark.Hue,Mark.Hue);
        }
        const FString Range=Mark.Metres>=1000.?FString::Printf(TEXT("%.2f km"),Mark.Metres*.001):
            FString::Printf(TEXT("%.0f m"),Mark.Metres);
        Text(Range,HX+11.,At,18,Mark.Hue,Bold,Center,60.);
    }
    // A scope only catches light when the shooter is looking our way.
    // Project the sight, then trace it. A silhouette behind cover stays hidden.
    FVector CameraEye;
    FRotator CameraAim;
    P.GetPlayerViewPoint(CameraEye,CameraAim);
    // The interaction panel is only visible beside the door. Keep the
    // same server-clock countdown legible while approaching on foot or by car.
    for(TActorIterator<ANightAmbulance> Van(P.GetWorld());Van;++Van)
    {
        const float LeftSec=Van->Wait();
        if(LeftSec<=0.f)continue;
        const FVector Roof=Van->GetActorLocation()+FVector(0.,0.,341.);
        const double Distance=FVector::Dist(CameraEye,Roof);
        if(Distance>8500.)continue;
        Point Dot;
        if(!Project(Roof,Dot) || Dot.X<L+90. || Dot.X>R-90. || Dot.Y<Y0+127. || Dot.Y>Y1-75.)continue;
        FCollisionQueryParams Trace(SCENE_QUERY_STAT(NightClinicTimer),false,Who);
        Trace.AddIgnoredActor(*Van);
        if(Who->Ride)Trace.AddIgnoredActor(Who->Ride.Get());
        if(P.GetWorld()->LineTraceTestByChannel(CameraEye,Roof,ECC_Visibility,Trace))continue;
        const double A=1.-FMath::SmoothStep(6220.,8500.,Distance);
        const double X=Dot.X-85.,Top=Dot.Y-53.;
        Box(X,Top,170.,51.,Tint(Night,.9*A),10.);
        Sign(Heal,X+18.,Top+17.,19.,Tint(Sea,A));
        Text(TEXT("RECHARGING"),X+34.,Top+17.,18,Tint(Paper,A),Tall,Left,87.);
        Text(FString::Printf(TEXT("%ds"),FMath::CeilToInt(LeftSec)),X+158.,Top+17.,19,Tint(Sea,A),Tall,Right,36.);
        Box(X+12.,Top+33.,146.,8.,Tint(Paper,.22*A),4.);
        const double Width=146.*ANightAmbulance::Charge(LeftSec);
        if(Width>=1.)Box(X+12.,Top+33.,Width,8.,Tint(Sea,A),FMath::Min(4.,Width*.5));
    }
    const auto LensStar=[&](ANightFighter& Target)
    {
        if(!Target.IsAiming || Target.Gun!=NightRules::Sniper || !Target.Standing() ||
           Target.ReloadAt>0 || Target.SwapAt>0 || Target.SameSide(*Who,State))return;
        const auto Axis=Target.Sight().Vector();
        const FVector Lens=Target.AimOrigin()+Axis*33.+FVector(0,0,5.);
        const FVector ToEye=CameraEye-Lens;
        const double D=ToEye.Size();
        if(D<920. || D>56000.)return;
        const double Cos=(ToEye|Axis)/D;
        if(Cos<.983 || (CameraAim.Vector()|ToEye)>0.)return;
        Point Pixel;
        if(!P.ProjectWorldLocationToScreen(Lens,Pixel,true))return;
        const Point At=(Pixel-Base)/S;
        if(At.X<L || At.X>R || At.Y<Y0 || At.Y>Y1)return;
        FCollisionQueryParams Check(SCENE_QUERY_STAT(ScopeReflection),false,Who);
        Check.AddIgnoredActor(&Target);
        if(P.GetWorld()->LineTraceTestByChannel(CameraEye,Lens,ECC_Visibility,Check))return;
        const double Shine=FMath::SmoothStep(.983,.998,Cos)*(.72+.28*sin(7.6*P.Time()+Target.GetUniqueID()%31));
        const double Size=FMath::Lerp(7.5,4.,FMath::SmoothStep(8600.,49000.,D))*(.7+.44*Shine);
        Disk(At.X,At.Y,Size*1.67,Tint(Sun,Shine*.16));
        Disk(At.X,At.Y,Size*.77,Tint(Sun,Shine*.49));
        for(const Point Ray:{Point(2.,-.13),Point(.09,1.16)})
            Line(At-Ray*Size,At+Ray*Size,1.4,Tint(Paper,Shine*.88));
        Disk(At.X,At.Y,Size*.44,Tint(Paper,Shine));
    };
    // Only advertise this public crew when a guard is actually visible.
    for(TActorIterator<ANightFighter> It(P.GetWorld());It;++It)
    {
        if(It->Gun==NightRules::Sniper)LensStar(**It);
        const bool Mine=!P.Watching && !It->PursuedBy.IsEmpty() && It->PursuedBy==P.CombatId();
        if((!Mine && !It->IsGuard()) || !It->Standing())continue;
        const auto Head=It->GetActorLocation()+FVector(0,0,108);
        const double Dist=FVector::Dist(Head,Who->GetActorLocation());
        if(Dist>(Mine?11340.:5310.))continue;
        Point Pixel;
        if(!P.ProjectWorldLocationToScreen(Head,Pixel,true))continue;
        Point Flag=(Pixel-Base)/S;
        if(Flag.X<L || Flag.X>R || Flag.Y<Y0+93. || Flag.Y>Y1-28.)continue;
        FCollisionQueryParams Sight(SCENE_QUERY_STAT(GuardCrest),false,Who);
        Sight.AddIgnoredActor(*It);
        if(P.GetWorld()->LineTraceTestByChannel(Who->GetPawnViewLocation(),It->GetActorLocation()+FVector(0,0,35),ECC_Visibility,Sight))continue;
        if(Mine)
        {
            const double A=1.-FMath::SmoothStep(8130.,11340.,Dist);
            Disk(Flag.X,Flag.Y,15,Tint(Night,.9*A));
            Arc(Flag.X,Flag.Y,15,Tint(Sea,A),0,1,1.8);
            Sign(Shuffle,Flag.X,Flag.Y,19,Tint(Sea,A));
            if(Flag.Y>Y0+125.)
                Text(TEXT("RECOVER"),Flag.X,Flag.Y-26,17,Tint(Paper,A),Tall,Center,97,2);
            continue;
        }
        const double Alpha=1.-FMath::SmoothStep(3880.,5310.,Dist);
        Disk(Flag.X,Flag.Y,11,Tint(Night,.84*Alpha));
        Sign(Shield,Flag.X,Flag.Y+1,15,Tint(Sun,Alpha));
        Sign(Star,Flag.X,Flag.Y,7,Tint(Red,Alpha));
    }
    // Keep the marker attached to the actual floor even inside a tower.
    for(TActorIterator<ANightToken> It(P.GetWorld());It;++It)
    {
        if(!It->ForSquad(P.CombatId()))continue;
        Point Tip;
        const FVector At=It->Position();
        if(!Project(At+FVector(0,0,33),Tip) || Tip.X<L+70 || Tip.X>R-70 || Tip.Y<Y0+124 || Tip.Y>Y1+45)continue;
        const int Metres=FMath::CeilToInt(FVector::Distance(At,Who->GetActorLocation())*.01);
        const auto& Name=It->Patient->Alias;
        const double W=FMath::Clamp(Measure(Name,17,Bold).X+97.,146.,240.);
        const double X=FMath::Clamp(Tip.X,L+W*.5+6,R-W*.5-6);
        const double Top=FMath::Min(Tip.Y-66.,Y1-93.);
        Cut(X-W*.5,Top,W,53,Tint(Night,.86),9,7);
        Disk(X-W*.5+24,Top+26,15,Sun);
        Disk(X-W*.5+24,Top+26,12,Night);
        Sign(Heal,X-W*.5+24,Top+26,18,Sea);
        Text(Name,X-W*.5+47,Top+15,17,Paper,Bold,Left,W-55);
        Text(FString::Printf(TEXT("TOKEN  ·  %d m"),Metres),X-W*.5+47,Top+37,18,Sea,Tall,Left,W-55);
        Tri({X-6,Top+55},{X+6,Top+55},{X,Top+63},Sea,Sea,Sea);
    }
    for(const FAlly& A:Allies)
    {
        Box(A.At.X-.5*A.Width,A.At.Y-13.5,A.Width,27,Tint(Night,.78),8.);
        Text(A.Name,A.At.X,A.At.Y,19,A.Tone,Bold,Center,A.Width-10.);
    }
}
void FUI::InGame()
{
    auto* Who=P.Viewing();
    if(!Who)return;
    if(P.InputMap)MapPanel(Who,true);
    else PingLights();
    const FNightCircle Tide=State.Circle();
    const bool Danger=!Who->Gliding && !Tide.Contains(Who->GetActorLocation());
    const float Since=P.Time()-P.HurtTime;
    const float DamageAge=P.Time()-FMath::Max(Who->HealthFlash,Who->WardFlash);
    const C Pulse=Who->WardFlash>Who->HealthFlash?Sea:Red;
    if(!P.InputMap)
    {
        Fade(L,Y0,R-L,156,Tint(Night,.49),Tint(Night,0));
        Fade(L,Y1-231,R-L,231,Tint(Night,0),Tint(Night,.47));
    }
    if(Danger || Since<.93f || DamageAge<.83f)
    {
        auto Border=[&](C Edge,double Span)
        {
            const C SoftEdge=Tint(Edge,0);
            Fade(L,Y0,R-L,Span,Edge,SoftEdge);
            Fade(L,Y1-Span,R-L,Span,SoftEdge,Edge);
            Fade(L,Y0,Span*1.18,Y1-Y0,Edge,SoftEdge,true);
            Fade(R-Span*1.18,Y0,Span*1.18,Y1-Y0,SoftEdge,Edge,true);
        };
        if(Danger)Border(Hue(0x934fec,.43+.111*sin(T*5)),152);
        if(DamageAge<.83f)
        {
            const float FadeOut=1.f-FMath::SmoothStep(.012f,.83f,DamageAge);
            Border(Tint(Pulse,.49f*FadeOut),103.+53.*FadeOut);
            const float Shatter=P.Time()-Who->ShatterFlash;
            if(Shatter<.32f)Border(Tint(Sea,.67*(1.-Shatter/.32f)),47);
        }
        if(!P.InputMap && Since<.93 && P.DamageAngle<720)
        {
            double Angle=FMath::FindDeltaAngleDegrees(Who->Sight().Yaw,double(P.DamageAngle))/360.;
            Arc(800,450,104.,Tint(Night,.46),Angle-.058,Angle+.058,11);
            Arc(800,450,104.,Tint(Pulse,1.-Since),Angle-.057,Angle+.057,8);
        }
        if(Danger && !P.InputMap)
        {
            FVector2D To=(Tide.Moving?Tide.Next:Tide.Center)-Point(Who->GetActorLocation());
            double Direction=FMath::FindDeltaAngleDegrees(Who->Sight().Yaw,FMath::RadiansToDegrees(atan2(To.Y,To.X)));
            Point F(sin(Direction*PI/180),-cos(Direction*PI/180)),RightOf(-F.Y,F.X);
            Point V=Point(800,450)+F*135;
            Tri(V+F*12.,V+RightOf*10.-F*10.,V-RightOf*10.-F*10.,Lime,Lime,Lime);
            double Need=(To.Size()-(Tide.Moving?Tide.NextRadius:Tide.Radius))*.01;
            Box(646,185,308,46,Tint(Night,.86),10);
            Text(State.Practice?FString::Printf(TEXT("CLEAR SKIES    %.0f m"),Need):FString::Printf(TEXT("REACH SAFETY    %.0f m"),Need),800,207,27,Paper,Tall,Center);
        }
    }
    if(P.Service && (P.Service->ResumingRelay() || P.Service->HostAway))
    {
        Box(644,Y0+120,312,37,Tint(Night,.9),10.);
        Text(P.Service->ResumingRelay()?TEXT("RECONNECTING…"):TEXT("WAITING FOR HOST…"),
             800,Y0+138,23,Sea,Tall,Center);
    }
    if(P.InputMap)return;
    if(P.InventoryOpen()){Inventory(*Who);return;}
    if(!Who->Downed && (!Who->Ride || (Who->Passenger() && !Who->UsingTool())))Reticle(Who);
    // An amber, notched wave for gunfire, outside the red damage arc.
    // The pulse decays in place relative to the compass as the viewer turns.
    if(P.Hearing.Get()==Who)
    for(const auto& Burst:P.Gunfire.Bursts)
    {
        const double Age=P.Time()-Burst.At;
        if(Age<0. || Age>=NightRules::ShotLife)continue;
        const double A=FMath::FindDeltaAngleDegrees(Who->Sight().Yaw,Burst.Yaw)/360.;
        const double Kick=FMath::Exp(-Age*9.);
        const double Radius=156.+Kick*9.;
        const double Size=.30+.70*Burst.Strength;
        const double Alpha=(.29+.71*Burst.Strength)*(1.-FMath::SmoothStep(.44,double(NightRules::ShotLife),Age));
        const Point Forward(sin(2.*PI*A),-cos(2.*PI*A));
        const Point Side(-Forward.Y,Forward.X),At=Point(800,450)+Forward*Radius;
        const C Shade=Tint(Night,.79*Alpha),Amber=Hue(0xffaa35,Alpha),Core=Hue(0xffefbd,Alpha);
        const double Span=.025*Size;
        Arc(800,450,Radius,Shade,A-Span,A+Span,8.*Size);
        Arc(800,450,Radius,Amber,A-Span,A+Span,4.*Size);
        auto Arrow=[&](double D,double W,C Color)
        {
            Tri(At+Forward*(D*Size),At-(Side*W+Forward*3.)*Size,At+(Side*W-Forward*3.)*Size,Color,Color,Color);
        };
        Arrow(17.+Kick*4.,11.,Shade);
        Arrow(13.+Kick*4.,8.,Amber);
        Arrow(7.+Kick*4.,4.5,Core);
        if(Kick>.04)Arc(800,450,Radius-(12.-5.*Kick)*Size,Tint(Core,Kick*Alpha),A-.01*Size,A+.01*Size,2.8*Size);
    }
    Vitals(Who);
    if(!P.Watching && !Who->Downed && !Who->Gliding && (!Who->Ride || (Who->Passenger() && !Who->UsingTool())))GunRack(Who);
    MapPanel(Who,false);
    Compass(Who);
    if(P.DisplayOptions.Current.Counter)
    {
        const int Fps=P.DisplayOptions.SampleRate(GFrameCounter,FPlatformTime::Seconds());
        if(Fps>0)
        {
            const double X=HudRight()-313.,Y=Y0+91.;
            Box(X-48.,Y-16.,96.,32.,Tint(Night,.72),7);
            Text(FString::Printf(TEXT("%d FPS"),Fps),X,Y,17,Paper,Bold,Center,84.);
        }
    }
    auto X=HudLeft()+41,Y=Y0+47;
    const FNightSeat* MySeat=State.FindSeat(P.CombatId());
    if(MySeat && MySeat->Team && State.Roster.ContainsByPredicate([&](const auto& Seat)
        {return Seat.User!=P.CombatId() && Seat.Team==MySeat->Team;}))
    {
        // Keep stable squad order and match the color numbers used on pings.
        // An eliminated pawn stays in the list while spectating or waiting
        // for an ambulance. Do not substitute the spectated player's squad.
        int Slot=0;
        for(const FNightSeat& Seat:State.Roster)
        {
            if(Seat.Team!=MySeat->Team || Slot==4)continue;
            const ANightFighter* Mate=nullptr;
            for(TActorIterator<ANightFighter> It(P.GetWorld());It;++It)
                if(!It->Bot && It->User==Seat.User){Mate=*It;break;}
            const bool Dead=Mate && !Mate->Alive();
            const bool Down=Mate && Mate->Downed && !Dead;
            const bool Me=Seat.User==P.CombatId();
            const C Muted=Hue(0x969fac);
            const C Tone=Dead?Muted:Down?Red:SignalColor(Seat.User);
            const double Top=Y0+23.+Slot*58.;
            const double Bar=X+55,Span=187.;
            Cut(X-9,Top,321,53,Tint(Night,Dead?.54:.79),7,7);
            Portrait(Seat.Skin,X,Top+7,39);
            if(Dead)Box(X-3,Top+4,45,45,Hue(0x3c424c,.81),9);
            Disk(X+39,Top+41,12,Night);
            Disk(X+39,Top+41,10,Tone);
            Text(FString::FromInt(Slot+1),X+39,Top+41,16,Night,Tall,Center);
            Text(Seat.Alias,Bar,Top+16,19,Dead?Muted:Me?Lime:Paper,Bold,Left,Span-3);
            if(Mate && !Dead)
            {
                const C HP=Down?Red:Lime;
                Rect(Bar,Top+30,Span,5,Tint(Paper,.18));
                Rect(Bar,Top+37,Span,9,Tint(Paper,.18));
                if(Mate->Shield>0)Rect(Bar,Top+30,Span*Mate->Shield/100.,5,Sea);
                Rect(Bar,Top+37,Span*Mate->Health/100.,9,HP);
                Sign(Down?Heal:Heart,X+258,Top+36,16,HP);
                if(Down)Text(TEXT("DOWN"),X+300,Top+13,15,Red,Tall,Right);
                Text(FString::FromInt(Mate->Health),X+300,Top+36,21,Paper,Tall,Right,32);
            }
            else
            {
                if(Mate && Mate->TokenRecovered)
                {
                    Sign(Heal,Bar+8,Top+37,14,Sea);
                    Text(TEXT("TOKEN RECOVERED"),Bar+22,Top+37,16,Sea,Tall);
                }
                else Rect(Bar,Top+35,Span,6,Tint(Muted,.28));
                Text(Dead?TEXT("OUT"):TEXT("…"),X+300,Top+27,19,Muted,Tall,Right);
            }
            ++Slot;
        }
        Y+=Slot*58.-91.;
    }
    else
    {
        Portrait(Who->Skin,X,Y-17,52);
        Text(Who->Alias,X+69,Y,23,Paper,Bold,Left,248,2);
        Text(Book.Title(Who->Skin),X+69,Y+27,18,Sea,Bold,Left,242,1.7);
    }
    int Count=0;
    for(int I=State.Feed.Num()-1;I>=0;--I)
    {
        const auto& Event=State.Feed[I];
        double Age=State.GetServerWorldTimeSeconds()-Event.Time;
        if(Age>6.15)continue;
        double U=X,V=Y+90+Count*39;
        C Ink=Tint(Paper,1.-FMath::SmoothStep(4.8,6.15,Age));
        double A=FMath::Min(161.,Measure(Event.From,17).X);
        double B=FMath::Min(161.,Measure(Event.Victim,17).X);
        Box(U-7,V-16,A+B+91,32,Tint(Night,.65*Ink.A),8);
        Text(Event.From,U+4,V,17,Ink,Bold,Left,A);
        if(Event.Cause==NightRules::HammerElimination)HammerGlyph(*this,U+41+A,V,23.);
        else if(Event.Cause==NightRules::BarrelElimination)
            Text(TEXT("BOOM"),U+41+A,V,16,Tint(Sun,Ink.A),Tall);
        else if(Event.Cause==NightRules::MotorElimination)
        {
            const double Axle=U+41+A;
            const C Body=Tint(Sun,Ink.A);
            Box(Axle-16,V-4,32,10,Body,3);
            Line({Axle-10,V-4},{Axle-5,V-11},2.6,Body);
            Line({Axle-5,V-11},{Axle+5,V-11},2.6,Body);
            Line({Axle+5,V-11},{Axle+10,V-4},2.6,Body);
            for(double Side:{-9.,9.})
            {
                Disk(Axle+Side,V+6,5,Tint(Night,Ink.A));
                Disk(Axle+Side,V+6,2.6,Ink);
            }
        }
        else if(Event.Cause==NightRules::FallElimination)
            Text(TEXT("FALL"),U+41+A,V,16,Tint(Sun,Ink.A),Tall);
        else if(Event.Cause>NightRules::Sniper)Sign(Storm,U+41+A,V,24,Tint(Lilac,Ink.A));
        else Pic(NightRules::WeaponIcon(Event.Cause,Event.Tier,Event.Variant),U+14+A,V-11,53,22,Ink);
        Text(Event.Victim,U+73+A,V,17,Tint(Red,Ink.A),Bold,Left,B);
        ++Count;
    }
    if(P.Watching)
    {
        const bool Leave=P.SquadWatching || (P.Service && P.Service->Observing());
        const bool Friend=P.Service && P.Service->Seats.IsValidIndex(P.Service->Slot) &&
            P.Service->Seats.ContainsByPredicate([&](const auto& Member)
            {
                return Member.Id==Who->User && Member.Party==P.Service->Seats[P.Service->Slot].Party;
            });
        Box(559,Y1-132,482,93,Tint(Night,.90),16);
        const float Seconds=P.VacancyUntil-NightRules::Now(P.GetWorld());
        if(!P.Vacancy.IsEmpty() && Seconds>0 && P.Service && P.Service->Observing())
        {
            Box(559,Y1-204,482,62,Tint(Night,.95),14);
            Key(TEXT("E"),599,Y1-174,36,33);
            Text(TEXT("Take over ")+P.VacantName,635,Y1-174,20,Paper,Bold,Left,327);
            Text(FString::Printf(TEXT("%ds"),FMath::CeilToInt(Seconds)),1013,Y1-174,22,Sun,Bold,Right);
        }
        const bool Screening=P.ScreeningOpponent();
        Text((Screening?TEXT("SCREENING   /   "):Friend && !P.SquadWatching?TEXT("PARTY   /   "):TEXT("WATCHING   /   "))+Who->Alias.ToUpper(),
             800,Y1-102,27,Sea,Tall,Center,453);
        Text(Screening?TEXT("A / D   Switch player     •     Pings disabled"):
             Leave?TEXT("A / D   Switch player        Esc   Leave match"):TEXT("A / D   Switch player        Esc   Results"),
             800,Y1-65,19,Paper,Bold,Center,453);
        return;
    }
    if(Who->Downed)
    {
        Cut(536,Y1-114,528,70,Tint(Night,.9),9,8);
        const auto* Rescuer=Who->Rescuer.Get();
        Sign(Heal,575,Y1-80,39,Rescuer?Lime:Red);
        if(Rescuer)
        {
            Text(Who->RescueCount>1?FString::Printf(TEXT("%d teammates reviving you"),Who->RescueCount):
                 Rescuer->Alias+TEXT(" is reviving you"),615,Y1-92,22,Paper,Bold,Left,420);
            Cut(615,Y1-69,407,9,Tint(Paper,.19),3,3);
            if(Who->ReviveProgress()>0)Cut(615,Y1-69,407*Who->ReviveProgress(),9,Lime,3,3);
        }
        else
        {
            Text(TEXT("Crawl to a teammate for a revive"),615,Y1-94,23,Paper,Bold,Left,420);
            Text(TEXT("Middle click to ping for help"),615,Y1-65,18,Sea,Normal,Left,420);
        }
        return;
    }
    if(auto* Car=Who->Ride.Get())
    {
        const bool HasRack=Who->Passenger() && !Who->UsingTool();
        const bool Driver=Car->Driver==Who;
        const double At=HudRight()-369,Top=Y1-(HasRack?386.:Driver?227.:148.);
        if(Driver && FVector::DistSquared(Who->GetActorLocation(),Car->GetActorLocation())<600.*600.)
        {
            for(TActorIterator<ANightEvent> Bay(P.GetWorld());Bay;++Bay)
            {
                if(Bay->Kind!=ENightEvent::Garage)continue;
                const auto Offset=Bay->GetActorTransform().InverseTransformPosition(Car->GetActorLocation());
                if(FMath::Abs(Offset.X)>622 || FMath::Abs(Offset.Y)>285 || FMath::Abs(Offset.Z)>137)continue;
                Cut(At,Top-48,322,41,Tint(Night,.92),8,8);
                Sign(Heal,At+24,Top-28,23,Sea);
                Text(Car->HP>=Car->MaxHP?TEXT("HULL RESTORED"):Bay->Active?TEXT("REPAIRING VEHICLE"):TEXT("STOP IN THE MARKED BAY"),
                     At+45,Top-27,21,Bay->Active?Lime:Paper,Tall,Left,269);
                break;
            }
        }
        Cut(At,Top,322,Driver?192:113,Tint(Night,.86),12,10);
        Text(FString::FromInt(FMath::RoundToInt(FMath::Abs(Car->Speed())*.036)),At+18,Top+37,54,Sun,Tall,Left,85);
        Text(TEXT("km/h"),At+98,Top+46,19,Paper,Bold);
        const TCHAR* Surface=Car->Airborne()?TEXT("AIR"):Car->Traction()>.72f?TEXT("PAVED"):
            Car->Traction()>.17f?TEXT("DIRT"):TEXT("FIELD");
        const bool Short=Driver && Car->Motor.Sample.Ramp<0;
        const bool Jump=Driver && Car->Motor.Sample.Ramp>0 && !Car->Airborne();
        Text(Short?TEXT("SHORT"):Jump?TEXT("JUMP"):Surface,At+98,Top+22,15,
             Short?Sun:(Jump || Car->Airborne())?Lime:Sea,Bold,Left,54);
        Text(FString::Printf(TEXT("%s  %d/%d"),Car->ModelName(),Car->Aboard(),Car->Seats()),At+296,Top+25,23,Paper,Tall,Right,132);
        Cut(At+164,Top+47,132,10,Tint(Paper,.19),3,3);
        if(Car->HP>0)Cut(At+164,Top+47,132.*Car->HP/Car->MaxHP,10,Car->HP<134?Red:Lime,3,3);
        if(Driver)
        {
            const auto Power=Car->Resting()?Sun:Car->Boosting()?Lime:Sea;
            Key(TEXT("Shift"),At+55,Top+125,78,28);
            Text(Car->Resting()?TEXT("Rest"):TEXT("Boost"),At+106,Top+125,18,Power,Bold);
            Cut(At+174,Top+118,122,14,Tint(Paper,.19),3,4);
            if(Car->Fuel()>.005f)Cut(At+174,Top+118,122*Car->Fuel(),14,Power,3,4);
            const bool Retry=Short && FMath::Abs(Car->Speed())<100.f;
            Key(Retry?TEXT("S"):TEXT("Space"),At+55,Top+86,Retry?38:78,28);
            Text(Retry?TEXT("Back up"):TEXT("Brake"),At+106,Top+86,18,Paper,Bold,Left,80);
            Key(TEXT("R"),At+55,Top+164,38,28);
            Text(TEXT("Slop Radio"),At+106,Top+164,18,Paper,Bold);
            Text(Car->RadioOn()?TEXT("ON"):TEXT("OFF"),At+296,Top+164,22,
                 Car->RadioOn()?Lime:Tint(Paper,.72),Tall,Right);
        }
        else Text(TEXT("PASSENGER"),At+20,Top+86,22,Sun,Tall);
        Key(TEXT("E"),At+214,Top+86,33,28);
        Text(TEXT("Exit"),At+246,Top+86,18,Paper,Bold);
        return;
    }
    if(Who->Zipline())
    {
        Cut(530,Y1-157,540,50,Tint(Night,.86),7,8);
        Key(TEXT("Space"),590,Y1-132,78,29);
        Text(TEXT("Jump off"),643,Y1-132,20,Paper,Bold);
        Text(TEXT("Hold"),761,Y1-132,19,Paper,Bold);
        Key(TEXT("E"),828,Y1-132,35,29);
        Text(TEXT("to catch in midair"),858,Y1-132,20,Who->WantsCable?Lime:Paper,Bold);
        return;
    }
    auto MarkLoot=[&](const ANightSupply* Item,C PointerColor)
    {
        // A small pointer over the selected model disambiguates two
        // weapons of the same type without covering either silhouette.
        Point Pin;
        if(P.ProjectWorldLocationToScreen(Item->GetActorLocation()+FVector(0,0,53),Pin,true))
        {
            Pin=(Pin-Base)/S-Point(0.,46.);
            for(double Side:{-1.,1.})
            {
                const Point Tip=Pin+Point(Side*9.,-6.);
                Line(Pin,Tip,6.,Tint(Night,.91));
                Line(Pin,Tip,3.,PointerColor);
            }
        }
    };
    const double CardLeft=FMath::Min(1100.,HudRight()-389.-32.);
    if(Who->Gliding && Book.ShowHints)
    {
        Cut(607,Y1-176,386,55,Tint(Night,.84),8,9);
        Key(TEXT("W A S D"),680,Y1-149,99,31);
        Text(TEXT("Steer to land"),759,Y1-149,23,Paper);
    }
    else if(!Who->Helping && (Who->IsAiming || Who->LocalZoom>.1f))return;
    else if(const FNightUse Interact(*Who);Interact.Patient)
    {
        const auto* Mate=Interact.Patient;
        const bool Holding=Who->Raising==Mate;
        const double Portion=Mate->ReviveProgress();
        const int Hands=FMath::Max(1,int(Mate->RescueCount));
        const int LeftSec=FMath::CeilToInt((1.-Portion)*ANightFighter::ReviveSeconds/Hands);
        Cut(865,477,336,94,Tint(Night,.92),10,11);
        Key(TEXT("E"),905,519,40,40);
        const FString Action=Holding?(Hands>1?FString::Printf(TEXT("REVIVING  ×%d"),Hands):TEXT("REVIVING")):
            (Mate->RescueCount?TEXT("HOLD TO HELP"):TEXT("HOLD TO REVIVE"));
        Text(Action,942,502,24,Lime,Tall,Left,227);
        Text(Mate->Alias+FString::Printf(TEXT("   ·   %d s"),LeftSec),942,532,18,Paper,Bold,Left,232);
        Cut(893,552,278,7,Tint(Paper,.2),2,2);
        if(Portion>0.)Cut(893,552,278*Portion,7,Lime,2,2);
    }
    else if(const auto* Van=Interact.Van)
    {
        const bool Holding=Van->Active() && Van->Medic==Who;
        const auto* Mate=Van->Active()?Van->Patient.Get():ANightAmbulance::PatientFor(*Who);
        const int Seconds=FMath::CeilToInt(Van->Wait());
        const bool Can=Mate && !Seconds && (!Van->Active() || Holding);
        bool MissingToken=false;
        if(!Mate)for(TActorIterator<ANightToken> It(P.GetWorld());It;++It)
            if(It->ForSquad(P.CombatId())){MissingToken=true;break;}
        const float Portion=Van->Progress();
        Cut(865,477,336,94,Tint(Night,.92),10,11);
        if(Can)Key(TEXT("E"),905,519,40,40);
        else Sign(Heal,905,519,34,Seconds?Soft:Sea);
        Text(Seconds?TEXT("RECHARGING"):Van->Active()?(Holding?TEXT("BRINGING BACK"):TEXT("IN USE")):Can?TEXT("HOLD TO REVIVE"):TEXT("AMBULANCE"),
             942,502,24,Can?Lime:Sea,Tall,Left,227);
        FString Info=Seconds?FString::Printf(TEXT("Ready in %d s"),Seconds):
            Mate?Mate->Alias+FString::Printf(TEXT("   ·   %d s"),FMath::CeilToInt32((1.-Portion)*ANightAmbulance::HoldTime)):
            MissingToken?TEXT("Recover their token first"):TEXT("No teammate to return");
        Text(Info,942,532,18,Paper,Bold,Left,232);
        Cut(893,552,278,7,Tint(Paper,.2),2,2);
        const double Fill=Seconds?ANightAmbulance::Charge(Van->Wait()):Portion;
        if(Fill>0.)Cut(893,552,278*Fill,7,Seconds?Sea:Lime,2,2);
    }
    else if(Interact.Chest && Interact.Chest->Locked)
    {
        Cut(876,473,318,78,Tint(Night,.92),9,11);
        Sign(Shield,914,512,34,Sun);
        Text(TEXT("GUARDED LOOT"),950,497,25,Sun,Tall,Left,212);
        Text(TEXT("Clear the convoy guards"),950,527,18,Paper,Normal,Left,220);
    }
    else if(Interact.Chest)
    {
        Cut(876,473,292,78,Tint(Night,.92),9,11);
        Key(TEXT("E"),914,512,40,40);
        const bool Gold=Interact.Chest->IsLegendary();
        const bool Sunken=Interact.Chest->Sunken();
        Text(Sunken?TEXT("SUNKEN CHEST"):Gold?TEXT("LEGENDARY CHEST"):TEXT("OPEN CHEST"),950,497,25,Hue(Sunken?0x6be9ff:Gold?0xffe16b:0xffca60),Tall,Left,202);
        Text(Sunken?TEXT("Rare weapon + supplies"):Gold?TEXT("Epic or Legendary"):TEXT("Weapon + supplies"),950,527,18,Paper,Normal,Left,193);
    }
    else if(Interact.Fruit.Id!=INDEX_NONE || (Interact.Item && Interact.Item->Kind>NightRules::Ammo))
    {
        // Healing fruit can be eaten with a full bag. Pick berries before throwing.
        const bool Plant=Interact.Fruit.Id!=INDEX_NONE;
        const int Kind=Plant?Interact.Fruit.Kind():Interact.Item->Kind;
        const auto Fruit=Plant?Interact.Fruit:FNightFruit::FromKind(Kind);
        const bool Bottle=Kind==NightRules::Tonic,Shell=Kind==NightRules::Armor;
        const bool IsShield=Shell || Fruit.Blue;
        const bool Fits=Plant?Who->CanPack(IsShield,Fruit.Bounce):Who->CanTake(*Interact.Item);
        const int Quantity=Fruit.Bounce?FMath::Min(Fruit.Available,FNightFruit::Bunch-Who->StackSize(Who->BounceStack)):1;
        const C Accent=Fruit.Bounce?Lilac:IsShield?Sea:Lime;
        const bool PickOnly=Plant && Fruit.Bounce;
        if(!Plant)MarkLoot(Interact.Item,Accent);
        const double LeftEdge=Plant?876.:CardLeft;
        Cut(LeftEdge,473,346,PickOnly?80:119,Tint(Night,.92),9,11);
        Text(NightRules::ItemName(Kind).ToUpper(),LeftEdge+22.,497,25,Accent,Tall,Left,292);
        if(Fits)
        {
            Key(TEXT("E"),LeftEdge+38.,531,33,27);
            Text(Quantity>1?FString::Printf(TEXT("Pick up ×%d"),Quantity):FString(TEXT("Pick up")),LeftEdge+74.,531,18,Paper,Bold);
        }
        else Text(TEXT("No room   ·   Tab to manage"),LeftEdge+22.,531,17,Sun,Bold,Left,303);
        const int Gain=FMath::Min(IsShield?100-Who->Shield:100-Who->Health,Shell?Who->ShellGain:Bottle?Who->NectarGain:FNightFruit::Gain);
        if(!PickOnly && Who->CanUseNow(Kind))
        {
            Key(TEXT("B"),LeftEdge+38.,565,33,27);
            const FString Verb=Fruit.Bounce?FString(TEXT("Throw one")):Bottle?
                FString::Printf(TEXT("Drink   +%d HP in %.2f s"),Gain,NightRules::HealSeconds):
                FString::Printf(TEXT("%s   +%d %s"),Shell?TEXT("Apply"):TEXT("Eat"),Gain,IsShield?TEXT("shield"):TEXT("HP"));
            Text(Verb,LeftEdge+74.,565,18,Accent,Bold,Left,254);
        }
        else if(!PickOnly)Text(Who->HealAt>=0?TEXT("Drinking…"):IsShield?TEXT("Full shield"):TEXT("Full health"),LeftEdge+22.,565,17,Soft,Bold);
    }
    else if(ANightEvent::Springboard(*Who))
    {
        Cut(876,473,292,78,Tint(Night,.92),9,11);
        Key(TEXT("Space"),933,512,82,38);
        Text(TEXT("LAUNCH"),990,497,24,Lime,Tall,Left,168);
        Text(TEXT("Jump to boost"),990,527,17,Paper,Normal,Left,168);
    }
    else if(const auto* Activity=Interact.Action)
    {
        Cut(876,473,292,78,Tint(Night,.92),9,11);
        Key(TEXT("E"),914,512,40,40);
        Text(Activity->Verb(),950,497,24,Lime,Tall,Left,202);
        Text(Activity->Hint(),950,527,17,Paper,Normal,Left,196);
    }
    else if(auto* Car=Interact.Car)
    {
        Cut(876,473,292,78,Tint(Night,.92),9,11);
        Key(TEXT("E"),914,512,40,40);
        Text(FString::Printf(TEXT("%s %s"),Car->HasDriver()?TEXT("RIDE"):TEXT("DRIVE"),Car->ModelName()),950,498,24,Sun,Tall,Left,195);
        Text(FString::Printf(TEXT("%d/%d aboard   %d%% hull"),Car->Aboard(),Car->Seats(),FMath::RoundToInt(100.f*Car->HP/Car->MaxHP)),950,529,17,Paper,Normal,Left,198);
    }
    else if(auto* Item=Interact.Item)
    {
        const int Kind=Item->Kind,Model=Item->Cargo.Variant;
        MarkLoot(Item,Hue(Kind<NightRules::Ammo?NightRules::TierColor(Item->Cargo.Tier):NightRules::Color(Kind)));
        const bool Weapon=Who->Gear.IsValidIndex(Kind);
        const bool Trade=Who->NeedsHold(*Item);
        const auto* Match=Who->FindWeapon(Kind,Model);
        const int Tier=Match?Match->AfterPickup(Item->Cargo.Tier,Model):int(Item->Cargo.Tier);
        const bool Upgrade=Match && Tier>Match->Tier;
        const C Color=Hue(Weapon?NightRules::TierColor(Tier):NightRules::Color(Kind));
        FNightSlot DisplaySlot;
        DisplaySlot.Type=Kind;DisplaySlot.Variant=Model;DisplaySlot.Tier=Tier;
        DisplaySlot.Signature=Item->Cargo.Signature;
        const FString Title=Weapon?FString(Who->Profile(DisplaySlot).Name).ToUpper():
            NightRules::ItemName(Kind,Model).ToUpper();
        const float Hold=P.TradeProgress(Item);
        const double Width=Weapon?389.:313.;
        const double Height=Trade?151.:Weapon?128.:83.;
        Cut(CardLeft,473,Width,Height,Tint(Night,.91),9,11);
        Key(TEXT("E"),CardLeft+38.,514,40,40);
        Text(Title,CardLeft+74.,498,25,Color,Tall,Left,Weapon?200.:Width-92.);
        FString Effect=TEXT("Take available ammo");
        if(Kind==NightRules::Ammo && Who->Gear.IsValidIndex(Item->Cargo.AmmoFor))
        {
            const auto& Bag=Who->Gear[Item->Cargo.AmmoFor];
            Effect=FString::Printf(TEXT("+%d %s ammo"),Who->SharedRounds(*Item),NightRules::Gun(Bag.Type,Bag.Variant).Class);
        }
        if(Weapon)
        {
            const auto Stats=Who->Profile(DisplaySlot);
            Pic(NightRules::WeaponIcon(Kind,Item->Cargo.Tier,Model),CardLeft+285.,477,88,38,Paper);
            Text(Stats.Role,CardLeft+74.,524,20,Paper,Bold,Left,Width-88.);
            Effect=NightRules::Rarity(Tier);
            if(Upgrade)Effect=FString::Printf(TEXT("Upgrade to %s"),NightRules::Rarity(Tier));
            else if(Match)Effect=FString::Printf(TEXT("+%d ammo"),FMath::Min(
                Item->Cargo.Recovered()?Item->Cargo.Rounds():Stats.Supply,Who->AmmoRoom(Kind,false)));
            const auto Next=NightRules::Part(Kind,Tier,Model);
            const FString Detail=Upgrade?FString(Next.Name)+TEXT("   ")+Next.Benefit():
                Match?FString(TEXT("Press E to collect")):
                FString::Printf(TEXT("%s   %d / %d"),Stats.Trait,Item->Cargo.Recovered()?int(Item->Cargo.Loaded):Stats.Magazine,
                    Item->Cargo.Recovered()?int(Item->Cargo.Reserve):Stats.Supply);
            Text(Detail,CardLeft+74.,577,17,Soft,Normal,Left,Width-88.);
            if(Trade)
            {
                const auto& Old=NightRules::Gun(Who->Gun,Who->Gear[Who->Gun].Variant);
                Text(TEXT("HOLD"),CardLeft+38.,548,15,Sun,Bold,Center,64);
                Text(Upgrade?FString(TEXT("Hold E to combine")):FString::Printf(TEXT("Swap out %s · %s"),Old.Name,Old.Role),CardLeft+74.,599,17,Sun,Bold,Left,Width-89.);
                Rect(CardLeft+10.,613,Width-22.,5,Tint(Paper,.25));
                if(Hold>0.f)Rect(CardLeft+10.,613,(Width-22.)*Hold,5,Sun);
            }
        }
        Text(Effect,CardLeft+74.,Weapon?551:529,18,Weapon?Color:Paper,Normal,Left,Width-88.);
    }
    else if(Book.ShowHints && State.BattleSeconds()<31. && !Who->IsAiming)
    {
        const double Mid=(HudLeft()+428.+HudRight()-604.)*.5;
        Text(TEXT("E  Loot    Hold E  Upgrade / swap"),Mid,Y1-81,18,Paper,Bold,Center,266,1.8);
        Text(TEXT("R  Reload   M  Map   Tab  Inventory"),Mid,Y1-54,18,Paper,Bold,Center,310,1.8);
    }
}

// The post-match Blender animates the existing portrait and draws the
// vortex in screen space. Its clock starts once, when the card first appears.
static void Vortex(FUI& UI,const FString& Skin,double X,double Y,double Clock)
{
    const double Draw=FMath::SmoothStep(.18,1.54,Clock);
    const double Release=FMath::SmoothStep(1.65,2.23,Clock);
    const double Charge=FMath::SmoothStep(.01,.32,Clock)*(1.-Release);
    const double Glint=FMath::Max(0.,1.-FMath::Abs(Clock-1.65)*4.6);
    const double T=Clock*.19+2.12*Draw*Draw;
    const C Glow=FMath::Lerp(Lilac,Sea,Draw);
    UI.Disk(X,Y,52,Tint(Blue,.96));
    UI.Disk(X,Y,50,Tint(Glow,.33*Charge));
    UI.Disk(X,Y,44,Tint(Night,.96));
    for(int N=0;N<6 && Charge>0.;++N)
    {
        const double A=T+N*.16667;
        const double W=1.+3.*(N%2);
        UI.Arc(X,Y,49-5.*(N%2),Tint(N%2?Sea:Lilac,Charge),A,A+.112,W);
    }
    if(Draw<1.)
    {
        if(auto* Icon=UI.H.Icon(Skin))
        {
            // Split the portrait into staggered spiralling strips. These
            // close on the downbeat without requesting a skin-specific clip.
            for(int I=0;I<12;++I)
            {
                const double Turn=FMath::SmoothStep(.04+.027*I,.72+.024*I,Draw);
                const double W=94.*(1.-Turn);
                const double Side=sin(I*1.21+Turn*9.)*Turn*W*.52;
                UI.Pic(Icon,X-.5*W+Side,Y+W*(I/12.-.5),W,W/12.+.36,
                    FMath::Lerp(Paper,Glow,Turn),Point(0.,I/12.),Point(1.,1./12.));
            }
        }
        else UI.Sign(Star,X,Y,57.*(1.-Draw),Glow);
    }
    for(int N=0;N<15 && Charge>0.;++N)
    {
        const double Phase=FMath::Frac(T+N*.381966);
        const double A=2.*PI*(N*.137+T+Phase*.15);
        const double Radius=9.+(36.+12.*Release)*(1.-Phase);
        UI.Sign(Star,X+Radius*cos(A),Y+Radius*sin(A),4.+6.*Phase,Tint(N%2?Sea:Paper,Charge*(1.-Phase)));
    }
    if(Glint>0.)
    {
        UI.Disk(X,Y,48*Glint,Tint(Paper,.84*Glint));
        UI.Sign(Star,X,Y,125.*Glint,Tint(Paper,Glint));
    }
    if(Release>0.)
    {
        const double Stamp=FMath::SmoothStep(1.86,2.28,Clock);
        if(Stamp>0.)
        {
            UI.Box(X-53,Y-53,106,106,Tint(Soft,.3*Stamp),9);
            UI.Pic(UI.H.Icon(Skin),X-50,Y-50,100,100,Tint(Paper,.60*Stamp));
            UI.Box(X-52,Y-52,104,104,Tint(Night,.42*Stamp),8);
        }
        UI.Sign(Shuffle,X,Y,48.*Release,Tint(Sea,Release));
    }
}
void FUI::Result()
{
    if(P.ShowingBurst())
    {
        // Close over the impact camera before handing off to the podium,
        // including the squad backdrop and a losing squad's match report.
        const float Reel=State.ReplayAge();
        if(Reel>=0.f)
        {
            const float Shade=FMath::SmoothStep(.76f,1.10f,Reel-State.FinalShot.SlowSeconds());
            if(Shade>0.f)Rect(L,Y0,R-L,Y1-Y0,Tint(Night,Shade));
        }
        return;
    }
    const bool Won=P.Position==1;
    const bool Squad=P.SquadResults();
    const bool End=State.Phase==ENightPhase::Results;
    const ANightFighter* Winner=End?(Won?P.Fighter():State.ChampionPawn()):nullptr;
    const double Age=Winner && Winner->Winner?Winner->CelebrationTime():20.;
    if(Age<0.)
    {
        const double Shade=FMath::SmoothStep(-.36,-.028,Age);
        Rect(L,Y0,R-L,Y1-Y0,Tint(Night,Shade));
        return;
    }
    if(P.ShowReport && !P.ReportRows.IsEmpty()){MatchReport();return;}
    const bool Solo=P.GetNetMode()==NM_Standalone;
    const auto* Look=Book.Find(P.ReviewKey);
    const bool Sub=!P.PlayingFor.IsEmpty();
    const bool Kept=Sub || Won || (Look && Look->Kept());
    const bool CanLeave=Solo || !P.IsHost() || End || P.CanLeaveEarly();
    const C HueA=Won?Sun:Sea;
    Fade(L,Y0,930.-L,Y1-Y0,Hue(0x11122e,.96),Hue(0x0c1738,0),true);
    Fade(L,Y1-322,R-L,322,Tint(Night,0),Tint(Night,.92));
    double X=88,Y=119;
    Sign(Won?Crown:Star,X+20,Y,41,HueA);
    Text(Won?(Squad?TEXT("SQUAD VICTORY"):TEXT("LAST ONE STANDING")):TEXT("MATCH REPORT"),X+64,Y,31,HueA,Tall,Left,448,2);
    FString Place=FString::Printf(TEXT("#%d"),P.Position);
    double Size=Text(Place,X,Y+102,167,Paper,Tall,Left,376,4);
    Text(FString::Printf(TEXT("/ %d"),P.FieldSize),X+Size+26,Y+132,62,HueA,Tall,Left,165,2);
    if(Won)Text(TEXT("YOU WIN"),X,Y+225,71,Lime,Tall,Left,480,3);
    else Text(TEXT("Eliminated by ")+P.Reason,X,Y+213,26,Paper,Bold,Left,530,2);
    Sign(Target,X+16,Y+289,29,Sea);
    Text(FString::Printf(TEXT("%d %s"),P.Eliminations,P.Eliminations==1?TEXT("elimination"):TEXT("eliminations")),X+44,Y+289,23,Paper,Bold,Left,179,1.8);
    if(!P.ReportRows.IsEmpty())
    {
        const auto& Row=P.ReportRows[0];
        Text(FString::Printf(TEXT("·   %d damage   ·   %s accuracy"),Row.Damage,*Row.Accuracy()),
             X+230,Y+289,20,Sea,Bold,Left,347,1.8);
        Button(TEXT("report"),P.ReportRows.Num()>1?TEXT("SQUAD STATS"):TEXT("MATCH STATS"),X,613,349,61,false,List);
        Key(TEXT("Tab"),X+405,644,61,34);
    }
    Box(X-4,461,491,130,Tint(Night,.87),22);
    const bool Retired=Look && Look->Retired();
    if(!Won && !Kept && !Retired)
    {
        if(P.BlendStarted<0)P.BlendStarted=P.Time();
        const float Clock=FMath::Max(0.f,P.Time()-P.BlendStarted);
        if(Clock<2.44f)
        {
            if(auto* Audio=P.GetWorld()->GetSubsystem<UNightSound>())Audio->Blend(Clock);
            Vortex(*this,P.ReviewKey,X+67,526,Clock);
        }
        else Vortex(*this,P.ReviewKey,X+67,526,2.44);
    }
    else Portrait(P.ReviewKey,X+14,473,105);
    const bool Milestone=!Sub && Won && Look && (Look->Victories==1 || Look->Victories==3 || Look->Victories==10);
    const auto Tone=Kept && Look?Crests::Tone(Look->Trim()):Sea;
    Sign(Sub?People:Kept?Crown:Retired?Close:Shuffle,X+162,499,29,Tone);
    if(Milestone)
        Text(Crests::Name(Look->Trim()).ToUpper()+TEXT(" CREST EARNED"),
             X+286,Y+227,21,Tone,Tall,Left,251,1.5);
    const FString Caption=Sub?TEXT("SUBSTITUTE"):Look?Look->ResultCaption(Won):Won?TEXT("YOURS TO KEEP"):TEXT("IN THE BLENDER");
    Text(Caption,X+187,499,25,Tone,Tall,Left,285);
    Text(Sub?TEXT("Locker unchanged"):Book.Title(P.ReviewKey),X+149,549,Sub?26:38,Paper,Bold,Left,303);
    if(End&&!Won)
    {
        Box(R-444,Y0+37,397,77,Tint(Night,.83),14);
        Sign(Crown,R-395,Y0+75,38,Sun);
        Text(State.ChampionName+TEXT(" wins"),R-354,Y0+74,24,Paper,Bold,Left,283);
    }
    if(Squad)SquadLineup();
    if(!Sub && !P.RecoveredSkin.IsEmpty())
    {
        const double GiftX=Squad?X:X+454,GiftY=Squad?805.:615.;
        Box(GiftX,GiftY,297,55,Tint(Night,.88),12);
        Sign(Shuffle,GiftX+25,GiftY+27,25,Sea);
        Text(TEXT("Another trial earned"),GiftX+48,GiftY+18,16,Sea,Bold,Left,245);
        Text(Book.Title(P.RecoveredSkin),GiftX+48,GiftY+39,17,Paper,Bold,Left,244);
    }
    double Top=709;
    if(CanLeave)
    {
        FString Action=Solo?TEXT("LOBBY"):P.IsHost()?TEXT("RETURN TO CREW"):TEXT("LEAVE ROOM");
        const bool Waiting=P.LeavingEarly || (P.Service && P.Service->Returning());
        if(P.Service && P.Service->Matched())Action=Waiting?TEXT("SAVING…"):TEXT("RETURN TO PARTY");
        if(P.IsHost() && !End && !Solo)Action=TEXT("LEAVE MATCH");
        Button(TEXT("home"),Action,X,Top,363,78,true,Arrow,!Waiting);
        if(!End&&!Won)Button(TEXT("spectate"),TEXT("Watch"),X+388,Top,174,78,false,Eye);
    }
    else
    {
        Button(TEXT("spectate"),TEXT("WATCH MATCH"),X,Top,369,78,true,Eye);
        Text(TEXT("Your crew returns when the match ends."),X,829,20,Paper,Normal);
    }
    if(Age<.39)Rect(L,Y0,R-L,Y1-Y0,Tint(Night,1.-FMath::SmoothStep(.03,.39,Age)));
}
}
