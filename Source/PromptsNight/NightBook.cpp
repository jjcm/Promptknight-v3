#include "NightBook.h"
#include "Wardrobe.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/Package.h"

namespace NightSave
{
    using Obj=TSharedPtr<FJsonObject>;
    using List=TArray<TSharedPtr<FJsonValue>>;
    static FString Field(Obj Row,const TCHAR* Key,int Limit=64)
    {
        FString S;
        return Row->TryGetStringField(Key,S)?UNightBook::Clean(S,Limit):FString();
    }
    static int Count(Obj Row,const TCHAR* Key,int Max=100000000)
    {
        int32 Result=0;
        Row->TryGetNumberField(Key,Result);
        return FMath::Clamp(Result,0,Max);
    }
    static float Level(Obj Row,const TCHAR* Key,float Default,float Lo=0.f,float Hi=1.f)
    {
        double Value=Default;
        if(!Row->TryGetNumberField(Key,Value) || !FMath::IsFinite(Value))return Default;
        return FMath::Clamp(float(Value),Lo,Hi);
    }
    static List Rows(Obj Row,const TCHAR* Key)
    {
        const List* Data=nullptr;
        return Row->TryGetArrayField(Key,Data)?*Data:List{};
    }
    static FString NewId()
    {
        return FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    }
}

FString UNightBook::Clean(const FString& Input,int Limit)
{
    FString Result;
    for(TCHAR C:Input)
    {
        if(Result.Len()>=Limit)break;
        if(C=='\n' || C=='\t')C=' ';
        if(C<32 || C==127 || (C>=0x202a && C<=0x202e) || (C>=0x2066 && C<=0x2069))continue;
        if(C==' ' && (Result.IsEmpty() || Result.EndsWith(TEXT(" "))))continue;
        Result.AppendChar(C);
    }
    return Result.TrimStartAndEnd();
}
FString UNightBook::Location() const
{
    if(!TestPath.IsEmpty())return TestPath;
    if(!Account.IsEmpty())return FPaths::ProjectSavedDir()/TEXT("Locker/Accounts")/(Account+TEXT(".json"));
    FString User;
    FParse::Value(FCommandLine::Get(),TEXT("NightProfile="),User);
    if(!UWardrobe::IsKey(User))User=TEXT("player");
    return FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Locker"),User+TEXT(".json"));
}
bool UNightBook::IsTrialKey(const FString& Key)
{
    if(UWardrobe::IsHouse(Key))return true;
    if(Key.Len()!=33 || !Key.StartsWith(TEXT("p")) || !UWardrobe::IsKey(Key))return false;
    for(int I=1;I<Key.Len();++I)if(!FChar::IsHexDigit(Key[I]))return false;
    return true;
}

FString UNightBook::HouseTitle(const FString& Key)
{
    for(const auto& Entry:UWardrobe::Samples())if(Key==Entry.Id)return Entry.Title;
    FString Base=Key;
    Base.RemoveFromEnd(TEXT("_meshy"));
    if(Base.IsEmpty())return TEXT("Unknown");
    Base[0]=FChar::ToUpper(Base[0]);
    return Base;
}

