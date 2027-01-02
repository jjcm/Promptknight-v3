#include "NightOnline.h"
#include "NightRemote.h"
#include "NightCanvas.h"
#include "NightBook.h"
#include "NightForge.h"
#include "NightPilot.h"
#include "NightFighter.h"
#include "Engine/Texture2D.h"
#include "Wardrobe.h"

int UNightOnline::FriendNotices() const
{
    int N=Invites.Num();
    for(const auto& V:Friends)if(V.Relation==TEXT("received"))++N;
    return N;
}
bool UNightOnline::CanInvite() const
{
    return SignedIn() && InviteAllowed && !Requesting && !Matched() && !Queued;
}
bool UNightOnline::CanJoinInvite() const
{
    return SignedIn() && !Requesting && !Matched() && !Queued && !InParty();
}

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
        SquadsOpen=false;
        P->Menu(ENightScreen::Network);
        P->Edit(ENightEdit::None);
        LastError.Reset();
    };
    if(Tag==TEXT("net.signin") && !SignedIn()){PanelOf(0);Link();}
    else if(Tag==TEXT("net.party")){PanelOf(0);Refresh();}
    else if(Tag==TEXT("net.friends") || Tag==TEXT("net.openfriends") || Tag==TEXT("net.moreinvites")){PanelOf(1);FriendOffset=0;FriendSearch.Reset();LastSearch.Reset();NextSocial=0.;}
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
    else if(Tag==TEXT("net.squads"))
    {
        SquadsOpen=!SquadsOpen;
        SquadPage=0;
        MovingMember.Reset();
        PartyContact.Reset();
    }
    else if(Tag==TEXT("net.partyPrev"))--PartyPage;
    else if(Tag==TEXT("net.partyNext"))++PartyPage;
    else if(Tag==TEXT("net.squadPrev"))--SquadPage;
    else if(Tag==TEXT("net.squadNext"))++SquadPage;
    else if(Tag.StartsWith(TEXT("net.observe.")) && CanAssignSelf)
        PartyAction(TEXT("observe"),{},false,FCString::Atoi(*Tag.RightChop(12)));
    else if((Tag==TEXT("net.autosub.on") || Tag==TEXT("net.autosub.off")) && CanVolunteer && Self())
        PartyAction(TEXT("autosub"),Tag.RightChop(12),false,Self()->Squad);
    else if(Tag.StartsWith(TEXT("net.policy.")) && CanSetPolicy)PartyAction(TEXT("policy"),Tag.RightChop(11));
    else if(Tag==TEXT("net.screening.on") && CanSetScreening)PartyAction(TEXT("screening"),TEXT("on"));
    else if(Tag==TEXT("net.screening.off") && CanSetScreening)PartyAction(TEXT("screening"),TEXT("off"));
    else if(Tag==TEXT("net.split"))PartyAction(TEXT("split"));
    else if(Tag.StartsWith(TEXT("net.join.")) && CanAssignSelf)PartyAction(TEXT("join"),Tag.RightChop(9));
    else if(Tag.StartsWith(TEXT("net.arrange.")) && CanArrange)PartyAction(TEXT("arrange"),Tag.RightChop(12));
    else if(Tag==TEXT("net.friend"))P->Edit(ENightEdit::Friend);
    else if(Tag==TEXT("net.add"))
    {
        P->Edit(ENightEdit::None);
        FriendAction(TEXT("add"),FriendName);
    }
    else if(Tag==TEXT("net.search"))P->Edit(ENightEdit::FriendSearch);
    else if(Tag==TEXT("net.clearsearch")){FriendSearch.Reset();P->Edit(ENightEdit::FriendSearch);}
    else if(Tag==TEXT("net.prev")){FriendOptions.Reset();FriendOffset=FMath::Max(FriendOffset-6,0);}
    else if(Tag==TEXT("net.next")){FriendOptions.Reset();FriendOffset+=6;}
    else if(Tag==TEXT("net.dismiss")){PartyContact.Reset();PendingKick.Reset();FriendOptions.Reset();}
    else if(Tag==TEXT("net.force") && CanForceStart && PartyHost())PartyAction(TEXT("force"));
    else if(Tag==TEXT("net.queue"))
    {
        if(Queued)PartyAction(TEXT("cancel"));
        else if(PartyHost()){if(QueueAllowed)PartyAction(TEXT("queue"));}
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
        if(Parts.Num()==3)
        {
            const FString& Id=Parts[2];
            if(Parts[1]==TEXT("joininvite") || Parts[1]==TEXT("later"))
            {
                auto* Invite=Invites.FindByPredicate([&](const auto& V){return V.Id==Id;});
                if(!Invite)return true;
                if(Parts[1]==TEXT("later"))Invite->ToastUntil=-1.;
                else if(CanJoinInvite())PartyAction(TEXT("accept"),Invite->Name);
                return true;
            }
            const auto* Member=Party.FindByPredicate([&](const auto& V){return V.Id==Id && V.Id!=Account;});
            const auto* Friend=Friends.FindByPredicate([&](const auto& V){return V.Id==Id;});
            if((Parts[1]==TEXT("person") || Parts[1]==TEXT("row") || Parts[1]==TEXT("more")) && Member)
            {
                PartyContact=Id;
                ContactInList=Parts[1]!=TEXT("person");
                PendingKick.Reset();
                FriendOptions.Reset();
            }
            else if(Member && PartyContact==Id && Parts[1]==TEXT("move") && Member->CanMove)
            {
                PanelOf(0);
                SquadsOpen=true;
                MovingMember=Id;
                SquadPage=0;
            }
            else if(Member && PartyContact==Id && Parts[1]==TEXT("confirm") && Member->CanKick)PendingKick=Id;
            else if(Member && PartyContact==Id && (
                (Parts[1]==TEXT("kick") && Member->CanKick && PendingKick==Id) ||
                (Parts[1]==TEXT("promote") && Member->CanPromote) ||
                (Parts[1]==TEXT("demote") && Member->CanDemote)))
            {
                PartyContact.Reset();PendingKick.Reset();
                PartyAction(Parts[1],Member->Name);
            }
            else if(Parts[1]==TEXT("befriend") && Member && PartyContact==Id)
            {
                PartyContact.Reset();
                if(!Friend)FriendAction(TEXT("add"),Member->Name);
                else if(Friend->Relation==TEXT("received"))FriendAction(TEXT("accept"),Member->Name);
            }
            else if(Friend && Friend->Relation==TEXT("friend") && !Member)
            {
                if(Parts[1]==TEXT("options"))FriendOptions=Id;
                else if(Parts[1]==TEXT("unfriend") && FriendOptions==Id)
                {
                    FriendOptions.Reset();
                    FriendAction(TEXT("remove"),Friend->Name);
                }
            }
        }
        if(Parts.Num()==4)
        {
            // Bind buttons to names rather than list indices. A refresh
            // between hover and click cannot address a different person.
            if((Parts[1]==TEXT("assign") || Parts[1]==TEXT("bench")) && MovingMember==Parts[2])
            {
                const auto* Member=Party.FindByPredicate([&](const auto& V){return V.Id==MovingMember && V.CanMove;});
                if(Member)PartyAction(Parts[1],Member->Name,false,FCString::Atoi(*Parts[3]));
                MovingMember.Reset();
            }
            else if(Parts[1]==TEXT("party") && (Parts[2]==TEXT("invite") || Parts[2]==TEXT("accept") || Parts[2]==TEXT("decline")))
            {
                if(Parts[2]==TEXT("invite") && !CanInvite())return true;
                if(Parts[2]==TEXT("accept") && !CanJoinInvite())return true;
                PartyAction(Parts[2],Parts[3]);
            }
            if(Parts[1]==TEXT("contact") && Parts[2]!=TEXT("remove"))FriendAction(Parts[2],Parts[3]);
        }
    }
    return true;
}

