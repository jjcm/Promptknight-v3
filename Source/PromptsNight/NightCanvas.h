#pragma once
#include "CoreMinimal.h"
#include "NightHUD.h"
#include "NightRules.h"
#include "Fonts/SlateFontInfo.h"
#include "Engine/Canvas.h"

struct FNightAccountMember;
class UNightBook;
class UTexture2D;

namespace Ink
{
    using Point=FVector2D;
    using C=FLinearColor;
    static const C Paper=C::FromSRGBColor(FColor(251,251,243));
    static const C Lime=C::FromSRGBColor(FColor(215,255,70));
    static const C Sea=C::FromSRGBColor(FColor(112,234,255));
    static const C Red=C::FromSRGBColor(FColor(255,111,124));
    static const C Sun=C::FromSRGBColor(FColor(255,200,101));
    static const C Lilac=C::FromSRGBColor(FColor(189,170,255));
    static const C Night=C::FromSRGBColor(FColor(13,16,44));
    static const C Blue=C::FromSRGBColor(FColor(28,35,76));
    static const C Soft=C::FromSRGBColor(FColor(184,199,223));
    static const C Clear=C(0,0,0,0);
    inline C Hue(uint32 Code,float Alpha=1)
    {
        C Color=C::FromSRGBColor(FColor(Code>>16,(Code>>8)&255,Code&255));Color.A=Alpha;
        return Color;
    }
    inline C Tint(C Color,float A){Color.A*=A;return Color;}
    enum EType { Normal, Bold, Tall, Heavy, Mono };
    enum ESign { Star, Arrow, Back, Next, Prev, Close, Check, Plus, Locker, Play, Pause, Replay, Shuffle, Crown, Lab, Options,
                 Player, People, Pencil, Network, List, Timer, Storm, Target, Heart, Shield, Heal, Pin, Dual, Eye, Clock, Wand };
    enum EAlign { Left,Center,Right };

    struct FUI
    {
        ANightHUD& H;
        UCanvas& Canvas;
        ANightPilot& P;
        ANightState& State;
        UNightBook& Book;
        Point Base,M;
        float S,T;
        double L=0,R=1600,Y0=0,Y1=900;
        TArray<FCanvasUVTri> Tris;
        bool ReadOnly=false;
        FUI(ANightHUD& HUD,UCanvas& Layer);
        Point Map(Point A)const {return Base+A*S;}
        void Tap(const FString& Name,double X,double Y,double W,double Height);
        bool Hot(const FString& Name) const;
        void Rect(double X,double Y,double W,double Height,C Color);
        void Fade(double X,double Y,double W,double Height,C A,C B,bool Across=false);
        void Tri(Point A,Point B,Point D,C CA,C CB,C CD);
        void Quad(Point A,Point B,Point D,Point E,C Color);
        void Flush();
        void Cut(double X,double Y,double W,double Height,C Color,double Slash=9,double Radius=0);
        void Box(double X,double Y,double W,double Height,C Color,double Radius=8){Cut(X,Y,W,Height,Color,0,Radius);}
        void Disk(double X,double Y,double Radius,C Color);
        void Arc(double X,double Y,double Radius,C Color,double A=0,double B=1,double Weight=2);
        void Line(Point A,Point B,double Width,C Color);
        void Pic(UTexture2D* Image,double X,double Y,double W,double Height,C Color=C::White,Point UV=Point::ZeroVector,Point Span=Point(1,1));
        void Pic(const FString& Name,double X,double Y,double W,double Height,C Color=C::White);
        void Sign(ESign What,double X,double Y,double D,C Color=Paper);
        FSlateFontInfo Face(EType Family,double Pixels);
        Point Measure(const FString& Value,double Size,EType Family=Bold);
        double Text(const FString& Value,double X,double MidY,double Size,C Color=Paper,EType Family=Bold,EAlign Align=Left,double Limit=0,double Shadow=0);
        FString ClipLine(FString Value,double Size,EType Family,double Width);
        TArray<FString> Wrap(const FString& Value,double Size,EType Family,double W,int MaxRows);
        void Key(const FString& Label,double X,double Y,double Width=30,double Height=29);
        void Button(const FString& Name,const FString& Label,double X,double Y,double W,double Height,bool Primary=false,int Symbol=-1,bool Enabled=true);
        void Small(const FString& Name,int Sign,double X,double Y,double Width=43,bool On=false);
        void Pill(const FString& Value,double X,double Y,C Label,C Fill);
        void Portrait(const FString& Id,double X,double Y,double Width,bool Active=false,const FString& Tag=FString());
        void Field(const FString& Id,const FString& Value,const FString& Hint,double X,double Y,double W,double Height,bool Selected);

        void Draw();
        void Top();
        void Lobby();
        void MatchCount(double X,double Y,bool Solo);
        void Collection();
        void Profile();
        void Studio();
        void Skeleton();
        void StrikePlane();
        void InspectFitting();
        void SourceView(int Camera,double X,double Y,double W,double Height);
        void WatchTake();
        void Group();
        void Social();
        bool PartyBadge(const FNightAccountMember& Member,double X,double Y,double Size);
        bool PartyNames();
        void PartyContext();
        void Contacts();
        void InviteToast();
        void JobPanel();
        void Room();
        void Dialog();
        void Progress();
        // Keep the world projection and bleed at physical viewport size.
        // Only corner HUD elements are pinned to a centred 150vh column.
        double HudLeft() const {return FMath::Max(L,800.-.75*(Y1-Y0));}
        double HudRight() const {return 1600.-HudLeft();}
        void InGame();
        void Result();
        void MatchReport();
        void SquadLineup();
        void Vitals(ANightFighter* Who);
        static void HammerGlyph(FUI& UI,double X,double Y,double Size);
        void GunRack(ANightFighter* Who);
        C SlotFrame(double X,double Y,double W,double Height,C Fill,bool InHand,const FNightSlot* Gun=nullptr);
        void AmmoGlyph(int Family,double X,double Y,double Size);
        void SupplyGlyph(const ANightFighter& Who,int Family,int Offset,double X,double Y,double Size);
        void Inventory(const ANightFighter& Who);
        int SignalIndex(const FString& Sender) const;
        C SignalColor(const FString& Sender) const;
        void MapPanel(ANightFighter* Who,bool Big);
        void PingLights();
        void Compass(ANightFighter* Who);
        void Reticle(ANightFighter* Who);
        double UpgradeCard();
    };
}