void UNightBook::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    const TCHAR* Cmd=FCommandLine::Get();
    FString Slot;
    bool Named=FParse::Value(Cmd,TEXT("NightProfile="),Slot) && UWardrobe::IsKey(Slot) && Slot!=TEXT("player");
    Temporary=FParse::Param(Cmd,TEXT("NightCheck")) || FParse::Param(Cmd,TEXT("NightSandbox")) ||
              (FParse::Param(Cmd,TEXT("RenderOffscreen")) && !Named) || IsRunningCommandlet();
    StartFresh();
    if(!Temporary)
    {
        const bool WasHere=IFileManager::Get().FileExists(*Location());
        if(!Read() && WasHere)
        {
            Temporary=true;
            Notice=TEXT("Could not read the locker. Changes will stay in this session.");
            return;
        }
        if(Committed())
        {
            const bool Kept=Find(AtStake)->Kept();
            const bool Imperfect=Find(AtStake)->Imperfect;
            Forfeit();
            Notice=Kept?TEXT("Unfinished match recorded. You still own this skin."):
                Imperfect?TEXT("Your unfinished trial was deleted."):TEXT("Your unfinished trial went back into the Blender.");
        }
        Write();
    }
}
bool UNightBook::UseAccount(const FString& AccountId,const FString& Name)
{
    if(Committed() || (!AccountId.IsEmpty() && (AccountId.Len()!=32 || !UWardrobe::IsKey(AccountId))))return false;
    if(Account==AccountId && (AccountId.IsEmpty() || Alias==Name))return true;
    // Read into a separate object before changing anything. Never write a
    // new file on top of a damaged guest locker, or mix two inventories.
    UNightBook* Loaded=NewObject<UNightBook>(GetOuter());
    Loaded->Account=AccountId;
    Loaded->Temporary=Temporary;
    Loaded->StartFresh();
    const bool Exists=!Temporary && IFileManager::Get().FileExists(*Loaded->Location());
    if(Exists && (!Loaded->Read() || (!AccountId.IsEmpty() && Loaded->PlayerId!=AccountId)))return false;
    if(!AccountId.IsEmpty())
    {
        Loaded->PlayerId=AccountId;
        Loaded->Alias=Clean(Name,18);
    }
    RestoredForfeit=Loaded->Committed();
    if(RestoredForfeit)Loaded->Forfeit();
    Account=AccountId;
    PlayerId=Loaded->PlayerId;
    Alias=Loaded->Alias;
    Selected=Loaded->Selected;
    Assignment=Loaded->Assignment;
    Rematch=Loaded->Rematch;
    Counterpart.Reset();
    LastHost=Loaded->LastHost;
    Pending=Loaded->Pending;
    PendingText=Loaded->PendingText;
    Skins=MoveTemp(Loaded->Skins);
    Results=MoveTemp(Loaded->Results);
    Games=Loaded->Games;
    Crowns=Loaded->Crowns;
    Tags=Loaded->Tags;
    if(Exists)
    {
        Sensitivity=Loaded->Sensitivity;Volume=Loaded->Volume;Music=Loaded->Music;
        Invert=Loaded->Invert;Shake=Loaded->Shake;FollowSlope=Loaded->FollowSlope;ShowHints=Loaded->ShowHints;
    }
    Joined=0;
    AtStake.Reset();
    Ticket.Reset();
    return Write();
}
void UNightBook::StartFresh()
{
    PlayerId=NightSave::NewId();
    Alias=TEXT("Rookie");
    Selected.Reset();
    Assignment.Reset();
    Rematch.Reset();
    Counterpart.Reset();
    Results.Reset();
    Skins.Reset();
    Ticket.Empty();AtStake.Empty();Pending.Empty();PendingText.Empty();
    Joined=Games=Crowns=Tags=0;
    const auto& Lineup=UWardrobe::Starters();
    const TCHAR* Descriptions[]={
        TEXT("A tournament knight in silver and gold, with a crimson plume."),
        TEXT("A freckled orange octopus with bright turquoise eyes."),
        TEXT("A corgi in a flight harness and brass aviator goggles."),
        TEXT("A school kid in a yellow rain jacket with a red backpack."),
        TEXT("A flying manta ray with glowing spots and gold-tipped fins.")};
    for(int I=0;I<5 && I<Lineup.Num();++I)
    {
        const FString& Key=Lineup[I];
        Skins.Add({Key,HouseTitle(Key),Descriptions[I],ENightRight::Trial,0});
    }
    for(const auto& Entry:UWardrobe::Samples())
        Skins.Add({Entry.Id,Entry.Title,Entry.Prompt,ENightRight::Trial,0});
    if(Account.IsEmpty())ChooseNext();
#if !UE_BUILD_SHIPPING
    // A camera or locomotion fixture may need a particular skeleton. This
    // never grants ownership and is unavailable in the released build.
    FString Fixture;
    if(Temporary && Account.IsEmpty() && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
       FParse::Value(FCommandLine::Get(),TEXT("NightSkin="),Fixture) && Find(Fixture))
        SetAssignment(Fixture,true);
#endif
}

FNightSkin* UNightBook::Find(const FString& Key)
{
    return Skins.FindByPredicate([&](const FNightSkin& S){return S.Key==Key;});
}
const FNightSkin* UNightBook::Find(const FString& Key) const
{
    return Skins.FindByPredicate([&](const FNightSkin& S){return S.Key==Key;});
}
TArray<FString> UNightBook::Available(bool KeptOnly) const
{
    TArray<FString> Out;
    if(!KeptOnly && !Assignment.IsEmpty() && CanWear(Assignment))Out.Add(Assignment);
    for(const auto& S:Skins)if(S.Kept())Out.AddUnique(S.Key);
    return Out;
}
TArray<FString> UNightBook::Studio() const
{
    TArray<FString> Result=UWardrobe::Starters();
    for(const auto& S:Skins)if(S.Available() && !UWardrobe::IsHouse(S.Key))Result.AddUnique(S.Key);
    return Result;
}