namespace Ink
{
bool FUI::PartyBadge(const FNightAccountMember& Member,double X,double Y,double Size)
{
    if(Member.Id==P.Service->Leader)Sign(Crown,X,Y,Size,Sun);
    else if(Member.Role==TEXT("moderator"))Sign(Shield,X,Y,Size,Sea);
    else return false;
    return true;
}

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
        Text(TEXT("100 players, squads of four and 8 observers."),X,238,26,Sea,Bold,Left,W);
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
        int Shown=0;
        const auto& Mine=Net.Seats[Net.Slot];
        Text(Mine.Observer?TEXT("WATCHING THIS SQUAD"):TEXT("YOUR SQUAD"),X,373,24,Sea,Tall);
        for(const auto& Seat:Net.Seats)
        {
            if(Seat.Observer || Seat.Side!=Mine.Side)continue;
            const double Y=421.+Shown++*46.;
            Disk(X+10,Y,6,Net.HasSyncedSkin(Seat.Skin)?Lime:Sun);
            Text(Seat.Name,X+34,Y,22,Paper,Bold,Left,282.);
            Text(Net.HasSyncedSkin(Seat.Skin)?TEXT("Ready"):TEXT("Downloading"),End,Y,19,Soft,Bold,Right);
        }
        Button(TEXT("net.exit"),TEXT("Leave match"),X,770,257,57,false,Back);
    }
    else
    {
        const auto* Self=Net.Self();
        TArray<const FNightAccountMember*> List;
        TArray<int> Teams;
        int Watchers=0;
        bool Busy=false;
        for(const auto& Member:Net.Party)
        {
            List.Add(&Member);
            if(Member.Observer)++Watchers;
            else Teams.AddUnique(Member.Squad);
            Busy|=Member.Busy;
        }
        Teams.Sort();
        List.StableSort([](const FNightAccountMember& A,const FNightAccountMember& B)
        {
            if(A.Squad!=B.Squad)return A.Squad<B.Squad;
            return !A.Observer && B.Observer;
        });
        const int Players=List.Num()-Watchers;
        auto Color=[](int Id)
        {
            const C Swatch[]={Sea,Sun,Lilac,Lime,Red,Hue(0x66f0bb),Hue(0xff9ddb)};
            return Id>0?Swatch[(Id-1)%UE_ARRAY_COUNT(Swatch)]:Soft;
        };
        const bool Editable=!Net.Queued && !Busy && !Net.Requesting;
        const FString Counts=FString::Printf(TEXT("%d / %d players     •     %d / %d observers"),
            Players,NightRules::HumanSlots,Watchers,NightRules::ObserverSlots);
        if(Net.SquadsOpen && Self)
        {
            // Cards stay in squad-number order. The party leader stays the
            // same when joining another team or watching from the sidelines.
            Box(54,112,1492,750,Tint(Night,.94),22);
            Text(TEXT("SQUADS"),94,166,58,Paper,Tall);
            const auto* Moving=Net.Party.FindByPredicate([&](const auto& V){return V.Id==Net.MovingMember && V.CanMove;});
            const auto* Subject=Moving?Moving:Self;
            const bool Choose=Moving || Net.CanAssignSelf;
            const FString Prefix=Moving?TEXT("net.assign.")+Moving->Id+TEXT("."):FString(TEXT("net.join."));
            Text(Moving?TEXT("Move  •  ")+Moving->Name:Counts,357,168,22,Moving?Sun:Sea,Bold,Left,428);
            Button(TEXT("net.squads"),Moving?TEXT("Cancel move"):TEXT("Back to party"),1284,137,218,53,false,Back);
            int NextId=1;
            while(Teams.Contains(NextId))++NextId;
            const FString WatchPrefix=Moving?TEXT("net.bench.")+Moving->Id+TEXT("."):FString(TEXT("net.observe."));
            if(!Moving && Self->Observer)
                Button(Self->AutoSub?TEXT("net.autosub.off"):TEXT("net.autosub.on"),
                       Self->AutoSub?TEXT("Auto sub on"):TEXT("Auto sub off"),
                       810,138,208,50,false,Self->AutoSub?Check:Shuffle,Editable && Net.CanVolunteer);
            if(Choose && (Subject->Observer || List.ContainsByPredicate([&](const auto* V){return V!=Subject && !V->Observer && V->Squad==Subject->Squad;})))
                Button(Prefix+FString::FromInt(NextId),TEXT("New squad"),1036,138,224,50,false,Plus,
                       Editable && NextId<=NightRules::HumanSlots && (!Subject->Observer || Players<NightRules::HumanSlots));
            const int Pages=FMath::Max(1,(Teams.Num()+5)/6);
            Net.SquadPage=FMath::Clamp(Net.SquadPage,0,Pages-1);
            for(int I=0;I<6 && Teams.IsValidIndex(Net.SquadPage*6+I);++I)
            {
                const int Id=Teams[Net.SquadPage*6+I];
                const double A=93.+(I%3)*478.,Y=219.+(I/3)*211.;
                const C Ink=Color(Id);
                const bool Mine=Subject->Squad==Id;
                Box(A,Y,453,191,Mine?Tint(Ink,.23):Tint(Paper,.075),13);
                Box(A,Y+11,6,169,Ink,3);
                Text(FString::Printf(TEXT("SQUAD %02d"),Id),A+24,Y+32,32,Ink,Tall);
                int N=0;
                for(const auto* Member:List)if(Member->Squad==Id && !Member->Observer)
                {
                    const double NameWidth=Text(Member->Name+(Member==Self?TEXT("   (you)"):TEXT("")),
                        A+25,Y+75+N*31,20,Member==Self?Lime:Paper,Bold,Left,335);
                    PartyBadge(*Member,A+43+NameWidth,Y+75+N*31,21);
                    if(N++==0)Sign(Pin,A+416,Y+75,20,Ink);
                }
                const bool CanWatch=Subject->Observer?!Mine:
                    (Watchers<NightRules::ObserverSlots && (!Mine || N>1));
                if(Choose && CanWatch)
                    Button(WatchPrefix+FString::FromInt(Id),TEXT("Watch"),A+183,Y+12,124,39,false,Eye,Editable);
                if(Mine && !Subject->Observer)
                    Text(Moving?TEXT("Current"):TEXT("Yours"),A+427,Y+32,18,Lime,Bold,Right);
                else if(N==NightRules::SquadSize)
                    Text(TEXT("Full"),A+427,Y+32,18,Soft,Bold,Right);
                else if(Choose)Button(Prefix+FString::FromInt(Id),Moving?TEXT("Move"):TEXT("Join"),A+315,Y+12,117,39,false,Plus,
                            Editable && (!Subject->Observer || Players<NightRules::HumanSlots));
            }
            Sign(Eye,108,657,24,Soft);
            if(!Watchers)Text(TEXT("No observers"),137,657,19,Soft,Bold);
            double At=137.;
            int Remaining=Watchers;
            for(const auto* Member:List)if(Member->Observer)
            {
                if(Remaining<Watchers)Disk(At-13,657,2,Soft);
                const double Limit=(1277.-At)/Remaining-91.;
                Box(At,644,35,26,Color(Member->Squad),7);
                Text(FString::Printf(TEXT("%02d"),Member->Squad),At+17,657,19,Night,Tall,Center,31.);
                At+=41.;
                At+=Text(ClipLine(Member->Name,18,Bold,Limit),At,657,18,Member==Self?Lime:Paper,Bold,Left,Limit);
                if(PartyBadge(*Member,At+16,657,20))At+=25.;
                At+=26.;
                --Remaining;
            }
            if(Pages>1)
            {
                if(Net.SquadPage)Small(TEXT("net.squadPrev"),Prev,1315,655);
                Text(FString::Printf(TEXT("%d / %d"),Net.SquadPage+1,Pages),1399,655,19,Paper,Bold,Center);
                if(Net.SquadPage+1<Pages)Small(TEXT("net.squadNext"),Next,1480,655);
            }
            Rect(93,693,1410,1,Tint(Paper,.19));
            if(Net.CanSetPolicy && !Moving)
                Button(Net.Managed?TEXT("net.policy.open"):TEXT("net.policy.managed"),Net.Managed?TEXT("Open squads"):TEXT("Lock squads"),93,715,218,53,false,People,Editable);
            Text(Moving?TEXT("Select a destination for ")+Subject->Name:
                 Net.Managed?TEXT("Squads locked"):TEXT("Open • Members choose their squad"),
                 Net.CanSetPolicy && !Moving?333:94,741,20,Paper,Bold,Left,Net.CanSetPolicy && !Moving?393:625);
            Text(!Net.LastError.IsEmpty()?Net.LastError:Busy?TEXT("Friends are still playing. Return to the party to split off."):
                 Net.Queued?TEXT("Cancel search to change squads."):
                 Self->Observer && !Moving?(Self->AutoSub?TEXT("Auto sub • Take over a dropout this match."):TEXT("Press E within 6s to take over if a player leaves.")):
                 TEXT("Changing teams or screening clears ready checks."),94,806,19,Sun,Bold,Left,620);
            if(Net.CanArrange && !Moving)
            {
                Button(TEXT("net.arrange.auto"),TEXT("Auto group"),745,715,227,53,false,People,Editable);
                Button(TEXT("net.arrange.shuffle"),TEXT("Shuffle"),992,715,222,53,false,Shuffle,Editable);
                Button(TEXT("net.arrange.balance"),TEXT("Balance skill"),1234,715,266,53,false,Star,Editable);
            }
            else Text(TEXT("First in each squad chooses the drop."),1499,741,21,Sea,Bold,Right);
            if(!Moving && !Busy)
            {
                if(Net.CanSetScreening)
                    Button(Net.Screening?TEXT("net.screening.off"):TEXT("net.screening.on"),
                           Net.Screening?TEXT("Disable screening"):TEXT("Allow screening"),745,782,269,50,false,Eye,Editable);
                Text(Net.Screening?TEXT("Watch party rivals before a wipe • Next match only"):
                     TEXT("Watch squadmates until your squad is out"),
                     1500,807,18,Net.Screening?Sun:Soft,Bold,Right,Net.CanSetScreening?474:740);
            }
            return;
        }
        Text(TEXT("PARTY"),X,148,51,Paper,Tall);
        Text(Counts,X,187,18,Sea,Bold,Left,306);
        Button(TEXT("net.squads"),TEXT("Squads"),End-175,131,175,47,false,People,Self!=nullptr);
        if(Net.InParty())Button(TEXT("net.leave"),TEXT("Leave"),End-313,131,122,47,false,Back,!Net.Requesting && !Net.Queued);
        // Keep your squad together on the first page, even in a full lobby.
        if(Self)
            List.StableSort([Self](const auto& A,const auto& B)
            {
                return A.Squad==Self->Squad && B.Squad!=Self->Squad;
            });
        const int Pages=FMath::Max(1,(List.Num()+5)/6);
        Net.PartyPage=FMath::Clamp(Net.PartyPage,0,Pages-1);
        for(int I=0;I<6 && List.IsValidIndex(Net.PartyPage*6+I);++I)
        {
            const auto* Member=List[Net.PartyPage*6+I];
            const double Y=231.+I*48.;
            const bool Own=Member==Self,Leader=Member->Id==Net.Leader;
            const C Ink=Color(Member->Squad);
            Box(X,Y-21,W,42,Own?Hue(0x293e66,.98):Tint(Night,.86),8);
            if(!Own)Tap(TEXT("net.row.")+Member->Id,X+6,Y-21,W-64,42);
            // One aligned role column, then a single squad-coloured frame.
            const bool Ranked=PartyBadge(*Member,X+22,Y,25);
            if(!Ranked)
            {
                if(Member->Observer)Sign(Eye,X+22,Y,24,Paper);
                else {Disk(X+22,Y,6.5,Paper);Disk(X+22,Y,3.4,Night);}
            }
            const FString Skin=Own?Book.Selected:Member->Skin;
            Box(X+43,Y-18,68,36,Ink,11);
            Text(Member->Squad?FString::Printf(TEXT("%02d"),Member->Squad):TEXT("–"),
                 X+60,Y,21,Night,Tall,Center,27.);
            Box(X+76,Y-16,33,32,Night,9);
            if(!Skin.IsEmpty() && Net.HasSyncedSkin(Skin) && H.Icon(Skin))
                Pic(H.Icon(Skin),X+77,Y-15,31,31);
            else Sign(Player,X+92,Y,21,Soft);
            if(Ranked && Member->Observer)
            {
                Disk(X+107,Y+11,10,Night);
                Sign(Eye,X+107,Y+11,16,Paper);
            }
            Text(Member->Name+(Own?TEXT("   (you)"):TEXT("")),X+125,Y,19,Own?Lime:Paper,Bold,Left,268.);
            const bool Waiting=!Leader && !Member->Ready && !Member->Busy && !Net.Queued && !Busy;
            Text(Member->Busy?TEXT("Playing"):Member->Ready?TEXT("Ready"):Net.Queued?TEXT("Queued"):
                 Waiting?(Member->Available?TEXT("Not ready"):TEXT("Syncing")):TEXT("Lobby"),
                 End-63,Y,16,Member->Ready?Lime:Waiting && Member->Available?Sun:Soft,Bold,Right,80.);
            if(Own)continue;
            const FString More=TEXT("net.more.")+Member->Id;
            Tap(More,End-53,Y-21,53,42);
            Box(End-48,Y-16,42,32,Tint(Paper,Hot(More) || Net.PartyContact==Member->Id?.25:.085),7);
            for(int D=-1;D<=1;++D)Disk(End-27+D*8,Y,2.4,Paper);
        }
        if(List.Num()<6 && Net.CanInvite())
        {
            const double Y=231.+List.Num()*48.;
            Tap(TEXT("net.friends"),X,Y-21,W,42);
            Box(X,Y-21,W,42,Tint(Night,.53),8);
            Sign(Plus,X+31,Y,20,Lime);
            Text(TEXT("Invite a friend"),X+65,Y,18,Hot(TEXT("net.friends"))?Lime:Paper,Bold);
        }
        if(List.Num()>1 && !Net.Queued && !Net.CanSplit)
            Text(Self && Self->Observer && Self->AutoSub?TEXT("Auto sub on • Next match only"):Net.Screening?TEXT("Screening on • Watch party rivals early"):
                 Net.Managed?TEXT("Squads locked"):TEXT("Choose Squads to change teams or watch."),
                 X,524,16,Net.Screening?Sun:Paper,Bold,Left,342);
        if(Pages>1)
        {
            if(Net.PartyPage)Small(TEXT("net.partyPrev"),Prev,End-174,523,36);
            Text(FString::Printf(TEXT("%d / %d"),Net.PartyPage+1,Pages),End-100,523,18,Paper,Bold,Center);
            if(Net.PartyPage+1<Pages)Small(TEXT("net.partyNext"),Next,End-24,523,36);
        }
        int Waiting=0;
        FString First,Unavailable;
        if(Net.PartyHost() && !Net.Queued && !Busy)
            for(const auto& Other:Net.Party)if(Other.Id!=Net.Account && !Other.Ready)
            {
                if(Waiting==0)First=Other.Name;
                ++Waiting;
                if(!Other.Available && Unavailable.IsEmpty())Unavailable=Other.Name;
            }
        const bool Override=Waiting>0 && Net.CanForceStart;
        const FString Warning=Waiting==1?First+TEXT(" hasn’t readied up."):
            FString::Printf(TEXT("%s and %d more haven’t readied up."),*First,Waiting-1);
        FString Entry=Override?TEXT("START ANYWAY"):TEXT("FIND MATCH");
        const bool Ready=Net.Self() && Net.Self()->Ready;
        if(Net.Queued)Entry=TEXT("CANCEL SEARCH    ")+NightRules::Clock(Net.QueueTime());
        else if(!Net.PartyHost())Entry=Ready?TEXT("UNREADY"):TEXT("READY UP");
        if(Net.CanSplit)Entry=TEXT("SPLIT OFF & REGROUP");
        const FString Friends=Net.Invites.IsEmpty()?TEXT("Friends"):Net.Invites.Num()==1?FString(TEXT("1 invite")):FString::Printf(TEXT("%d invites"),Net.Invites.Num());
        Button(TEXT("net.friends"),Friends,X,557,270,55,false,People);
        Button(TEXT("net.jobs"),TEXT("My skins"),X+286,557,272,55,false,Wand);
        const FString SkinNotice=Net.SkinNotice();
        const FString Tip=Net.Queued?TEXT("Searching for other parties…"):
            !Net.LastError.IsEmpty()?Net.LastError:
            !Net.Online?TEXT("Connecting…"):
            Net.Saving()?TEXT("Saving match results…"):
            !SkinNotice.IsEmpty()?SkinNotice:
            !Net.SkinReady()?TEXT("Syncing your draw and earned skins…"):
            !Players?TEXT("Choose a playing squad before starting a match."):
            Net.CanSplit?TEXT("Regroup with friends who also split off, or wait here."):
            !Net.PartyHost()?TEXT("Your party host starts matchmaking"):
            Override?Warning:
            !Unavailable.IsEmpty()?TEXT("Waiting for ")+Unavailable+TEXT(" to sync in the game."):
            !Net.CanPlay()?TEXT("Waiting for the party to return to the lobby."):
            TEXT("Squads of up to 4   •   Bots fill open player seats");
        Text(Tip,X,656,20,!Override && Net.LastError.IsEmpty() && SkinNotice.IsEmpty()?Sea:Sun,Bold,Left,W);
        Button(Net.CanSplit?TEXT("net.split"):Override?TEXT("net.force"):TEXT("net.queue"),Entry,X,690,W,75,true,Net.Queued?Close:Arrow,
               !Net.Requesting && (Net.CanSplit || Net.Queued || (Ready && !Net.PartyHost()) || Net.CanPlay(Override)));
        Button(TEXT("net.lan"),TEXT("Local network"),X,804,271,50,false,Network,!Net.Locked());
        Button(TEXT("net.logout"),TEXT("Sign out"),X+291,804,267,50,false,Back,!Net.InParty() && !Net.Locked());
        // Account totals and global history belong to different screens.
        // Resolve on each draw so cycling does not wait for a network refresh.
        const auto* Skin=Book.Find(Book.Selected);
        const int Plays=Skin?Skin->Record.Plays:0;
        const int Wins=Skin?Skin->Victories:0;
        const int Kills=Skin?Skin->Record.Tags:0;
        Text(FString::Printf(TEXT("%d %s     /     %d %s     /     %d %s"),
             Plays,Plays==1?TEXT("GAME"):TEXT("GAMES"),Wins,Wins==1?TEXT("WIN"):TEXT("WINS"),
             Kills,Kills==1?TEXT("ELIMINATION"):TEXT("ELIMINATIONS")),
             1075,789,23,Sea,Tall,Center,618,2);
    }
    if(!PartyNames())Tap(TEXT("rotate"),707,129,821,548);
    Text(P.SkinName().ToUpper(),1075,722,54,Paper,Tall,Center,531,2.5);
    if(!Net.Locked())
    {
        Small(TEXT("prev"),Prev,784,725,53);
        Small(TEXT("next"),Next,1365,725,53);
    }
}

