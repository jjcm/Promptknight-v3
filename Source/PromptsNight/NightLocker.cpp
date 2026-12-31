#include "NightCanvas.h"
#include "NightCrests.h"
#include "NightPilot.h"
#include "NightOnline.h"
#include "NightBook.h"
#include "NightForge.h"
#include "Wardrobe.h"

namespace Ink
{
// Show the same permanent rights as the locker. The pedestal can still
// display a trial without implying that the player owns it.
void FUI::Profile()
{
    constexpr double X=78., Width=660., CX=1137.;
    const bool Signed=P.Service && P.Service->SignedIn();
    const bool AccountStats=Signed && P.Service->StatsReady && !P.Service->Saving();
    const int Games=AccountStats?P.Service->Games:Book.Games;
    const int Wins=AccountStats?P.Service->Wins:Book.Wins();
    const int Eliminations=AccountStats?P.Service->Tags:Book.Tags;
    const FString Rate=Games?FString::Printf(TEXT("%.1f%%"),100.*Wins/Games):TEXT("—");

    Sign(Player,X+13,133,24,Sea);
    Text(Signed?TEXT("PLAYER PROFILE"):TEXT("LOCAL PROFILE"),X+36,133,22,Sea,Tall,Left,400,1);
    const double End=Text(Book.SafeName(),X,190,54,Paper,Bold,Left,Width-76,2);
    if(!Signed && !(P.Service && P.Service->Locked()))Small(TEXT("rename"),Pencil,X+End+43.,190,42);

    Box(X,248,Width,112,Tint(Night,.84),15);
    auto Stat=[&](int Col,const TCHAR* Label,const FString& Value,C Color)
    {
        const double LeftX=X+Col*Width*.25;
        if(Col)Rect(LeftX,269,1,70,Tint(Paper,.21));
        Text(Value,LeftX+Width*.125,288,46,Color,Tall,Center,143);
        Text(Label,LeftX+Width*.125,332,18,Soft,Bold,Center,143);
    };
    Stat(0,TEXT("Matches"),FString::FromInt(Games),Paper);
    Stat(1,TEXT("Wins"),FString::FromInt(Wins),Sun);
    Stat(2,TEXT("Win rate"),Rate,Paper);
    Stat(3,TEXT("Eliminations"),FString::FromInt(Eliminations),Paper);

    const auto Owned=Book.Available(true);
    const bool Editable=!Book.Committed() && !(P.Service && P.Service->Locked());
    constexpr int Across=5, PerPage=2*Across;
    const int Pages=FMath::Max(1,FMath::DivideAndRoundUp(Owned.Num(),PerPage));
    P.ProfilePage=FMath::Clamp(P.ProfilePage,0,Pages-1);
    const int Start=P.ProfilePage*PerPage;
    const double TitleWidth=Text(TEXT("MY SKINS"),X,414,36,Paper,Tall,Left,319,2);
    Text(FString::FromInt(Owned.Num()),X+TitleWidth+17,414,36,Sea,Tall,Left,140,2);
    if(Pages>1)
    {
        if(P.ProfilePage>0)Small(TEXT("profile_prev"),Prev,X+Width-168.,414,39);
        Text(FString::Printf(TEXT("%d / %d"),P.ProfilePage+1,Pages),X+Width-94,414,20,Paper,Bold,Center,96,2);
        if(P.ProfilePage+1<Pages)Small(TEXT("profile_next"),Next,X+Width-20.,414,39);
    }
    if(!Owned.Num())
    {
        const bool Waiting=Signed && !P.Service->SkinReady();
        Box(X,463,Width,121,Tint(Night,.77),14);
        Sign(Waiting?Clock:Crown,X+59,523,51,Waiting?Sea:Sun);
        Text(Waiting?TEXT("Syncing skins…"):TEXT("Win a match to keep the skin you wore."),X+110,523,24,Paper,Bold,Left,Width-126);
    }
    for(int I=0;I<PerPage && Start+I<Owned.Num();++I)
    {
        const FString& KeyId=Owned[Start+I];
        const FNightSkin* Item=Book.Find(KeyId);
        if(!Item || !Item->Kept())continue;
        const double CellX=X+4+(I%Across)*136.,Y=464+(I/Across)*163.;
        const bool Here=Book.Selected==KeyId;
        const FString Tag=Editable?TEXT("wear.")+KeyId:FString();
        Portrait(KeyId,CellX,Y,108,Here,Tag);
        Crests::Medal(*this,Item->Trim(),CellX+97,Y+11,.78);
        Text(Item->Title,CellX+54,Y+131,18,Here?Lime:Paper,Bold,Center,123,2);
    }
    Button(TEXT("back"),TEXT("BACK"),X,801,231,59,true,Back);
    if(Book.Results.Num())Button(TEXT("profile_history"),TEXT("Match history"),X+252,801,278,59,false,List);
    Tap(TEXT("rotate"),771,125,776,550);
    if(const auto* Skin=Book.Find(Book.Selected))
    {
        const int Rank=Skin->Trim();
        const double Label=FMath::Clamp(Measure(Skin->Title.ToUpper(),49,Tall).X+96.,224.,584.);
        Cut(CX-Label*.5,704,Label,63,Tint(Night,.91),9,9);
        Crests::Medal(*this,Rank,CX-Label*.5+33,735,1.03);
        Text(Skin->Title.ToUpper(),CX+(Rank?12:0),734,49,Paper,Tall,Center,Label-68,2);
        const FString Banner=Skin->Kept()?FString::Printf(TEXT("%d WIN%s IN THIS SKIN"),Skin->Victories,Skin->Victories==1?TEXT(""):TEXT("S")):P.Status().ToUpper();
        Pill(Banner,CX-.5*(Measure(Banner,16,Bold).X+26),779,Night,Rank?Crests::Tone(Rank):Lime);
    }
}

void FUI::Collection()
{
    const int Tab=P.LockerTab;
    const bool Records=Tab==2;
    TArray<FString> Choices;
    if(Tab==1)Choices=Book.Available(true);
    else if(Tab==0 && !Book.Assigned().IsEmpty())Choices.Add(Book.Assigned());
    int Count=Records?Book.Results.Num():Choices.Num();
    int Limit=Records?5:8;
    const int Waiting=Tab==0 && P.Service?P.Service->WaitingTrials.Num():0;
    int Pages=Waiting?FMath::DivideAndRoundUp(Waiting,3):FMath::Max(1,(Count+Limit-1)/Limit);
    P.LockerPage=FMath::Clamp(P.LockerPage,0,Pages-1);
    int Start=Tab==0?0:P.LockerPage*Limit;
    double X=76;
    Text(TEXT("LOCKER"),X,163,77,Paper,Tall);
    auto Stats=FString::Printf(TEXT("%d %s    /    %d %s    /    %d %s"),
        Book.Games,Book.Games==1?TEXT("match"):TEXT("matches"),
        Book.Wins(),Book.Wins()==1?TEXT("win"):TEXT("wins"),
        Book.Tags,Book.Tags==1?TEXT("elimination"):TEXT("eliminations"));
    Text(Stats,X+4,227,22,Sea);
    const TCHAR* Tags[]={TEXT("available"),TEXT("owned"),TEXT("records")};
    FString Tabs[]={TEXT("Your draw"),FString::Printf(TEXT("Kept  %d"),Book.GallerySize()),TEXT("History")};
    for(int J=0;J<3;++J)
    {
        double TX=X+J*185;
        bool Here=J==Tab;
        Tap(Tags[J],TX,273,175,50);
        Cut(TX,273,175,50,Here?Paper:Hot(Tags[J])?Blue:Tint(Night,.88),8,8);
        Text(Tabs[J],TX+87.5,298,22,Here?Night:Paper,Bold,Center);
    }
    if(!Count)
    {
        const bool Sync=Tab==0 && P.Service && P.Service->SignedIn() && !P.Service->SkinReady();
        Sign(Tab==1?Crown:Star,X+48,415,68,Sync?Sea:Sun);
        Text(Tab==1?TEXT("Your first trophy awaits"):Records?TEXT("No matches yet"):Sync?TEXT("Syncing your draw…"):TEXT("No skin waiting"),X+104,395,28,Paper);
        Text(Tab==1?TEXT("Win a match to keep the skin you wore."):Records?TEXT("Your last 64 results will appear here."):
             Sync?TEXT("Checking your locker and downloading any new skins."):TEXT("Use a kept skin or try a new prompt."),X+104,435,20,Soft,Normal,Left,479);
    }
    for(int I=0;I<Limit && Start+I<Count;++I)
    {
        int Index=I+Start;
        if(Records)
        {
            const auto& Round=Book.Results[Index];
            double Y=377+I*68.;
            Box(X,Y-31,586,62,Tint(Night,.84),8);
            Portrait(Round.Skin,X+12,Y-21,42);
            Text(Book.Title(Round.Skin),X+76,Y,22,Paper,Bold,Left,165);
            Text(Round.Abandoned?TEXT("Left"):FString::Printf(TEXT("#%d / %d"),Round.Place,Round.Field),X+249,Y,21,
                Round.Place==1&&!Round.Abandoned?Sun:Paper,Bold,Left,96);
            Sign(Target,X+357,Y,20,Soft);
            Text(FString::FromInt(Round.Eliminations),X+377,Y,20,Soft);
            const auto* Played=Book.Find(Round.Skin);
            Pill(Round.Kept?TEXT("KEPT"):Played && Played->Retired()?TEXT("DELETED"):TEXT("BLENDER"),X+440,Y,Night,Round.Kept?Sun:Sea);
        }
        else
        {
            const auto& K=Choices[Index];
            const auto& Model=*Book.Find(K);
            double PX=X+(I%4)*153+3,Y=359+(I/4)*177;
            Portrait(K,PX,Y,128,K==Book.Selected,Model.Kept()?TEXT("wear.")+K:FString());
            if(Tab==0)
            {
                Text(Book.Rematch==K?TEXT("A second chance"):TEXT("A single match"),X+161,391,28,Sea,Bold,Left,421);
                Text(TEXT("Win to add this skin to your locker."),X+161,429,20,Paper,Normal,Left,419);
                Text(Model.Imperfect?TEXT("A loss deletes this imperfect trial."):TEXT("Lose and it goes to the Blender."),X+161,458,20,Soft,Normal,Left,419);
                Text(TEXT("Practice keeps this draw intact."),X+161,505,18,Soft,Normal,Left,419);
            }
            Crests::Medal(*this,Model.Trim(),PX+110,Y+17);
            Text(Book.Title(K),PX+64,Y+150,21,K==Book.Selected?Lime:Paper,Bold,Center,139);
        }
    }
    if(Tab==0)
    {
        const auto Rival=Book.Opponent();
        const auto* Item=Book.Find(Rival);
        if(Waiting)
        {
            Box(X,550,566,142,Tint(Night,.87),14);
            Text(FString::Printf(TEXT("UP NEXT    /    %d"),Waiting),X+20,573,21,Sea,Tall);
            Text(TEXT("One trial per match"),X+545,573,17,Soft,Normal,Right);
            for(int I=0;I<3;++I)
            {
                const int Row=P.LockerPage*3+I;
                if(Row>=Waiting)break;
                const double Y=608+I*31;
                Text(FString::FromInt(Row+1),X+25,Y,18,Soft,Bold);
                Text(P.Service->WaitingTrials[Row],X+64,Y,19,Paper,Bold,Left,460);
            }
        }
        else if(Item && !Rival.IsEmpty() && (!P.Service || !P.Service->SignedIn() || P.Service->HasSyncedSkin(Rival)))
        {
            Box(X,558,566,129,Tint(Night,.83),16);
            Portrait(Rival,X+19,577,90);
            Sign(Shuffle,X+150,591,25,Sea);
            Text(TEXT("BACK IN PLAY"),X+174,591,25,Sea,Tall);
            Text(Item->Title,X+136,625,23,Paper,Bold,Left,404);
            Text(TEXT("Eliminate the marked bot for another trial."),X+136,656,18,Soft,Normal,Left,408);
        }
        else if(const auto* Assigned=Book.Find(Book.Assigned());Assigned && !Assigned->Prompt.IsEmpty())
        {
            const auto Lines=Wrap(Assigned->Prompt,20,Normal,525,4);
            for(int I=0;I<Lines.Num();++I)Text(Lines[I],X+3,581+I*27,20,Paper,Normal,Left,538,1.6);
        }
    }
    if(Pages>1)
    {
        if(P.LockerPage>0)Small(TEXT("locker_prev"),Prev,X+161,721,36);
        if(P.LockerPage<Pages-1)Small(TEXT("locker_next"),Next,X+413,721,36);
        Text(FString::Printf(TEXT("Page %d of %d"),P.LockerPage+1,Pages),X+287,721,19,Soft,Bold,Center);
    }
    const bool Switch=!Book.Assigned().IsEmpty() && Book.Assigned()!=Book.Selected;
    Button(Switch?TEXT("blend"):TEXT("play"),Switch?TEXT("USE DRAW"):TEXT("BACK TO LOBBY"),X+2,777,278,63,true,Switch?Shuffle:Back);
    Button(TEXT("prompt"),TEXT("New skin"),X+303,777,265,63,false,Wand,!P.Forge->Busy());
    Tap(TEXT("rotate"),699,121,849,545);
    if(const auto* Now=Book.Find(Book.Selected))
    {
        constexpr double CX=1137.;
        const auto& D=Now->Record;
        const int Tier=Now->Trim();
        const C Accent=Tier?Crests::Tone(Tier):Lime;
        const double W=FMath::Min(493.,Measure(Now->Title.ToUpper(),49,Tall).X);
        const double Ribbon=FMath::Max(W+(Tier?108.:60.),314.);
        Cut(CX-.5*Ribbon,665,Ribbon,59,Tint(Night,.87),9,9);
        if(Tier)Crests::Medal(*this,Tier,CX-W*.5-21,695,1.14);
        Text(Now->Title.ToUpper(),CX+(Tier?12:0),694,49,Paper,Tall,Center,493,3);
        const FString Origin=D.Original?TEXT("YOUR DESIGN"):UWardrobe::IsHouse(Now->Key)?TEXT("ISLAND ORIGINAL"):TEXT("FROM THE BLENDER");
        const FString Label=Tier?Crests::Name(Tier).ToUpper()+TEXT(" CREST"):P.Status().ToUpper();
        const FString Caption=Origin+TEXT("   /   ")+Label;
        const double BW=Measure(Caption,16,Bold).X+26;
        Pill(Caption,CX-.5*BW,735,Night,Accent);
        Box(CX-321,758,642,106,Tint(Night,.86),15);
        auto Cell=[&](double DX,const TCHAR* Name,const FString& Value,C Tone)
        {
            Text(Value,CX+DX,792,32,Tone,Tall,Center,112);
            Text(Name,CX+DX,819,15,Soft,Bold,Center,113);
        };
        Cell(-243,TEXT("Matches"),FString::FromInt(D.Plays),Paper);
        Cell(-125,TEXT("Eliminations"),FString::FromInt(D.Tags),Paper);
        Cell(0,TEXT("Wins"),FString::FromInt(Now->Victories),Accent);
        Cell(127,TEXT("Best finish"),D.Best?FString::Printf(TEXT("#%d"),D.Best):TEXT("—"),Paper);
        Cell(244,TEXT("Keepers"),FString::FromInt(D.Keepers),Paper);
        Line(Point(CX-301,834),Point(CX+301,834),1,Tint(Soft,.17));
        const FString SkinTotals=P.Service && P.Service->SignedIn()?FString::Printf(TEXT("Worldwide    %d matches  /  %d eliminations  /  %d wins"),D.Games,D.Eliminations,D.Crowns):TEXT("Stats on this device");
        const FString Goal=Tier>=3?TEXT("Sunfire unlocked"):FString::Printf(TEXT("%s at %d win%s"),*Crests::Name(Tier+1),Tier==2?10:Tier==1?3:1,Tier?TEXT("s"):TEXT(""));
        Text(SkinTotals,CX-299,848,14,Soft,Normal,Left,407);
        Text(Goal,CX+299,848,14,Accent,Bold,Right,175);
    }
}
void FUI::Group()
{
    if(P.HostingOnly)
    {
        const double X=80.,W=556.;
        Fade(L,Y0+93,830-L,Y1-Y0-93,Hue(0x080d28,.56),Tint(Night,0),true);
        Sign(Network,X+15,164,29,Lime);
        Text(TEXT("STILL HOSTING"),X+48,164,28,Lime,Tall);
        Text(TEXT("ROUND SUMMARY"),X,235,71,Paper,Tall,Left,W);
        Text(FString::Printf(TEXT("Lantern Shoals   ·   %d left   ·   %s"),int(State.Alive),
            *NightRules::Clock(State.BattleSeconds())),X,304,23,Sea,Bold,Left,W);
        Box(X,355,W,258,Tint(Night,.81),17.);
        Text(TEXT("AT DEPARTURE"),X+24,388,21,Sea,Tall);
        Text(TEXT("ELIMS"),X+395,388,20,Soft,Tall,Right);
        Text(TEXT("DAMAGE"),X+W-26,388,20,Soft,Tall,Right);
        for(int I=0;I<FMath::Min(4,P.ReportRows.Num());++I)
        {
            const auto& Row=P.ReportRows[I];
            const double Y=438.+I*43.;
            Text(Row.Name,X+24,Y,21,I?Paper:Lime,Bold,Left,279.);
            Text(FString::FromInt(Row.Eliminations),X+395,Y,21,Paper,Bold,Right);
            Text(FString::FromInt(Row.Damage),X+W-26,Y,21,Paper,Bold,Right);
        }
        Text(TEXT("Keep the game open for the remaining players."),X,661,21,Paper,Bold,Left,W);
        Text(TEXT("You’ll return to your party when the match ends."),X,696,20,Soft,Normal,Left,W);
        Button(TEXT("options"),TEXT("Settings"),X,759,248,60,false,Options);
        return;
    }
    if(P.Service && P.Service->Panel!=2){Social();return;}
    const double X=83;
    Text(TEXT("LOCAL NETWORK"),X,180,68,Paper,Tall);
    Button(TEXT("net.party"),TEXT("Online"),486,150,145,54,false,Back);
    Text(TEXT("Play on the same local network"),X,245,25,Sea);
    Button(TEXT("host"),TEXT("HOST A MATCH"),X,311,501,73,true,Plus);
    Text(FString::Printf(TEXT("Up to %d people. Bots fill the field to %d."),NightRules::HumanSlots,NightRules::FieldSize),
         X,422,20,Paper,Normal,Left,513);
    Rect(X,483,500,1,Tint(Soft,.38));
    Text(TEXT("JOIN A CREW"),X,540,34,Paper,Tall);
    Field(TEXT("address"),P.JoinIP,TEXT("Host’s IPv4 address"),X,581,499,65,P.Editing==ENightEdit::Address);
    Button(TEXT("join"),TEXT("Join"),X,672,499,62,false,Network);
    Text(TEXT("The host shares their address from the crew screen."),X,793,20,Soft,Normal,Left,560);
    Tap(TEXT("rotate"),710,125,835,557);
}
// Crew capacity is the connection limit. The island has its own field
// size. Count seated players even while their selected skin is arriving.
void FUI::MatchCount(double X,double Y,bool Solo)
{
    const int Humans=Solo?1:State.Roster.Num();
    if(Humans==0)return;
    constexpr int Field=NightRules::FieldSize;
    const int Bots=FMath::Max(0,Field-Humans);
    Sign(People,X+13,Y,25,Sea);
    double At=X+37;
    At+=Text(FString::Printf(TEXT("%d FIGHTERS"),Field),At,Y,21,Paper,Tall,Left,132,1);
    Disk(At+14,Y,2.7,Sea);
    const FString Party=Solo?TEXT("YOU"):Humans==1?TEXT("1 PLAYER"):FString::Printf(TEXT("%d PLAYERS"),Humans);
    At+=28;
    At+=Text(Party,At,Y,21,Paper,Tall,Left,105,1);
    if(Bots==0)return;
    Rect(At+8.5,Y-1.25,11,2.5,Sea);
    Rect(At+12.75,Y-5.5,2.5,11,Sea);
    At+=28;
    At+=Text(Bots==1?FString(TEXT("1 BOT")):FString::Printf(TEXT("%d BOTS"),Bots),At,Y,21,Sea,Tall,Left,91,1);
    if(Solo)
    {
        Disk(At+14,Y,2.7,Sea);
        Text(TEXT("LANTERN SHOALS"),At+28,Y,21,Paper,Tall,Left,155,1);
    }
}

void FUI::Room()
{
    const double X=79;
    bool Host=P.IsHost();
    Text(TEXT("YOUR CREW"),X,154,64,Paper,Tall);
    const bool Reserved=P.Service && P.Service->Matched();
    FString Label=Reserved?P.Service->Progress:State.HostAddress.IsEmpty()?TEXT("Local network"):State.HostAddress;
    Sign(Network,X+16,218,26,Sea);
    Text(Label,X+48,218,23,Sea,Normal,Left,360);
    Box(X+421,198,131,40,Tint(Night,.86),13);
    Text(FString::Printf(TEXT("CREW   %d / %d"),State.Roster.Num(),NightRules::HumanSlots),X+486.5,218,19,Paper,Bold,Center,112);
    constexpr int PerPage=8;
    const int Pages=FMath::Max(1,FMath::DivideAndRoundUp(State.Roster.Num(),PerPage));
    P.RoomPage=FMath::Clamp(P.RoomPage,0,Pages-1);
    const int First=P.RoomPage*PerPage;
    if(Pages>1)
    {
        if(P.RoomPage>0)Small(TEXT("room_prev"),Prev,X+163,712,38);
        Text(FString::Printf(TEXT("%d / %d"),P.RoomPage+1,Pages),X+276,712,19,Soft,Bold,Center);
        if(P.RoomPage+1<Pages)Small(TEXT("room_next"),Next,X+389,712,38);
    }
    bool Ready=false;
    for(int I=0;I<State.Roster.Num();++I)
    {
        const auto& Seat=State.Roster[I];
        bool Me=Seat.User==Book.PlayerId;
        if(Me)Ready=Seat.Ready;
        if(I<First || I>=First+PerPage)continue;
        double Y=277+55*(I-First);
        Box(X,Y-24,552,48,Me?Hue(0x293861):Tint(Night,.83),9);
        Portrait(Seat.Skin,X+10,Y-17,34);
        Text(Seat.Alias,X+61,Seat.SkinTitle.IsEmpty()?Y:Y-9,19,Me?Lime:Paper,Bold,Left,252);
        if(!Seat.SkinTitle.IsEmpty())Text(Seat.SkinTitle,X+61,Y+11,16,Soft,Normal,Left,252);
        if(Seat.Host)Sign(Crown,X+326,Y,22,Sun);
        const bool Sync=!Seat.Arrived && !Seat.Skin.IsEmpty();
        FString Line=Seat.Host?TEXT("Host"):Seat.Ready?TEXT("Ready"):TEXT("Choosing");
        if(Sync)
        {
            Line=FString::Printf(TEXT("Syncing  %d%%"),int(Seat.SyncPercent));
            Box(X+379,Y+13,156,3,Tint(Soft,.24f),1);
            if(Seat.SyncPercent>0)Box(X+379,Y+13,1.56f*Seat.SyncPercent,3,Sea,1);
        }
        else if(Seat.Skin.IsEmpty())Line=TEXT("Choosing");
        Text(Line,X+535,Sync?Y-3:Y,19,Sync?Sea:Seat.Host?Sun:Seat.Ready?Lime:Soft,Bold,Right);
    }
    const bool Empty=Book.Selected.IsEmpty();
    if(Reserved)
    {
        Button(TEXT("net.exit"),TEXT("Leave match"),X,759,211,57,false,Back);
        Text(TEXT("Launching when everyone is ready"),X+235,788,19,Sea,Bold,Left,328);
        MatchCount(X,855,false);
        return;
    }
    Button(TEXT("ready"),Empty?TEXT("DRAW A SKIN"):Host?TEXT("START MATCH"):Ready?TEXT("UNREADY"):TEXT("READY UP"),
           X,746,330,71,true,Host?Arrow:Check,Empty||P.ReadyToStart());
    Button(TEXT("leave"),Host?TEXT("Close room"):TEXT("Leave"),X+354,746,195,71);
    MatchCount(X,855,false);
    Tap(TEXT("rotate"),698,122,830,557);
    Text(P.SkinName().ToUpper(),1075,726,52,Paper,Tall,Center,396,2);
    if(Book.Available().Num()>1)
    {
        Small(TEXT("prev"),Prev,831,728,52);
        Small(TEXT("next"),Next,1319,728,52);
    }
    Text(P.Status(),1075,773,20,Lime,Bold,Center);
}
}