TArray<FString> UNightBook::Pool() const
{
    TArray<FString> Keys;
    for(const auto& S:Skins)
        if(!S.Imperfect && (S.Right==ENightRight::Blended || S.Right==ENightRight::Draw))Keys.Add(S.Key);
    return Keys;
}
FString UNightBook::Title(const FString& Key) const
{
    if(auto* Item=Find(Key))return Item->Title;
    return UWardrobe::IsHouse(Key)?HouseTitle(Key):TEXT("Guest");
}
FString UNightBook::SafeName() const
{
    FString Name=Clean(Alias,18);
    return Name.IsEmpty()?FString(TEXT("Rookie")):Name;
}
int UNightBook::Wins() const { return Crowns; }
int UNightBook::GallerySize() const
{
    int Count=0;
    for(const auto& S:Skins)if(S.Kept())Count++;
    return Count;
}
bool UNightBook::CanWear(const FString& Key) const
{
    const auto* Entry=Find(Key);
    return Entry && (Entry->Kept() || (Key==Assignment && Entry->Available()));
}
void UNightBook::FreeDraw()
{
    if(Committed())return;
    Assignment.Reset();
    for(auto& S:Skins)if(S.Right==ENightRight::Draw)S.Right=ENightRight::Blended;
}
void UNightBook::SetAssignment(const FString& Key,bool Equip)
{
    if(Committed())return;
    FNightSkin* Next=Find(Key);
    if(!Key.IsEmpty() && (!Next || Next->Kept() || Next->Retired()))return;
    if(Assignment!=Key)
    {
        FreeDraw();
        Assignment=Key;
    }
    if(Next && Next->Right==ENightRight::Blended)Next->Right=ENightRight::Draw;
    if(Equip || !CanWear(Selected))Selected=Assignment;
    if(!CanWear(Selected))
    {
        const auto Earned=Available(true);
        Selected=Earned.IsEmpty()?FString():Earned[0];
    }
}
void UNightBook::ChooseNext(const FString& Avoid)
{
    if(Committed())return;
    // Signed-in users get their draw from the service after score delivery.
    if(!Account.IsEmpty()){SetAssignment(FString(),false);return;}
    TArray<FString> Bag;
    for(const auto& S:Skins)
    {
        if(S.Kept() || S.Retired() || S.Key.EndsWith(TEXT("_meshy")))continue;
        if(!UWardrobe::IsHouse(S.Key))
        {
            if(!Temporary && TestPath.IsEmpty() && !IFileManager::Get().FileExists(*UWardrobe::PathFor(S.Key)))continue;
            if(S.Right==ENightRight::Trial)
            {
                SetAssignment(S.Key,true);
                return;
            }
        }
        Bag.Add(S.Key);
    }
    if(Bag.Contains(Rematch))
    {
        SetAssignment(Rematch,true);
        return;
    }
    if(Bag.Num()>1)Bag.Remove(Avoid);
    const FString Pick=Bag.IsEmpty()?FString():Bag[FMath::RandHelper(Bag.Num())];
    SetAssignment(Pick,false);
}
void UNightBook::Select(const FString& Key)
{
    if(Committed() || Selected==Key || !CanWear(Key))return;
    Selected=Key;
    Write();
}
bool UNightBook::Draw()
{
    // Switching to an earned skin parks the draw. B returns to that same
    // draw until its match resolves, including after quitting the app.
    if(Committed() || Assignment.IsEmpty() || !CanWear(Assignment))return false;
    Select(Assignment);
    return Selected==Assignment;
}
bool UNightBook::Publish(const FString& Key,const FString& Name,const FString& Prompt)
{
    if(!IsTrialKey(Key) || UWardrobe::IsHouse(Key) || Name.IsEmpty())return false;
    if(!Temporary && TestPath.IsEmpty() && !IFileManager::Get().FileExists(*UWardrobe::PathFor(Key)))return false;
    if(Find(Key))return false;
    const FString PreviousSelection=Selected,PreviousJob=Pending,PreviousPrompt=PendingText,PreviousAssignment=Assignment;
    auto PreviousSkins=Skins;
    Skins.Add_GetRef({Key,Clean(Name,32),Clean(Prompt,240),ENightRight::Trial,0}).Record.Original=true;
    if(!Committed() && Account.IsEmpty())ChooseNext();
    if(Key==Pending){Pending.Empty();PendingText.Empty();}
    if(Write())return true;
    Skins=MoveTemp(PreviousSkins);
    Selected=PreviousSelection;
    Assignment=PreviousAssignment;
    Pending=PreviousJob;
    PendingText=PreviousPrompt;
    return false;
}
void UNightBook::Blend(const FString& Key,const FString& Name)
{
    if(!IsTrialKey(Key) || Find(Key) || Key==Pending)return;
    if(!Temporary && !IFileManager::Get().FileExists(*UWardrobe::PathFor(Key)))return;
    Skins.Add({Key,Clean(Name,32),TEXT("From the Blender"),ENightRight::Blended,0});
    Write();
}
bool UNightBook::Reserve(const FString& Match,const FString& Key,int Players,bool Multiplayer)
{
    if(!UWardrobe::IsKey(Match) || Committed() || Key!=Selected)return false;
    const auto* S=Find(Key);
    if(!S || !CanWear(Key) || Results.ContainsByPredicate([&](const auto& R){return R.Match==Match;}))return false;
    Ticket=Match;
    TicketMultiplayer=Multiplayer;
    AtStake=Key;
    Joined=FMath::Clamp(Players,2,100);
    return Write();
}
FString UNightBook::Opponent() const
{
    if(!Account.IsEmpty())return Counterpart;
    if(!Rematch.IsEmpty())return {};
    // Prefer a recently lost custom design, then a house draw.
    for(bool House:{false,true})for(int I=0;I<FMath::Min(Results.Num(),32);++I)
    {
        const auto& Round=Results[I];
        const auto* Item=Find(Round.Skin);
        if(!Round.Kept && Round.Place>1 && Item && !Item->Kept() && !Item->Imperfect && Item->Key!=Assignment &&
           UWardrobe::IsHouse(Item->Key)==House)return Item->Key;
    }
    return {};
}
FString FNightSkin::ResultCaption(bool JustWon) const
{
    // The round has been settled by ClientResult. Only Plays and Victories
    // belong to this player. Games and Crowns also include other wearers.
    if(Retired())return TEXT("TRIAL DELETED");
    if(!Kept() || (JustWon && Victories==1))
        return JustWon?TEXT("YOURS TO KEEP"):TEXT("IN THE BLENDER");
    if(Record.Plays<Victories)
        return FString::Printf(TEXT("%d WIN%s"),Victories,Victories==1?TEXT(""):TEXT("S"));
    const int Losses=Record.Plays-Victories;
    if(!Losses)return FString::Printf(TEXT("%dW / 0L   ·   UNDEFEATED"),Victories);
    return FString::Printf(TEXT("%dW / %dL   ·   %.2f W/L"),Victories,Losses,double(Victories)/Losses);
}