void FUI::PartyContext()
{
    auto& Net=*P.Service;
    const auto* Person=Net.Party.FindByPredicate([&](const auto& V){return V.Id==Net.PartyContact;});
    const FString Label=(Net.ContactInList?TEXT("net.row."):TEXT("net.person."))+Net.PartyContact;
    const auto* Anchor=H.Buttons.FindByPredicate([&](const auto& B){return B.Name==Label;});
    if(!Person || Person->Id==Net.Account || !Anchor){Net.PartyContact.Reset();return;}
    const bool Confirm=Net.PendingKick==Person->Id && Person->CanKick;
    const int Rows=Confirm?2:1+int(Person->CanMove)+int(Person->CanPromote || Person->CanDemote)+int(Person->CanKick);
    const double Width=310.,Header=Confirm?72.:52.,Height=Header+16.+Rows*51.;
    const double X=FMath::Clamp(Net.ContactInList?(Anchor->Hi.X-Base.X)/S+63.:((Anchor->Lo.X+Anchor->Hi.X)*.5-Base.X)/S-Width*.5,
                                 L+12.,R-Width-12.);
    const double Y=FMath::Clamp((Anchor->Lo.Y-Base.Y)/S-(Net.ContactInList?0.:Height+8.),Y0+16.,Y1-Height-16.);
    const auto* Friend=Net.Friends.FindByPredicate([&](const auto& V){return V.Id==Person->Id;});
    const bool Here=Friend && Friend->Relation==TEXT("friend");
    const bool Sent=Friend && Friend->Relation==TEXT("sent");
    const bool From=Friend && Friend->Relation==TEXT("received");
    Tap(TEXT("net.dismiss"),L,Y0,R-L,Y1-Y0);
    Box(X-1,Y-1,Width+2,Height+2,Tint(Sea,.55),15);
    Box(X,Y,Width,Height,Hue(0x151f3b),14);
    const double NameWidth=Text(Person->Name,X+18,Y+25,22,Paper,Bold,Left,Width-66.);
    PartyBadge(*Person,X+37+NameWidth,Y+25,23);
    if(Confirm)Text(TEXT("Remove from this party?"),X+18,Y+52,17,Sun,Bold);
    double Line=Y+Header;
    auto Option=[&](const FString& Tag,const FString& Title,int Icon,bool Enabled=true)
    {
        Button(Tag,Title,X+15,Line,Width-30.,44,false,Icon,Enabled && !Net.Requesting);
        Line+=51.;
    };
    if(Confirm)
    {
        Option(TEXT("net.dismiss"),TEXT("Cancel"),Back);
        Option(TEXT("net.kick.")+Person->Id,TEXT("Yes, kick from party"),Close);
        return;
    }
    Option(TEXT("net.befriend.")+Person->Id,Here?TEXT("Friends"):Sent?TEXT("Request sent"):
           From?TEXT("Accept request"):TEXT("Add friend"),Here||From?Check:Sent?Clock:Plus,!Sent && !Here);
    if(Person->CanMove)Option(TEXT("net.move.")+Person->Id,TEXT("Move to squad"),People);
    if(Person->CanPromote)Option(TEXT("net.promote.")+Person->Id,TEXT("Make moderator"),Shield);
    if(Person->CanDemote)Option(TEXT("net.demote.")+Person->Id,TEXT("Remove moderator"),Shield);
    if(Person->CanKick)Option(TEXT("net.confirm.")+Person->Id,TEXT("Kick from party"),Close);
}

