#include "NightOnline.h"
#include "NightRemote.h"
#include "NightCanvas.h"
#include "NightBook.h"
#include "NightForge.h"
#include "NightPilot.h"
#include "NightFighter.h"
#include "Engine/Texture2D.h"
#include "Wardrobe.h"

bool UNightOnline::Handle(const FString& Tag)
{
    auto* P=Pilot.Get();
    if(!P || P->InBattle())return true;
    if(Tag==TEXT("net.studio")){OpenStudio(P->Draft);return true;}
    if(Tag==TEXT("net.exit")){EndSession(true);return true;}
    if(Matched() || !LocalGame())return true;
    auto PanelOf=[&](int View)
    {
        Panel=View;
        P->Menu(ENightScreen::Network);
        P->Edit(ENightEdit::None);
        LastError.Reset();
    };
    if(Tag==TEXT("net.signin") && !SignedIn()){PanelOf(0);Link();}
    else if(Tag==TEXT("net.party")){PanelOf(0);Refresh();}
    else if(Tag==TEXT("net.friends")){PanelOf(1);FriendPage=0;}
    else if(Tag==TEXT("net.lan") && !Locked())PanelOf(2);
    else if(Tag==TEXT("net.jobs")){PanelOf(3);Refresh();}
    else if(Tag==TEXT("net.link"))Link();
    else if(Tag==TEXT("net.discard"))
    {
        LinkCode.Reset();LinkSecret.Reset();LastError.Reset();PromptAfterLink=false;
    }
    else if(Tag==TEXT("net.logout"))
    {
        if(InParty()){Error(TEXT("Leave the party before signing out."));return true;}
        SignOut();
    }
    else if(Tag==TEXT("net.friend"))P->Edit(ENightEdit::Friend);
    else if(Tag==TEXT("net.add"))
    {
        P->Edit(ENightEdit::None);
        FriendAction(TEXT("add"),FriendName);
    }
    else if(Tag==TEXT("net.prev"))FriendPage=FMath::Max(FriendPage-1,0);
    else if(Tag==TEXT("net.next"))++FriendPage;
    else if(Tag==TEXT("net.queue"))
    {
        if(Queued)PartyAction(TEXT("cancel"));
        else if(Captain())PartyAction(TEXT("queue"));
        else PartyAction(TEXT("ready"),{},!Self() || !Self()->Ready);
    }
    else if(Tag==TEXT("net.leave"))PartyAction(TEXT("leave"));
    else if(Tag==TEXT("net.refresh"))Refresh();
    else if(Tag==TEXT("net.cancel") && CurrentJob())CancelSkin(CurrentJob()->Id);
    else if(Tag==TEXT("net.make")){P->Menu(ENightScreen::Play);P->Popup(ENightPopup::Prompt);}
    else if(Tag==TEXT("net.alias") && !SignedIn())P->Popup(ENightPopup::Name);
    else
    {
        TArray<FString> Parts;
        Tag.ParseIntoArray(Parts,TEXT("."));
        if(Parts.Num()==4)
        {
            // Bind buttons to names rather than list indices. A refresh
            // between hover and click cannot address a different person.
            if(Parts[1]==TEXT("party"))PartyAction(Parts[2],Parts[3]);
            if(Parts[1]==TEXT("contact"))FriendAction(Parts[2],Parts[3]);
        }
    }
    return true;
}