bool UNightBook::Resolve(const FString& Match,int Rank,int Field,int Kills,const FString& Returned)
{
    if(!Committed() || Match!=Ticket || Rank<1 || Rank>Field || Field<2 || Field>100)return false;
    if(Kills>0 && !Returned.IsEmpty() && Returned!=AtStake && Returned==Opponent())
        Rematch=Returned;
    return Finish(Rank,Field,Kills,false);
}
// A confirmed handoff keeps the online result open. Do not also write
// a local abandonment or spend the trial while the same fighter is alive.
bool UNightBook::ReleaseToHost(const FString& Match)
{
    if(!Committed() || Ticket!=Match || !TicketMultiplayer || Account.IsEmpty())return false;
    Ticket.Reset();
    AtStake.Reset();
    TicketMultiplayer=false;
    Joined=0;
    return Write();
}
bool UNightBook::Forfeit()
{
    if(!Committed())return false;
    return Finish(Joined,Joined,0,true);
}
bool UNightBook::Finish(int Rank,int Players,int Kills,bool Abandoned)
{
    FNightSkin* S=Find(AtStake);
    if(!S)return false;
    const bool SpendsDraw=AtStake==Assignment;
    const bool Won=Rank==1 && !Abandoned;
    if(Rematch==AtStake)Rematch.Reset();
    Kills=FMath::Clamp(Kills,0,99);
    S->Record.AddGame(Rank,Kills,Won && !S->Kept());
    if(Won)
    {
        S->Right=ENightRight::Won;
        ++S->Victories;
        ++Crowns;
    }
    else if(!S->Kept())S->Right=S->Imperfect?ENightRight::Retired:ENightRight::Blended;
    ++Games;
    Tags+=Kills;
    Results.Insert(FNightResult{Ticket,AtStake,Rank,Players,Kills,S->Kept(),Abandoned,TicketMultiplayer},0);
    if(Results.Num()>64)Results.SetNum(64);
    Ticket.Empty();AtStake.Empty();
    Joined=0;
    if(SpendsDraw || !CanWear(Selected))
    {
        FreeDraw();
        ChooseNext(S->Key);
    }
    return Write();
}

