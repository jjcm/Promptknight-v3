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
    constexpr double X=110.,Y=97.,W=680.,Pitch=92.,RightX=808.,End=1490.;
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
        else if(const auto* HoverGun=Who.AtKey(I))P.BagHover=HoverGun->Type+Hammer*HoverGun->Variant;
    }
    const bool Dragging=P.DragRow!=INDEX_NONE && Who.ModelAt(P.DragRow)==P.DragWeapon;
    const int Preview=Dragging?P.DragRow:P.BagPreview(Who);
    int Destination=INDEX_NONE;

    Rect(L,Y0,R-L,Y1-Y0,Tint(Night,.43));
    Text(TEXT("INVENTORY"),X+2,46,58,Paper,Tall,Left,0,3);
    Text(TEXT("Up / Down   Compare     Enter   Equip"),RightX+2,42,18,Paper,Bold,Left,412,2);
    Text(TEXT("Drag or Left / Right   Move     1–5   Draw"),RightX+2,68,17,Sea,Bold,Left,420,2);
    Tap(TEXT("bagdetails"),End-222,32,222,46);
    Box(End-222,32,222,46,Tint(Sea,.22),6);
    Text(P.BagDetails?TEXT("I    Show ammo"):TEXT("I    Weapon details"),End-111,55,19,Sea,Bold,Center,210);

    Sign(Heart,X+320,52,27,Lime);
    Text(FString::FromInt(Who.Health),X+344,52,27,Paper,Tall,Left,70,2);
    Sign(Shield,X+426,52,27,Sea);
    Text(FString::FromInt(Who.Shield),X+450,52,27,Paper,Tall,Left,70,2);

    const bool Ready=Who.Armed() && !Who.HandsBusy() && !Who.Staged && Who.SwapAt<0 && Who.HealAt<0;
    auto Action=[&](int Command,int Value,const FString& Caption,double U,double V,double Width,C Color,bool Enabled=true)
    {
        const FString Id=FString::Printf(TEXT("bag.%d.%d"),Command,Value);
        const bool Active=Ready && Enabled;
        if(Active)Tap(Id,U,V,Width,33);
        const bool Over=Active && M.X>=U && M.X<U+Width && M.Y>=V && M.Y<V+33;
        Box(U,V,Width,33,Over?Color:Tint(Color,Active?.15:.05),6);
        Text(Caption,U+Width*.5,V+16,17,Over?Night:Active?Color:Tint(Soft,.65),Bold,Center,Width-9);
    };
    int FruitLeft=Who.FruitBag.Num();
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
                const C Accent=Stack>0?Lime:Sea;
                Text(Stack>0?TEXT("NECTAR"):TEXT("FRUIT"),X+206,V+28,28,Accent,Tall);
                if(Stack>0)
                {
                    Sign(Heal,X+124,V+42,36,Lime);
                    Text(TEXT("6   Drink"),X+206,V+57,18,Paper);
                }
                else
                {
                    // Low rows contain the tail of the auto-packed fruit list.
                    FruitLeft+=Stack;
                    for(int J=0;J<-Stack;++J)
                    {
                        const bool ForShield=FNightFruit::FromToken(Who.FruitBag[FruitLeft+J]).Blue;
                        Sign(ForShield?Shield:Heart,X+124+(2*J+Stack+1)*19,V+42,29,ForShield?Sea:Lime);
                    }
                    Text(Stack==-1?FString::Printf(TEXT("%d   Eat"),7+FruitLeft)
                        :FString::Printf(TEXT("%d / %d   Eat"),7+FruitLeft,8+FruitLeft),X+206,V+57,18,Paper);
                }
                Text(FString::Printf(TEXT("%d / 2"),FMath::Abs(Stack)),X+W-28,V+42,22,Accent,Bold,Right);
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
            Text(FString::Printf(TEXT("%d / %d"),Slot->Loaded,Spare),X+510,V+(I==Current?54:42),
                19,Slot->Loaded?Paper:Red,Bold,Right,96);
            if(Focus && !Dragging)
            {
                const int Selection=Kind+Model*NightRules::Ammo;

                Action(NightKeys::BagGun,Selection,TEXT("Drop gun"),X+529,V+7,134,Sun);
                Tap(TEXT("bagdetails"),X+529,V+44,134,33);
                Box(X+529,V+44,134,33,Tint(Sea,.15),6);
                Text(P.BagDetails?TEXT("Ammo"):TEXT("Details"),X+596,V+60,17,Sea,Bold,Center);
            }
        }
        if(I==Current)Text(TEXT("EQUIPPED"),X+510,V+25,16,Lime,Bold,Right);
        Text(Tool?FString(TEXT("TIDEBREAKER")):FString(NightRules::Gun(Kind,Model).Name).ToUpper(),
            X+206,V+28,29,Rank,Tall,Left,183);
        Text(Tool?TEXT("Melee hammer"):NightRules::Gun(Kind,Model).Role,X+206,V+57,18,Paper,Normal,Left,207);
    }

    if(Dragging && Destination!=INDEX_NONE)
    {
        const auto& Held=*Who.AtKey(P.DragRow);
        const double At=Y+Pitch*Destination;
        const bool Swap=Has(Destination) || Who.SupplyAt(Destination)!=0;
        Box(X+524,At+19,143,46,Sea,8);
        Text(Swap?FString::Printf(TEXT("Swap %d / %d"),P.DragRow+1,Destination+1)
                 :FString::Printf(TEXT("Move %d to %d"),P.DragRow+1,Destination+1),
            X+595,At+42,19,Night,Bold,Center,136);
        // Float the carried icon above the pointer without covering the destination.
        const double U=FMath::Clamp(M.X-65.,X,X+W-140.);
        Box(U,M.Y-76,138,67,Tint(Night,.97),8);
        Pic(NightRules::WeaponIcon(Held.Type,Held.Tier,Held.Variant),U+7,M.Y-70,124,55);
    }

    const double A=RightX+30,B=End-30;
    Cut(RightX,Y,End-RightX,544,Tint(Night,.97),12,14);
    Text(TEXT("SUPPLIES"),X+2,674,33,Paper,Tall,Left,0,2);
    Text(FString::Printf(TEXT("Fruit   %d / %d"),Who.FruitBag.Num(),FNightFruit::Capacity),
        X+168,676,19,Paper,Bold,Left,130,2);
    if(P.Time()<P.ToastEnd && !P.Message.IsEmpty())
        Text(P.Message,X+310,676,18,Sun,Bold,Left,362,2);
    else if(!Ready)
        Text(Who.HealAt>=0?TEXT("Drinking Nectar…"):TEXT("Actions unavailable"),X+310,676,18,Sun,Bold,Left,362,2);
    else if(Who.FreeKey()==INDEX_NONE)
        Text(TEXT("All five slots in use"),X+310,676,18,Sun,Bold,Left,362,2);
    else if(Who.FruitBag.Num()<FNightFruit::Capacity)
        Text(TEXT("Press B near a plant to pack fruit"),X+310,676,18,Paper,Normal,Left,362,2);
    if(P.BagDetails && Preview!=Hammer)
        Text(TEXT("Same rarity  ·  Longer bars mean higher values"),End-5,676,19,Paper,Normal,Right,End-RightX,2);

    // Nectar is a stack. Each fruit retains its variety and effect, even
    // when two fruit of the same variety restore different meters.
    constexpr double Gap=12.,Card=(End-X-Gap*FNightFruit::Capacity)/(1+FNightFruit::Capacity);
    for(int I=0;I<=FNightFruit::Capacity;++I)
    {
        const double U=X+I*(Card+Gap);
        const bool Bottle=I==0,Have=Bottle?Who.Tonics>0:Who.FruitBag.IsValidIndex(I-1);
        Cut(U,706,Card,146,Tint(Night,Have?.95:.79),8,10);
        if(!Have && !Bottle)
        {
            Sign(Plus,U+Card*.5,752,25,Soft);
            Text(TEXT("No fruit"),U+Card*.5,798,19,Soft,Bold,Center);
            continue;
        }
        const int Token=Bottle?0:Who.FruitBag[I-1];
        const auto Fruit=Bottle?FNightFruit{}:FNightFruit::FromToken(Token);
        const C HueLabel=Fruit.Blue?Sea:Lime;
        Sign(Bottle?Heal:Fruit.Blue?Shield:Heart,U+33,739,27,HueLabel);
        Text(Bottle?TEXT("NECTAR"):Fruit.Name(),U+59,739,26,Paper,Tall,Left,Card-79);
        if(Bottle)Text(FString::Printf(TEXT("%d / 3"),Who.Tonics),U+Card-21,739,19,HueLabel,Bold,Right);
        const int Gain=FMath::Min(Bottle?55:FNightFruit::Gain,100-(Fruit.Blue?Who.Shield:Who.Health));
        const TCHAR* Meter=Fruit.Blue?TEXT("shield"):TEXT("health");
        const FString Detail=!Have?FString(TEXT("No bottles")):Gain>0?FString::Printf(TEXT("+%d %s"),Gain,Meter):
            FString::Printf(TEXT("Full %s"),Meter);
        Text(Detail,U+21,774,18,HueLabel);
        const double Width=(Card-50)*.5;
        const FString Use=FString::Printf(TEXT("%d   %s"),6+I,Bottle?TEXT("Drink"):TEXT("Eat"));
        Action(Bottle?NightKeys::Restore:NightKeys::EatFruit,Token,Use,U+20,801,Width,HueLabel,Have && Gain>0);
        Action(NightKeys::DropSupply,Token,TEXT("Drop"),U+30+Width,801,Width,Sun,Have);
    }

    if(!P.BagDetails)
    {
        Text(TEXT("AMMO"),A,143,36,Paper,Tall);
        Text(TEXT("Shared by weapons of the same class"),A,180,18,Soft);
        Text(TEXT("CLASS"),A,225,16,Sea,Bold);
        Text(TEXT("RESERVE"),A+240,225,16,Sea,Bold,Right);
        Text(TEXT("AUTO LIMIT"),A+390,225,16,Sea,Bold,Right);
        Text(TEXT("SHARE"),B-78,225,16,Sea,Bold,Center);
        for(int K=0;K<Who.Gear.Num();++K)
        {
            const auto& Pool=Who.Gear[K];
            const auto& Weapon=NightRules::Gun(K,Pool.Variant);
            const double Top=243+65*K;
            Rect(A,Top,B-A,1,Tint(Paper,.13));
            Text(Weapon.Class,A,Top+31,22,Paper,Bold);
            Text(FString::FromInt(Pool.Spare),A+240,Top+31,24,Paper,Bold,Right);
            const int Amount=FMath::Min(Pool.Spare,Weapon.Magazine);
            const int Room=Who.AmmoRoom(K,true);
            Text(Room?FString::FromInt(Pool.Spare+Room):FString(TEXT("Paused")),
                A+390,Top+31,20,Room?Soft:Sun,Bold,Right);
            Action(NightKeys::BagAmmo,K+Pool.Variant*Hammer,
                FString::Printf(TEXT("Drop %d"),Amount),B-156,Top+15,156,Sea,Amount>0);
        }
        Text(TEXT("Press E near ammo to take more than the auto limit."),A,600,18,Soft,Normal,Left,B-A);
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
