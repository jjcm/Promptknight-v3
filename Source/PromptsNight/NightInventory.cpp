#include "NightCanvas.h"
#include "NightFighter.h"
#include "NightPilot.h"
#include "Wardrobe.h"

namespace Ink
{
void FUI::Inventory(const ANightFighter& Who)
{
    // The mouse is in the same 1600 x 900 space as the rack. Hovering only
    // changes the preview. No slot selection or gameplay input leaves the HUD.
    constexpr double X=188.,Y=169.,W=524.,Pitch=92.,RightX=730.,End=1412.;
    constexpr int Hammer=NightRules::Ammo;
    const auto Has=[&](int I){return Who.Gear.IsValidIndex(I) && Who.Gear[I].Equipped;};
    const int Current=Who.UsingTool() || !Has(Who.Gun)?Hammer:Who.Gun;
    int Preview=Current;
    for(int I=0;I<=Hammer;++I)
    {
        const double V=Y+Pitch*I;
        if((I==Hammer || Has(I)) && M.X>=X && M.X<X+W && M.Y>=V-4. && M.Y<V+Pitch-4.)Preview=I;
    }

    Rect(L,Y0,R-L,Y1-Y0,Tint(Night,.43));
    Text(TEXT("INVENTORY"),X+2,118,58,Paper,Tall,Left,0,3);
    Text(TEXT("Hover a weapon to inspect it"),X+W+19,125,21,Paper,Bold,Left,368,2);
    Text(TEXT("Release"),End-151,125,19,Paper,Bold,Right,0,2);
    Key(TEXT("Tab"),End-113,124,52,32);
    Text(TEXT("to close"),End-75,125,19,Paper,Bold,Left,0,2);

    for(int I=0;I<=Hammer;++I)
    {
        const bool Tool=I==Hammer,Have=Tool || Has(I),Focus=I==Preview;
        const double V=Y+Pitch*I;
        const auto* Slot=!Tool && Have?&Who.Gear[I]:nullptr;
        const int Tier=Slot?Slot->Tier:0,Model=Slot?Slot->Variant:0;
        const C Rank=Tool?Sea:Hue(NightRules::TierColor(Tier));
        if(Focus)Cut(X-3,V-3,W+6,90,Lime,9,11);
        Cut(X,V,W,84,Focus?Hue(0x283565):Tint(Night,Have?.94:.68),9,9);
        if(I==Current)Key(Tool?FString(TEXT("F")):FString::FromInt(I+1),X+33,V+42,31,31);
        else Text(Tool?FString(TEXT("F")):FString::FromInt(I+1),X+33,V+42,20,Have?Paper:Soft,Bold,Center);
        if(Tool)HammerGlyph(*this,X+124,V+41,54.);
        else Pic(NightRules::WeaponIcon(I,Tier,Model),X+62,V+11,124,55,Have?C::White:Tint(Soft,.27));
        if(!Have)
        {
            Text(NightRules::Gun(I).Class,X+206,V+42,22,Soft);
            Text(TEXT("Empty"),X+W-28,V+42,18,Soft,Normal,Right);
            continue;
        }
        if(Slot)
        {
            for(int K=0;K<=NightRules::MaxTier;++K)
                Cut(X+73+K*21,V+69,18,4,K<=Tier?Rank:Tint(Rank,.23),1,1);
            Text(FString::Printf(TEXT("%d / %d"),Slot->Loaded,Slot->Spare),X+W-26,V+54,
                19,Slot->Loaded?Paper:Red,Bold,Right,106);
        }
        if(I==Current)Text(TEXT("EQUIPPED"),X+W-26,V+25,16,Lime,Bold,Right);
        Text(Tool?FString(TEXT("TIDEBREAKER")):FString(NightRules::Gun(I,Model).Name).ToUpper(),
            X+206,V+28,29,Rank,Tall,Left,183);
        Text(Tool?TEXT("Melee hammer"):NightRules::Gun(I,Model).Role,X+206,V+57,18,Paper,Normal,Left,207);
    }

    const double A=RightX+30,B=End-30;
    Cut(RightX,Y,End-RightX,544,Tint(Night,.97),12,14);
    Sign(Heart,X+19,762,27,Lime);
    Text(FString::FromInt(Who.Health),X+43,762,27,Paper,Tall,Left,70,2);
    Sign(Shield,X+125,762,27,Sea);
    Text(FString::FromInt(Who.Shield),X+149,762,27,Paper,Tall,Left,70,2);
    Sign(Heal,X+231,762,27,Lime);
    Text(FString::FromInt(Who.Tonics),X+255,762,27,Paper,Tall,Left,70,2);
    if(Preview==Hammer)
    {
        HammerGlyph(*this,RightX+139,302,148.);
        Text(TEXT("ALWAYS CARRIED"),RightX+261,239,17,Sea);
        Text(TEXT("TIDEBREAKER"),RightX+261,284,45,Paper,Tall);
        Text(TEXT("Melee hammer"),RightX+261,330,23,Soft);
        Text(TEXT("Break through walls or strike an opponent at close range."),A,423,21,Paper,Normal,Left,B-A);
        Rect(A,464,B-A,1,Tint(Paper,.18));
        Key(TEXT("F"),A+39,504,74,35);
        Text(TEXT("Equip or put away the hammer"),A+99,504,21,Paper);
        Key(TEXT("V"),A+39,561,74,35);
        Text(TEXT("Quick strike with your gun out"),A+99,561,21,Paper);
        Key(TEXT("LMB"),A+39,618,74,35);
        Text(TEXT("Hold to keep swinging"),A+99,618,21,Paper);
        Text(FString::Printf(TEXT("%.2f s per swing    ·    %d damage to walls"),FNightSwing::Seconds,
            NightRules::HammerWallDamage),A,676,19,Sea);
        return;
    }

    const auto& Bag=Who.Gear[Preview];
    const int Model=Bag.Variant;
    const auto& Arm=NightRules::Gun(Preview,Model);
    const C Rank=Hue(NightRules::TierColor(Bag.Tier));
    Fade(A,191,261,117,Tint(Rank,.13),Tint(Rank,0.),true);
    Pic(NightRules::WeaponIcon(Preview,Bag.Tier,Model),A+5,195,250,109);
    const double Title=A+283;
    Text(FString(NightRules::Rarity(Bag.Tier)).ToUpper()+(Arm.Repeating?TEXT("   /   AUTO"):
         Arm.Magazine==1?TEXT("   /   SINGLE SHOT"):TEXT("   /   SEMI-AUTO")),Title,207,17,Rank,Bold,Left,B-Title);
    Text(FString(Arm.Name).ToUpper(),Title,250,46,Paper,Tall,Left,B-Title);
    Text(Arm.Role,Title,291,23,Paper,Bold,Left,B-Title);
    const auto Lines=Wrap(Arm.Tip,21,Normal,B-A,2);
    for(int I=0;I<Lines.Num();++I)Text(Lines[I],A,333+I*25,21,Paper,Normal,Left,B-A);

    // Compare the current tier against both peers at that very same tier.
    // Each track starts at zero. Long means more, including time and kick.
    constexpr int Count=NightRules::Variants;
    FNightGun Guns[Count];
    const double Col=(B-A-190.)/Count;
    Text(FString(NightRules::Rarity(Bag.Tier)).ToUpper()+TEXT("  /  ")+FString(Arm.Class).ToUpper(),
        A,403,17,Soft,Bold,Left,180);
    for(int J=0;J<Count;++J)
    {
        Guns[J]=NightRules::RankedGun(Preview,Bag.Tier,J);
        const double At=A+190.+Col*J;
        if(J==Model)Box(At+3.,381.,Col-6.,311.,Tint(Lime,.086),8);
        Text(Guns[J].Name,At+Col*.5,403,20,J==Model?Lime:Paper,Bold,Center,Col-12.);
    }
    Rect(A,425,B-A,1,Tint(Paper,.18));
    auto Row=[&](int Index,const TCHAR* Name,auto Read,auto Format)
    {
        const double V=446.+38.*Index;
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
    Text(TEXT("Compared at the same rarity. Longer bars mean higher values."),
        RightX+6,762,19,Paper,Normal,Left,End-RightX,2);
}
}