bool UNightBook::Write()
{
    using namespace NightSave;
    if(Temporary)return true;
    Obj Root=MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("format"),1);
    Root->SetStringField(TEXT("identity"),PlayerId);
    Root->SetStringField(TEXT("alias"),SafeName());
    Root->SetStringField(TEXT("selected"),Selected);
    Root->SetStringField(TEXT("assigned"),Assignment);
    Root->SetStringField(TEXT("rematch"),Rematch);
    Root->SetStringField(TEXT("ticket"),Ticket);
    Root->SetBoolField(TEXT("ticketMultiplayer"),Committed() && TicketMultiplayer);
    Root->SetStringField(TEXT("atStake"),AtStake);
    Root->SetStringField(TEXT("host"),LastHost);
    Root->SetStringField(TEXT("pending"),Pending);
    Root->SetStringField(TEXT("request"),PendingText);
    Root->SetNumberField(TEXT("joined"),Joined);
    Root->SetNumberField(TEXT("games"),Games);
    Root->SetNumberField(TEXT("wins"),Crowns);
    Root->SetNumberField(TEXT("tags"),Tags);
    Root->SetNumberField(TEXT("sensitivity"),Sensitivity);
    Root->SetNumberField(TEXT("audio"),Volume);
    Root->SetNumberField(TEXT("music"),Music);
    Root->SetBoolField(TEXT("invert"),Invert);
    Root->SetBoolField(TEXT("shake"),Shake);
    Root->SetBoolField(TEXT("followSlope"),FollowSlope);
    Root->SetBoolField(TEXT("help"),ShowHints);
    List Items,Previous;
    for(const auto& S:Skins)
    {
        auto Row=MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("skin"),S.Key);
        Row->SetStringField(TEXT("name"),S.Title);
        Row->SetStringField(TEXT("prompt"),S.Prompt);
        Row->SetNumberField(TEXT("state"),int(S.Right));
        Row->SetNumberField(TEXT("wins"),S.Victories);
        if(S.Imperfect)Row->SetBoolField(TEXT("imperfect"),true);
        const auto& D=S.Record;
        Row->SetNumberField(TEXT("plays"),D.Plays);Row->SetNumberField(TEXT("tags"),D.Tags);
        Row->SetNumberField(TEXT("best"),D.Best);Row->SetNumberField(TEXT("games"),D.Games);
        Row->SetNumberField(TEXT("crowns"),D.Crowns);Row->SetNumberField(TEXT("eliminations"),D.Eliminations);
        Row->SetNumberField(TEXT("owners"),D.Keepers);Row->SetBoolField(TEXT("created"),D.Original);
        Row->SetNumberField(TEXT("first"),D.First);Row->SetNumberField(TEXT("last"),D.Last);
        Items.Add(MakeShared<FJsonValueObject>(Row));
    }
    for(const auto& R:Results)
    {
        auto Row=MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("id"),R.Match);
        Row->SetStringField(TEXT("skin"),R.Skin);
        Row->SetNumberField(TEXT("place"),R.Place);
        Row->SetNumberField(TEXT("players"),R.Field);
        Row->SetNumberField(TEXT("tags"),R.Eliminations);
        Row->SetBoolField(TEXT("kept"),R.Kept);
        Row->SetBoolField(TEXT("left"),R.Abandoned);
        Row->SetBoolField(TEXT("multiplayer"),R.Multiplayer);
        Previous.Add(MakeShared<FJsonValueObject>(Row));
    }
    Root->SetArrayField(TEXT("skins"),Items);
    Root->SetArrayField(TEXT("results"),Previous);
    FString Data;
    auto Writer=TJsonWriterFactory<>::Create(&Data);
    const FString Path=Location(),Temp=Path+TEXT(".new");
    auto& Files=IFileManager::Get();
    Files.MakeDirectory(*FPaths::GetPath(Path),true);
    if(!FJsonSerializer::Serialize(Root.ToSharedRef(),Writer) ||
        !FFileHelper::SaveStringToFile(Data,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
        !Files.Move(*Path,*Temp,true,false,false,true))
    {
        Notice=TEXT("Could not save the locker on this device.");
        return false;
    }
    return true;
}

