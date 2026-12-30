#include "NightOnline.h"
#include "NightRemote.h"
#include "NightBook.h"
#include "NightRules.h"
#include "NightWeaponLog.h"
#include "GeneralProjectSettings.h"
#include "Misc/FileHelper.h"

using namespace NightRemote;

namespace NightScore
{
    static TArray<TSharedPtr<FJsonValue>> Usage(const FNightWeaponLog& Log)
    {
        TArray<TSharedPtr<FJsonValue>> Output;
        Output.Reserve(Log.Rows.Num());
        for(const auto& Pair:Log.Rows)
        {
            const auto& R=Pair.Value;
            TArray<TSharedPtr<FJsonValue>> Row;
            for(int Value:{Pair.Key,R.Shots,R.Hits,R.Damage,R.Knocks,R.Elims,R.VsPlayers})
                Row.Add(MakeShared<FJsonValueNumber>(Value));
            Output.Add(MakeShared<FJsonValueArray>(MoveTemp(Row)));
        }
        return Output;
    }

    static FString Path(const FString& Id)
    {
        return FPaths::ProjectSavedDir()/TEXT("Locker/Accounts")/(Id+TEXT(".pending"));
    }
}

void UNightOnline::RestoreScores()
{
    PendingScores.Reset();
    if(Sandbox || !Hex(Account,32))return;
    FString Raw;
    const auto Path=NightScore::Path(Account);
    if(IFileManager::Get().FileSize(*Path)>524288 || !FFileHelper::LoadFileToString(Raw,*Path))return;
    for(const auto& Row:Rows(Decode(Raw),TEXT("reports")))
    {
        const auto Match=Str(Row,TEXT("match"));
        const auto Mode=Str(Row,TEXT("mode"));
        if(Hex(Match,32) && (Mode==TEXT("solo") || Mode==TEXT("party")))PendingScores.Add(Row);
    }
}
void UNightOnline::SaveScores()
{
    if(Sandbox || !SignedIn())return;
    TArray<TSharedPtr<FJsonValue>> List;
    for(const auto& Item:PendingScores)List.Add(MakeShared<FJsonValueObject>(Item));
    auto State=New();
    State->SetArrayField(TEXT("reports"),List);
    const auto Path=NightScore::Path(Account);
    const auto Temp=Path+TEXT(".new");
    auto& Files=IFileManager::Get();
    Files.MakeDirectory(*FPaths::GetPath(Path),true);
    if(!FFileHelper::SaveStringToFile(Encode(State),*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
        !Files.Move(*Path,*Temp,true,false,false,true))Error(TEXT("Unable to save pending results on this device."));
}
void UNightOnline::ReportForfeit()
{
    if(!SignedIn() || !Book || Book->Account!=Account || Book->Results.IsEmpty())return;
    const FNightResult& Last=Book->Results[0];
    if(Last.Abandoned && !Last.Multiplayer && Last.Field==NightRules::SoloSize)
        Report(Last.Match,Account,Last.Skin,Last.Place,Last.Eliminations,false);
}
void UNightOnline::Report(const FString& Match,const FString& User,const FString& Skin,
    int Rank,int Eliminations,bool PartyRound,const FString& Recovered,
    const FNightWeaponLog* Weapons,int BotCount,const FNightWeaponLog* Bots)
{
    if(!SignedIn() || !Hex(Match,32) || !Hex(User,32) || Rank<=0 || !UNightBook::IsTrialKey(Skin))return;
    if(PartyRound?(Slot!=0 || Match!=MatchId || !HasReservation(User)):(User!=Account || Matched()))return;
    for(const auto& Report:PendingScores)
        if(Str(Report,TEXT("match"))==Match)
            for(const auto& Item:Rows(Report,TEXT("scores")))if(Str(Item,TEXT("id"))==User)return;
    auto Score=New();
    Score->SetStringField(TEXT("id"),User);Score->SetStringField(TEXT("skin"),Skin);
    if(Eliminations>0 && UNightBook::IsTrialKey(Recovered))Score->SetStringField(TEXT("recovered"),Recovered);
    Score->SetNumberField(TEXT("rank"),Rank);Score->SetNumberField(TEXT("eliminations"),Eliminations);
    if(Weapons)
    {
        auto Totals=New();
        Totals->SetStringField(TEXT("build"),GetDefault<UGeneralProjectSettings>()->ProjectVersion);
        Totals->SetArrayField(TEXT("rows"),NightScore::Usage(*Weapons));
        if(BotCount>0 && Bots)
        {
            Totals->SetNumberField(TEXT("bots"),BotCount);
            Totals->SetArrayField(TEXT("ai"),NightScore::Usage(*Bots));
        }
        Score->SetObjectField(TEXT("weapons"),Totals);
    }
    auto Body=New();
    Body->SetStringField(TEXT("match"),Match);
    Body->SetStringField(TEXT("mode"),PartyRound?TEXT("party"):TEXT("solo"));
    TArray<TSharedPtr<FJsonValue>> Scores;
    Scores.Add(MakeShared<FJsonValueObject>(Score));
    Body->SetArrayField(TEXT("scores"),Scores);
    PendingScores.Add(Body);
    SaveScores();
    NextSubmit=0.;
}
void UNightOnline::SubmitScores()
{
    if(Publishing || PendingScores.IsEmpty() || !SignedIn())return;
    Publishing=true;
    const auto First=PendingScores[0];
    Call(TEXT("/v1/results"),First,[this,First](const FNightReply& R)
    {
        Publishing=false;
        if(R.Good() || R.Status==400 || R.Status==403 || R.Status==409)
        {
            PendingScores.RemoveSingle(First);
            LockerReady=false;
            NextStats=0.;
            SaveScores();
            if(!R.Good())Error(TEXT("This match could only be saved on this device."));
            else
            {
                UE_LOG(LogTemp,Display,TEXT("Night match score synchronized"));
                NextStats=NextAssets=0.;
            }
            NextSubmit=0.;
        }
        else NextSubmit=FPlatformTime::Seconds()+(R.Status==429?60.:9.);
    });
}
