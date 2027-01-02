#include "NightOnline.h"
#include "Algo/Reverse.h"

#if !UE_BUILD_SHIPPING
#include "NightRemote.h"
#include "NightUpdate.h"
#include "NightAmbulance.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "NightToken.h"
#include "NightBuggy.h"
#include "NightSupply.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "InputKeyEventArgs.h"
#include "NightBook.h"
#include "NightRules.h"
#include "NightMode.h"
#include "NightPilot.h"
#include "NightHUD.h"
#include "NightFighter.h"
#include "NightUse.h"
#include "NightIsland.h"
#include "NightDestinations.h"
#include "Wardrobe.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "Misc/FileHelper.h"

// This test drives the real menu handlers and the installed game net driver.
// Only isolated, temporary test clients can exercise the scripted endgame.
bool NightTestSession(ANightPilot& P,const FString& Name,float Dt)
{
    const bool TestMatch=Name==TEXT("online");
    const bool Solo=Name==TEXT("onlinesolo");
    const bool FastReturn=FParse::Param(FCommandLine::Get(),TEXT("NightFastReturn"));
    const bool TestLogin=Name==TEXT("onlineprofile");
    const bool LoginOnly=Name==TEXT("linkgame");
    if(!TestMatch && !TestLogin && !LoginOnly && !Solo)return false;
    if(!P.Service || !P.Book || !P.Book->Temporary || !FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))return true;
    auto* State=P.StateOfPlay();
    if(!State)return true;
    auto& Net=*P.Service;
    const TCHAR* Cmd=FCommandLine::Get();
    static FString Out,Pool,Skin;
    static int Count=0,Members=0,Step=0,LastPhase=-1,RelayOutageMs=0;
    static double Started=FPlatformTime::Seconds(),Since=Started,At=0.,ShotAt=0.;
    static bool Selected=false,Linked=false,Verified=false,Settled=false,Steered=false;
    static int LastStatus=-1;
    const double Time=FPlatformTime::Seconds();
    auto Fail=[](const TCHAR* Message)
    {
        UE_LOG(LogTemp,Error,TEXT("Night online test failed. %s"),Message);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(Time-Started>205.){Fail(TEXT("timeout"));return true;}
    if(Out.IsEmpty())
    {
        FParse::Value(Cmd,TEXT("NightOut="),Out);
        FParse::Value(Cmd,TEXT("NightPool="),Pool);
        FParse::Value(Cmd,TEXT("NightSkin="),Skin);
        FParse::Value(Cmd,TEXT("NightCrew="),Count);
        FParse::Value(Cmd,TEXT("NightParty="),Members);
        if(NightRemote::LocalPort())FParse::Value(Cmd,TEXT("NightRelayOutageMs="),RelayOutageMs);
        if(!UWardrobe::IsKey(Out) || (TestMatch && (!NightRemote::Hex(Pool,32) || Count<1 || Count>NightRules::PartySize || Members<1 || Members>NightRules::PartySize)))
        {Fail(TEXT("invalid rehearsal configuration"));return true;}
    }
    auto Shot=[&](const TCHAR* Tag)
    {
        if(!FApp::CanEverRender() || FParse::Param(Cmd,TEXT("NightNoFrames")))return;
        const FString Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Shots")/Out);
        IFileManager::Get().MakeDirectory(*Folder,true);
        FScreenshotRequest::RequestScreenshot(Folder/(FString(Tag)+TEXT(".png")),false,false);
    };
    if(LastPhase!=int(State->Phase))
    {
        UE_LOG(LogTemp,Display,TEXT("Night online test phase %d net %d"),int(State->Phase),int(P.GetNetMode()));
        LastPhase=int(State->Phase);
        Since=Time;
    }
    if(int(Time-Started)/5!=LastStatus)
    {
        LastStatus=int(Time-Started)/5;
        UE_LOG(LogTemp,Display,TEXT("Night online test %d s account %d online %d party %d queued %d match %d seats %d server roster %d, clock %.1f. %s %s"),
            int(Time-Started),Net.SignedIn(),Net.Online,Net.Party.Num(),Net.Queued,Net.Matched(),Net.Seats.Num(),State->Roster.Num(),State->UntilLaunch(),*Net.Progress,*Net.LastError);
    }
    if(LoginOnly && Step==11 && !Net.SignedIn() && Time>ShotAt){FPlatformMisc::RequestExit(false);return true;}
    if(!Net.SignedIn())
    {
        if(LoginOnly && Time-Started>.9)
        {
            if(!Step){Net.Handle(TEXT("net.party"));Net.Link(false);++Step;}
            if(Net.Linked() && !Linked)
            {
                Linked=true;
                const FString Path=FPaths::ProjectSavedDir()/TEXT("QA/Online")/(Out+TEXT(".code"));
                if(!FFileHelper::SaveStringToFile(Net.LinkCode,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))Fail(TEXT("write game code"));
                Step=0;
            }
        }
        return true;
    }
    if(!Net.Username.StartsWith(TEXT("pkqa_"))){Fail(TEXT("reserved for test accounts"));return true;}
    const bool PartyTest=TestMatch && NightRemote::LocalPort() && FParse::Param(Cmd,TEXT("NightPartyTest"));
    const bool ForceTest=PartyTest && FParse::Param(Cmd,TEXT("NightForceStartTest"));
    const bool ExpectScreening=PartyTest && FParse::Param(Cmd,TEXT("NightScreeningTest"));
    static FString SubTest;
    if(PartyTest && SubTest.IsEmpty())FParse::Value(Cmd,TEXT("NightSubTest="),SubTest);
    const bool Substitute=PartyTest && !SubTest.IsEmpty();
    const bool Auto=SubTest==TEXT("auto"),Expire=SubTest==TEXT("expire");
    // Six combat seats, observers 6 and 7 on side two, and a control
    // observer on the other side. Screening grants no substitution rights.
    const bool Contested=Substitute && Count==9;
    const bool Abrupt=Substitute && FParse::Param(Cmd,TEXT("NightDropClient"));
    static int RecordsBeforeExit=0;
    if(Substitute && Step==19)
    {
        if(!Net.Matched() && Net.LocalGame() && P.Screen==ENightScreen::Network)
        {
            if(P.Book->Committed() || P.Book->Games!=RecordsBeforeExit)
            {Fail(TEXT("departing client recorded a premature forfeit"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night party rehearsal passed after departure"));
            FPlatformMisc::RequestExit(false);
        }
        return true;
    }
    if(PartyTest && Step>=20)
    {
        // Exercise guest return and voluntary regrouping through real
        // handlers. Do not release the other squad's live reservation.
        if(Net.Matched() || !Net.LocalGame() || !Net.Self() || Net.Requesting || P.Screen!=ENightScreen::Network)return true;
        if(Step==20 && Net.CanSplit)
        {
            if(!ShotAt){ShotAt=Time+.6;return true;}
            if(Time<ShotAt)return true;
            Shot(TEXT("Breakaway"));
            Net.Handle(TEXT("net.split"));
            ++Step;
            return true;
        }
        if(Step==21 && Net.Party.Num()==2 && !Net.CanSplit)
        {
            if(Net.Managed || Net.Screening || Net.Self()->Role==TEXT("moderator")){Fail(TEXT("authority followed split"));return true;}
            if(!Net.PartyHost() && !Net.Self()->Ready && Net.CanPlay())Net.Handle(TEXT("net.queue"));
            if(Net.PartyHost() && Net.CanPlay()){Net.Handle(TEXT("net.queue"));++Step;}
            if(!Net.PartyHost() && Net.Queued)++Step;
        }
        if(Step==22 && Net.Queued && Net.Party.Num()==2)
        {
            Step=23;
            At=Time;
        }
        if(Step==23 && Time-At>2.5)
        {
            UE_LOG(LogTemp,Display,TEXT("Night party rehearsal passed after requeue"));
            FPlatformMisc::RequestExit(false);
        }
        return true;
    }
    const bool Retiring=FParse::Param(Cmd,TEXT("NightRetire"));
    if(Retiring && Step>=14 && !Net.Matched())
    {
        if(Net.LocalGame() && !Net.Saving() && !Net.Requesting && P.Screen==ENightScreen::Network)
        {
            UE_LOG(LogTemp,Display,TEXT("Night online rehearsal completed with early departure"));
            FPlatformMisc::RequestExit(false);
        }
        return true;
    }
    if(FastReturn && Step==15)
    {
        if(!Net.Matched() && Net.LocalGame() && !Net.Saving() && !Net.Requesting &&
            P.Screen==ENightScreen::Network)
        {
            UE_LOG(LogTemp,Display,TEXT("Night online rehearsal completed with instant return"));
            FPlatformMisc::RequestExit(false);
            Step=16;
        }
        return true;
    }
    if(!Net.Online || !Net.Self() || (!Net.Matched() && !Step && !Net.SkinReady()))return true;
    if(Solo)
    {
        if(P.GetNetMode()!=NM_Standalone || Net.Matched() || Net.Queued || Net.InParty() || Count!=1)
        {Fail(TEXT("not an isolated solo game"));return true;}
        const bool CheckGrade=NightRemote::LocalPort() && FParse::Param(Cmd,TEXT("NightCheckGrade"));
        if(!Step && Time-Started>2. && Net.HasSyncedSkin(Skin))
        {
            P.Book->Select(Skin);
            if(P.Book->Selected!=Skin){Fail(TEXT("solo trial unavailable"));return true;}
            if(CheckGrade)
            {
                const auto* Trial=P.Book->Find(Skin);
                if(!Trial || !Trial->Imperfect || Trial->Right!=ENightRight::Trial || P.Book->Assigned()!=Skin)
                {Fail(TEXT("missing private trial"));return true;}
                if(!Steered)
                {
                    Steered=true;
                    P.RosterChanged();
                    At=Time;
                }
                if(Time-At<1.)return true;
                if(!Selected)
                {
                    Shot(TEXT("PrivateTrial"));
                    Selected=true;
                    At=Time;
                    return true;
                }
            }
            P.RosterChanged();
            P.Ready();
            ++Step;
        }
        if(Step==1 && State->Phase==ENightPhase::Drop && Time-Since>.6)
        {
            if(State->Field!=NightRules::SoloSize || !P.Book->Committed()){Fail(TEXT("solo start"));return true;}
            P.Invoke(TEXT("home"));
            ++Step;
        }
        if(Step==2 && Net.LocalGame() && !Net.Saving())
        {
            if(P.Book->Results.IsEmpty() || P.Book->Results[0].Place<=1 || P.Book->Committed())
            {Fail(TEXT("solo forfeit"));return true;}
            if(CheckGrade)
            {
                // Score acknowledgement precedes the authoritative locker refresh.
                if(!Net.SkinReady() || Net.IsTrial(Skin))return true;
                const auto* Trial=P.Book->Find(Skin);
                if(!Trial || !Trial->Retired() || P.Book->CanWear(Skin) || P.Book->Pool().Contains(Skin))
                {Fail(TEXT("private trial returned"));return true;}
                if(IFileManager::Get().FileExists(*UWardrobe::PathFor(Skin)) ||
                   IFileManager::Get().FileExists(*(UWardrobe::CustomRoot()/(Skin+TEXT(".png")))))
                {Fail(TEXT("discarded trial files remain"));return true;}
                UE_LOG(LogTemp,Display,TEXT("Night private trial retired"));
            }
            UE_LOG(LogTemp,Display,TEXT("Night online solo saved #%d"),P.Book->Results[0].Place);
            ++Step;
            FPlatformMisc::RequestExit(false);
        }
        return true;
    }
    if(TestLogin || LoginOnly)
    {
        if(Time<ShotAt)return true;
        FString UpdateRole;
        if(TestLogin && NightRemote::LocalPort() && FParse::Param(Cmd,TEXT("NightPatchPreview")) &&
           FParse::Value(Cmd,TEXT("NightUpdateParty="),UpdateRole))
        {
            if(!P.Patch){Fail(TEXT("missing updater"));return true;}
            if(!Step)
            {
                if(Time-Started<2.5 || Net.Requesting || !Net.InParty() || !P.Patch->Available())return true;
                if(Net.PartyHost()!=(UpdateRole==TEXT("leader") || UpdateRole==TEXT("queued")))
                {Fail(TEXT("wrong party role"));return true;}
                P.Menu(ENightScreen::Play);
                if(UpdateRole==TEXT("queued"))Net.PartyAction(TEXT("queue"));
                if(UpdateRole==TEXT("ready"))Net.PartyAction(TEXT("ready"),{},true);
                ++Step;
                ShotAt=Time+.2;
                return true;
            }
            if(Step==1)
            {
                if(Net.Requesting)return true;
                if(!Net.InParty() || (UpdateRole==TEXT("queued") && !Net.Queued) ||
                    (UpdateRole==TEXT("ready") && !Net.Self()->Ready))
                {Fail(TEXT("update setup"));return true;}
                auto* HUD=Cast<ANightHUD>(P.GetHUD());
                if(!HUD)return true;
                const auto* Button=HUD->Buttons.FindByPredicate([](const auto& B){return B.Name==TEXT("patch");});
                if(!Button)
                {
                    if(Time-Started>8.)Fail(TEXT("missing update button"));
                    return true;
                }
                P.LastMouse=(Button->Lo+Button->Hi)*.5;
                if(HUD->Target(P.LastMouse)!=TEXT("patch") || !P.PointerPress()){Fail(TEXT("update hitbox"));return true;}
                P.Pointer(false);
                P.Invoke(TEXT("patch")); // A second click must not start a second leave.
                if(P.Patch->Installing || !Net.Updating()){Fail(TEXT("did not wait for leave"));return true;}
                ++Step;
                return true;
            }
            if(Net.Updating())return true;
            if(!P.Patch->Installing || Net.Locked() || Net.InParty() || !Net.PartyHost() || Net.Saving())
            {Fail(TEXT("party not cleared before restart"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night online profile verified. Restart after party departure %s"),*UpdateRole);
            FPlatformMisc::RequestExit(false);
            return true;
        }
        if(TestLogin && FParse::Param(Cmd,TEXT("NightInboxCheck")) && NightRemote::LocalPort())
        {
            auto* HUD=Cast<ANightHUD>(P.GetHUD());
            if(!HUD || Net.Requesting || !Net.Self())return true;
            auto Button=[&](const FString& Tag)
            {
                return HUD->Buttons.FindByPredicate([&](const auto& B){return B.Name==Tag;});
            };
            auto Click=[&](const FString& Key)
            {
                if(const auto* Hit=Button(Key))
                {
                    P.LastMouse=(Hit->Lo+Hit->Hi)*.5;
                    if(HUD->Target(P.LastMouse)==Key && P.PointerPress())
                    {
                        P.Pointer(false);
                        return;
                    }
                }
                Fail(TEXT("inbox hitbox"));
            };
            static FString FirstId,NextId,Recipient;
            auto ActiveCard=[&]()
            {
                for(const auto& V:Net.Invites)if(Button(TEXT("net.joininvite.")+V.Id))return V.Id;
                return FString();
            };
            if(Step==0)
            {
                if(Net.FriendNotices()!=3 || Net.Invites.Num()!=2 || ActiveCard().IsEmpty())return true;
                FirstId=ActiveCard();
                Shot(TEXT("PartyToast"));
            }
            if(Step==1)Click(TEXT("net.later.")+FirstId);
            if(Step==2)
            {
                NextId=ActiveCard();
                if(NextId.IsEmpty() || NextId==FirstId || Net.Invites.Num()!=2){Fail(TEXT("later dismissed wrong invite"));return true;}
                Click(TEXT("net.openfriends"));
            }
            if(Step==3)
            {
                if(P.Screen!=ENightScreen::Network || Net.Panel!=1){Fail(TEXT("friends button"));return true;}
                Shot(TEXT("Inbox"));
            }
            if(Step==4)
            {
                const auto* Request=Net.Friends.FindByPredicate([](const auto& V){return V.Relation==TEXT("received");});
                if(!Request){Fail(TEXT("missing request"));return true;}
                Click(TEXT("net.contact.accept.")+Request->Name);
            }
            if(Step==5)
            {
                if(Net.FriendNotices()!=2){Fail(TEXT("request count after accepting"));return true;}
                Click(TEXT("play"));
            }
            if(Step==6)
            {
                if(ActiveCard()!=NextId){Fail(TEXT("dismissed card returned on refresh"));return true;}
                Shot(TEXT("SecondInvite"));
            }
            if(Step==7)Click(TEXT("net.joininvite.")+NextId);
            if(Step==8)
            {
                if(Net.PartyHost() || Net.Leader!=NextId || Net.Party.Num()!=2 || Net.FriendNotices()!=0 ||
                   P.Screen!=ENightScreen::Network || Net.Panel!=0 || !Button(TEXT("net.friends")))
                    {Fail(TEXT("instant join wrong party or stale badge"));return true;}
                Shot(TEXT("Joined"));
            }
            if(Step==9)Click(TEXT("net.openfriends"));
            if(Step==10)
            {
                const auto* Choice=Net.Friends.FindByPredicate([&](const auto& V){return V.Id!=NextId && V.Relation==TEXT("friend");});
                if(!Choice){Fail(TEXT("member missing friend"));return true;}
                Recipient=Choice->Name;
                Click(TEXT("net.party.invite.")+Recipient);
            }
            if(Step==11)
            {
                if(!Net.Friends.ContainsByPredicate([&](const auto& V){return V.Name==Recipient && V.Invited;}))
                    {Fail(TEXT("invitation from a nonleader"));return true;}
                Shot(TEXT("MemberInvited"));
                UE_LOG(LogTemp,Display,TEXT("Night inbox verified. Night online profile verified."));
            }
            if(Step>=12)FPlatformMisc::RequestExit(false);
            ++Step;
            ShotAt=Time+(Step==1?1.1:.58);
            return true;
        }
        const bool Friends=TestLogin && FParse::Param(Cmd,TEXT("NightFriendCheck")) && FString(Cmd).Contains(TEXT("-NightLocalRelay="));
        if(Friends && Step>=30)
        {
            const auto* Peer=Net.Party.FindByPredicate([&](const auto& Person){return Person.Id!=Net.Account;});
            auto* HUD=Cast<ANightHUD>(P.GetHUD());
            if(!HUD || !Peer){Fail(TEXT("missing local party"));return true;}
            auto Find=[&](FString Key){return HUD->Buttons.FindByPredicate([&](const auto& B){return B.Name==Key;});};
            auto Open=[&](const TCHAR* Tag){
                const auto* Anchor=Find(FString(Tag)+Peer->Id);
                if(!Anchor)return false;
                P.PartyMenuAt((Anchor->Lo+Anchor->Hi)*.5);
                return Net.PartyContact==Peer->Id;
            };
            // Unreal records the next rendered frame. Keep the menu in
            // place through that frame before sending another input.
            static int Captured=-1;
            auto Capture=[&](const TCHAR* Name)
            {
                if(Captured==Step)return false;
                Captured=Step;
                Shot(Name);
                ShotAt=Time+.22;
                return true;
            };
            if(Step==30)
            {
                if(!Open(TEXT("net.row.")) || !Net.ContactInList){Fail(TEXT("party row right click"));return true;}
            }
            if(Step==31)
            {
                if(Capture(TEXT("RowFriend")))return true;
                Net.Handle(TEXT("net.dismiss"));
                P.Menu(ENightScreen::Play);
            }
            if(Step==32 && (!Open(TEXT("net.person.")) || Net.ContactInList)){Fail(TEXT("party disc right click"));return true;}
            if(Step==33)
            {
                if(Capture(TEXT("DiscFriend")))return true;
                const auto* Add=Find(TEXT("net.befriend.")+Peer->Id);
                if(!Add){Fail(TEXT("missing add friend"));return true;}
                P.LastMouse=(Add->Lo+Add->Hi)*.5;
                P.PointerPress();P.Pointer(false);
            }
            if(Step==34)
            {
                const auto* Sent=Net.Friends.FindByPredicate([&](const auto& Person){return Person.Id==Peer->Id;});
                if(!Sent || Sent->Relation!=TEXT("sent"))return true;
                Net.Handle(TEXT("net.friends"));
            }
            if(Step==35)
            {
                if(Net.Friends.Num()<10 || !Net.Friends.ContainsByPredicate([](const auto& F){return F.Invited;}))
                    {Fail(TEXT("missing friends or invite status"));return true;}
                int Active=0;
                for(const auto& F:Net.Friends)
                {
                    if(!F.Online || F.Relation!=TEXT("friend"))continue;
                    if(!Find(TEXT("net.options.")+F.Id) || (F.Invited && Find(TEXT("net.party.invite.")+F.Name)))
                        {Fail(TEXT("online friend order or duplicate invite"));return true;}
                    ++Active;
                }
                if(Active<2){Fail(TEXT("missing online fixtures"));return true;}
                if(Capture(TEXT("FriendsSent")))return true;
                FInputKeyEventArgs Args{};
                Args.Key=EKeys::MouseScrollDown;
                Args.Event=IE_Pressed;
                P.InputKey(Args);
            }
            if(Step==36)
            {
                if(Net.FriendOffset!=1){Fail(TEXT("scroll friends"));return true;}
                if(Capture(TEXT("FriendsScrolled")))return true;
                Net.FriendSearch=Peer->Name;
            }
            if(Step==37)
            {
                if(Net.FriendOffset!=0 || !Find(TEXT("net.contact.decline.")+Peer->Name))
                    {Fail(TEXT("search friends"));return true;}
                if(Capture(TEXT("FriendsSearch")))return true;
                Net.Handle(TEXT("net.clearsearch"));
                Step=3;ShotAt=Time+.5;return true;
            }
            ++Step;ShotAt=Time+.55;return true;
        }
        if(Step==0){Net.Handle(TEXT("net.party"));ShotAt=Time+1.;++Step;}
        else if(Step==1){Shot(TEXT("Party"));Step=Friends?30:2;ShotAt=Time+.4;}
        else if(Step==2){Net.Handle(TEXT("net.friends"));++Step;ShotAt=Time+.25;}
        else if(Step==3){Shot(TEXT("Friends"));++Step;ShotAt=Time+.4;}
        else if(Step==4){Net.Handle(TEXT("net.jobs"));++Step;ShotAt=Time+.25;}
        else if(Step==5){Shot(TEXT("Jobs"));++Step;ShotAt=Time+.4;}
        else if(Step==6){Net.Handle(TEXT("net.make"));++Step;ShotAt=Time+.25;}
        else if(Step==7){Shot(TEXT("Prompt"));++Step;ShotAt=Time+.4;}
        else if(Step==8)
        {
            P.Menu(ENightScreen::Play);
            if(!Skin.IsEmpty())
            {
                if(!Net.HasSyncedSkin(Skin) || !P.Book->Find(Skin))return true;
                P.Book->Select(Skin);P.RosterChanged();
                if(P.Book->Selected!=Skin){Fail(TEXT("couldn't equip"));return true;}
            }
            ++Step;ShotAt=Time+2.4;
        }
        else if(Step==9){Shot(TEXT("Profile"));++Step;ShotAt=Time+.6;}
        else if(Step==10)
        {
            UE_LOG(LogTemp,Display,TEXT("Night online profile verified. Fresh game link %d"),Linked);
            if(LoginOnly)Net.SignOut();
            ++Step;ShotAt=Time+.5;
        }
        else FPlatformMisc::RequestExit(false);
        return true;
    }
    if(!Net.Matched())
    {
        if(Step>=5){Fail(TEXT("lost reservation"));return true;}
        if(!Selected && Net.Party.Num()==Members)
        {
            if(!Net.SkinReady() || (!Skin.IsEmpty() && (!Net.HasSyncedSkin(Skin) || !P.Book->Find(Skin))))return true;
            if(!Skin.IsEmpty())P.Book->Select(Skin);
            if(!Skin.IsEmpty() && P.Book->Selected!=Skin){Fail(TEXT("private fixture skin unavailable"));return true;}
            P.RosterChanged();
            Net.Handle(TEXT("net.party"));
            Selected=true;
            At=Time;
        }
        if(Selected && Step==0 && Time-At>.95 && (!PartyTest || !Net.Requesting))
        {
            if(PartyTest && Net.Party.IsValidIndex(2) && FApp::CanEverRender() &&
               (Net.PartyHost() || Net.Account==Net.Party[2].Id))
            {
                // Exercise real hit testing on the observer host and a newly
                // promoted player. Keep menus open through the screenshot frame.
                static int Stage=0;
                static double After=0.;
                if(Time-At>48.){Fail(TEXT("party menu or moderator grant timed out"));return true;}
                if(Time<After)return true;
                const bool Host=Net.PartyHost();
                if(!Host && (!Net.Self() || Net.Self()->Role!=TEXT("moderator") || !Net.CanArrange))return true;
                const auto* Other=Host?&Net.Party[2]:Net.Party.FindByPredicate([&](const auto& M)
                {
                    return M.Id!=Net.Account && M.CanMove && !Net.Friends.ContainsByPredicate([&](const auto& V){return V.Id==M.Id;});
                });
                if(!Other){Fail(TEXT("missing party contact"));return true;}
                if(Stage<3)
                {
                    auto* HUD=Cast<ANightHUD>(P.GetHUD());
                    const FString Key=FString(Stage==0?TEXT("net.more."):Host?TEXT("net.promote."):TEXT("net.befriend."))+Other->Id;
                    const auto* Button=HUD?HUD->Buttons.FindByPredicate([&](const auto& B){return B.Name==Key;}):nullptr;
                    if(!Button)return true;
                    if(Stage==1)Shot(Host?TEXT("LeaderMenu"):TEXT("Member"));
                    else
                    {
                        P.LastMouse=(Button->Lo+Button->Hi)*.5;
                        if(HUD->Target(P.LastMouse)!=Key || !P.PointerPress()){Fail(TEXT("party menu hitbox"));return true;}
                        P.Pointer(false);
                    }
                    ++Stage;
                    After=Time+.45;
                    return true;
                }
                if(Host && Other->Role!=TEXT("moderator"))return true;
            }
            Shot(TEXT("Party"));
            ++Step;
            if(PartyTest)
            {
                if(Net.PartyHost() && !FApp::CanEverRender() && Net.Party.IsValidIndex(2))
                    Net.PartyAction(TEXT("promote"),Net.Party[2].Name);
                At=Time;
            }
            return true;
        }
        if(PartyTest && Selected && Step==1)
        {
            if(Time-At<2.3 || Net.Requesting)return true;
            if(!Net.SquadsOpen){Net.Handle(TEXT("net.squads"));return true;}
            if(Time-At<3.)return true;
            const bool AwaitingPolicy=!Net.Managed || Net.Screening!=ExpectScreening;
            if(Net.Self() && Net.Self()->Role==TEXT("moderator") && AwaitingPolicy)
            {
                if(Time-At>20.){Fail(TEXT("moderator could not lock squads"));return true;}
                const FString Key=!Net.Managed?TEXT("net.policy.managed"):TEXT("net.screening.on");
                if(!ExpectScreening && Net.Screening){Fail(TEXT("unexpected screening"));return true;}
                if(!FApp::CanEverRender()){Net.Handle(Key);return true;}
                auto* HUD=Cast<ANightHUD>(P.GetHUD());
                const auto* Control=HUD?HUD->Buttons.FindByPredicate([&](const auto& B){return B.Name==Key;}):nullptr;
                if(!Control)return true;
                P.LastMouse=(Control->Lo+Control->Hi)*.5;
                if(HUD->Target(P.LastMouse)!=Control->Name || !P.PointerPress()){Fail(TEXT("team policy hitbox"));return true;}
                P.Pointer(false);
                return true;
            }
            if(AwaitingPolicy)
            {
                if(Time-At>40.)Fail(TEXT("host did not receive moderator policy"));
                return true;
            }
            if(Auto && Net.Self()->Observer && !Net.Self()->AutoSub)
            {
                if(!Net.CanVolunteer){Fail(TEXT("observer cannot volunteer"));return true;}
                if(!FApp::CanEverRender()){Net.Handle(TEXT("net.autosub.on"));return true;}
                auto* HUD=Cast<ANightHUD>(P.GetHUD());
                const auto* Control=HUD?HUD->Buttons.FindByPredicate([](const auto& B){return B.Name==TEXT("net.autosub.on");}):nullptr;
                if(!Control)return true;
                P.LastMouse=(Control->Lo+Control->Hi)*.5;
                if(HUD->Target(P.LastMouse)!=Control->Name || !P.PointerPress()){Fail(TEXT("volunteer hitbox"));return true;}
                P.Pointer(false);
                return true;
            }
            static double CapturedAt=0.;
            if(!Steered){Shot(TEXT("Squads"));Steered=true;CapturedAt=Time;return true;}
            if(Time-CapturedAt<.7)return true;
            Net.Handle(TEXT("net.squads"));
            Step=4;
        }
        // Leave the listen host and the moderator unready. Both must deploy
        // with their actual selections under an observing party host.
        if(ForceTest && Step==4 && Net.Party.Num()==Count)
        {
            if(Net.PartyHost())
            {
                if(!Net.CanPlay(true) || Net.Requesting || Net.Queued)return true;
                for(int I=3;I<Count;++I)if(!Net.Party[I].Ready)return true;
                if(Net.CanPlay() || Net.Party[1].Ready || Net.Party[2].Ready)
                {Fail(TEXT("ready bypass precondition"));return true;}
                auto* HUD=Cast<ANightHUD>(P.GetHUD());
                const auto* Start=HUD?HUD->Buttons.FindByPredicate([](const auto& B){return B.Name==TEXT("net.force");}):nullptr;
                if(!Start)return true;
                static double ForceAt=0.;
                if(!ForceAt){Shot(TEXT("StartAnyway"));ForceAt=Time+.55;return true;}
                if(Time<ForceAt)return true;
                P.LastMouse=(Start->Lo+Start->Hi)*.5;
                if(HUD->Target(P.LastMouse)!=Start->Name || !P.PointerPress()){Fail(TEXT("start anyway hitbox"));return true;}
                P.Pointer(false);
                Step=2;
            }
            else if(Net.Account==Net.Party[1].Id || Net.Account==Net.Party[2].Id)
            {
                if(Net.CanForceStart || Net.Self()->Ready){Fail(TEXT("incorrect ready or host grant"));return true;}
                if(Net.Queued)Step=2;
                else return true;
            }
        }
        if(Selected && (Step==4 || Step==1) && Time-At>1.6 && Net.CanPlay() && !Net.Queued && !Net.Self()->Ready)
        {
            Net.Handle(TEXT("net.queue"));
            Step=2;
        }
        if(Step==2 && Net.Queued)
        {
            if(ForceTest && Net.PartyHost())
            {
                if(Net.Party.Num()!=Count || Net.Party[1].Ready || Net.Party[2].Ready)
                {Fail(TEXT("override changed ready flags"));return true;}
                UE_LOG(LogTemp,Display,TEXT("Night verified host override with two unready members"));
            }
            Shot(TEXT("Searching"));
            ++Step;
        }
        return true;
    }
    if(Net.Seats.Num()!=Count || Net.Seats.ContainsByPredicate([](const auto& Seat){return !Seat.Name.StartsWith(TEXT("pkqa_"));}))
    {Fail(TEXT("refuse to drive a public match"));return true;}
    if(PartyTest)
    {
        const auto& Mine=Net.Seats[Net.Slot];
        const bool Eligible=Mine.Observer && Mine.Side==Net.Seats[5].Side;
        if(ForceTest && Mine.Skin!=Skin){Fail(TEXT("override changed skin"));return true;}
        if(Net.MatchScreening!=ExpectScreening){Fail(TEXT("reservation screening mismatch"));return true;}
        if(Step<5){Shot(TEXT("Matched"));Step=5;}
        if(State->Phase==ENightPhase::Countdown && State->LaunchAt>0 && State->UntilLaunch()<4 && Step==5)
        {
            const auto* Drop=State->DropLeader(Net.Account);
            const auto* Captain=Net.Seats.FindByPredicate([&](const auto& S){return S.Team==Mine.Team;});
            if(Mine.Observer?(Drop || !P.Signals.IsEmpty()):
               (!Drop || !Captain || Drop->User!=Captain->Id || P.Signals.Num()!=1 || !P.Signals.Contains(Drop->User)))
            {Fail(TEXT("squad drop privacy"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night verified private drop team %d pins %d"),Mine.Team,P.Signals.Num());
            Step=6;
        }
        if(State->Phase!=ENightPhase::Battle || Time-Since<.75)return true;
        if(Step==6)
        {
            if(Mine.Observer)
            {
                if(P.Fighter() || !P.Watching || !P.Viewing() || P.Viewing()->Bot || P.Book->Committed())
                {Fail(TEXT("observer acquired a pawn, trial or wrong camera"));return true;}
                if(!P.SquadWatching || P.ScreeningOpponent() || Mine.AutoSub!=Auto || Eligible!=(Net.Slot!=8))
                {Fail(TEXT("observer assignment"));return true;}
                TSet<FString> Seen;
                for(int I=0;I<14;++I)
                {
                    P.Watch(I<7?1:-1);
                    auto* View=P.Viewing();
                    if(!View || View->Bot || (!ExpectScreening && P.ScreeningOpponent()))
                    {Fail(TEXT("observer crossed private squad"));return true;}
                    Seen.Add(View->User);
                }
                if(Seen.Num()!=(ExpectScreening?6:3)){Fail(TEXT("observer camera set"));return true;}
                UE_LOG(LogTemp,Display,TEXT("Night verified observer targets %d"),Seen.Num());
                Shot(TEXT("Observer"));
            }
            else if(!P.Fighter() || !P.Book->Committed() || !State->FindSeat(Net.Account) || State->FindSeat(Net.Account)->Team!=Mine.Team)
            {Fail(TEXT("wrong player team"));return true;}
            if(auto* Info=P.GetPlayerState<APlayerState>())
                UE_LOG(LogTemp,Display,TEXT("Night deployment ping slot %d %.0f ms"),Net.Slot,Info->GetPingInMilliseconds());
            UE_LOG(LogTemp,Display,TEXT("Night verified deployment slot %d team %d observer %d"),Net.Slot,Mine.Team,Mine.Observer);
            Step=7;
        }
        if(!Net.Slot && Step==7 && Time-Since>3.)
        {
            auto* Mode=P.GetWorld()->GetAuthGameMode<ANightMode>();
            if(!Mode || Mode->Pilots.Num()!=Count){Fail(TEXT("missing pilots"));return true;}
            int Field=0,Humans=0;
            for(ANightFighter* F:Mode->Fighters)if(!F->Guardian)
            {
                ++Field;
                if(!F->Bot)
                {
                    ++Humans;
                    if(Substitute && F->User==Net.Seats[5].Id)
                    {
                        F->Health=83;F->Shield=37;F->Takedowns=2;
                        auto& Sidearm=F->Gear[NightRules::Pistol];
                        Sidearm.Equipped=true;Sidearm.Loaded=7;Sidearm.Spare=29;
                        F->ForceNetUpdate();
                    }
                    if(F->User==Net.Seats[1].Id)Mode->Death(F,nullptr,NightRules::StormElimination);
                }
            }
            if(Field!=NightRules::FieldSize || Humans!=6){Fail(TEXT("observer counted in field"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night party field %d players %d bots %d"),Field,Humans,Field-Humans);
            ++Step;
        }
        // Eliminate one member first. Cycle both directions with two live
        // teammates, three party opponents and 94 unrelated bots.
        static bool Checked=false;
        if(Net.Slot==1 && Step==7 && !Checked && P.SquadWatching && P.Spectating.IsValid())
        {
            if(P.Position || P.ScreeningOpponent()){Fail(TEXT("initial camera must follow a teammate"));return true;}
            TSet<FString> Seen;
            for(int I=0;I<12;++I)
            {
                P.Watch(I<6?1:-1);
                const auto* View=P.Viewing();
                if(!View || View->Bot || View->User==Net.Account || (!ExpectScreening && P.ScreeningOpponent()))
                {Fail(TEXT("ineligible pre-wipe target"));return true;}
                Seen.Add(View->User);
            }
            if(Seen.Num()!=(ExpectScreening?5:2)){Fail(TEXT("wrong pre-wipe camera set"));return true;}
            if(ExpectScreening)
            {
                for(int I=0;I<5 && !P.ScreeningOpponent();++I)P.Watch(1);
                if(!P.ScreeningOpponent()){Fail(TEXT("screening unavailable"));return true;}
            }
            UE_LOG(LogTemp,Display,TEXT("Night verified pre-wipe screening %d targets %d"),int(ExpectScreening),Seen.Num());
            Shot(TEXT("BeforeWipe"));
            Checked=true;
        }
        const auto& Vacated=Net.Seats[5];
        static TWeakObjectPtr<ANightFighter> PreviousBody;
        if(Substitute && !Net.Slot && Step==8 && !PreviousBody.IsValid())
            for(ANightFighter* F:P.GetWorld()->GetAuthGameMode<ANightMode>()->Fighters)
                if(F->User==Vacated.Id)PreviousBody=F;
        if(Substitute && Net.Slot==5 && Step==7 && Time-Since>6.)
        {
            // The private harness kills this process from outside Unreal, so
            // neither the Leave RPC nor the normal exit path can run.
            if(Abrupt)
            {
                UE_LOG(LogTemp,Display,TEXT("Night ready for abrupt disconnect slot 5"));
                Step=18;
                return true;
            }
            RecordsBeforeExit=P.Book->Games;
            Step=19;
            P.Invoke(TEXT("quitround"));
            return true;
        }
        if(Mine.Observer && !Eligible && (!P.Vacancy.IsEmpty() || P.Fighter() || !P.PlayingFor.IsEmpty()))
        {Fail(TEXT("unrelated squad received a vacancy"));return true;}
        if(Eligible && Step==7 && Substitute)
        {
            if(!P.Vacancy.IsEmpty() && !Verified)
            {
                if(Auto || P.Vacancy!=Vacated.Id || P.Fighter() || P.VacancyUntil<=NightRules::Now(P.GetWorld()))
                {Fail(TEXT("unexpected substitute offer"));return true;}
                UE_LOG(LogTemp,Display,TEXT("Night substitute offer slot %d %.2fs left"),Net.Slot,P.VacancyUntil-NightRules::Now(P.GetWorld()));
                Shot(TEXT("Offer"));
                Verified=true;
                At=Time;
            }
            if(!Expire && Verified && !Settled && !P.Vacancy.IsEmpty() && Time-At>1.2)
            {
                FInputKeyEventArgs Args{};
                Args.Key=EKeys::E;Args.Event=IE_Pressed;P.InputKey(Args);
                Args.Event=IE_Released;P.InputKey(Args);
                UE_LOG(LogTemp,Display,TEXT("Night substitute E slot %d"),Net.Slot);
                Settled=true;
            }
            auto* Body=P.Fighter();
            if(Body && !P.Watching && P.PlayingFor==Vacated.Id)
            {
                if(Expire || (!Auto && !Settled) || Net.Observing() || P.Book->Committed() ||
                   Body->User!=Vacated.Id || Body->Skin!=Vacated.Skin || !P.Playing())
                {Fail(TEXT("substitute seat or locker"));return true;}
                At=Time;
                P.Signal(FVector2D(1200.,300.));
                Shot(TEXT("Takeover"));
                UE_LOG(LogTemp,Display,TEXT("Night verified substitute controls %s"),*SubTest);
                ++Step;
            }
        }
        static bool Echoed=false;
        if(Eligible && Step==8 && !Echoed && P.Signals.Contains(Vacated.Id))
        {
            if(P.Signals.Contains(Net.Account)){Fail(TEXT("substitute ping attributed to observer"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night substitute ping echo slot %d %.0f ms"),Net.Slot,(Time-At)*1000.);
            Echoed=true;
        }
        const double WipeAt=Abrupt?41.:Substitute?18.:11.;
        if(!Net.Slot && Step==8 && Time-Since>WipeAt)
        {
            auto* Mode=P.GetWorld()->GetAuthGameMode<ANightMode>();
            if(Substitute)
            {
                auto* Body=PreviousBody.Get();
                if(!Body || (Expire?(!Body->ScoreIssued || Body->Alive() || Body->Pilot):
                    (!Body->Alive() || !Body->Pilot ||
                     (Body->Pilot->User!=Net.Seats[6].Id && (!Contested || Auto || Body->Pilot->User!=Net.Seats[7].Id)) ||
                     Body->Pilot->Fighter()!=Body || Body->Pilot->PlayingFor!=Vacated.Id ||
                     Body->Health!=83 || Body->Shield!=37 || Body->Takedowns!=2 ||
                     !Body->Gear[NightRules::Pistol].Equipped || Body->Gear[NightRules::Pistol].Loaded!=7 ||
                     Body->Gear[NightRules::Pistol].Spare!=29)))
                {Fail(TEXT("vacant body state or expiry"));return true;}
                int Owners=0;
                for(ANightPilot* Peer:Mode->Pilots)if(Peer->PlayingFor==Vacated.Id || Peer->Fighter()==Body)++Owners;
                if(Owners!=(Expire?0:1)){Fail(TEXT("wrong controller count"));return true;}
                UE_LOG(LogTemp,Display,TEXT("Night verified vacancy outcome %s owners %d"),*SubTest,Owners);
            }
            for(ANightFighter* F:Mode->Fighters)
                if(!F->Bot && !F->Guardian && F->Alive() && !State->Squad(F->User,Net.Account))
                    Mode->Death(F,nullptr,NightRules::StormElimination);
            ++Step;
        }
        if(Mine.Observer && !Eligible && Time-Since>WipeAt+2. && Step<9)
        {
            if(!P.SquadWatching || !Net.Observing() || P.Position || P.Book->Committed() ||
               !P.Viewing() || !State->Squad(P.Viewing()->User,Net.Seats[0].Id))
            {Fail(TEXT("other squad wipe unlocked observer"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night verified opposing observer still restricted"));
            Step=9;
        }
        if(Eligible && Time-Since>WipeAt+2. && Step<9)
        {
            if(P.Book->Committed() || P.SquadWatching || !P.Vacancy.IsEmpty())
            {Fail(TEXT("observer stuck after wipe"));return true;}
            if(!Expire && Substitute && Step==8)
            {
                if(!Echoed || !P.Position || P.ReportRows.Num()!=3 || P.Eliminations!=2 || Step!=8)
                {Fail(TEXT("substitute result"));return true;}
                static double ResultShot=-1.;
                if(ResultShot<0.){Shot(TEXT("SubResult"));ResultShot=Time;}
                if(Time-ResultShot<.45)return true;
                P.Invoke(TEXT("spectate"));
            }
            else
            {
                if(P.Fighter() || !Net.Observing() || !P.PlayingFor.IsEmpty() || P.Position ||
                   (Substitute && !Auto && (!Verified || (!Expire && !Settled))))
                {Fail(TEXT("unexpected spectator state after handoff"));return true;}
                UE_LOG(LogTemp,Display,TEXT("Night verified spectator retained slot %d"),Net.Slot);
            }
            if(!P.Viewing() || !State->Squad(P.Viewing()->User,Net.Seats[0].Id))
            {Fail(TEXT("observer after wipe"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night verified observer after wipe"));
            Step=9;
        }
        if(!Mine.Observer && Mine.Team!=Net.Seats[0].Team && Step==7 && Time-Since>WipeAt+2.)
        {
            if(Net.Slot==1 && !Checked){Fail(TEXT("missed the pre-wipe interval"));return true;}
            if(!P.Position || P.ReportRows.Num()!=3){Fail(TEXT("squad result size"));return true;}
            P.Invoke(TEXT("spectate"));
            if(!P.Viewing() || P.Viewing()->Bot || !State->Squad(P.Viewing()->User,Net.Seats[0].Id))
            {Fail(TEXT("party spectating after wipe"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night wiped squad watching opposing friends"));
            ++Step;
        }
        if(Step==8 && (Net.Slot==1 || Net.Slot==3) && Time-Since>WipeAt+4.)
        {
            P.Invoke(TEXT("back"));
            if(P.Screen!=ENightScreen::Result){Fail(TEXT("spectator return"));return true;}
            Step=20;
            P.Invoke(TEXT("home"));
            return true;
        }
        if(Time-Since>WipeAt+(Net.Slot?28.:34.))
        {
            if(Step<7 || (Mine.Observer && Step!=9)){Fail(TEXT("missed deployment or wipe"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night party rehearsal passed"));
            FPlatformMisc::RequestExit(false);
        }
        return true;
    }
    if(Step<5)
    {
        const FString Chosen=P.Book->Selected;
        P.Step(1);
        P.Invoke(TEXT("wear.kiko"));
        P.Message.Reset();
        P.Ready();
        if(P.Book->Selected!=Chosen || Chosen!=Skin){Fail(TEXT("reservation changed"));return true;}
        Shot(TEXT("Matched"));Step=5;
    }
    if(State->Phase==ENightPhase::Countdown && State->LaunchAt>0)
    {
        if(Step==5 && State->UntilLaunch()<7.f)
        {
            const auto Center=NightDestinations::Districts()[3].At;
            P.Signal(Center+FVector2D(0.,(Net.Slot%4)*7200.));
            // Replay a stale client's direct RPC as well as the normal guarded UI.
            if(!State->CanChooseDrop(Net.Account))
                P.ServerSignal(State->RoundStamp(),FVector(Center+FVector2D(8200.,4500.),0.),true,false);
            ++Step;
        }
        else if(Step==6 && State->UntilLaunch()<4.5f)
        {
            const auto* Lead=State->DropLeader(Net.Account);
            if(!Lead || (Members>1 && Lead->User!=Net.Leader) || P.Signals.Num()!=1 ||
               P.HasMark!=(Lead->User==Net.Account) || !P.Signals.Contains(Lead->User))
            {Fail(TEXT("drop visibility"));return true;}
            for(const auto& Pair:P.Signals)
            {
                if(!State->Squad(Net.Account,Pair.Key)){Fail(TEXT("other team pin"));return true;}
                if(!Pair.Value.Chosen)
                {
                    if(State->UntilLaunch()<1.5f)Fail(TEXT("unconfirmed squad choice"));
                    return true;
                }
            }
            UE_LOG(LogTemp,Display,TEXT("Night online verified %d private drop pins"),P.Signals.Num());
            Shot(TEXT("SquadDrop"));++Step;
        }
        return true;
    }
    auto* F=P.Fighter();
    if(!F || !State->OnIsland())return true;
    if(State->Phase==ENightPhase::Drop)
    {
        if(Step==7 && Time-Since>.6)
        {
            const auto* Lead=State->DropLeader(Net.Account);
            const auto* Shared=Lead?P.Signals.Find(Lead->User):nullptr;
            if(!Shared || P.Signals.Num()!=1){Fail(TEXT("shared launch pin"));return true;}
            double Radius=(FVector2D(F->GetActorLocation())-Shared->Spot).Size();
            if(!P.Book->Committed() || Radius>1300. || State->Field!=NightRules::FieldSize)
            {Fail(TEXT("departure from assigned position"));return true;}
            P.AimOffset.X=.1;
            P.SetControlRotation(FRotator(0.,Net.Slot==0?90.:-90.,0.));
            ++Step;
        }
        if(Step==8 && Time-Since>1.45)
        {
            P.PingSight();Steered=true;
            ++Step;
        }
        if(Step==9 && Time-Since>2.5)
        {
            if(P.Signals.Num()!=Members || !P.HasMark)
            {
                // The first interruption straddles the drop. Require all
                // reliable markers after the relay starts accepting peers.
                if(RelayOutageMs>0 && Time-Since<2.5+RelayOutageMs*.001)return true;
                Fail(TEXT("field visibility"));return true;
            }
            if(RelayOutageMs>0)UE_LOG(LogTemp,Display,TEXT("Night recovered field markers %.3f s after ping"),Time-Since-1.45);
            Shot(TEXT("Signals"));++Step;
        }
        if(Step==10 && Time-Since>3.25)
        {
            P.InputMap=true;P.Focus();
            Shot(TEXT("SharedMap"));++Step;
        }
        if(Step==11 && Time-Since>4.1)
        {
            P.InputMap=false;P.Focus();++Step;
            UE_LOG(LogTemp,Display,TEXT("Night online verified %d field markers"),P.Signals.Num());
        }
        return true;
    }
    // Independently verify all 100 slots. Guardians may already have
    // spawned by the first battle tick and aren't members of the field.
    auto FullField=[](const ANightMode& Authority)
    {
        int Players=0;
        for(const auto& Fighter:Authority.Fighters)if(IsValid(Fighter) && !Fighter->Guardian)++Players;
        UE_LOG(LogTemp,Display,TEXT("Night deployed %d contestants, %d extras"),Players,Authority.Fighters.Num()-Players);
        return Players==NightRules::FieldSize;
    };
    if(State->Phase==ENightPhase::Battle && Time-Since>.45 && NightRemote::LocalPort() &&
       FParse::Param(Cmd,TEXT("NightRoadTest")))
    #include "NightRoadNet.inl"
    if(State->Phase==ENightPhase::Battle && Time-Since>.45 && Retiring)
    #include "NightRetireChecks.inl"
    if(State->Phase==ENightPhase::Battle && Time-Since>.45 && NightRemote::LocalPort() && FParse::Param(Cmd,TEXT("NightGroupAid")))
    #include "NightGroupAid.inl"
    if(State->Phase==ENightPhase::Battle && Time-Since>.45 && FParse::Param(Cmd,TEXT("NightMedic")))
    #include "NightMedicChecks.inl"
    if(State->Phase==ENightPhase::Battle && Time-Since>.45 && FParse::Param(Cmd,TEXT("NightClosing")))
    #include "NightClosingChecks.inl"
    if(State->Phase==ENightPhase::Battle && Time-Since>.45 && Net.Slot==0)
    {
        auto* Mode=P.GetWorld()->GetAuthGameMode<ANightMode>();
        // Keep everyone in battle while the guest recovers, before forcing
        // the final eliminations in the local interruption exercise.
        if(RelayOutageMs>0 && Time-Since<RelayOutageMs*.002)return true;
        if(!Mode || Mode->Pilots.Num()!=Count){Fail(TEXT("incomplete authority roster"));return true;}
        if(!Verified)
        {
            if(Step<12 || !FullField(*Mode)){Fail(TEXT("skipped deployment"));return true;}
            for(ANightFighter* Other:Mode->Fighters)if(Other!=F && Other->Alive() && State->Squad(F->User,Other->User))
            {
                const int Before=Other->Shield+Other->Health;
                Other->Hurt(10,F,NightRules::Pistol);
                if(Before!=Other->Shield+Other->Health){Fail(TEXT("friendly fire"));return true;}
                if(Members>1){Mode->Death(Other,nullptr,NightRules::StormElimination);break;}
            }
            Verified=true;
            At=Time;
        }
        else if(!Settled && Time-At>2.3)
        {
            for(ANightFighter* Other:Mode->Fighters)if(Other!=F && !Other->Guardian && Other->Alive() && !State->Squad(F->User,Other->User))
            {
                if(!NightRemote::LocalPort() || !FParse::Param(Cmd,TEXT("NightWeaponCheck")))
                {
                    Mode->Death(Other,F,NightRules::Pistol);
                    continue;
                }
                // Model the existing scripted finish as volleys with distinct
                // release models, independent of the gun equipped at settlement.
                const int Slot=F->Takedowns%75;
                const int Family=Slot/15,Model=((Slot%5)<<8)|((Slot/5)%3);
                F->WeaponLog.Fire(Family,Model);
                F->WeaponLog.Hit(Family,Model);
                if(Other->Armed())Other->Hurt(500.f,F,Family,FVector::ZeroVector,FVector::ZeroVector,false,Model);
                if(Other->Alive())Mode->Death(Other,F,Family,Model);
            }
            Settled=true;
        }
    }
    // The authority can finish the battle synchronously in Death. Start the
    // results clock on the next tick, as a remote client does. Otherwise both
    // captures happen inside the slow-motion transition, before the podium.
    if(LastPhase!=int(State->Phase))return true;
    if(State->Phase==ENightPhase::Results && Time-Since>1.25 && !Verified && P.SquadWatching)
        Fail(TEXT("squad outcome not applied"));
    if(State->Phase==ENightPhase::Results && P.Position>0 && Time-Since>(FastReturn?.03:1.9) && Step<14)
    {
        const bool Won=State->Squad(Net.Account,State->Champion);
        if(!Steered || P.Book->Committed() || (P.Position==1)!=Won){Fail(TEXT("wrong team result"));return true;}
        Shot(TEXT("Result"));
        UE_LOG(LogTemp,Display,TEXT("Night online verified result #%d, field %d"),P.Position,P.FieldSize);
        Step=14;
    }
    if(Step==14 && FastReturn)
    {
        if(!Net.Slot || Time-Since>1.)
        {
            Step=15;
            P.Invoke(TEXT("home"));
        }
        return true;
    }
    if(!FastReturn && FParse::Param(Cmd,TEXT("NightReport")))
    {
        static int Page=0;
        if(Step==14 && !Page && Time-Since>2.34)
        {
            if(P.ReportRows.Num()!=Members || P.ReportRows[0].Name!=F->Alias || P.ReportRows[0].Eliminations!=P.Eliminations)
            {Fail(TEXT("incomplete local report"));return true;}
            FNightRoundLine Team;
            TSet<FString> SquadNames;
            for(const auto& Line:P.ReportRows)
            {
                if(Line.Name.IsEmpty() || Line.Skin.IsEmpty() || SquadNames.Contains(Line.Name))
                {Fail(TEXT("missing or duplicate result participant"));return true;}
                SquadNames.Add(Line.Name);
                Team.Include(Line);
            }
            const int Pick=FNightRoundLine::MVP(P.ReportRows);
            if(P.SquadResults()!=(Members>1) || P.ReportRows.IsValidIndex(Pick)!=(Members>1))
            {Fail(TEXT("squad stage or MVP missing"));return true;}
            if(Members>1)
            {
                auto Reverse=P.ReportRows;
                Algo::Reverse(Reverse);
                if(Reverse[FNightRoundLine::MVP(Reverse)].Name!=P.ReportRows[Pick].Name)
                {Fail(TEXT("local order determined MVP"));return true;}
            }
            if(Team.Hits>Team.Shots || (FParse::Param(Cmd,TEXT("NightClosing")) &&
                (P.Position==1?(Team.Eliminations!=2 || Team.Knockdowns!=1 || Team.Damage<=0):Team.Taken<=0)))
            {Fail(TEXT("inconsistent squad report"));return true;}
            FInputKeyEventArgs Args{};
            Args.Key=EKeys::Tab;
            Args.Event=IE_Pressed;
            Args.AmountDepressed=1.f;
            P.InputKey(Args);
            if(!P.ShowReport){Fail(TEXT("report shortcut"));return true;}
            UE_LOG(LogTemp,Display,TEXT("Night report verified %d players, %d elims, %d downs, %d dealt, %d taken, %d revives, %d returns"),
                Members,Team.Eliminations,Team.Knockdowns,Team.Damage,Team.Taken,Team.Revives,Team.Recalls);
            Page=1;
            ShotAt=Time+.42;
        }
        if(Page==1 && Time>ShotAt){Shot(TEXT("Stats"));Page=2;ShotAt=Time+.35;}
        if(Page==2 && Time>ShotAt)
        {
            P.Invoke(TEXT("report"));
            if(P.ShowReport){Fail(TEXT("close report"));return true;}
            Page=3;
        }
        if(Page<3)return true;
    }
    if(Step==14 && Time-Since>(Net.Slot?4.:7.))
    {
        UE_LOG(LogTemp,Display,TEXT("Night online rehearsal completed"));
        Net.EndSession(false);
        FPlatformMisc::RequestExit(false);
        ++Step;
    }
    return true;
}
#endif