namespace Ink
{
void FUI::Social()
{
    auto& Net=*P.Service;
    const double X=80.,W=558.,End=X+W;
    Fade(L,Y0+93,830-L,Y1-Y0-93,Hue(0x080d28,.41),Tint(Night,0),true);
    if(Net.Panel==1 && Net.SignedIn()){Contacts();return;}
    if(Net.Panel==3 && Net.SignedIn()){JobPanel();return;}
    if(!Net.SignedIn())
    {
        Text(TEXT("MULTIPLAYER"),X,175,73,Paper,Tall,Left,W);
        Text(TEXT("Play with a party of up to four."),X,238,26,Sea,Bold,Left,W);
        if(Net.Linked())
        {
            Text(TEXT("Confirm this code in your browser"),X,319,23,Paper,Bold,Left,W);
            Box(X,361,W,98,Tint(Night,.89),14);
            const auto Code=Net.LinkCode.ToUpper();
            Text(Code.Left(5)+TEXT("   ")+Code.Right(5),X+W*.5,409,56,Lime,Tall,Center,W-64);
            Text(TEXT("Expires in  ")+NightRules::Clock(Net.LinkRemaining()),X+8,493,20,Soft,Bold);
            Button(TEXT("net.link"),TEXT("REOPEN BROWSER"),X,537,360,69,true,Arrow);
            Button(TEXT("net.discard"),TEXT("Cancel"),X+382,537,W-382,69,false,Close);
        }
        else
        {
            Box(X,292,W,195,Tint(Night,.69),17.);
            const C Colors[]={Lime,Sun,Lilac};
            const ESign Symbols[]={People,Crown,Wand};
            const TCHAR* Info[]={TEXT("Invite friends and choose your drop."),TEXT("Track wins and eliminations."),TEXT("Sync generated skins across devices.")};
            for(int I=0;I<3;++I)
            {
                const double Y=330+60*I;
                Sign(Symbols[I],X+37,Y,28,Colors[I]);
                Text(Info[I],X+72,Y,22,Paper,Bold,Left,W-97);
            }
            Button(TEXT("net.link"),TEXT("SIGN IN OR CREATE ACCOUNT"),X,522,W,77,true,Arrow);
            Text(TEXT("Continue at promptknight.fun in your browser."),X,642,20,Soft,Normal,Left,W);
        }
        if(!Net.LastError.IsEmpty())Text(Net.LastError,X,686,18,Red,Bold,Left,W);
        Rect(X,716,W,1,Tint(Paper,.27));
        Button(TEXT("net.lan"),TEXT("Local network"),X,754,272,57,false,Network);
        Button(TEXT("net.alias"),TEXT("Guest name"),X+292,754,266,57,false,Pencil);
    }
    else if(Net.Matched())
    {
        Sign(Network,X+14,163,28,Lime);
        Text(TEXT("MATCH FOUND"),X+48,163,28,Lime,Tall);
        Text(TEXT("LANTERN SHOALS"),X,233,65,Paper,Tall,Left,W);
        Text(Net.Progress,X,315,25,Sea,Bold,Left,W);
        for(int I=0;I<Net.Seats.Num();++I)
        {
            const auto& Seat=Net.Seats[I];
            const double Y=383.+I*40.;
            Disk(X+10,Y,6,Net.HasSyncedSkin(Seat.Skin)?Lime:Sun);
            Text(Seat.Name,X+34,Y,22,Paper,Bold,Left,282.);
            Text(Net.HasSyncedSkin(Seat.Skin)?TEXT("Ready"):TEXT("Downloading"),End,Y,19,Soft,Bold,Right);
        }
        Button(TEXT("net.exit"),TEXT("Leave match"),X,770,257,57,false,Back);
    }
    else
    {
        Text(TEXT("YOUR PARTY"),X,160,61,Paper,Tall,Left,380.);
        Text(FString::Printf(TEXT("%d / 4"),Net.Party.Num()),End,160,39,Sea,Tall,Right);
        Sign(Net.Online?Check:Clock,X+10,221,23,Net.Online?Lime:Sun);
        Text(!Net.Online?TEXT("Connecting…"):Net.Captain()?TEXT("You lead this party"):TEXT("Your leader starts matchmaking"),
             X+37,221,21,Paper,Bold,Left,351);
        if(Net.InParty())Button(TEXT("net.leave"),TEXT("Leave party"),End-147,201,147,42,false,-1,!Net.Requesting && !Net.Queued);
        for(int I=0;I<4;++I)
        {
            const auto* Member=Net.Party.IsValidIndex(I)?&Net.Party[I]:nullptr;
            const double Y=288.+I*69.;
            const bool Own=Member && Member->Id==Net.Account;
            const bool Leader=Member && Member->Id==Net.Leader;
            Box(X,Y-29,W,58,Own?Hue(0x2a3e69,.98):Tint(Night,Member?.82:.47),10);
            if(!Member)
            {
                if(I==Net.Party.Num() && Net.Captain() && !Net.Queued)
                {
                    Sign(Plus,X+35,Y,24,Lime);
                    Text(TEXT("Invite a friend"),X+75,Y,20,Hot(TEXT("net.friends"))?Lime:Paper,Bold);
                    Tap(TEXT("net.friends"),X,Y-29,W,58);
                }
                else
                {
                    Arc(X+34,Y,15,Tint(Soft,.44),0,1,1.5);
                    Text(TEXT("Open slot"),X+75,Y,19,Tint(Soft,.66),Normal);
                }
                continue;
            }
            const FString Skin=Own?Book.Selected:Member->Skin;
            if(!Skin.IsEmpty() && Net.HasSyncedSkin(Skin))Portrait(Skin,X+13,Y-21,42);
            else Sign(Player,X+35,Y,26,Sea);
            Text(Member->Name+(Own?TEXT("   (you)"):TEXT("")),X+75,Y,22,Own?Lime:Paper,Bold,Left,245.);
            const bool CanKick=Net.Captain() && !Own && !Net.Queued;
            if(Leader)Sign(Crown,End-128,Y,23,Sun);
            const FString Label=Member->Ready?TEXT("Ready"):Leader?TEXT("Leader"):TEXT("Choosing");
            Text(Label,End-(CanKick?66:20),Y,18,Member->Ready?Lime:Soft,Bold,Right,99.);
            if(CanKick)Small(TEXT("net.party.kick.")+Member->Name,Close,End-31,Y,39);
        }
        FString Entry=TEXT("FIND MATCH");
        const bool Ready=Net.Self() && Net.Self()->Ready;
        if(Net.Queued)Entry=TEXT("CANCEL SEARCH    ")+NightRules::Clock(Net.QueueTime());
        else if(!Net.Captain())Entry=Ready?TEXT("UNREADY"):TEXT("READY UP");
        const FString Friends=Net.Invites.IsEmpty()?TEXT("Friends"):Net.Invites.Num()==1?FString(TEXT("1 invite")):FString::Printf(TEXT("%d invites"),Net.Invites.Num());
        Button(TEXT("net.friends"),Friends,X,557,268,55,false,People);
        Button(TEXT("net.jobs"),TEXT("My skins"),X+288,557,270,55,false,Wand);
        const FString Tip=Net.Queued?TEXT("Searching for other parties…"):
            !Net.LastError.IsEmpty()?Net.LastError:
            Net.Saving()?TEXT("Saving match results…"):
            !Net.SkinReady()?TEXT("Syncing your draw and earned skins…"):
            Net.Captain() && !Net.CanPlay() && Net.Online?TEXT("Waiting for every party member to ready up."):
            TEXT("32 fighters   •   Up to 8 people   •   Bots fill open places");
        Text(Tip,X,656,20,Net.LastError.IsEmpty()?Sea:Sun,Bold,Left,W);
        Button(TEXT("net.queue"),Entry,X,690,W,75,true,Net.Queued?Close:Arrow,!Net.Requesting && (Net.Queued || Ready || Net.CanPlay()));
        Button(TEXT("net.lan"),TEXT("Local network"),X,804,271,50,false,Network,!Net.Locked());
        Button(TEXT("net.logout"),TEXT("Sign out"),X+291,804,267,50,false,Back,!Net.InParty() && !Net.Locked());
        Text(FString::Printf(TEXT("%d %s     /     %d %s     /     %d %s"),Net.Games,Net.Games==1?TEXT("GAME"):TEXT("GAMES"),
             Net.Wins,Net.Wins==1?TEXT("WIN"):TEXT("WINS"),Net.Tags,Net.Tags==1?TEXT("ELIMINATION"):TEXT("ELIMINATIONS")),
             1075,789,23,Sea,Tall,Center,618,2);
    }
    PartyNames();
    Tap(TEXT("rotate"),707,129,821,548);
    Text(P.SkinName().ToUpper(),1075,722,54,Paper,Tall,Center,531,2.5);
    if(!Net.Locked())
    {
        Small(TEXT("prev"),Prev,784,725,53);
        Small(TEXT("next"),Next,1365,725,53);
    }
}

void FUI::Contacts()
{
    auto& Net=*P.Service;
    const double X=78.,W=647.,End=X+W;
    Text(TEXT("FRIENDS"),X,159,62,Paper,Tall);
    Button(TEXT("net.party"),TEXT("My party"),End-183,130,183,52,false,Back);
    Field(TEXT("net.friend"),Net.FriendName,TEXT("Enter a username"),X,232,443,58,P.Editing==ENightEdit::Friend);
    Button(TEXT("net.add"),TEXT("ADD FRIEND"),X+460,232,187,58,true,Plus,!Net.Requesting && Net.FriendName.Len()>=3);
    TArray<FNightAccountMember> List=Net.Invites;
    for(const TCHAR* StateName:{TEXT("received"),TEXT("friend"),TEXT("sent")})
        for(const auto& Friend:Net.Friends)if(Friend.Relation==StateName)List.Add(Friend);
    const int Pages=FMath::Max(1,(List.Num()+5)/6);
    Net.FriendPage=FMath::Clamp(Net.FriendPage,0,Pages-1);
    Text(Net.LastError.IsEmpty()?TEXT("INVITATIONS & FRIENDS"):Net.LastError,X,344,22,
         Net.LastError.IsEmpty()?Sea:Red,Net.LastError.IsEmpty()?Tall:Bold,Left,W);
    if(List.IsEmpty())
    {
        Box(X,386,W,155,Tint(Night,.79),14);
        Sign(People,X+49,464,37,Lime);
        Text(TEXT("Ready to squad up?"),X+94,443,25,Paper,Bold,Left,W-116);
        Text(TEXT("Add a friend by their unique username."),X+94,482,21,Soft,Normal,Left,W-116);
    }
    for(int K=0;K<6;++K)
    {
        int I=Net.FriendPage*6+K;
        if(!List.IsValidIndex(I))break;
        const auto& V=List[I];
        const bool Invite=V.Relation.IsEmpty(),Sent=V.Relation==TEXT("sent"),From=V.Relation==TEXT("received");
        const bool Here=Net.Party.ContainsByPredicate([&](const auto& Member){return V.Id==Member.Id;});
        const double Y=405.+K*71.;
        Box(X,Y-31,W,62,Tint(Night,.85),11);
        const C Tone=Invite?Sun:From?Sea:V.Online?Lime:Soft;
        Disk(X+26,Y,5.,Tone);
        Text(V.Name,X+51,Y-10,21,Paper,Bold,Left,284);
        Text(Invite?TEXT("Party invitation"):From?TEXT("Friend request"):Sent?TEXT("Request sent"):
             Here?TEXT("In party"):V.Online?TEXT("Online"):TEXT("Offline"),X+51,Y+13,17,Tone,Normal);
        const FString Prefix=Invite?TEXT("net.party."):TEXT("net.contact.");
        if(!Sent && (Invite || From || !Here))
        {
            const bool Enabled=Invite?!Net.InParty():From || (Net.Captain() && !Net.Queued && Net.Party.Num()<4);
            const FString Action=(From || Invite)?Prefix+TEXT("accept."):FString(TEXT("net.party.invite."));
            Button(Action+V.Name,Invite?TEXT("Join party"):From?TEXT("Accept"):TEXT("Invite"),End-222,Y-22,149,43,false,
                   Invite || From?Check:Plus,Enabled && !Net.Requesting);
        }
        if(!Here || Invite)Small(Prefix+(From || Invite || Sent?TEXT("decline."):TEXT("remove."))+V.Name,Close,End-36,Y,42);
    }
    if(Pages>1)
    {
        Text(FString::Printf(TEXT("%d / %d"),Net.FriendPage+1,Pages),X+W*.5,833,22,Paper,Bold,Center);
        if(Net.FriendPage>0)Small(TEXT("net.prev"),Prev,X+W*.5-81,833,42);
        if(Net.FriendPage+1<Pages)Small(TEXT("net.next"),Next,X+W*.5+81,833,42);
    }
}
void FUI::JobPanel()
{
    auto& Net=*P.Service;
    const double X=79.,W=584.;
    Text(TEXT("MY SKINS"),X,157,64,Paper,Tall);
    Button(TEXT("net.party"),TEXT("My party"),X+395,131,189,52,false,Back);
    Text(Net.QueueLabel(),X,235,22,Sea,Bold,Left,W);
    const auto* Job=Net.CurrentJob();
    const auto* Display=Job?Job:!Net.Jobs.IsEmpty()?&Net.Jobs[0]:nullptr;
    if(Job && Job->Active())
    {
        const auto& Part=Job->Phase;
        const int Stage=Job->Stage==TEXT("queued")?0:Part==TEXT("concept")?1:
            Part==TEXT("mesh") || Part==TEXT("rig")?2:Part==TEXT("video") || Part==TEXT("samples") || Part==TEXT("reader")?3:
            Part==TEXT("track")?4:Part==TEXT("finish") || Part==TEXT("export")?5:
            Job->Progress<.01?0:Job->Progress<.075?1:Job->Progress<.18?2:Job->Progress<.79?3:Job->Progress<.916?4:5;
        constexpr const TCHAR* Steps[]={TEXT("Queue"),TEXT("Sketch"),TEXT("Model"),TEXT("Film"),TEXT("Motion"),TEXT("Polish")};
        Box(X,270,W,293,Tint(Night,.91),17);
        Box(X+20,290,146.,146.,Hue(0x303761),14);
        if(Net.Sketch)
        {
            const double A=Net.Sketch->GetSizeX(),B=Net.Sketch->GetSizeY();
            const double Scale=135./FMath::Max(A,B);
            Pic(Net.Sketch.Get(),X+93.-.5*A*Scale,363.-.5*B*Scale,A*Scale,B*Scale);
        }
        else
        {
            Sign(Wand,X+93,363,43,Sea);
            Arc(X+93,363,47,Sea,T*.22,T*.22+.73,2.3);
        }
        const FString Title=Net.Sketch?(Job->Art==TEXT("concept")?TEXT("FIRST SKETCH"):TEXT("MODEL PREVIEW")):
            Stage?TEXT("CREATING YOUR SKIN"):TEXT("IN THE QUEUE");
        Text(Title,X+188,312,30,Sea,Tall,Left,W-211);
        const auto Lines=Wrap(Job->Prompt.IsEmpty()?TEXT("From your reference image"):Job->Prompt,18,Normal,W-214,3);
        for(int J=0;J<Lines.Num();++J)Text(Lines[J],X+188,351+22.*J,18,Paper,Normal,Left,W-216);
        Text(Job->Message.IsEmpty()?TEXT("Waiting for the studio"):Job->Message,X+20,466,18,Paper,Bold,Left,W-112);
        Text(FString::Printf(TEXT("%d%%"),int(Job->Progress*100)),X+W-21,466,19,Lime,Bold,Right,70);
        for(int I=0;I<6;++I)
        {
            const auto HueA=I<Stage?Lime:I==Stage?Sea:Soft;
            const double LeftX=X+20.+I*91.;
            Box(LeftX,493,84,5,I<=Stage?HueA:Tint(Soft,.2),2);
            Text(Steps[I],LeftX+42,523,16,HueA,Bold,Center,88);
        }
    }
    else
    {
        Box(X,280,W,265,Tint(Night,.87),16);
        Sign(Wand,X+40,323,27,Lime);
        Text(!Display?TEXT("MAKE A CHARACTER"):!Display->Title.IsEmpty()?Display->Title.ToUpper():Display->Lane==TEXT("rapid")?
             TEXT("FAST SKIN"):TEXT("FREE SKIN"),X+72,323,32,Paper,Tall,Left,W-106);
        const FString Summary=Display?Display->Prompt:TEXT("Describe a skin here or upload a reference image on the website.");
        auto Lines=Wrap(Summary,20,Normal,W-70,3);
        for(int J=0;J<Lines.Num();++J)Text(Lines[J],X+32,376+J*27,20,Soft,Normal,Left,W-62);
        if(Display)Text(Display->Message.IsEmpty()?Display->Stage:Display->Message,X+32,477,20,Paper,Bold,Left,W-68);
    }
    Button(Job?TEXT("net.studio"):TEXT("net.make"),Job?TEXT("OPEN SKIN STUDIO"):TEXT("CREATE A SKIN"),X,588,W,72,true,Wand);
    Button(TEXT("locker"),TEXT("Open locker"),X,697,264,56,false,Locker);
    const bool Cancel=Job && (Job->Stage==TEXT("checkout") || (Job->Stage==TEXT("queued") && Job->Lane==TEXT("free")));
    Button(Cancel?TEXT("net.cancel"):TEXT("net.studio"),Cancel?TEXT("Cancel request"):TEXT("Image reference"),
           X+281,697,W-281,56,false,Cancel?Close:Plus);
    Text(TEXT("Skins sync automatically. Win a match to keep yours."),X,816,21,Soft,Normal,Left,W);
}
}