void FUI::InviteToast()
{
    auto& Net=*P.Service;
    if(!Net.SignedIn() || Net.Invites.IsEmpty() || !Net.LocalGame() || Net.Matched() || Net.Queued ||
        Net.InParty() || P.Screen==ENightScreen::Studio ||
        (P.Screen==ENightScreen::Network && Net.Panel==1))return;
    const double Now=FPlatformTime::Seconds();
    auto* Invite=Net.Invites.FindByPredicate([&](const auto& V)
        {return V.ToastUntil==0. || V.ToastUntil>Now || V.Name==Net.JoiningInvite;});
    if(!Invite)return;
    const bool Joining=Net.JoiningInvite==Invite->Name;
    // Keep the card above the carousel, clear of both outfit arrows.
    const double W=314.,Height=143.,X=FMath::Min(R-30.,1654.)-W;
    const double Y=P.Screen==ENightScreen::Play?Y1-273.:Y1-Height-54.;
    constexpr double Lifetime=25.;
    if(Invite->ToastUntil==0.)Invite->ToastUntil=Now+Lifetime;
    const bool Over=M.X>=X && M.X<=X+W && M.Y>=Y && M.Y<=Y+Height;
    if(Over || Joining)Invite->ToastUntil=FMath::Max(Invite->ToastUntil,Now+3.);
    const double LeftToAct=FMath::Clamp((Invite->ToastUntil-Now)/Lifetime,0.,1.);
    const double Flash=FMath::Clamp((LeftToAct-.96)*25.,0.,1.);
    const FString Join=TEXT("net.joininvite.")+Invite->Id;
    const FString Later=TEXT("net.later.")+Invite->Id;
    Tap(TEXT("net.invitecard"),X,Y,W,Height);
    Box(X-3,Y+4,W+6,Height+5,Tint(Night,.50),19);
    Box(X-2,Y-2,W+4,Height+4,Tint(Sea,.66+.34*Flash),17);
    Box(X,Y,W,Height,Hue(0x101a38),15);
    Box(X+14,Y+14,49,49,Hue(0x243e65),14);
    Sign(People,X+38.5,Y+38,31,Sea);
    Text(TEXT("PARTY INVITE"),X+78,Y+23,21,Sea,Tall,Left,172);
    Text(Invite->Name,X+78,Y+48,23,Paper,Bold,Left,W-94);
    if(Net.Invites.Num()>1)
    {
        const auto More=FString::Printf(TEXT("+%d"),Net.Invites.Num()-1);
        Box(X+W-62,Y+9,47,25,Hot(TEXT("net.moreinvites"))?Paper:Hue(0x25486a),12);
        Text(More,X+W-38,Y+21,16,Hot(TEXT("net.moreinvites"))?Night:Sea,Bold,Center,40);
        Tap(TEXT("net.moreinvites"),X+W-68,Y+4,58,34);
    }
    Button(Join,Joining?TEXT("JOINING…"):TEXT("JOIN PARTY"),X+16,Y+76,180,46,true,Arrow,Net.CanJoinInvite());
    Button(Later,TEXT("Later"),X+207,Y+76,91,46,false,-1,!Joining);
    Box(X+17,Y+Height-6,W-34,3,Tint(Sea,.14),1.5);
    if(LeftToAct>.002)Box(X+17,Y+Height-6,(W-34)*LeftToAct,3,Sea,1.5);
}