bool UNightBook::Read()
{
    using namespace NightSave;
    Obj Root;
    FString Data;
    if(Temporary || !FFileHelper::LoadFileToString(Data,*Location()))return false;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),Root) || !Root ||
        Count(Root,TEXT("format"))!=1)return false;
    FString Id=Field(Root,TEXT("identity"));
    if(Id.Len()!=32 || !UWardrobe::IsKey(Id))return false;
    PlayerId=Id;
    Alias=Field(Root,TEXT("alias"),18);
    Selected=Field(Root,TEXT("selected"));
    Assignment=Field(Root,TEXT("assigned"));
    Rematch=Field(Root,TEXT("rematch"));
    if(!IsTrialKey(Rematch))Rematch.Reset();
    LastHost=Field(Root,TEXT("host"),56);
    Ticket=Field(Root,TEXT("ticket"));
    AtStake=Field(Root,TEXT("atStake"));
    Joined=Count(Root,TEXT("joined"),100);
    // Legacy saves used 100 exclusively for solo. Never infer the mode of a new ticket by its size.
    if(!Root->TryGetBoolField(TEXT("ticketMultiplayer"),TicketMultiplayer))TicketMultiplayer=Joined!=100;
    Pending=Field(Root,TEXT("pending"));
    if(!IsTrialKey(Pending) || UWardrobe::IsHouse(Pending))Pending.Empty();
    PendingText=Field(Root,TEXT("request"),240);
    Games=Count(Root,TEXT("games"));
    Crowns=Count(Root,TEXT("wins"),Games);
    Tags=Count(Root,TEXT("tags"));
    Sensitivity=Level(Root,TEXT("sensitivity"),1.f,.15f,4.f);
    Volume=Level(Root,TEXT("audio"),.78f);
    Music=Level(Root,TEXT("music"),.54f);
    Root->TryGetBoolField(TEXT("invert"),Invert);
    Root->TryGetBoolField(TEXT("shake"),Shake);
    if(!Root->TryGetBoolField(TEXT("followSlope"),FollowSlope))FollowSlope=true;
    Root->TryGetBoolField(TEXT("help"),ShowHints);
    for(const auto& Item:Rows(Root,TEXT("skins")))
    {
        if(!Item || Item->Type!=EJson::Object)continue;
        Obj Row=Item->AsObject();
        FString Key=Field(Row,TEXT("skin"));
        if(!IsTrialKey(Key))continue;
        auto* S=Find(Key);
        if(!S)
        {
            S=&Skins.AddDefaulted_GetRef();
            S->Key=Key;
        }
        S->Title=Field(Row,TEXT("name"),32);
        S->Prompt=Field(Row,TEXT("prompt"),240);
        S->Victories=Count(Row,TEXT("wins"));
        Row->TryGetBoolField(TEXT("imperfect"),S->Imperfect);
        auto& D=S->Record;
        D.Plays=Count(Row,TEXT("plays"));D.Tags=Count(Row,TEXT("tags"));
        D.Best=Count(Row,TEXT("best"),100);D.Games=Count(Row,TEXT("games"));
        D.Crowns=Count(Row,TEXT("crowns"));D.Eliminations=Count(Row,TEXT("eliminations"));
        D.Keepers=Count(Row,TEXT("owners"));Row->TryGetBoolField(TEXT("created"),D.Original);
        Row->TryGetNumberField(TEXT("first"),D.First);Row->TryGetNumberField(TEXT("last"),D.Last);
        S->Right=ENightRight(Count(Row,TEXT("state"),int(ENightRight::Retired)));
        if(S->Victories>0)S->Right=ENightRight::Won;
        else if(S->Imperfect && S->Right!=ENightRight::Trial)S->Right=ENightRight::Retired;
        else if(S->Right==ENightRight::Won)S->Right=ENightRight::Trial;
        else if(S->Right==ENightRight::Draw && S->Key!=Assignment)S->Right=ENightRight::Blended;
    }
    Results.Reset();
    for(const auto& Item:Rows(Root,TEXT("results")))
    {
        if(!Item || Item->Type!=EJson::Object || Results.Num()>=64)continue;
        Obj Row=Item->AsObject();
        FNightResult R;
        R.Match=Field(Row,TEXT("id"));
        R.Skin=Field(Row,TEXT("skin"));
        if(!UWardrobe::IsKey(R.Match) || !IsTrialKey(R.Skin))continue;
        R.Place=Count(Row,TEXT("place"),100);
        R.Field=Count(Row,TEXT("players"),100);
        R.Eliminations=Count(Row,TEXT("tags"),99);
        Row->TryGetBoolField(TEXT("kept"),R.Kept);
        Row->TryGetBoolField(TEXT("left"),R.Abandoned);
        if(!Row->TryGetBoolField(TEXT("multiplayer"),R.Multiplayer))R.Multiplayer=R.Field!=100;
        Results.Add(R);
    }
    // Older local lockers have up to 64 result rows but no per-skin totals.
    for(auto& S:Skins)if(!S.Record.Plays)
    {
        auto& D=S.Record;
        for(const auto& R:Results)if(R.Skin==S.Key)
        {
            ++D.Plays;
            D.Tags+=R.Eliminations;
            if(D.Best==0 || R.Place<D.Best)D.Best=R.Place;
        }
        D.Plays=FMath::Max(D.Plays,S.Victories);
        D.Games=FMath::Max(D.Games,D.Plays);
        D.Crowns=FMath::Max(D.Crowns,S.Victories);
        D.Eliminations=FMath::Max(D.Eliminations,D.Tags);
        if(S.Kept()){D.Best=1;D.Keepers=FMath::Max(1,D.Keepers);}
    }
    if(Committed())
    {
        // Migrate pre-draw match tickets without evading the original stake.
        if(const auto* Stake=Find(AtStake);Stake && !Stake->Kept())Assignment=AtStake;
        Selected=AtStake;
    }
    else
    {
        const auto* Trial=Find(Assignment);
        if(!Trial || Trial->Kept() || !Trial->Available())
        {
            FreeDraw();
            ChooseNext();
        }
        else if(!CanWear(Selected))Selected=Assignment;
    }
    return !Committed() || (UWardrobe::IsKey(Ticket) && Find(AtStake) && Joined>=2);
}

