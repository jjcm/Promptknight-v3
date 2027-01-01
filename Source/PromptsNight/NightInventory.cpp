#include "NightCanvas.h"
#include "NightFruitArt.h"
#include "Engine/Texture2D.h"
#include "NightHunt.h"
#include "NightFighter.h"
#include "NightPilot.h"
#include "NightOrchard.h"
#include "Wardrobe.h"

namespace Ink
{
// Both views mark the item in hand, independently of which row is being
// inspected. A weapon's rarity edge expands to one outline when equipped.
C FUI::SlotFrame(double X,double Y,double W,double Height,C Fill,bool InHand,const FNightSlot* Gun)
{
    constexpr double Edge=3.;
    const C Accent=Gun?Hue(NightRules::TierColor(Gun->Tier)):Paper;
    if(InHand)Cut(X-Edge,Y-Edge,W+2*Edge,Height+2*Edge,Accent,7,9);
    else if(Gun)
    {
        Cut(X,Y,W,Height,Accent,7,7);
        Height-=Edge;
    }
    Cut(X,Y,W,Height,Fill,7,7);
    return Accent;
}

// Side profiles of SupplyArt::Cartridges. Keep bands and silhouette
// distinct even where the metal highlights merge at hotbar scale.
void FUI::AmmoGlyph(int Family,double X,double Y,double Size)
{
    // Anchor the drawing to the pixel grid so the same ammo looks the
    // same in every slot, even when the HUD is scaled between pixels.
    const Point Origin=Map({X,Y});
    X+=(FMath::RoundToDouble(Origin.X)-Origin.X)/S;
    Y+=(FMath::RoundToDouble(Origin.Y)-Origin.Y)/S;
    const double Unit=Size/36.,Pixel=1./(S*Unit);
    const C Brass=Hue(0xefaa43),Bright=Hue(0xffdf81),Copper=Hue(0xef7845),Nickel=Hue(0xd6ebff);
    auto Block=[&](double U,double V,double Width,double Height,C Tone)
    {
        Rect(X+U*Unit,Y+V*Unit,Width*Unit,Height*Unit,Tone);
    };
    auto Tip=[&](double U,double V,double Width,double Height,C Tone)
    {
        Tri({X+U*Unit,Y+V*Unit},{X+(U-Width*.5)*Unit,Y+(V+Height)*Unit},
            {X+(U+Width*.5)*Unit,Y+(V+Height)*Unit},Tone,Tone,Tone);
    };
    switch(Family)
    {
    case NightRules::Pistol:
        for(int J=0;J<4;++J)
        {
            const double U=(J%2)*13-15+(J<2?5:0),V=J<2?-15:-8;
            Box(X+U*Unit,Y+V*Unit,10*Unit,16*Unit,Copper,5*Unit);
            Block(U,V+7,10,14,Brass);
            Block(U,V+7,3,14,Bright);
            Block(U,V+20,10,2,Bright);
        }
        Block(-16,3,26,6,Hue(0x627dff));
        break;
    case NightRules::SMG:
        Block(-17,0,34,14,Hue(0x1dcfca));
        for(int J=0;J<4;++J)
        {
            const double U=J*8-15,V=J%2?-11:-14;
            Block(U,V+5,6,-V-4,Nickel);
            Tip(U+3,V-2,6,7,Bright);
            Block(U+1,4,4,7,Night);
        }
        break;
    case NightRules::Rifle:case NightRules::Sniper:
    {
        const bool Long=Family==NightRules::Sniper;
        const double Pitch=FMath::Clamp(8.+Pixel,10.,12.);
        for(int J=0;J<(Long?2:3);++J)
        {
            const double U=Long?J*13-6.5:(J-1)*Pitch,V=Long?-18:J==1?-17:-13;
            Tip(U,V,7,11,Copper);
            if(Long)
            {
                Tip(U,V,6,8,Nickel);
                Tip(U,V+1,4,6,Hue(0x202941));
            }
            Block(U-3,V+10,6,4,Bright);
            Block(U-4,V+14,8,16,Brass);
            Block(U-4,V+14,2,16,Bright);
            Block(U-4,V+30,8,2,Long?Nickel:Bright);
        }
        Block(Long?-12:-16,3,Long?24:32,6,Long?Lilac:Hue(0x88bf3e));
        break;
    }
    case NightRules::Shotgun:
    {
        // Preserve a pixel of separation between the red hulls.
        const double Width=FMath::Clamp(11.-Pixel,7.,10.);
        for(int J=0;J<3;++J)
        {
            const double U=(J-1)*11-Width*.5,V=J==1?-15:-12;
            Block(U,V,Width,21,Hue(0xef2843));
            Block(U,V+3,Width,3,Paper);
            Block(U,V+21,Width,7,Brass);
            Block(U,V+26,Width,2,Bright);
        }
        break;
    }
    }
}

// Read-only design preview. Do not imply that held duplicate upgrades
// generate currency or grant a passive effect in a real match.
#if !UE_BUILD_SHIPPING
static void SpecialSlots(FUI& UI,const ANightFighter& Who,double X,double Y)
{
    struct FPin { int Kind,Variant,Tokens; };
    const FPin Pins[]={{NightRules::SMG,2,1},{NightRules::Rifle,0,2}};
    UI.Cut(X,Y,616,65,Tint(Night,.96),9,9);
    for(int J=0;J<2;++J)
    {
        const auto& PinItem=Pins[J];
        const double U=X+23+J*197;
        if(J)UI.Rect(U-11,Y+12,1,41,Tint(Soft,.32));
        const auto* Item=Who.Hunt?nullptr:Who.FindWeapon(PinItem.Kind,PinItem.Variant);
        if(!Item)
        {
            UI.Text(TEXT("Unpinned"),U,Y+32,17,Soft);
            continue;
        }
        UI.Text(NightRules::Gun(Item->Type,Item->Variant).Name,U,Y+19,18,Paper,Bold,Left,172);
        for(int K=0;K<=Item->Tier && K<NightRules::MaxTier;++K)
        {
            const double D=U+8+K*21;
            UI.Quad({D-8,Y+44},{D,Y+36},{D+8,Y+44},{D,Y+52},K<PinItem.Tokens?Sun:Tint(Soft,.32));
        }
    }
    UI.Rect(X+403,Y+12,1,41,Tint(Soft,.32));
    UI.Box(X+421,Y+12,42,42,Tint(Lilac,.16),21);
    UI.Sign(Star,X+442,Y+33,28,Lilac);
    UI.Text(TEXT("MEDALLION"),X+477,Y+20,16,Lilac,Bold);
    UI.Text(Who.Hunt && Who.Hunt->Carrier?Who.Hunt->Carrier->Charm:FString(TEXT("Empty")),X+477,Y+44,17,Soft);
}
#endif

// Draw the same mesh as a dropped fruit. Bake once per variety and HUD so the
// inventory does not need a live scene capture or a parallel catalogue of art.
static UTexture2D* FruitPortrait(ANightHUD& Hud,const FNightFruit& Fruit)
{
    const FString Key=FString::Printf(TEXT("Harvest/%d"),Fruit.Kind());
    if(auto* Cached=Hud.Textures.Find(Key))return Cached->Get();
    Reef::FReefMesh Mesh;
    NightFruitArt::Build(Mesh,Fruit.Region,Fruit.Part());
    if(Mesh.P.IsEmpty())return nullptr;
    constexpr int Size=80;
    const FVector View=FVector(1.,.24,.3).GetSafeNormal();
    const FVector Side=FVector::CrossProduct(FVector::UpVector,View).GetSafeNormal();
    const FVector Up=FVector::CrossProduct(View,Side);
    FBox Bounds(ForceInit);
    for(auto& V:Mesh.P)
    {
        V=FVector(V|Side,-(V|Up),V|View);
        Bounds+=V;
    }
    const auto Span=Bounds.GetSize();
    const double Scale=(Size-5.)/FMath::Max(1.,FMath::Max(Span.X,Span.Y));
    for(auto& V:Mesh.P)V=(V-Bounds.GetCenter())*Scale+FVector(Size*.5,Size*.5,0);
    TArray<float> Depth;
    TArray<FColor> Pixels;
    Depth.Init(-FLT_MAX,Size*Size);
    Pixels.SetNumZeroed(Size*Size);
    for(int J=0;J<Mesh.I.Num();J+=3)
    {
        const int I=Mesh.I[J],K=Mesh.I[J+1],L=Mesh.I[J+2];
        const auto A=Mesh.P[I],B=Mesh.P[K],D=Mesh.P[L];
        const FVector N=((B-A)^(D-A)).GetSafeNormal();
        if(FMath::Abs(N.Z)<.0001)continue;
        const double Light=.56+.68*FMath::Max(0.,(N|FVector(-.4,-.6,.69))*FMath::Sign(N.Z));
        const FVector2D U(B-A),V(D-A);
        const double Area=U^V;
        const int X1=FMath::CeilToInt(FMath::Max3(A.X,B.X,D.X)),Y1=FMath::CeilToInt(FMath::Max3(A.Y,B.Y,D.Y));
        for(int Y=int(FMath::Min3(A.Y,B.Y,D.Y));Y<Y1;++Y)
            for(int X=int(FMath::Min3(A.X,B.X,D.X));X<X1;++X)
            {
                const FVector2D P(X+.5-A.X,Y+.5-A.Y);
                const float S=(P^V)/Area,T=(U^P)/Area,R=1-S-T;
                if(S<0 || T<0 || R<0)continue;
                const int Index=Y*Size+X;
                const float Z=R*A.Z+S*B.Z+T*D.Z;
                if(Z<=Depth[Index])continue;
                Depth[Index]=Z;
                auto Tone=(Mesh.Colors[I]*R+Mesh.Colors[K]*S+Mesh.Colors[L]*T)*float(Light);
                Tone.A=1;
                Pixels[Index]=Tone.ToFColor(true);
            }
    }
    // Keep each fruit legible against the slot at small sizes.
    for(int Y=1;Y<Size-1;++Y)for(int X=1;X<Size-1;++X)
    {
        const int At=Y*Size+X;
        if(Depth[At]!=-FLT_MAX)continue;
        for(int Offset:{1,-1,Size,-Size,Size+1,Size-1,1-Size,-Size-1,2,-2,2*Size,-2*Size})
            if(Depth.IsValidIndex(At+Offset) && Depth[At+Offset]!=-FLT_MAX)
            {
                Pixels[At]=FColor(18,28,48);
                break;
            }
    }
    auto* Image=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8);
    if(!Image)return nullptr;
    auto& Data=Image->GetPlatformData()->Mips[0].BulkData;
    FMemory::Memcpy(Data.Lock(LOCK_READ_WRITE),Pixels.GetData(),Size*Size*sizeof(FColor));
    Data.Unlock();
    Image->SRGB=true;
    Image->AddressX=Image->AddressY=TA_Clamp;
    Image->Filter=TF_Bilinear;
    Image->UpdateResource();
    Hud.Textures.Add(Key,Image);
    return Image;
}

