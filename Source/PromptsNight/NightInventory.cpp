#include "NightCanvas.h"
#include "NightFighter.h"
#include "NightPilot.h"
#include "NightOrchard.h"
#include "Wardrobe.h"

namespace Ink
{
void FUI::Inventory(const ANightFighter& Who)
{
    // Remember the rendered model for keyboard navigation from a hovered row.
    constexpr double Y=97.,Pitch=92.,Panel=62.,X=742.,End=1538.,W=End-X,Edge=End;
    constexpr int Hammer=NightRules::Ammo;
    const auto Has=[&](int I){return Who.AtKey(I)!=nullptr;};
    const int Current=Who.UsingTool() || !Who.Gear.IsValidIndex(Who.Gun) || !Who.Gear[Who.Gun].Equipped?
        Hammer:Who.Gear[Who.Gun].Key();
    P.BagHover=INDEX_NONE;
    for(int I=0;I<=Hammer;++I)
    {
        const double V=Y+Pitch*I;
        if(M.X<X || M.X>=X+W || M.Y<V-4. || M.Y>=V+Pitch-4.)continue;
        if(I==Hammer)P.BagHover=ANightPilot::HammerFocus;
        else P.BagHover=Who.ModelAt(I);
    }
    const bool Dragging=P.DragRow!=INDEX_NONE && Who.ModelAt(P.DragRow)==P.DragWeapon;
    const int Preview=Dragging?P.DragRow:P.BagPreview(Who);
    int Destination=INDEX_NONE;

    Rect(L,Y0,R-L,Y1-Y0,Tint(Night,.43));
    Text(TEXT("INVENTORY"),Panel+2,46,58,Paper,Tall,Left,0,3);
    Text(TEXT("Up / Down   Browse     Enter   Use"),End-394,42,18,Paper,Bold,Left,412,2);
    Text(TEXT("Drag or Left / Right   Move     1–5   Use"),End-394,68,17,Sea,Bold,Left,420,2);
    Sign(Heart,Panel+320,52,27,Lime);
    Text(FString::FromInt(Who.Health),Panel+344,52,27,Paper,Tall,Left,70,2);
    Sign(Shield,Panel+426,52,27,Sea);
    Text(FString::FromInt(Who.Shield),Panel+450,52,27,Paper,Tall,Left,70,2);

    const bool Ready=Who.Armed() && !Who.HandsBusy() && !Who.Staged && Who.SwapAt<0 && Who.HealAt<0;
    auto Action=[&](int Command,int Value,const FString& Caption,double U,double V,double Width,C Color,bool Enabled=true)
    {
        const FString Id=FString::Printf(TEXT("bag.%d.%d"),Command,Value);
        const bool Active=Ready && Enabled;
        if(Active && !Dragging)Tap(Id,U,V,Width,33);
        const bool Over=Active && M.X>=U && M.X<U+Width && M.Y>=V && M.Y<V+33;
        Box(U,V,Width,33,Over?Color:Tint(Color,Active?.15:.05),6);
        Text(Caption,U+Width*.5,V+16,17,Over?Night:Active?Color:Tint(Soft,.65),Bold,Center,Width-9);
    };
    const int Quick=Who.QuickToken();
    const bool OnAmmo=M.X>=Panel && M.X<End && M.Y>=712 && M.Y<802;
    for(int I=0;I<=Hammer;++I)
    {
        const int Stack=I==Hammer?0:Who.SupplyAt(I);
        const bool Tool=I==Hammer,Have=Tool || Has(I),Focus=I==Preview;
        const double V=Y+Pitch*I;
        const auto* Slot=Who.AtKey(I);
        const int Kind=Slot?Slot->Type:0;
        const int Spare=Slot?Who.Gear[Kind].Spare:0;
        const int Tier=Slot?Slot->Tier:0,Model=Slot?Slot->Variant:0;
        const C Rank=Tool?Sea:Hue(NightRules::TierColor(Tier));
        const bool Over=M.X>=X && M.X<X+W && M.Y>=V && M.Y<V+84;
        if(!Tool && (Dragging || Ready))
            Tap(FString::Printf(TEXT("rack.%d.%d"),I,Who.ModelAt(I)),X,V,W,84);
        if(Dragging && !Tool && Over && !Focus)
        {
            Destination=I;
            Cut(X-3,V-3,W+6,90,Sea,9,11);
        }
        if(Focus)Cut(X-3,V-3,W+6,90,Lime,9,11);
        Cut(X,V,W,84,Focus?Hue(0x283565):Tint(Night,(Have || Stack)?.94:.68),9,9);
        if(I==Current)Key(Tool?FString(TEXT("F")):FString::FromInt(I+1),X+33,V+42,31,31);
        else Text(Tool?FString(TEXT("F")):FString::FromInt(I+1),X+33,V+42,20,(Have || Stack)?Paper:Soft,Bold,Center);
        if(Tool)HammerGlyph(*this,X+124,V+41,54.);
        else if(Slot)Pic(NightRules::WeaponIcon(Kind,Tier,Model),X+62,V+11,124,55,Have?C::White:Tint(Soft,.27));
        if(!Have)
        {
            if(Stack)
            {
                const bool Bottle=Stack>0;
                const int Start=Who.FruitStart(Who.StackAt(I));
                Text(Bottle?TEXT("NECTAR"):TEXT("FRUIT"),X+64,V+28,23,Bottle?Lime:Sea,Tall);
                Text(Bottle?FString(TEXT("1 bottle")):FString::Printf(TEXT("%d / %d"),-Stack,Who.FruitPerSlot),X+64,V+57,18,Soft,Bold);
                for(int J=0;J<(Bottle?1:-Stack);++J)
                {
                    const double Line=V+(Stack==-2?22.+J*40.:42.);
                    const int Token=Bottle?0:Who.FruitBag[Start+J];
                    const auto Fruit=Bottle?FNightFruit{}:FNightFruit::FromToken(Token);
                    const C Accent=Fruit.Blue?Sea:Lime;
                    Sign(Bottle?Heal:Fruit.Blue?Shield:Heart,X+172,Line,24,Accent);
                    const int Total=Bottle?Who.NectarGain:FNightFruit::Gain;
                    const TCHAR* Meter=Fruit.Blue?TEXT("shield"):TEXT("HP");
                    const int Gain=FMath::Min(Total,100-(Fruit.Blue?Who.Shield:Who.Health));
                    const FString Effect=Bottle?
                        FString::Printf(TEXT("+%d HP after %.2f s"),Total,NightRules::HealSeconds):
                        FString::Printf(TEXT("+%d %s instantly"),Total,Meter);
                    if(!Bottle)Text(Fruit.Name(),X+196,Line,19,Paper,Bold,Left,157);
                    Text(Effect,X+(Bottle?196:362),Line,18,Accent,Bold,Left,
                        Bottle?226:186);
                    if(Focus && !Dragging && !OnAmmo)
                    {
                        Action(Bottle?NightKeys::UseRow:NightKeys::EatFruit,Bottle?I:Token,Bottle?TEXT("Drink"):TEXT("Eat"),
                            Edge-189,Line-16,83,Accent,Gain>0);
                        Action(NightKeys::DropSupply,Bottle?-I-1:Token,TEXT("Drop"),Edge-98,Line-16,82,Sun);
                    }
                }
                continue;
            }
            Text(TEXT("Weapon or supplies"),X+206,V+42,22,Soft);
            Text(TEXT("Empty"),X+W-28,V+42,18,Soft,Normal,Right);
            continue;
        }
        if(Slot)
        {
            for(int K=0;K<=NightRules::MaxTier;++K)
                Cut(X+73+K*21,V+69,18,4,K<=Tier?Rank:Tint(Rank,.23),1,1);
            Text(FString::Printf(TEXT("%d / %d"),Slot->Loaded,Spare),Edge-170,V+(I==Current?54:42),
                19,Slot->Loaded?Paper:Red,Bold,Right,96);
            if(Focus && !Dragging && !OnAmmo)
                Action(NightKeys::BagGun,Kind+Model*Hammer,TEXT("Drop gun"),Edge-151,V+25,134,Sun);
        }
        if(I==Current)Text(TEXT("EQUIPPED"),Edge-170,V+25,16,Lime,Bold,Right);
        Text(Tool?FString(TEXT("TIDEBREAKER")):FString(NightRules::Gun(Kind,Model).Name).ToUpper(),
            X+206,V+28,29,Rank,Tall,Left,183);
        Text(Tool?TEXT("Melee hammer"):NightRules::Gun(Kind,Model).Role,X+206,V+57,18,Paper,Normal,Left,207);
    }

    if(Dragging && Destination!=INDEX_NONE)
    {
        const auto* Held=Who.AtKey(P.DragRow);
        const double At=Y+Pitch*Destination;
        const bool Swap=Has(Destination) || Who.SupplyAt(Destination)!=0;
        Box(Edge-156,At+19,143,46,Sea,8);
        Text(Swap?FString::Printf(TEXT("Swap %d / %d"),P.DragRow+1,Destination+1)
                 :FString::Printf(TEXT("Move %d to %d"),P.DragRow+1,Destination+1),
            Edge-85,At+42,19,Night,Bold,Center,136);
        // Float the carried icon above the pointer without covering the destination.
        const double U=FMath::Clamp(M.X-65.,X,X+W-140.);
        Box(U,M.Y-76,138,67,Tint(Night,.97),8);
        if(Held)Pic(NightRules::WeaponIcon(Held->Type,Held->Tier,Held->Variant),U+7,M.Y-70,124,55);
        else Text(Who.SupplyAt(P.DragRow)>0?TEXT("NECTAR"):TEXT("FRUIT"),U+69,M.Y-43,25,Sea,Tall,Center);
    }

    Text(TEXT("AMMO"),Panel+2,682,33,Paper,Tall);
    if(P.Time()<P.ToastEnd && !P.Message.IsEmpty())Text(P.Message,Panel+150,682,18,Sun,Bold,Left,500);
    Text(Who.HealAt>=0?TEXT("Drinking Nectar…"):Quick<0?TEXT("G   No quick heal available"):
        Quick==0?TEXT("G   Quick use   /   Nectar"):FString::Printf(TEXT("G   Quick use   /   %s"),FNightFruit::FromToken(Quick).Name()),
        End-4,682,19,Sea,Bold,Right,440);
    const double Card=(End-Panel+12.)/Hammer;
    for(int K=0;K<Who.Gear.Num();++K)
    {
        const auto& Pool=Who.Gear[K];
        const auto& Weapon=NightRules::Gun(K,Pool.Variant);
        const double U=Panel+K*Card;
        const bool Show=OnAmmo && !Dragging && M.X>=U && M.X<U+Card-12 && Pool.Spare>0;
        Cut(U,712,Card-12,90,Show?Hue(0x283565):Tint(Night,.95),9,9);
        Text(Weapon.Class,U+18,757,21,Paper,Bold,Left,Show?114:Card-105);
        if(Show)
        {
            const int Amount=FMath::Min(Pool.Spare,Weapon.Magazine);
            Text(FString::FromInt(Pool.Spare),U+163,757,21,Sea,Tall,Right,33);
            Action(NightKeys::BagAmmo,K+Pool.Variant*Hammer,FString::Printf(TEXT("Drop %d"),Amount),
                U+172,741,Card-196,Sea);
        }
        else Text(FString::FromInt(Pool.Spare),U+Card-30,757,27,Sea,Tall,Right);
    }
    const double A=Panel+26,B=X-44;
    Cut(Panel,Y,X-Panel-18,544,Tint(Night,.97),12,14);
    if(Who.SupplyAt(Preview))
    {
        const bool Bottle=Who.SupplyAt(Preview)>0;
        Text(FString::Printf(TEXT("SLOT %d"),Preview+1),A,143,18,Sea,Bold);
        Text(Bottle?TEXT("NECTAR"):TEXT("FRUIT"),A,193,44,Paper,Tall);
        Text(Bottle?FString::Printf(TEXT("+%d HP after %.2f seconds"),Who.NectarGain,NightRules::HealSeconds):
            FString::Printf(TEXT("+%d health or shield instantly per fruit"),FNightFruit::Gain),A,242,23,Paper,Bold);
        Text(TEXT("RECOVERY IF USED NOW"),A,303,17,Soft,Bold);
        const int Stack=Who.StackAt(Preview);
        for(int J=0;J<FMath::Abs(Who.SupplyAt(Preview));++J)
        {
            const auto Fruit=Bottle?FNightFruit{}:FNightFruit::FromToken(Who.FruitBag[Who.FruitStart(Stack)+J]);
            const int Before=Fruit.Blue?Who.Shield:Who.Health;
            const int After=FMath::Min(100,Before+(Bottle?Who.NectarGain:FNightFruit::Gain));
            const C Accent=Fruit.Blue?Sea:Lime;
            const double Line=351+J*92;
            Sign(Bottle?Heal:Fruit.Blue?Shield:Heart,A+14,Line,24,Accent);
            Text(Bottle?TEXT("Nectar"):Fruit.Name(),A+40,Line,21,Paper,Bold,Left,300);
            Text(FString::Printf(TEXT("%d  →  %d   (+%d %s)"),Before,After,After-Before,
                Fruit.Blue?TEXT("shield"):TEXT("HP")),B,Line,20,Accent,Bold,Right,259);
            Box(A,Line+25,B-A,9,Tint(Soft,.23),3);
            if(After>0)Box(A,Line+25,(B-A)*After/100.,9,Accent,3);
            if(Before>0)Box(A,Line+25,(B-A)*Before/100.,9,Tint(Night,.56),3);
        }
        Text(TEXT("G   Quick use"),A,543,22,Sea,Bold);
        Text(TEXT("First heal in slot order, then shield fruit at full health."),A,586,19,Soft,Normal,Left,B-A);
        return;
    }
    if(Preview==Hammer)
    {
        HammerGlyph(*this,Panel+139,230,148.);
        Text(TEXT("ALWAYS CARRIED"),Panel+261,167,17,Sea);
        Text(TEXT("TIDEBREAKER"),Panel+261,212,45,Paper,Tall);
        Text(TEXT("Melee hammer"),Panel+261,258,23,Soft);
        Text(TEXT("Break through walls or strike an opponent at close range."),A,351,21,Paper,Normal,Left,B-A);
        return;
    }

    const auto& Bag=*Who.AtKey(Preview);
    const int Model=Bag.Variant;
    const auto& Arm=NightRules::Gun(Bag.Type,Model);
    const C Rank=Hue(NightRules::TierColor(Bag.Tier));
    Fade(A,119,261,117,Tint(Rank,.13),Tint(Rank,0.),true);
    Pic(NightRules::WeaponIcon(Bag.Type,Bag.Tier,Model),A+5,123,250,109);
    const double Title=A+283;
    Text(FString(NightRules::Rarity(Bag.Tier)).ToUpper()+(Arm.Repeating?TEXT("   /   AUTO"):
         Arm.Magazine==1?TEXT("   /   SINGLE SHOT"):TEXT("   /   SEMI-AUTO")),Title,135,17,Rank,Bold,Left,B-Title);
    Text(FString(Arm.Name).ToUpper(),Title,178,46,Paper,Tall,Left,B-Title);
    Text(Arm.Role,Title,219,23,Paper,Bold,Left,B-Title);
    const auto Lines=Wrap(Arm.Tip,21,Normal,B-A,2);
    for(int I=0;I<Lines.Num();++I)Text(Lines[I],A,261+I*25,21,Paper,Normal,Left,B-A);

    // Compare the current tier against both peers at that very same tier.
    // Each track starts at zero. Long means more, including time and kick.
    constexpr int Count=NightRules::Variants;
    FNightGun Guns[Count];
    const double Col=(B-A-190.)/Count;
    Text(FString(NightRules::Rarity(Bag.Tier)).ToUpper()+TEXT("  /  ")+FString(Arm.Class).ToUpper(),
        A,331,17,Soft,Bold,Left,180);
    for(int J=0;J<Count;++J)
    {
        Guns[J]=NightRules::RankedGun(Bag.Type,Bag.Tier,J);
        const double At=A+190.+Col*J;
        if(J==Model)Box(At+3.,309.,Col-6.,311.,Tint(Lime,.086),8);
        Text(Guns[J].Name,At+Col*.5,331,20,J==Model?Lime:Paper,Bold,Center,Col-12.);
    }
    Rect(A,353,B-A,1,Tint(Paper,.18));
    auto Row=[&](int Index,const TCHAR* Name,auto Read,auto Format)
    {
        const double V=374.+38.*Index;
        Text(Name,A,V+2,18,Soft,Bold,Left,183);
        float Max=0.f;
        for(const auto& G:Guns)Max=FMath::Max(Max,float(Read(G)));
        for(int J=0;J<Count;++J)
        {
            const auto& G=Guns[J];
            const double Mid=A+190.+Col*(J+.5);
            const float Value=Read(G);
            const C Tone=J==Model?Lime:Soft;
            Text(Format(Value),Mid,V-2,18,J==Model?Lime:Paper,Bold,Center,Col-12.);
            if(Max>0 && Value>0)
            {
                Rect(Mid-48,V+12,96,3,Tint(Paper,.15));
                Rect(Mid-48,V+12,96.*Value/Max,3,Tone);
            }
        }
    };
    Row(0,Arm.Pellets>1?TEXT("Damage (all pellets)"):TEXT("Damage per shot"),[](const auto& G){return G.Damage*G.Pellets;},
        [](float N){return FString::Printf(TEXT("%.1f"),N);});
    Row(1,TEXT("Full damage to"),[](const auto& G){return G.Falloff*.01f;},
        [](float N){return FString::Printf(TEXT("%.1f m"),N);});
    Row(2,TEXT("Shot interval"),[](const auto& G){return G.Magazine==1?0.f:G.Interval;},
        [](float N){return N>0?FString::Printf(TEXT("%.0f ms"),N*1000.f):FString(TEXT("Reload"));});
    Row(3,TEXT("Magazine"),[](const auto& G){return G.Magazine;},
        [](float N){return FString::FromInt(int(N));});
    Row(4,TEXT("Reload"),[](const auto& G){return G.Reload;},
        [](float N){return FString::Printf(TEXT("%.2f s"),N);});
    Row(5,TEXT("Base spread"),[](const auto& G){return G.Spread;},
        [](float N){return FString::Printf(TEXT("%.2f°"),N);});
    Row(6,TEXT("Base kick"),[](const auto& G){return G.Kick;},
        [](float N){return FString::Printf(TEXT("%.2f"),N);});
}
}
