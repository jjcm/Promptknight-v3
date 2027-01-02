#pragma once

#include "CoreMinimal.h"
#include "NightLegacy.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NightBook.generated.h"

enum class ENightRight : uint8 { Trial, Won, Blended, Draw, Retired };

struct FNightSkin
{
    FString Key, Title, Prompt;
    ENightRight Right=ENightRight::Trial;
    int Victories=0;
    FNightLegacy Record{};
    bool Imperfect=false;
    bool Retired() const { return Right==ENightRight::Retired; }
    FString ResultCaption(bool JustWon) const;
    int Trim() const {return FNightLegacy::Trim(Victories);}
    bool Available() const { return Right!=ENightRight::Blended && !Retired(); }
    bool Kept() const { return Victories>0 && Right==ENightRight::Won; }
};

struct FNightResult
{
    FString Match, Skin;
    int Place=0, Field=0, Eliminations=0;
    bool Kept=false, Abandoned=false, Multiplayer=false;
};

/** Saved on this device. An unfinished round is settled once, on reconnect
 *  or restart. Only a server-reported first place awards a new permanent skin. */
UCLASS()
class UNightBook : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    void StartFresh();
    bool UseAccount(const FString& AccountId,const FString& Name);
    FString Account;
    bool RestoredForfeit=false;
    bool Read();
    bool Write();
    void Select(const FString& Key);
    bool Draw();
    bool CanWear(const FString& Key) const;
    void SetAssignment(const FString& Key,bool Equip);
    const FString& Assigned() const {return Assignment;}
    bool Publish(const FString& Key,const FString& Title,const FString& Prompt);
    void Blend(const FString& Key,const FString& Title);
    bool Reserve(const FString& Match,const FString& Key,int Players,bool Multiplayer=false);
    bool Resolve(const FString& Match,int Rank,int Field,int Kills,const FString& Returned=FString());
    FString Opponent() const;
    FString Rematch,Counterpart;
    bool Forfeit();
    bool ReleaseToHost(const FString& Match);
    FNightSkin* Find(const FString& Key);
    const FNightSkin* Find(const FString& Key) const;
    TArray<FString> Available(bool KeptOnly=false) const;
    TArray<FString> Pool() const;
    TArray<FString> Studio() const;
    FString Title(const FString& Key) const;
    FString SafeName() const;
    int Wins() const;
    int GallerySize() const;
    bool Committed() const { return !Ticket.IsEmpty(); }
    static FString Clean(const FString& Input,int Limit);
    static FString HouseTitle(const FString& Key);
    FString Location() const;
    static bool IsTrialKey(const FString& Key);
    bool Test();

    FString PlayerId, Alias, Selected, LastHost, Pending, PendingText;
    TArray<FNightSkin> Skins;
    TArray<FNightResult> Results;
    int Games=0, Crowns=0, Tags=0;
    float Sensitivity=1.f, Volume=.78f, Music=.54f;
    // Carries the next lobby track across map travel for this game session.
    int NextOverture=INDEX_NONE;
    bool Invert=false, Shake=true, FollowSlope=true, ShowHints=true;
    bool Temporary=false;
    bool SawOpening=false; // Session only. Do not repeat the reveal after a network travel.
    FString Notice;
private:
    FString Ticket, AtStake, Assignment;
    void ChooseNext(const FString& Avoid=FString());
    void FreeDraw();
    FString TestPath;
    int Joined=0;
    bool TicketMultiplayer=false;
    bool Finish(int Rank,int Players,int Kills,bool Abandoned);
};
