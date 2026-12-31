#include "NightCanvas.h"
#include "NightCrests.h"
#include "Misc/CommandLine.h"
#include "NightRules.h"
#include "NightBoarding.h"
#include "NightPilot.h"
#include "NightUpdate.h"
#include "NightOnline.h"
#include "NightFighter.h"
#include "NightBook.h"
#include "NightForge.h"
#include "NightStage.h"
#include "Performer.h"
#include "NightIsland.h"
#include "Engine/Texture2D.h"
#include "GeneralProjectSettings.h"
#include "GameFramework/PlayerController.h"

namespace Ink
{
void FUI::Draw()
{
#if !UE_BUILD_SHIPPING
    if(P.PrintStyle>=0)
    {
        // Web layouts place the wordmark separately, including on narrow screens.
        if(FParse::Param(FCommandLine::Get(),TEXT("NightPosterBare")))return;
        const auto FadeColor=Hue(0x080e2a);
        Fade(L,Y0,811.-L,Y1-Y0,Tint(FadeColor,.98),Tint(FadeColor,0.),true);
        Fade(L,Y0,640.-L,Y1-Y0,Tint(FadeColor,.65),Tint(FadeColor,0.),true);
        Fade(L,Y1-211.,R-L,211.,Tint(FadeColor,0.),Tint(FadeColor,.76));
        Pic(TEXT("Wordmark"),66,245,578,301);
        Text(TEXT("WIN THE MATCH. KEEP THE SKIN."),90,604,41,Paper,Tall,Left,527,2);
        Flush();
        return;
    }
#endif
    const bool Updating=P.Service && P.Service->Updating();
    if(P.Patch && (P.Patch->Installing || Updating))
    {
        H.Buttons.Reset();
        Rect(L,Y0,R-L,Y1-Y0,Tint(Night,.88));
        Sign(Replay,800,367,52,Sea);
        const bool Leaving=Updating && !P.Service->Saving() && (P.Service->InParty() || P.Service->Queued);
        const auto* Title=Updating?(Leaving?TEXT("LEAVING PARTY"):TEXT("SYNCING")):
            P.Patch->Closing?TEXT("RESTARTING"):TEXT("INSTALLING UPDATE");
        Text(Title,800,444,62,Paper,Tall,Center);
        Text(Updating?TEXT("PromptKnight will restart automatically."):
            TEXT("Checking the game files before restarting PromptKnight."),800,502,23,Paper,Bold,Center,890);
        Flush();
        return;
    }
    if(State.Phase==ENightPhase::Countdown)
    {
        H.Buttons.Reset();
        const bool Waiting=State.LaunchAt<=0;
#if !UE_BUILD_SHIPPING
        static const bool ColdHUD=FParse::Param(FCommandLine::Get(),TEXT("NightColdHUD"));
        if(!ColdHUD)
#endif
        {
            // The empty inventory shows one silhouette for each weapon.
            // Decode at most one per loading frame, before controls go live.
            if(H.ReadySlots<5)H.Icon(NightRules::WeaponIcon(H.ReadySlots++,0));
            else if(!Waiting)
            {
                // Don't ask for an unfinished custom download. The roster is
                // stable after boarding and can include up to four portraits.
                if(const FNightSeat* Local=State.FindSeat(Book.PlayerId))
                    for(const FNightSeat& Seat:State.Roster)
                    {
                        if(Seat.User!=Local->User && (!Local->Team || Seat.Team!=Local->Team))continue;
                        if(Seat.Skin.IsEmpty() || H.Textures.Contains(Seat.Skin))continue;
                        H.Icon(Seat.Skin);
                        break;
                    }
            }
            // Practice skips drop selection. Give the artist the finished
            // island during the same countdown the online map would use.
            if(State.Practice && !Waiting)H.Atlas();
        }
        if(!Waiting && !State.Practice && P.BoardingPawn())
        {
            ReadOnly=false;
            MapPanel(P.BoardingPawn(),true);
            Flush();
            return;
        }
        const double Span=NightRules::BoardingSeconds(State.Practice);
        const double Q=Waiting?Span:FMath::Clamp(double(State.UntilLaunch()),0.,Span);
        const double Phase=1.-Q/Span;
        Fade(L,Y0,R-L,172,Tint(Night,.75),Tint(Night,0));
        Fade(L,Y1-394,R-L,394,Tint(Night,0),Tint(Night,.93));
        const double Iris=FMath::SmoothStep(.18,.56,double(P.StageAge));
        Rect(L,Y0,R-L,Y1-Y0,Tint(Night,1.-Iris));
        const double Y=737.+32.*(1.-Iris);
        Sign(Pin,87,Y-72,32,Lime);
        Text(State.Practice?TEXT("ISLAND PRACTICE"):TEXT("BATTLE ROYALE"),115,Y-72,25,Lime,Bold,Left);
        Text(TEXT("LANTERN SHOALS"),65,Y,96,Paper,Tall,Left,890,2);
        Text(State.Practice?FString(TEXT("Free roam")):FString::Printf(TEXT("%d players"),State.Field),72,Y+74,24,Paper,Bold);
        Disk(236,Y+74,4,Sea);
        Text(P.SkinName(),261,Y+74,24,Paper,Bold,Left,467);
        Box(72,Y+113,1456,5,Tint(Paper,.23),2);
        const float Land=FNightBoarding::Land(State);
        const double Progress=Waiting?.43*Land+.21*P.PreparedCount/FMath::Max(1,State.Field):.64+.36*Phase;
        if(Progress>0.)Box(72,Y+113,1456*Progress,5,Lime,2);
        FString Caption=State.Practice?TEXT("READY TO EXPLORE"):TEXT("READY TO DROP");
        if(Waiting)
        {
            Caption=Land<1.f?FString::Printf(TEXT("PREPARING THE ISLAND   %d%%"),FMath::FloorToInt(Land*100.f)):
                P.PreparedCount<State.Field?
                FString::Printf(TEXT("FITTING CHARACTERS   %d / %d"),P.PreparedCount,State.Field):TEXT("FORMING UP");
        }
        const double RightEdge=Waiting?1526:1425;
        Text(Caption,RightEdge,Y+47,33,Lime,Tall,Right);
        if(!Waiting)
        {
            Disk(1490,Y+49,37,Tint(Night,.82));
            Arc(1490,Y+49,37,Lime,0.,1.-Phase,5);
            Text(FString::FromInt(FMath::Max(1,FMath::CeilToInt(Q))),1490,Y+48,46,Paper,Tall,Center);
        }
        Flush();
        return;
    }
    if(P.Modal==ENightPopup::Production && P.Forge->Studying && P.Forge->SampleRig &&
       !P.InBattle() && State.Phase!=ENightPhase::Countdown)
    {
        InspectFitting();
        Flush();
        return;
    }
    ReadOnly=P.Modal!=ENightPopup::None || State.Phase==ENightPhase::Countdown;
    if(P.InBattle())
    {
        if(P.Screen==ENightScreen::Field)InGame();
        else Result();
    }
    else
    {
        Fade(L,Y0,R-L,164,Tint(Night,.74),Tint(Night,0));
        Fade(L,Y1-225,R-L,225,Tint(Night,0),Tint(Night,.85));
        if(P.Screen!=ENightScreen::Studio)
        {
            Rect(L,Y0,120-L,Y1-Y0,Hue(0x080d27,.79));
            Fade(120,Y0,726,Y1-Y0,Hue(0x080d27,.79),Hue(0x131535,0),true);
        }
        if(P.Stage && P.Stage->Changing && (P.Screen==ENightScreen::Play || P.Screen==ENightScreen::Locker || P.Screen==ENightScreen::Profile))
        {
            const double X=P.Screen==ENightScreen::Play?1075.:1137.;
            Fade(585,Y0,180,Y1-Y0,Tint(Night,0),Tint(Night,.67),true);
            Rect(765,Y0,R-765,Y1-Y0,Tint(Night,.67));
            if(auto* Icon=H.Icon(Book.Selected))Pic(Icon,X-72,299,144,144);
            Text(P.Stage->Missing?TEXT("Checking skin…"):TEXT("Preparing skin…"),X,474,32,Paper,Tall,Center);
        }
        switch(P.Screen)
        {
        case ENightScreen::Play: Lobby();break;
        case ENightScreen::Locker: Collection();break;
        case ENightScreen::Profile: Profile();break;
        case ENightScreen::Studio:
            if(!P.CanUseMotionLab())break;
            if(P.Stage && P.Stage->Changing)
            {
                Rect(L,Y0,R-L,Y1-Y0,Tint(Night,.72));
                Text(P.Stage->Missing?TEXT("Skin unavailable"):TEXT("Preparing motion"),800,429,46,Paper,Tall,Center);
                Text(P.Stage->Missing?TEXT("Select another skin or try again shortly."):P.LabTitle(P.StudioKey),
                     800,481,22,Sea,Bold,Center,620);
                if(!P.FullStage)Button(TEXT("catalog"),TEXT("ALL SKINS"),675,526,250,53,false,List);
            }
            else Studio();
            break;
        case ENightScreen::Network: Group();break;
        case ENightScreen::Room: Room();break;
        default:break;
        }
        if(!P.FullStage)
        {
            Top();
            if(!ReadOnly && P.Service && P.Service->PartyContact.IsEmpty())InviteToast();
        }
        if(!ReadOnly && P.Service && !P.Service->PartyContact.IsEmpty())PartyContext();
        if(P.Screen==ENightScreen::Play || P.Screen==ENightScreen::Network || P.Screen==ENightScreen::Room)
        {
            // The handshake stays at the first compatible patch, and the
            // updater can already be offering a different version.
            const auto& Installed=GetDefault<UGeneralProjectSettings>()->ProjectVersion;
            if(!Installed.IsEmpty())
                Text(TEXT("v")+Installed,R-24,Y1-24,17,Tint(Paper,.78),Mono,Right,88,1.5);
        }
    }
    if(P.Modal!=ENightPopup::None)
    {
        H.Buttons.Reset();
        ReadOnly=false;
        Dialog();
    }
    const double UpgradeBottom=UpgradeCard();
    if(P.Time()<P.ToastEnd && !P.Message.IsEmpty() && !P.InputMap && !P.InventoryOpen() && P.Modal==ENightPopup::None && P.Screen!=ENightScreen::Result)
    {
        double Width=FMath::Min(801.,Measure(P.Message,22).X+62);
        // The waypoint distance sits 123 units below the safe top.
        double At=P.InBattle()?Y0+(P.HasMark?175.:147.):107.;
        if(UpgradeBottom>0.)At=UpgradeBottom+34.;
        Box(800-Width*.5,At-26,Width,52,Tint(Night,.96),14);
        Text(P.Message,800,At,22,Paper,Bold,Center,Width-30);
    }
    Flush();
}

void FUI::Top()
{
    double Y=Y0+52;
    Pic(TEXT("Brand"),41,Y-32,66,66);
    if(P.HostingOnly || (P.Service && P.Service->Matched()))
    {
        Text(TEXT("MULTIPLAYER"),146,Y,26,Paper,Tall);
        return;
    }
    Tap(TEXT("play"),34,Y-33,80,66);
    const bool LAN=State.InRoom();
    const bool SocialAccess=P.Service && !LAN && P.GetNetMode()==NM_Standalone;
    const bool Browsing=SocialAccess && P.Service->SignedIn() && P.Screen==ENightScreen::Network && P.Service->Panel==1;
    struct FTab {const TCHAR* Name;const TCHAR* Label;ENightScreen Page;};
    const FTab Tabs[]={{TEXT("play"),LAN?TEXT("CREW"):TEXT("PLAY"),LAN?ENightScreen::Room:ENightScreen::Play},
                       {TEXT("locker"),TEXT("LOCKER"),ENightScreen::Locker},
                       {TEXT("studio"),TEXT("MOTION LAB"),ENightScreen::Studio},
                       {TEXT("lan"),TEXT("MULTIPLAYER"),ENightScreen::Network}};
    double X=147;
    for(const auto& Tab:Tabs)
    {
        if(Tab.Page==ENightScreen::Studio && !P.CanUseMotionLab())continue;
        if(LAN && Tab.Page==ENightScreen::Network)continue;
        double Width=Measure(Tab.Label,26,Tall).X+43;
        bool Here=P.Screen==Tab.Page && !Browsing;
        bool Hover=Hot(Tab.Name);
        if(Here || Hover)Cut(X,Y-23,Width,46,Here?Paper:Tint(Paper,.18),9,7);
        Text(Tab.Label,X+Width*.5,Y,26,Here?Night:Paper,Tall,Center,0,Here?0:2);
        Tap(Tab.Name,X,Y-27,Width,54);
        X+=Width+8;
    }
    Small(TEXT("help"),List,1468,Y,46);
    Small(TEXT("options"),Options,1528,Y,46);
    const bool Guest=P.Service && !P.Service->SignedIn() && !LAN && P.GetNetMode()==NM_Standalone;
    const double W=FMath::Min(Guest?218.:245.,Measure(Book.SafeName(),22).X+70);
    const double TabEnd=X;
    if(SocialAccess)
    {
        Small(TEXT("net.openfriends"),People,1408,Y,46,Browsing);
        const int Notices=P.Service->FriendNotices();
        if(Notices>0)
        {
            const FString Badge=Notices>99?TEXT("99+"):FString::FromInt(Notices);
            const double BW=FMath::Max(23.,Measure(Badge,16,Bold).X+11.);
            Box(1426-BW*.5-2,Y-32,BW+4,27,Night,13);
            Box(1426-BW*.5,Y-30,BW,23,Hue(0xff456b),11);
            Text(Badge,1426,Y-19,16,Paper,Bold,Center,BW-3);
            Tap(TEXT("net.openfriends"),1426-BW*.5,Y-30,BW,23);
        }
        if(Hot(TEXT("net.openfriends")) && !Browsing)
        {
            const FString Hint=Notices?FString::Printf(TEXT("Friends  ·  %d new"),Notices):FString(TEXT("Friends"));
            const double Width=Measure(Hint,17,Bold).X+26;
            Box(1408-Width*.5,Y+31,Width,34,Tint(Night,.97),9);
            Text(Hint,1408,Y+48,17,Paper,Bold,Center,Width-12);
        }
    }
    X=(SocialAccess?1368.:1428.)-W;
    const bool Mine=P.Screen==ENightScreen::Profile;
    Tap(TEXT("profile"),X,Y-23,W,46);
    Box(X,Y-23,W,46,Mine?Paper:Hot(TEXT("profile"))?Tint(Paper,.19):Tint(Night,.63),14);
    Sign(Player,X+26,Y,24,Mine?Night:Lime);
    Text(Book.SafeName(),X+51,Y,22,Mine?Night:Paper,Bold,Left,W-64);
    if(Guest)
    {
        X-=130.;
        const bool Linked=P.Service->Linked();
        const auto Ink=Hot(TEXT("net.signin"))?Paper:Lime;
        Cut(X,Y-22.,112,44,Ink,7,7);
        Text(Linked?TEXT("SIGNING IN"):TEXT("SIGN IN"),X+56,Y,23,Night,Tall,Center,92.);
        Tap(TEXT("net.signin"),X,Y-24,112,48);
    }
    FString Wins=FString::FromInt(P.Service && P.Service->SignedIn()?FMath::Max(P.Service->Wins,Book.Wins()):Book.Wins());
    double N=Measure(Wins,24).X;
    if(P.Patch && P.Screen==ENightScreen::Play && (P.Patch->Available() || P.Patch->Downloading() || P.Patch->Manual()))
    {
        const double Edge=X-103.-N;
        const double Width=FMath::Clamp(Edge-TabEnd,88.,271.);
        const double Start=Edge-Width;
        const bool Clickable=!P.Patch->Downloading();
        const C Fill=Clickable?(Hot(TEXT("patch"))?Paper:Lime):Tint(Night,.85);
        const C Ink=Clickable?Night:Paper;
        Box(Start,Y-20,Width,40,Fill,12);
        Sign(Replay,Start+22,Y,21,Clickable?Night:Sea);
        const FString Label=P.Patch->Manual()?TEXT("UPDATE FROM SITE"):P.Patch->Available()?
            TEXT("RESTART FOR ")+P.Patch->Target:FString::Printf(TEXT("UPDATING   %d%%"),FMath::RoundToInt(P.Patch->Progress*100.f));
        Text(Label,Start+40,Y,21,Ink,Tall,Left,Width-52.);
        if(Clickable)Tap(TEXT("patch"),Start,Y-22,Width,44);
        else if(P.Patch->Progress>0.f)Box(Start+10,Y+16,(Width-20)*P.Patch->Progress,3,Sea,1.5);
    }
    Sign(Crown,X-59-N,Y,28,Sun);
    Text(Wins,X-29,Y,24,Paper,Bold,Right);
}

void FUI::Progress()
{
    auto& Job=*P.Forge;
    const double X=83,Y=468;
    const bool Failed=!Job.Error.IsEmpty();
    if(!Failed)Tap(TEXT("working"),X,Y,490,100);
    Box(X,Y,490,100,Hot(TEXT("working"))?Hue(0x293966):Tint(Night,.93),16);
    if(Job.Preview)
    {
        Box(X+10,Y+10,80,80,Hue(0x343c65,.8),10);
        const float W=Job.Preview->GetSizeX(),Height=Job.Preview->GetSizeY();
        const float Scale=78.f/FMath::Max(W,Height);
        Pic(Job.Preview,X+50-W*Scale*.5,Y+50-Height*Scale*.5,W*Scale,Height*Scale);
    }
    else
    {
        Sign(Failed?Close:Star,X+51,Y+50,33,Failed?Red:Lime);
        if(!Failed)Arc(X+51,Y+50,29,Lime,T*.45,T*.45+.71,3);
    }
    if(Failed)
    {
        auto Parts=Wrap(Job.Error,17,Bold,305,3);
        for(int J=0;J<Parts.Num();++J)Text(Parts[J],X+101,Y+50+(J-(Parts.Num()-1)*.5)*20,17,Red);
        Small(TEXT("dismiss"),Close,X+453,Y+50);
    }
    else
    {
        FString Percent=FString::Printf(TEXT("%d%%"),FMath::RoundToInt(Job.Progress*100));
        Text(Job.Stage==TEXT("queue")?TEXT("IN QUEUE"):TEXT("CREATING SKIN"),X+106,Y+24,20,Lime,Tall);
        Text(Job.Estimate(),X+255,Y+24,16,Sea,Normal,Left,120);
        Text(Percent,X+438,Y+24,18,Lime,Bold,Right);
        Sign(Next,X+455,Y+24,17,Paper);
        Text(Job.Line,X+106,Y+55,19,Paper,Normal,Left,360);
        Box(X+106,Y+76,359,5,Tint(Paper,.16),3);
        Box(X+106,Y+76,359*FMath::Max(.016f,Job.Progress),5,Lime,3);
    }
}
void FUI::Lobby()
{
    double CX=1075;
    const auto* Current=Book.Find(Book.Selected);
    const bool Has=Current && Book.CanWear(Book.Selected);
    const bool Earned=Has && Current->Kept();
    const bool Synchronized=!P.Service || P.Service->SkinReady();
    const bool Multiple=Book.Available().Num()>1;
    double Shift=FMath::Max(0.,-Y0*.27);
    Pic(TEXT("Wordmark"),59,102-Shift,535,279);
    const bool Second=Has && Book.Rematch==Current->Key;
    Text(Second?TEXT("You earned another shot."):Earned?TEXT("You won this skin. It’s yours."):TEXT("Win the match. Keep your skin."),85,401-Shift,28,Paper,Bold,Left,555,2);
    Text(Second?TEXT("Win with this skin to keep it."):Earned?TEXT("Play it again or try your next draw."):
        Has && Current->Imperfect?TEXT("A loss deletes this imperfect trial."):TEXT("Lose this trial and it goes into the Blender."),85,437-Shift,21,Hue(0xcfdbec),Normal,Left,546,2);
    if(P.Service && P.Service->CurrentJob())
    {
        const auto* Item=P.Service->CurrentJob();
        Tap(TEXT("net.jobs"),82,482,490,80);
        Box(82,482,490,80,Hot(TEXT("net.jobs"))?Hue(0x2c3c72):Tint(Night,.95),18);
        if(auto* Image=P.Service->Sketch.Get())
        {
            const double W=Image->GetSizeX(),Hgt=Image->GetSizeY();
            const double Scale=64./FMath::Max(W,Hgt);
            Pic(Image,119-W*Scale*.5,522-Hgt*Scale*.5,W*Scale,Hgt*Scale);
        }
        else Sign(Wand,121,520,34,Sea);
        Text(P.Service->QueueLabel(),155,506,21,Paper,Bold,Left,399);
        const FString Detail=Item->Message.IsEmpty()?Item->Prompt:Item->Message;
        Text(ClipLine(Detail.IsEmpty()?TEXT("From your reference image"):Detail,18,Normal,382),155,532,18,Soft,Normal);
        Box(155,549,382,4,Tint(Paper,.19),2);
        Box(155,549,382*FMath::Max(.015,Item->Progress),4,Lime,2);
    }
    else if(P.Forge->Busy() || !P.Forge->Error.IsEmpty())Progress();
    else
    {
        bool HotText=Hot(TEXT("prompt"));
        Tap(TEXT("prompt"),83,483,488,78);
        Box(82,482,490,80,HotText?Lime:Tint(Paper,.46),18);
        Box(84,484,486,76,Hue(0x0c1535,.95),16);
        Sign(Wand,125,522,31,Sea);
        FString Prompt=P.Draft.IsEmpty()?TEXT("Describe a new skin…"):P.Draft;
        Text(ClipLine(Prompt,21,Normal,331),157,522,21,P.Draft.IsEmpty()?Hue(0xdce3ee):Paper,Normal);
        Box(506,496,50,51,HotText?Lime:Hue(0x304570),12);
        Sign(Arrow,531,521,26,HotText?Night:Paper);
    }
    const double Start=615+Shift;
    MatchCount(86,Start,true);
    const bool Locked=P.Service && P.Service->Locked();
    Button(TEXT("ready"),Locked?TEXT("RETURN TO PARTY"):Synchronized?TEXT("PLAY SOLO"):TEXT("SYNCING LOCKER"),86,Start+31,480,86,true,Arrow,Locked || Synchronized);
    if(Has && P.GetNetMode()==NM_Standalone)
    {
        Button(TEXT("practice"),TEXT("Island practice"),86,Start+138,230,52,false,Pin,!Locked && Synchronized);
        Text(TEXT("No stakes"),348,Start+164,20,Sea,Bold,Left,219,1);
    }
    if(!PartyNames())Tap(TEXT("rotate"),638,132,889,540);
    if(Has)
    {
        double Y=717+Shift;
        auto Title=P.SkinName().ToUpper();
        double Width=FMath::Clamp(Measure(Title,49,Tall).X+90.,160.,362.);
        Cut(CX-.5*Width,Y-32,Width,60,Hue(0x12183b,.95),12,8);
        Crests::Medal(*this,Current->Trim(),CX-Width*.5+30,Y-2,.95);
        Text(Title,CX+(Current->Kept()?11:0),Y-4,49,Paper,Tall,Center,Width-58);
        FString StateName=P.Status().ToUpper();
        if(Earned)StateName+=FString::Printf(TEXT("   /   %d WIN%s"),Current->Victories,Current->Victories==1?TEXT(""):TEXT("S"));
        double StatusW=Measure(StateName,16,Bold).X+26;
        Pill(StateName,CX-.5*StatusW,Y+37,Night,Earned?Crests::Tone(Current->Trim()):Lime);
    }
    // Keep the draw at the right end of the rail, even when the kept
    // selection scrolls. Returning to it never rerolls a parked trial.
    const TArray<FString> ListKeys=Book.Available(true);
    const auto* Ahead=Book.Find(Book.Assigned());
    const bool Trial=Ahead && !UWardrobe::IsHouse(Ahead->Key) &&
        (P.Service && P.Service->SignedIn()?P.Service->IsTrial(Ahead->Key):Ahead->Right==ENightRight::Trial);
    const int Count=FMath::Min(ListKeys.Num(),Trial?7:8);
    const int StartIndex=FMath::Clamp(ListKeys.IndexOfByKey(Book.Selected)-3,0,ListKeys.Num()-Count);
    const bool Editable=!Locked && !Book.Committed();
    const bool Assigned=!Book.Assigned().IsEmpty();
    const bool Equipped=Assigned && Has && Book.Selected==Book.Assigned();
    const bool CanDraw=Editable && Synchronized && Assigned &&
        (!P.Service || !P.Service->SignedIn() || P.Service->HasSyncedSkin(Book.Assigned()));
    // Reserve the lower-right corner even with eight outfits and Random Skin.
    const double Y=805+Shift,DrawWidth=102;
    const int Slots=Count+(Trial?1:0);
    const double Step=FMath::Min(94.,(2.*(R-CX-124.)-DrawWidth)/FMath::Max(1,Slots));
    const double Span=Slots?Slots*Step:Has?394.:0.;
    // Reserve both targets even while related art loads. Neither the title
    // width nor which part of a long collection is visible moves them.
    const double StartX=FMath::Min(CX-.5*(Span+DrawWidth),R-188.-Span-DrawWidth);
    if(Multiple && Editable)
    {
        Small(TEXT("prev"),Prev,StartX-43.,Y+36.5,52);
        Small(TEXT("next"),Next,StartX+Span+DrawWidth+43.,Y+36.5,52);
    }
    for(int I=0;I<Count;++I)
    {
        const auto& K=ListKeys[I+StartIndex];
        Portrait(K,StartX+I*Step,Y,73,Book.Selected==K,Editable?TEXT("wear.")+K:FString());
        if(const auto* Item=Book.Find(K))Crests::Medal(*this,Item->Trim(),StartX+I*Step+63.,Y+9.,.66);
    }
    if(!Slots && Has)
    {
        Box(StartX,Y,Span-17,73,Hue(0x101c36,.91),12);
        Text(TEXT("One trial per match"),StartX+20,Y+22,20,Paper,Bold,Left,332);
        Text(TEXT("Win to keep this skin for future matches."),StartX+20,Y+48,16,Soft,Normal,Left,337);
    }
    if(Trial)
    {
        const double LeftX=StartX+Count*Step;
        Portrait(Ahead->Key,LeftX,Y,73,Equipped,CanDraw?TEXT("blend"):FString());
        Box(LeftX,Y+50,73,23,Tint(Night,.91),6);
        Text(TEXT("TRIAL"),LeftX+36,Y+61,16,Equipped?Lime:Paper,Tall,Center);
        if(Hot(TEXT("blend")) && !Equipped)Pill(Ahead->Title,LeftX-15,Y-23,Night,Sea);
    }
    const double X=StartX+Span;
    const bool Hover=CanDraw && !Trial && Hot(TEXT("blend"));
    Box(X-3,Y-3,DrawWidth+6,79,Equipped && !Trial?Lime:Hover?Paper:Tint(Paper,.28),11);
    Box(X,Y,DrawWidth,73,Hue(Hover?0x2e467b:0x17254d),8);
    Sign(Shuffle,X+.5*DrawWidth,Y+24,32,!Trial && (CanDraw || Equipped)?Sea:Soft);
    Text(TEXT("RANDOM SKIN"),X+.5*DrawWidth,Y+55,19,!Trial && (CanDraw || Equipped)?Paper:Soft,Tall,Center,DrawWidth-10);
    if(CanDraw)Tap(Trial?TEXT("trialfirst"):TEXT("blend"),X-3,Y-3,DrawWidth+6,79);
}
}