bool UNightBook::Test()
{
    if(!Temporary)return false;
    const FString Key=TEXT("p")+NightSave::NewId();
    TestPath=FPaths::ProjectSavedDir()/TEXT("QA")/(NightSave::NewId()+TEXT(".json"));
    Temporary=false;
    bool Ok=[&]()
    {
        StartFresh();
        const FString Id=PlayerId;
        if(!FollowSlope)return false;
        FollowSlope=false;
        if(!Write())return false;
        FollowSlope=true;
        if(!Read() || FollowSlope || PlayerId!=Id)return false;
        FollowSlope=true;
        if(!Write())return false;
        FollowSlope=false;
        if(!Read() || !FollowSlope || PlayerId!=Id)return false;
        if(Available().Num()!=1 || GallerySize()!=0 || Committed() || !CanWear(Selected))return false;
        const FString Initial=Selected;
        for(const auto& Trial:UWardrobe::Starters())
        {
            Select(Trial);
            if(Selected!=Initial || (Trial!=Initial && Reserve(TEXT("forged"),Trial,12)))return false;
        }
        if(!Draw() || Assignment!=Initial || !Write())return false;
        StartFresh();
        if(!Read() || Selected!=Initial || Assignment!=Initial || Studio().Num()<5)return false;
        if(!Reserve(TEXT("match1"),Initial,12) || Draw() || Resolve(TEXT("wrong"),1,12,5))return false;
        if(!Resolve(TEXT("match1"),1,12,3) || !Find(Initial)->Kept() || Selected!=Initial)return false;
        if(Resolve(TEXT("match1"),1,12,3) || GallerySize()!=1 || Available().Num()!=2)return false;
        if(Find(Initial)->ResultCaption(true)!=TEXT("YOURS TO KEEP"))return false;
        auto Sample=*Find(Initial);
        Sample.Record.Games=73;
        Sample.Record.Crowns=50;
        Sample.Record.Plays=5;
        Sample.Victories=2;
        if(Sample.ResultCaption(false)!=TEXT("2W / 3L   ·   0.67 W/L"))return false;
        Sample.Record.Plays=2;
        if(Sample.ResultCaption(true)!=TEXT("2W / 0L   ·   UNDEFEATED"))return false;
        Sample.Record.Plays=0;
        if(Sample.ResultCaption(false)!=TEXT("2 WINS"))return false;
        const FString Other=Assignment;
        if(!Draw() || Selected!=Other || Other==Initial)return false;
        Select(Initial);
        if(Selected!=Initial || !Draw() || Selected!=Other || !Draw() || Selected!=Other)return false;
        if(!Reserve(TEXT("match2"),Other,12) || !Resolve(TEXT("match2"),3,12,1))return false;
        if(Find(Other)->ResultCaption(false)!=TEXT("IN THE BLENDER"))return false;
        if(CanWear(Other) || Assignment==Other || !Pool().Contains(Other))return false;
        if(!Publish(Key,TEXT("Moss"),TEXT("A forest sprite wearing a moss coat.")))return false;
        if(Selected!=Key || Assignment!=Key || !Reserve(TEXT("match3"),Key,12))return false;
        Select(Initial);
        if(Selected!=Key || !Resolve(TEXT("match3"),1,12,6) || !Find(Key)->Kept())return false;
        StartFresh();
        if(!Read() || PlayerId!=Id || Selected!=Key || Tags!=10 || GallerySize()!=2 || !CanWear(Key))return false;
        const FString Parked=Assignment;
        if(Reserve(TEXT("match3"),Key,12) || !Reserve(TEXT("match4"),Key,12))return false;
        if(!Resolve(TEXT("match4"),5,12,1) || !Find(Key)->Kept() || Wins()!=2 || Assignment!=Parked)return false;
        if(Find(Key)->ResultCaption(false)!=TEXT("1W / 1L   ·   1.00 W/L"))return false;
        if(!Draw() || Selected!=Parked || !Reserve(TEXT("match5"),Parked,100,true))return false;
        StartFresh();
        if(!Read() || !Committed() || !Forfeit() || Forfeit() || Committed())return false;
        if(CanWear(Parked) || !Pool().Contains(Parked) || !Find(Initial)->Kept())return false;
        if(Results.Num()!=5 || !Results[0].Abandoned || !Results[0].Multiplayer || Results[1].Multiplayer || Results[1].Place!=5 || Tags!=11)return false;
        for(int Index=0;Index<72;Index++)
        {
            const FString Pick=Assignment;
            if(!Draw() || Pick==Key || Pick==Initial || !Reserve(NightSave::NewId(),Pick,12) || !Forfeit())return false;
            if(Assignment==Pick || CanWear(Pick) || !CanWear(Selected) || Available().Num()!=3)return false;
        }
        StartFresh();
        if(!Read() || GallerySize()!=2 || Wins()!=2 || Games!=77 || Results.Num()!=64 || Assignment!=Selected)return false;
        const auto* Design=Find(Key);
        if(!Design || !Design->Record.Original || Design->Record.Tags!=7 || Design->Record.Plays!=2 ||
           Design->Record.Best!=1 || Design->Record.Crowns!=1 || Design->Trim()!=1)return false;
        // A parked draw is not thrown away when a different skin earns
        // a rematch. Confirm the queue survives a restart and is spent once.
        const FString Returned=Opponent(),Park=Assignment;
        if(Returned.IsEmpty() || Returned==Park || CanWear(Returned))return false;
        Select(Key);
        if(!Reserve(TEXT("zero"),Key,12) || !Resolve(TEXT("zero"),7,12,0,Returned) || !Rematch.IsEmpty())return false;
        if(!Reserve(TEXT("duplicate"),Key,12) || !Resolve(TEXT("duplicate"),6,12,2,Initial) || !Rematch.IsEmpty())return false;
        if(!Reserve(TEXT("rescue"),Key,12) || !Resolve(TEXT("rescue"),3,12,1,Returned) ||
            Rematch!=Returned || Assignment!=Park || CanWear(Returned))return false;
        StartFresh();
        if(!Read() || Rematch!=Returned || !Opponent().IsEmpty() || !Draw() || Selected!=Park)return false;
        if(!Reserve(TEXT("use_draw"),Park,12) || !Forfeit() || Assignment!=Returned || !Draw())return false;
        if(!Reserve(TEXT("redeem"),Returned,12) || !Resolve(TEXT("redeem"),1,12,2) ||
            !Rematch.IsEmpty() || !Find(Returned)->Kept() || GallerySize()!=3)return false;
        if(Resolve(TEXT("redeem"),1,12,2) || Find(Returned)->Record.Crowns!=1)return false;
        for(int I=2;I<=10;++I)
        {
            const FString Round=NightSave::NewId();
            if(!Reserve(Round,Returned,12) || !Resolve(Round,1,12,3) || Find(Returned)->Trim()!=(I>=10?3:I>=3?2:1))return false;
        }
        StartFresh();
        if(!Read() || !Find(Returned) || Find(Returned)->Record.Keepers!=1 || Find(Returned)->Trim()!=3)return false;
        const FString Miss=TEXT("p")+NightSave::NewId(),Win=TEXT("p")+NightSave::NewId();
        if(!Publish(Miss,TEXT("Poppy"),TEXT("Wild flower")))return false;
        Find(Miss)->Imperfect=true;
        if(!Reserve(TEXT("miss"),Miss,12))return false;
        StartFresh();
        if(!Read() || !Find(Miss) || !Find(Miss)->Imperfect || !Forfeit())return false;
        SetAssignment(Miss,true);
        if(!Find(Miss)->Retired() || Find(Miss)->ResultCaption(false)!=TEXT("TRIAL DELETED") ||
           Assignment==Miss || CanWear(Miss) || Pool().Contains(Miss) || Opponent()==Miss || Studio().Contains(Miss))return false;
        if(!Publish(Win,TEXT("Salty"),TEXT("A seagull")))return false;
        Find(Win)->Imperfect=true;
        if(!Reserve(TEXT("privatewin"),Win,12) || !Resolve(TEXT("privatewin"),1,12,2) ||
           !Reserve(TEXT("laterloss"),Win,12) || !Resolve(TEXT("laterloss"),4,12,1))return false;
        StartFresh();
        return Read() && Find(Miss) && Find(Miss)->Retired() && !Pool().Contains(Miss) &&
            Find(Win) && Find(Win)->Imperfect && Find(Win)->Kept() && CanWear(Win);
    }();
    IFileManager::Get().Delete(*TestPath,false);
    Temporary=true;
    TestPath.Empty();
    StartFresh();
    UE_LOG(LogTemp,Display,TEXT("Night locker test %s"),Ok?TEXT("passed"):TEXT("failed"));
    return Ok;
}
