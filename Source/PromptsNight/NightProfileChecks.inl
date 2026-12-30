// Offscreen UI exercise. Only work on a fresh in-memory locker.
if(Scenario==TEXT("profile") && Book->Temporary && GetNetMode()==NM_Standalone &&
   Service && Service->IsAutomated() && !FParse::Value(FCommandLine::Get(),TEXT("NightSession="),DepartAt))
{
    auto* Layer=Cast<ANightHUD>(GetHUD());
    if(!Layer || !Greeted || TestClock<2.f || TestClock<PauseUntil || (Stage && Stage->Changing))return;
    PauseUntil=TestClock+.42f;
    auto Verify=[&](bool Good,const TCHAR* At)
    {
        if(Good)return;
        UE_LOG(LogTemp,Error,TEXT("Profile failed at %d %s"),TestStep,At);
        FPlatformMisc::RequestExitWithStatus(false,7);
    };
    auto FindBox=[&](const TCHAR* Name)
    {
        for(const auto& B:Layer->Buttons)if(B.Name==Name)return (B.Lo+B.Hi)*.5;
        return FVector2D(-1.,-1.);
    };
    auto Click=[&](const TCHAR* Name)
    {
        const FString Found=Layer->Target(FindBox(Name));
        Verify(Found==Name,Name);
        if(Found==Name)Invoke(Found);
    };
    static FVector2D Forward,Reverse;
    static FString Initial,Draw;
    switch(TestStep++)
    {
        case 0:
            Verify(!Service->SignedIn() && !Book->Wins() && Book->GallerySize()==0,TEXT("guest"));
            Click(TEXT("profile"));
            break;
        case 1:
            Verify(Screen==ENightScreen::Profile && FindBox(TEXT("net.signin")).X>0,TEXT("profile"));
            Capture(TEXT("Guest"));
            break;
        case 2:Click(TEXT("rename"));Verify(Modal==ENightPopup::Name,TEXT("rename"));Invoke(TEXT("close"));break;
        case 3:Click(TEXT("back"));Verify(Screen==ENightScreen::Play,TEXT("return"));break;
        case 4:
        {
            for(int I=0;I<12;++I)
            {
                const FString Id=FString::Printf(TEXT("rail%d"),I);
                const FString Skin=Book->Assigned();
                Verify(Book->Draw() && Book->Reserve(Id,Skin,100) && Book->Resolve(Id,1,100,3+I),TEXT("win"));
            }
            Verify(Book->GallerySize()==12,TEXT("kept"));
            const auto Collection=Book->Available(true);
            if(Collection.Num()<2)return;
            Initial=Collection[0];
            // Exercise both limits of the variable-width title backing.
            Book->Find(Initial)->Title=TEXT("Sol");
            Book->Find(Collection[1])->Title=TEXT("Captain Moonlight");
            Book->Select(Initial);
            Book->Alias=TEXT("Moonlight");
            RosterChanged();
            break;
        }
        case 5:
            Forward=FindBox(TEXT("next"));
            Reverse=FindBox(TEXT("prev"));
            Verify(Reverse.X>0 && Forward.X>Reverse.X && Reverse.Y==Forward.Y && Forward.Y>Layer->Size.Y*.8,TEXT("arrows"));
            Verify(Layer->Buttons.FilterByPredicate([](const FNightBox& B)
                {return B.Name==TEXT("lan") || B.Name==TEXT("locker");}).Num()==2,TEXT("top tabs only"));
            Capture(TEXT("Short"));
            break;
        case 6:Click(TEXT("next"));break;
        case 7:
            Verify(Forward==FindBox(TEXT("next")) && Reverse==FindBox(TEXT("prev")) && Book->Selected!=Initial,TEXT("stable"));
            Capture(TEXT("Long"));
            break;
        case 8:
            Click(TEXT("prev"));
            Verify(Book->Selected==Initial,TEXT("previous"));
            // Stub an authoritative aggregate distinct from the 12 local entries.
            Service->Account=TEXT("sandbox");
            Service->Username=Book->Alias;
            Service->Games=40;Service->Wins=14;Service->Tags=127;Service->StatsReady=true;
            Draw=Book->Assigned();
            break;
        case 9:Click(TEXT("profile"));break;
        case 10:
            Verify(Screen==ENightScreen::Profile && FindBox(TEXT("rename")).X<0 && ProfilePage==0,TEXT("account"));
            Verify(Layer->Buttons.FilterByPredicate([](const FNightBox& B)
                {return B.Name.StartsWith(TEXT("wear."));}).Num()==10,TEXT("first page"));
            Capture(TEXT("Profile"));
            break;
        case 11:Click(TEXT("profile_next"));break;
        case 12:
            Verify(ProfilePage==1 && Layer->Buttons.FilterByPredicate([](const FNightBox& B)
                {return B.Name.StartsWith(TEXT("wear."));}).Num()==2,TEXT("last page"));
            Capture(TEXT("Last"));
            break;
        case 13:
            Click(*(TEXT("wear.")+Book->Available(true).Last()));
            Verify(Book->Selected==Book->Available(true).Last() && Book->Assigned()==Draw,TEXT("wear"));
            break;
        case 14:Click(TEXT("profile_prev"));break;
        case 15:Verify(!ProfilePage,TEXT("previous page"));Click(TEXT("profile_history"));break;
        case 16:
            Verify(Screen==ENightScreen::Locker && LockerTab==2,TEXT("history"));
            Click(TEXT("profile"));
            break;
        case 17:
            Click(TEXT("back"));
            Verify(Screen==ENightScreen::Locker && LockerTab==2,TEXT("return to history"));
            Service->Account.Reset();
            Service->StatsReady=false;
            UE_LOG(LogTemp,Display,TEXT("Night profile passed. Guest, 12 owned, stable arrows, account, equip, history."));
            FPlatformMisc::RequestExit(false);
            break;
    }
    return;
}