// The compact rack shows the next piece to be used. The open bag can
// show each piece in order, sharing the same cached pickup portraits.
void FUI::SupplyGlyph(const ANightFighter& Who,int Family,int Offset,double X,double Y,double Size)
{
    if(Who.IsShell(Family))Sign(Shield,X,Y,Size,Sea);
    else if(Family>=0 && Family<Who.HealthStack)Sign(Heal,X,Y,Size,Lime);
    else if(const int Token=Who.FruitToken(Family,Offset);Token!=INDEX_NONE)
        Pic(FruitPortrait(H,FNightFruit::FromToken(Token)),X-Size*.5,Y-Size*.5,Size,Size);
}

void FUI::Inventory(const ANightFighter& Who)
{
    bool Special=false;
#if !UE_BUILD_SHIPPING
    Special=FParse::Param(FCommandLine::Get(),TEXT("NightSpecialPreview")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightInventoryVisit"));
#endif
    const double Y=Special?178.:104.;
    const double AmmoY=Y+492.,SummaryY=AmmoY+79.;
    constexpr double Pitch=98.,Panel=58.,X=926.,W=616.,Edge=X+W;
    constexpr int Hammer=NightRules::Ammo;
    const auto Has=[&](int I){return Who.AtKey(I)!=nullptr;};
    const int Current=Who.ActiveRow();
    // Retain the last hovered item in gaps, over ammo and in the comparison pane.
    for(int I=0;I<Hammer;++I)
    {
        const double V=Y+Pitch*I;
        if(M.X>=X && M.X<Edge && M.Y>=V && M.Y<V+87 && Who.ModelAt(I)!=INDEX_NONE)
            P.BagHover=Who.ModelAt(I);
    }
    const bool Dragging=P.DragRow!=INDEX_NONE && Who.ModelAt(P.DragRow)==P.DragWeapon;
    const int Preview=Dragging?P.DragRow:P.BagPreview(Who);
    int Destination=INDEX_NONE;

    Rect(L,Y0,R-L,Y1-Y0,Tint(Night,P.BagDetails?.34:.17));
    Cut(X,28,W,64,Tint(Night,.95),9,10);
    Text(TEXT("INVENTORY"),X+19,60,33,Paper,Tall);
    // A real carrier gets their own charm and its disclosure rule. The
    // prototype salvage pins belong only to the development preview.
    if(!Special && Who.Hunt && Who.Hunt->Carrier)
    {
        const auto& Charm=*Who.Hunt->Carrier;
        Sign(Star,X+199,60,25,Sun);
        Text(Charm.Charm.ToUpper(),X+222,48,20,Sun,Tall,Left,200);
        Text(Charm.Stealth()?TEXT("No ping  ·  Extra circle"):TEXT("Area revealed every 10 s"),
            X+222,71,16,Paper,Normal,Left,209);
    }
    Sign(Heart,Edge-164,60,22,Lime);
    Text(FString::FromInt(Who.Health),Edge-146,60,22,Paper,Bold);
    Sign(Shield,Edge-80,60,22,Sea);
    Text(FString::FromInt(Who.Shield),Edge-62,60,22,Paper,Bold);
#if !UE_BUILD_SHIPPING
    if(Special)SpecialSlots(*this,Who,X,104);
#endif
    const bool Ready=Who.Armed() && !Who.HandsBusy() && !Who.Staged && Who.SwapAt<0 && Who.HealAt<0;
    auto Action=[&](int Command,int Value,const FString& Caption,double U,double V,double Width,C Color,bool Enabled=true)
    {
        const FString Id=FString::Printf(TEXT("bag.%d.%d"),Command,Value);
        const bool Active=Ready && Enabled;
        if(Active && !Dragging)Tap(Id,U,V,Width,35);
        const bool Over=Active && M.X>=U && M.X<U+Width && M.Y>=V && M.Y<V+35;
        Box(U,V,Width,35,Over?Color:Tint(Night,Active?.66:.24),6);
        Text(Caption,U+Width*.5,V+17,18,Over?Night:Active?Paper:Tint(Soft,.75),Bold,Center,Width-9);
    };
    // Use the same capped preview for one item and for each step in a stack.
    auto Recovery=[&](int Before,int Gain,bool IsShield,double LeftX,double RightX,double Line,bool Bar)
    {
        const int After=FMath::Min(100,Before+Gain);
        const C Accent=IsShield?Sea:Lime;
        const FString Change=After>Before?FString::Printf(TEXT("%d → %d   (+%d %s)"),Before,After,After-Before,
            IsShield?TEXT("shield"):TEXT("HP")):FString(IsShield?TEXT("Full shield"):TEXT("Full health"));
        Text(Change,RightX,Line,20,Accent,Bold,Right,235);
        if(Bar)
        {
            const double Span=RightX-LeftX;
            Box(LeftX,Line+27,Span,9,Tint(Soft,.22),3);
            if(After)Box(LeftX,Line+27,Span*After/100.,9,Accent,3);
            if(Before)Box(LeftX,Line+27,Span*Before/100.,9,Tint(Night,.58),3);
        }
        return After;
    };
    const int Quick=Who.QuickToken();
    const bool OnAmmo=M.X>=X && M.X<Edge && M.Y>=AmmoY && M.Y<AmmoY+70;
    for(int I=0;I<Hammer;++I)
    {
        const double V=Y+Pitch*I;
        const auto* Slot=Who.AtKey(I);
        const int Stack=Who.SupplyAt(I);
        const bool Focus=I==Preview,Actions=Focus && !Dragging && !OnAmmo;
        const bool Target=Dragging && !Focus && M.X>=X && M.X<Edge && M.Y>=V && M.Y<V+87;
        if(Ready || Dragging)Tap(FString::Printf(TEXT("rack.%d.%d"),I,Who.ModelAt(I)),X,V,W,87);
        if(Target)Destination=I;
        const C Fill=Target?Hue(0x17435c):Focus?Hue(0x2a3b61):Slot || Stack?Hue(0x131f3b):Tint(Night,.64);
        const C Rank=SlotFrame(X,V,W,87,Fill,I==Current && (Slot || Stack),Slot);
        Text(FString::FromInt(I+1),X+23,V+21,19,Slot || Stack?Paper:Soft,Bold,Center);
        if(Slot)
        {
            const auto& GunInfo=Who.Profile(*Slot);
            Pic(NightRules::WeaponIcon(Slot->Type,Slot->Tier,Slot->Variant),X+39,V+18,113,50);
            Text(FString(GunInfo.Name).ToUpper(),X+164,V+29,27,Rank,Tall,Left,216);
            Text(GunInfo.Role,X+164,V+59,18,Paper,Normal,Left,216);
            // Keep the magazine and its shared reserve fixed when actions appear.
            Text(FString::FromInt(Slot->Loaded),Edge-22,V+26,25,Slot->Loaded?Rank:Red,Bold,Right,65);
            AmmoGlyph(Slot->Type,Edge-73,V+60,22);
            Text(FString::FromInt(Who.Gear[Slot->Type].Spare),Edge-22,V+60,18,Paper,Bold,Right,34);
            if(Actions)Action(NightKeys::BagGun,Who.ModelAt(I),TEXT("Drop gun"),Edge-209,V+26,109,Sun);
        }
        else if(Stack)
        {
            const int Family=Who.StackAt(I);
            const bool Shell=Who.IsShell(Family),Bottle=Stack>0 && !Shell;
            const bool Bounce=Family==Who.BounceStack,ForShield=Family>=Who.ShieldStack;
            const C Accent=Bounce?Lilac:ForShield?Sea:Lime;
            if(Bottle || Shell)SupplyGlyph(Who,Family,0,X+96,V+44,38);
            else
            {
                const double Size=Stack==-3?39.:Stack==-2?49.:61.;
                for(int J=0;J<-Stack;++J)
                {
                    const double Mid=X+96+(Stack==-3?(J-1)*35.:Stack==-2?(J?24.:-24.):0.);
                    SupplyGlyph(Who,Family,J,Mid,V+40,Size);
                }
            }
            Text(Bounce?TEXT("BOUNCEBERRY"):Shell?TEXT("SHELL SHIELD"):Bottle?TEXT("NECTAR"):ForShield?TEXT("SHIELD FRUIT"):TEXT("HEALTH FRUIT"),
                X+164,V+29,26,Accent,Tall,Left,202);
            Text(Bounce?FString(TEXT("Knockback")):Bottle?FString::Printf(TEXT("+%d HP after %.2f s"),Who.NectarGain,NightRules::HealSeconds):
                FString::Printf(TEXT("+%d %s instantly"),Shell?Who.ShellGain:FNightFruit::Gain,ForShield?TEXT("shield"):TEXT("HP")),
                X+164,V+59,18,Paper,Normal,Left,202);
            // The stack is homogeneous. Match Enter and quick-use by taking
            // the first fruit, retaining its exact token for stale-click checks.
            const int Limit=Bounce?FNightFruit::Bunch:Who.PerStack;
            Text(FString::Printf(TEXT("%d/%d"),FMath::Abs(Stack),Limit),Edge-22,V+43,21,Paper,Bold,Right,54);
            if(Actions)
            {
                const int Token=Who.DropToken(I);
                Action(Stack>0?NightKeys::UseRow:NightKeys::EatFruit,Stack>0?I:Token,
                    Bounce?TEXT("Throw"):Shell?TEXT("Apply"):Bottle?TEXT("Drink"):TEXT("Eat"),
                    Edge-241,V+26,80,Accent,Bounce || (ForShield?Who.Shield:Who.Health)<100);
                Action(NightKeys::DropSupply,Token,TEXT("Drop"),Edge-153,V+26,76,Sun);
            }
        }
        else Text(TEXT("Empty slot"),X+164,V+44,19,Soft,Normal);
    }

    if(Dragging && Destination!=INDEX_NONE)
    {
        const auto* Held=Who.AtKey(P.DragRow);
        const double At=Y+Pitch*Destination;
        const bool Swap=Has(Destination) || Who.SupplyAt(Destination)!=0;
        Box(Edge-226,At+23,132,40,Sea,7);
        Text(Swap?FString::Printf(TEXT("Swap with %d"),P.DragRow+1)
                 :FString::Printf(TEXT("Move to %d"),Destination+1),
            Edge-160,At+43,18,Night,Bold,Center,123);
        // The gap between the panels leaves the destination and controls clear.
        const double U=X-154,Top=At+13;
        SlotFrame(U,Top,114,61,Hue(0x152343),true,Held);
        Sign(Next,X-21,At+43,16,Sea);
        if(Held)
        {
            Pic(NightRules::WeaponIcon(Held->Type,Held->Tier,Held->Variant),U+6,Top+4,102,45);
            AmmoGlyph(Held->Type,U+98,Top+47,16);
        }
        else
        {
            const int Family=Who.StackAt(P.DragRow);
            SupplyGlyph(Who,Family,0,U+42,Top+30,44);
            Text(FString::Printf(TEXT("×%d"),Who.StackSize(Family)),U+93,Top+30,18,Paper,Bold,Center);
        }
    }

    // Highlight the inspected weapon's reserve. Never hide its count on hover.
    const auto* Inspect=Who.AtKey(Preview);
    Cut(X,AmmoY,W,70,Tint(Night,.96),8,9);
    for(int K=0;K<Who.Gear.Num();++K)
    {
        const auto& Pool=Who.Gear[K];
        // DropHeld uses the primary model, including magazine upgrades
        // and signature overrides, even when inspecting a second gun.
        const auto Weapon=Who.Profile(Pool);
        const double Mid=X+W*(K+.5)/Hammer;
        const bool Match=Inspect && Inspect->Type==K;
        const C Accent=Match?Hue(NightRules::TierColor(Inspect->Tier)):Soft;
        const bool Offer=OnAmmo && !Dragging && FMath::Abs(M.X-Mid)<W/(2*Hammer) && Pool.Spare>0 && Ready;
        if(Offer)
        {
            const int Amount=FMath::Min(Pool.Spare,Weapon.Magazine);
            Tap(FString::Printf(TEXT("bag.%d.%d"),NightKeys::BagAmmo,K+Pool.Variant*Hammer),Mid-56,AmmoY+4,112,62);
            Box(Mid-56,AmmoY+4,112,62,Hue(0x294766),7);
            Text(FString::Printf(TEXT("Drop %d"),Amount),Mid,AmmoY+19,16,Sea,Bold,Center,104);
        }
        else
        {
            if(Match)Box(Mid-56,AmmoY+4,112,62,Tint(Accent,.16),7);
            Text(Weapon.Class,Mid,AmmoY+19,16,Accent,Bold,Center,108);
        }
        AmmoGlyph(K,Mid-23,AmmoY+46,31);
        Text(FString::FromInt(Pool.Spare),Mid+17,AmmoY+46,21,Pool.Spare?Paper:Soft,Bold,Center,45);
    }
    Cut(X,SummaryY,W,Special?140:213,Tint(Night,.96),10,11);
    if(Inspect)
    {
        const auto Stats=Who.Profile(*Inspect);
        const C Accent=Hue(NightRules::TierColor(Inspect->Tier));
        Text(FString(Stats.Name).ToUpper(),X+23,SummaryY+28,32,Accent,Tall,Left,224);
        Text(FString(NightRules::Rarity(Inspect->Tier))+TEXT("  ·  ")+Stats.Role,
            Edge-23,SummaryY+28,18,Paper,Bold,Right,333);
        if(P.BagDetails)
        {
            // The tip is already in the comparison. Make the two numbers on
            // the right explicit, especially for guns sharing one reserve.
            AmmoGlyph(Inspect->Type,X+36,SummaryY+65,23);
            Text(FString::Printf(TEXT("%d of %d loaded   ·   %d in reserve"),Inspect->Loaded,Stats.Magazine,
                Who.Gear[Inspect->Type].Spare),X+60,SummaryY+65,18,Paper,Bold,Left,W-86);
        }
        else
        {
            const auto Advice=Wrap(Stats.Tip,18,Normal,W-46,2);
            const double First=SummaryY+(Advice.Num()>1?56.:65.);
            for(int J=0;J<Advice.Num();++J)Text(Advice[J],X+23,First+21*J,18,Paper,Normal,Left,W-46);
        }
        auto Stat=[&](int Index,const TCHAR* Label,const FString& Value)
        {
            const double U=X+23+Index*197;
            if(Index)Rect(U-18,SummaryY+94,1,40,Tint(Soft,.24));
            Text(Label,U,SummaryY+101,16,Soft,Bold,Left,168);
            Text(Value,U,SummaryY+125,22,Paper,Bold);
        };
        Stat(0,Stats.Pellets>1?TEXT("Damage (all pellets)"):TEXT("Damage per shot"),
            FString::Printf(TEXT("%.1f"),Stats.Damage*Stats.Pellets));
        Stat(1,TEXT("Full damage to"),FString::Printf(TEXT("%.1f m"),Stats.Falloff*.01f));
        Stat(2,TEXT("Reload"),FString::Printf(TEXT("%.2f s"),Stats.Reload));
    }
    else if(Preview==Hammer)
    {
        HammerGlyph(*this,X+92,SummaryY+79,82.);
        Text(TEXT("TIDEBREAKER"),X+176,SummaryY+54,33,Sea,Tall);
        Text(TEXT("Always carried   /   Melee hammer"),X+176,SummaryY+99,19,Paper);
    }
    else if(Who.StackAt(Preview)==Who.BounceStack)
    {
        Text(TEXT("BOUNCEBERRY"),X+24,SummaryY+38,34,Lilac,Tall);
        Text(TEXT("Mobility"),Edge-24,SummaryY+38,18,Soft,Bold,Right);
        Text(TEXT("Click to throw. Aim down to launch yourself."),X+24,SummaryY+81,21,Paper,Bold);
        Text(TEXT("Pushes nearby players. Safe landing for everyone launched."),X+24,SummaryY+120,17,Paper,Normal,Left,W-48);
    }
    else
    {
        const int Family=Who.StackAt(Preview);
        const bool Shell=Who.IsShell(Family),Bottle=Who.SupplyAt(Preview)>0 && !Shell,ForShield=Family>=Who.ShieldStack;
        const C Accent=ForShield?Sea:Lime;
        Text(Shell?TEXT("SHELL SHIELD"):Bottle?TEXT("NECTAR"):ForShield?TEXT("SHIELD FRUIT"):TEXT("HEALTH FRUIT"),X+24,SummaryY+38,34,Accent,Tall);
        Text(ForShield?TEXT("Shield"):TEXT("Health"),Edge-24,SummaryY+38,18,Soft,Bold,Right);
        const int Before=ForShield?Who.Shield:Who.Health;
        const int Gain=Shell?Who.ShellGain:Bottle?Who.NectarGain:FNightFruit::Gain;
        Text(Bottle?FString::Printf(TEXT("+%d HP after %.2f seconds"),Who.NectarGain,NightRules::HealSeconds):
            FString::Printf(TEXT("+%d %s instantly"),Shell?Who.ShellGain:FNightFruit::Gain,ForShield?TEXT("shield"):TEXT("HP")),X+24,SummaryY+81,21,Paper,Bold);
        Recovery(Before,Gain,ForShield,X+24,Edge-24,SummaryY+81,Bottle || Shell);
        if(!Bottle && !Shell)for(int J=0;J<Who.StackSize(Family);++J)
        {
            const auto Fruit=FNightFruit::FromToken(Who.FruitToken(Family,J));
            const double From=X+22+J*285;
            Pic(FruitPortrait(H,Fruit),From,SummaryY+104,32,32);
            Text(Fruit.Name(),From+40,SummaryY+120,17,Paper,Bold,Left,239);
        }
    }
    const double ButtonX=X+(Special?210:22),ButtonY=Special?40:SummaryY+156;
    if(!Dragging)Tap(TEXT("details"),ButtonX,ButtonY,167,39);
    const bool Highlight=!Dragging && Hot(TEXT("details"));
    Box(ButtonX,ButtonY,167,39,Highlight?Sea:Tint(Sea,.16),6);
    Text(P.BagDetails?TEXT("I   Hide details"):TEXT("I   Details"),ButtonX+83,ButtonY+19,18,Highlight?Night:Sea,Bold,Center);
    if(!Special)
    {
        const TCHAR* Hint=Dragging?TEXT("Release to move      Esc   Cancel"):Preview==Hammer?
            TEXT("↑ ↓   Browse      Enter   Equip"):Inspect?TEXT("↑ ↓   Browse     ← →   Move     Enter   Equip"):
            TEXT("↑ ↓   Browse     ← →   Move     Enter   Use");
        Text(Hint,Edge-23,SummaryY+176,17,Paper,Bold,Right,380);
    }
    Key(TEXT("F"),Panel+15,806);
    Text(TEXT("Tidebreaker"),Panel+40,806,20,Current==Hammer?Sea:Paper,Bold,Left,0,2);
    if(Who.HealAt>=0)Text(TEXT("Drinking Nectar…"),Panel+193,806,20,Paper,Bold,Left,0,2);
    else if(Quick!=INDEX_NONE)
    {
        Key(TEXT("G"),Panel+208,806);
        const FString Name=Quick==0?FString(TEXT("Nectar")):Quick==Who.ShellToken?
            FString(TEXT("Shell shield")):FNightFruit::FromToken(Quick).Name();
        Text(Name,Panel+233,806,20,Paper,Bold,Left,355,2);
    }
    if(P.Time()<P.ToastEnd && !P.Message.IsEmpty())Text(P.Message,Panel,849,19,Sun,Bold,Left,600,2);
    if(!P.BagDetails)return;
    const double A=Panel+26,B=Panel+636;
    Cut(Panel,97,662,544,Tint(Night,.97),12,14);
    if(Who.SupplyAt(Preview))
    {
        if(Who.StackAt(Preview)==Who.BounceStack)
        {
            Text(TEXT("BOUNCEBERRY"),A,167,44,Lilac,Tall);
            Text(TEXT("Hold right mouse to aim. Click to throw on the arc."),A,230,21,Paper,Bold);
            Text(TEXT("Look down and click to boost. Repeat in the air."),A,281,20,Paper);
            Text(TEXT("6.5 m radius   /   No damage   /   Safe landing"),A,350,22,Lilac,Bold);
            Text(TEXT("Affects you, teammates and opponents."),A,401,20,Paper);
            return;
        }
        const bool Shell=Who.IsShell(Who.StackAt(Preview));
        const bool Bottle=Who.SupplyAt(Preview)>0 && !Shell;
        Text(FString::Printf(TEXT("SLOT %d"),Preview+1),A,143,18,Sea,Bold);
        Text(Shell?TEXT("SHELL SHIELD"):Bottle?TEXT("NECTAR"):Who.StackAt(Preview)>=Who.ShieldStack?TEXT("SHIELD FRUIT"):TEXT("HEALTH FRUIT"),A,193,44,Paper,Tall);
        Text(Bottle?FString::Printf(TEXT("+%d HP after %.2f seconds per bottle"),Who.NectarGain,NightRules::HealSeconds):
            Shell?FString::Printf(TEXT("+%d shield instantly per shell"),Who.ShellGain):
            FString::Printf(TEXT("+%d %s instantly per fruit"),FNightFruit::Gain,Who.StackAt(Preview)>=Who.ShieldStack?TEXT("shield"):TEXT("HP")),A,242,23,Paper,Bold);
        Text(TEXT("RECOVERY IN USE ORDER"),A,303,17,Soft,Bold);
        const int Stack=Who.StackAt(Preview);
        const bool IsShield=Stack>=Who.ShieldStack;
        const int Gain=Shell?Who.ShellGain:Bottle?Who.NectarGain:FNightFruit::Gain;
        int Before=IsShield?Who.Shield:Who.Health;
        for(int J=0;J<Who.StackSize(Stack);++J)
        {
            const double Line=351+J*92;
            SupplyGlyph(Who,Stack,J,A+16,Line,Bottle || Shell?27:36);
            const FString Item=Shell?FString(TEXT("Shell shield")):Bottle?FString(TEXT("Nectar")):
                FNightFruit::FromToken(Who.FruitToken(Stack,J)).Name();
            Text(Item,A+44,Line,21,Paper,Bold,Left,299);
            Before=Recovery(Before,Gain,IsShield,A,B,Line,true);
        }
        Text(TEXT("Hold right mouse and click to throw"),A,543,22,Sea,Bold);
        Text(FString::Printf(TEXT("+%d %s within 4.75 m, including opponents"),Bottle || Shell?25:15,
            IsShield?TEXT("shield"):TEXT("HP")),A,586,19,Soft,Normal,Left,B-A);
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

    if(!Inspect)return;
    const auto& Bag=*Inspect;
    const int Model=Bag.Variant;
    const auto Arm=Who.Profile(Bag);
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
        Guns[J]=J==Model?Arm:NightRules::RankedGun(Bag.Type,Bag.Tier,J);
        const double At=A+190.+Col*J;
        if(J==Model)Box(At+3.,309.,Col-6.,316.,Tint(Rank,.12),8);
        Text(Guns[J].Name,At+Col*.5,331,20,J==Model?Rank:Paper,Bold,Center,Col-12.);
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
            const C Tone=J==Model?Rank:Soft;
            Text(Format(Value),Mid,V-2,18,J==Model?Rank:Paper,Bold,Center,Col-12.);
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