void FUI::Contacts()
{
    auto& Net=*P.Service;
    const double X=78.,W=647.,End=X+W;
    Text(TEXT("FRIENDS"),X,154,62,Paper,Tall);
    int Available=0,Total=0;
    for(const auto& Friend:Net.Friends)
        if(Friend.Relation==TEXT("friend")){++Total;if(Friend.Online)++Available;}
    Disk(X+224,157,5.5,Available?Lime:Soft);
    Text(FString::Printf(TEXT("%d / %d online"),Available,Total),X+241,157,19,Available?Lime:Soft,Bold,Left,192);
    Button(TEXT("net.party"),TEXT("My party"),End-183,125,183,52,false,Back);
    Field(TEXT("net.friend"),Net.FriendName,TEXT("Enter a username"),X,211,443,55,P.Editing==ENightEdit::Friend);
    Button(TEXT("net.add"),TEXT("ADD FRIEND"),X+460,211,187,55,true,Plus,!Net.Requesting && Net.FriendName.Len()>=3);
    const FString Search=Net.FriendSearch.TrimStartAndEnd();
    if(Net.LastSearch!=Search)
    {
        Net.LastSearch=Search;
        Net.FriendOffset=0;
        Net.FriendOptions.Reset();
    }
    Field(TEXT("net.search"),Net.FriendSearch,TEXT("Search friends and invitations"),X,288,Search.IsEmpty()?W:W-93.,49,
          P.Editing==ENightEdit::FriendSearch);
    if(!Search.IsEmpty())Button(TEXT("net.clearsearch"),TEXT("Clear"),End-80,289,80,45);
    TArray<FNightAccountMember> List;
    auto Append=[&](const FNightAccountMember& V)
    {
        if(Search.IsEmpty() || V.Name.Contains(Search,ESearchCase::IgnoreCase))List.Add(V);
    };
    for(const auto& V:Net.Invites)Append(V);
    for(const auto& V:Net.Friends)Append(V);
    auto Rank=[](const auto& V)
    {
        if(V.Relation.IsEmpty())return 0;
        if(V.Relation==TEXT("friend"))return V.Online?2:3;
        return V.Relation==TEXT("received")?1:4;
    };
    List.Sort([&](const auto& A,const auto& B)
    {
        int First=Rank(A),Second=Rank(B);
        return First==Second?A.Name.Compare(B.Name,ESearchCase::IgnoreCase)<0:First<Second;
    });
    constexpr int Rows=6;
    const int MaxOffset=FMath::Max(0,List.Num()-Rows);
    Net.FriendOffset=FMath::Clamp(Net.FriendOffset,0,MaxOffset);
    if(!Net.LastError.IsEmpty())Text(Net.LastError,X,361,19,Red,Bold,Left,W);
    if(List.IsEmpty())
    {
        Box(X,383,W,121,Tint(Night,.79),14);
        Sign(People,X+49,443,37,Lime);
        Text(Search.IsEmpty()?TEXT("Ready to squad up?"):TEXT("No matches"),X+94,425,25,Paper,Bold,Left,W-116);
        Text(Search.IsEmpty()?TEXT("Add a friend by their unique username."):TEXT("Try a different name."),
             X+94,462,21,Soft,Normal,Left,W-116);
    }
    for(int K=0;K<Rows;++K)
    {
        int I=Net.FriendOffset+K;
        if(!List.IsValidIndex(I))break;
        const auto& V=List[I];
        const bool Invite=V.Relation.IsEmpty(),Sent=V.Relation==TEXT("sent"),From=V.Relation==TEXT("received");
        const bool Here=Net.Party.ContainsByPredicate([&](const auto& Member){return V.Id==Member.Id;});
        const double Y=409.+K*71.;
        Box(X,Y-31,W,62,Tint(Night,.85),11);
        const C Tone=Invite?Sun:From?Sea:V.Online?Lime:Soft;
        Disk(X+26,Y,5.,Tone);
        const bool Friend=V.Relation==TEXT("friend");
        const bool Removing=Friend && !Here && Net.FriendOptions==V.Id;
        Text(V.Name,X+51,Y-10,21,Paper,Bold,Left,269);
        Text(Removing?TEXT("Remove this friend?"):Invite?TEXT("Party invitation"):From?TEXT("Friend request"):Sent?TEXT("Request sent"):
             Here?TEXT("In party"):V.Online?TEXT("Online"):TEXT("Offline"),X+51,Y+13,17,Removing?Red:Tone,Normal);
        const FString Prefix=Invite?TEXT("net.party."):TEXT("net.contact.");
        if(Removing)
        {
            Button(TEXT("net.dismiss"),TEXT("Keep"),End-286,Y-22,89,42);
            Button(TEXT("net.unfriend.")+V.Id,TEXT("Remove friend"),End-183,Y-22,165,42,false,-1,!Net.Requesting);
        }
        else if(Invite || From)
        {
            Button(Prefix+TEXT("accept.")+V.Name,Invite?TEXT("Join party"):TEXT("Accept"),End-301,Y-22,149,43,false,
                   Check,Invite?Net.CanJoinInvite():!Net.Requesting);
            Button(Prefix+TEXT("decline.")+V.Name,TEXT("Decline"),End-140,Y-22,122,43,false,-1,!Net.Requesting);
        }
        else if(Sent)
        {
            Button(Prefix+TEXT("decline.")+V.Name,TEXT("Cancel request"),End-197,Y-22,179,43,false,-1,!Net.Requesting);
        }
        else if(Friend && !Here)
        {
            if(V.Invited || Net.SendingInvite==V.Name)
            {
                Cut(End-225,Y-22,149,43,Hue(0x203955),6,7);
                Text(TEXT("Sent"),End-163,Y,18,Sea,Bold,Center);
                const double A=T*1.05;
                Arc(End-113,Y,8,Tint(Sea,.23),0,1,2.5);
                Arc(End-113,Y,8,Sea,A,A+.61,2.5);
            }
            else Button(TEXT("net.party.invite.")+V.Name,TEXT("Invite"),End-225,Y-22,149,43,false,Plus,
                        Net.CanInvite());
            const FString More=TEXT("net.options.")+V.Id;
            Tap(More,End-62,Y-22,46,44);
            Box(End-62,Y-22,46,44,Hot(More)?Hue(0x3e538f):Tint(Night,.75),10);
            for(int D=-1;D<=1;++D)Disk(End-39+D*8,Y,2.3,Paper);
        }
    }
    if(MaxOffset)
    {
        const int Start=Net.FriendOffset;
        Box(End+8,379,5,415,Tint(Night,.55),2);
        const double Thumb=FMath::Max(29.,415.*Rows/List.Num());
        Box(End+8,379+(415-Thumb)*Start/MaxOffset,5,Thumb,Sea,2);
        Text(FString::Printf(TEXT("%d – %d   /   %d"),Start+1,Start+Rows,List.Num()),X+W*.5,841,21,Paper,Bold,Center);
        if(Start>0)Small(TEXT("net.prev"),Prev,X+W*.5-117,841,42);
        if(Start<MaxOffset)Small(TEXT("net.next"),Next,X+W*.5+117,841,42);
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
        Text(ClipLine(Job->Message.IsEmpty()?TEXT("Waiting for the studio"):Job->Message,18,Bold,W-112),X+20,466,18,Paper,Bold);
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
        if(Display)Text(ClipLine(Display->Message.IsEmpty()?Display->Stage:Display->Message,20,Bold,W-68),X+32,477,20,Paper,Bold);
    }
    Button(Job?TEXT("net.studio"):TEXT("net.make"),Job?TEXT("OPEN SKIN STUDIO"):TEXT("CREATE A SKIN"),X,588,W,72,true,Wand);
    Button(TEXT("locker"),TEXT("Open locker"),X,697,264,56,false,Locker);
    const bool Cancel=Job && (Job->Stage==TEXT("checkout") || (Job->Stage==TEXT("queued") && Job->Lane==TEXT("free")));
    Button(Cancel?TEXT("net.cancel"):TEXT("net.studio"),Cancel?TEXT("Cancel request"):TEXT("Image reference"),
           X+281,697,W-281,56,false,Cancel?Close:Plus);
    Text(TEXT("Skins sync automatically. Win a match to keep yours."),X,816,21,Soft,Normal,Left,W);
}
}
