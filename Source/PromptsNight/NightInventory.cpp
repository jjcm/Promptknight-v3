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
    constexpr double Y=97.,Pitch=92.,RightX=808.;
    const double X=P.BagDetails?110.:230.,W=P.BagDetails?680.:1140.,End=1600.-X;
    const double Edge=X+W;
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
    Text(TEXT("INVENTORY"),X+2,46,58,Paper,Tall,Left,0,3);
    Text(TEXT("Up / Down   Browse     Enter   Use"),End-598,42,18,Paper,Bold,Left,412,2);
    Text(TEXT("Drag or Left / Right   Move     1–5   Use"),End-598,68,17,Sea,Bold,Left,420,2);
    Tap(TEXT("bagdetails"),End-222,32,222,46);
    Box(End-222,32,222,46,Tint(Sea,.22),6);
    Text(P.BagDetails?TEXT("I    Hide details"):TEXT("I    Details"),End-111,55,19,Sea,Bold,Center,210);

    Sign(Heart,X+320,52,27,Lime);
    Text(FString::FromInt(Who.Health),X+344,52,27,Paper,Tall,Left,70,2);
    Sign(Shield,X+426,52,27,Sea);
    Text(FString::FromInt(Who.Shield),X+450,52,27,Paper,Tall,Left,70,2);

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
                const int Start=2*(Who.StackAt(I)%2);
                Text(Bottle?TEXT("NECTAR"):TEXT("FRUIT"),X+64,V+28,23,Bottle?Lime:Sea,Tall);
                Text(FString::Printf(TEXT("%d / 2"),FMath::Abs(Stack)),X+64,V+57,18,Soft,Bold);
                for(int J=0;J<(Bottle?1:-Stack);++J)
                {
                    const double Line=V+(Stack==-2?22.+J*40.:42.);
                    const int Token=Bottle?0:Who.FruitBag[Start+J];
                    const auto Fruit=Bottle?FNightFruit{}:FNightFruit::FromToken(Token);
                    const C Accent=Fruit.Blue?Sea:Lime;
                    Sign(Bottle?Heal:Fruit.Blue?Shield:Heart,X+172,Line,24,Accent);
                    Text(Bottle?FString(TEXT("2.05 s")):Fruit.Name(),X+196,Line,19,Paper,Bold,Left,W-518);
                    const int Gain=FMath::Min(Bottle?55:FNightFruit::Gain,100-(Fruit.Blue?Who.Shield:Who.Health));
                    Text(FString::Printf(TEXT("+%d %s"),Gain,Fruit.Blue?TEXT("shield"):TEXT("HP")),
                        Edge-204,Line,17,Accent,Bold,Right,105);
                    if(!Dragging)
                    {
                        Action(Bottle?NightKeys::Restore:NightKeys::EatFruit,Token,Bottle?TEXT("Drink"):TEXT("Eat"),
                            Edge-189,Line-16,83,Accent,Gain>0);
                        Action(NightKeys::DropSupply,Token,TEXT("Drop"),Edge-98,Line-16,82,Sun);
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
            if(!Dragging)
            {
                const int Selection=Kind+Model*NightRules::Ammo;

                Action(NightKeys::BagGun,Selection,TEXT("Drop gun"),Edge-151,V+7,134,Sun);
                Tap(FString::Printf(TEXT("inspect.%d"),Selection),Edge-151,V+44,134,33);
                Box(Edge-151,V+44,134,33,Tint(Sea,.15),6);
                Text(P.BagDetails && Focus?TEXT("Hide"):TEXT("Details"),Edge-84,V+60,17,Sea,Bold,Center);
            }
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

    Text(TEXT("AMMO"),X+2,682,33,Paper,Tall);
    if(P.Time()<P.ToastEnd && !P.Message.IsEmpty())Text(P.Message,X+150,682,18,Sun,Bold,Left,500);
    Text(Who.HealAt>=0?TEXT("Drinking Nectar…"):Quick<0?TEXT("G   No quick heal available"):
        Quick==0?TEXT("G   Quick use   /   Nectar"):FString::Printf(TEXT("G   Quick use   /   %s"),FNightFruit::FromToken(Quick).Name()),
        End-4,682,19,Sea,Bold,Right,440);
    const double Card=(End-X+12.)/Hammer;
    for(int K=0;K<Who.Gear.Num();++K)
    {
        const auto& Pool=Who.Gear[K];
        const auto& Weapon=NightRules::Gun(K,Pool.Variant);
        const double U=X+K*Card;
        Cut(U,712,Card-12,126,Tint(Night,.95),9,9);
        Text(Weapon.Class,U+18,746,21,Paper,Bold,Left,Card-105);
        Text(FString::FromInt(Pool.Spare),U+Card-30,746,27,Sea,Tall,Right);
        const int Amount=FMath::Min(Pool.Spare,Weapon.Magazine);
        Action(NightKeys::BagAmmo,K+Pool.Variant*Hammer,FString::Printf(TEXT("Drop %d"),Amount),
            U+17,784,Card-46,Sea,Amount>0);
    }
    if(!P.BagDetails)return;
    const double A=RightX+30,B=End-30;
    Cut(RightX,Y,End-RightX,544,Tint(Night,.97),12,14);
    if(Who.SupplyAt(Preview))
    {
        const bool Bottle=Who.SupplyAt(Preview)>0;
        Text(Bottle?TEXT("NECTAR"):TEXT("FRUIT"),A,164,44,Paper,Tall);
        Text(Bottle?TEXT("55 health per bottle   /   2.05 seconds"):TEXT("25 health or shield per fruit   /   Instant"),A,224,23,Sea,Bold);
        Text(TEXT("G   Quick use"),A,334,29,Paper,Tall);
        Text(TEXT("Move your preferred heal to an earlier slot."),A,385,21,Paper);
        Text(TEXT("At full health, quick use looks for shield fruit."),A,422,21,Paper);
        Text(TEXT("Use the row buttons to choose an individual item."),A,489,20,Soft);
        return;
    }
    if(Preview==Hammer)
    {
        HammerGlyph(*this,RightX+139,230,148.);
        Text(TEXT("ALWAYS CARRIED"),RightX+261,167,17,Sea);
        Text(TEXT("TIDEBREAKER"),RightX+261,212,45,Paper,Tall);
        Text(TEXT("Melee hammer"),RightX+261,258,23,Soft);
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
