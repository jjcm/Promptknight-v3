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
    if(Family==Who.ShellStack)Sign(Shield,X,Y,Size,Sea);
    else if(Family>=0 && Family<Who.HealthStack)Sign(Heal,X,Y,Size,Lime);
    else if(const int Token=Who.FruitToken(Family,Offset);Token!=INDEX_NONE)
        Pic(FruitPortrait(H,FNightFruit::FromToken(Token)),X-Size*.5,Y-Size*.5,Size,Size);
}

void FUI::Inventory(const ANightFighter& Who)
{
    bool Special=false;
#if !UE_BUILD_SHIPPING
    static const bool Study=FParse::Param(FCommandLine::Get(),TEXT("NightSpecialPreview")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightInventoryVisit"));
    Special=Study || Who.Relic!=0;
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
        if(Focus || Target)Cut(X-4,V-4,W+8,95,Target?Sea:Lime,9,10);
        Cut(X,V,W,87,Focus?Hue(0x2E3866):Tint(Night,Slot || Stack?.94:.65),8,10);
        Text(FString::FromInt(I+1),X+23,V+21,19,Paper,Bold,Center);
        if(Slot)
        {
            const auto& GunInfo=Who.Profile(*Slot);
            const C Accent=Hue(NightRules::TierColor(Slot->Tier));
            Pic(NightRules::WeaponIcon(Slot->Type,Slot->Tier,Slot->Variant),X+41,V+20,110,48);
            Text(FString(GunInfo.Name).ToUpper(),X+164,V+30,26,Accent,Tall,Left,Target?156:Actions?178:212);
            Text(GunInfo.Role,X+164,V+60,18,Paper,Normal,Left,212);
            const double CountX=Edge-(Target?176:Actions?155:19);
            AmmoGlyph(Slot->Type,CountX-98,V+38,27);
            Text(FString::Printf(TEXT("%d / %d"),Slot->Loaded,Who.Gear[Slot->Type].Spare),
                CountX,V+38,20,Paper,Bold,Right,78);
            if(Actions)Action(NightKeys::BagGun,Who.ModelAt(I),TEXT("Drop gun"),Edge-135,V+26,116,Sun);
            if(I==Current)Rect(X+11,V+81,W-22,4,Sea);
        }
        else if(Stack)
        {
            const int Family=Who.StackAt(I);
            const bool Shell=Family==Who.ShellStack,Bottle=Stack>0 && !Shell;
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
                X+164,V+30,25,Accent,Tall,Left,Actions?195:303);
            Text(Bounce?FString(TEXT("Knockback")):Bottle?FString::Printf(TEXT("+%d HP after %.2f s"),Who.NectarGain,NightRules::HealSeconds):
                FString::Printf(TEXT("+%d %s instantly"),Shell?Who.ShellGain:FNightFruit::Gain,ForShield?TEXT("shield"):TEXT("HP")),
                X+164,V+60,18,Paper);
            // The stack is homogeneous. Match Enter and quick-use by taking
            // the first fruit, retaining its exact token for stale-click checks.
            Text(FString::Printf(TEXT("×%d"),FMath::Abs(Stack)),Edge-(Actions?207:Target?162:19),V+43,20,Paper,Bold,Right);
            if(Actions)
            {
                const int Token=Who.DropToken(I);
                Action(Stack>0?NightKeys::UseRow:NightKeys::EatFruit,Stack>0?I:Token,
                    Bounce?TEXT("Throw"):Shell?TEXT("Apply"):Bottle?TEXT("Drink"):TEXT("Eat"),
                    Edge-191,V+27,84,Accent,Bounce || (ForShield?Who.Shield:Who.Health)<100);
                Action(NightKeys::DropSupply,Token,TEXT("Drop"),Edge-98,V+27,81,Sun);
            }
            if(I==Current)Rect(X+11,V+81,W-22,4,Sea);
        }
        else Text(TEXT("Empty slot"),X+164,V+44,21,Soft);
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
        else Text(Who.StackAt(P.DragRow)==Who.BounceStack?TEXT("BOUNCE"):Who.StackAt(P.DragRow)==Who.ShellStack?TEXT("SHELL"):Who.SupplyAt(P.DragRow)>0?TEXT("NECTAR"):Who.StackAt(P.DragRow)>=Who.ShieldStack?
            TEXT("SHIELD"):TEXT("HEALTH"),U+69,M.Y-43,25,Sea,Tall,Center);
    }

    Cut(X,AmmoY,W,70,Tint(Night,.94),8,9);
    for(int K=0;K<Who.Gear.Num();++K)
    {
        const auto& Pool=Who.Gear[K];
        const auto& Weapon=NightRules::Gun(K,Pool.Variant);
        const double Mid=X+W*(K+.5)/Hammer;
        Text(Weapon.Class,Mid,AmmoY+19,16,Soft,Bold,Center,110);
        if(OnAmmo && !Dragging && FMath::Abs(M.X-Mid)<W/(2*Hammer) && Pool.Spare>0)
        {
            const int Amount=FMath::Min(Pool.Spare,Weapon.Magazine);
            Action(NightKeys::BagAmmo,K+Pool.Variant*Hammer,FString::Printf(TEXT("Drop %d"),Amount),
                Mid-54,AmmoY+32,108,Sea);
        }
        else
        {
            AmmoGlyph(K,Mid-23,AmmoY+46,34);
            Text(FString::FromInt(Pool.Spare),Mid+17,AmmoY+46,21,Paper,Bold,Center,45);
        }
    }
    Cut(X,SummaryY,W,Special?140:213,Tint(Night,.96),10,11);
    if(const auto* Selected=Who.AtKey(Preview))
    {
        const auto Stats=Who.Profile(*Selected);
        Text(FString(Stats.Name).ToUpper(),X+24,SummaryY+38,37,Hue(NightRules::TierColor(Selected->Tier)),Tall,Left,305);
        Text(Stats.Role,Edge-24,SummaryY+39,19,Paper,Bold,Right,254);
        const auto Advice=Wrap(Stats.Tip,18,Normal,W-48,2);
        for(int J=0;J<Advice.Num();++J)Text(Advice[J],X+24,SummaryY+75+22*J,18,Paper);
        Text(FString::Printf(TEXT("%.1f damage    /    Full to %.0f m    /    %.2f s reload"),
            Stats.Damage*Stats.Pellets,Stats.Falloff*.01f,Stats.Reload),X+24,Special?SummaryY+120:SummaryY+128,19,Sea,Bold,Left,W-48);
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
        Text(FString::Printf(TEXT("%d / 3"),Who.StackSize(Who.BounceStack)),Edge-24,SummaryY+38,20,Paper,Bold,Right);
        Text(TEXT("Click to throw. Aim down to launch yourself."),X+24,SummaryY+81,21,Paper,Bold);
        Text(TEXT("Pushes nearby players. Safe landing for everyone launched."),X+24,SummaryY+120,17,Paper,Normal,Left,W-48);
    }
    else
    {
        const int Family=Who.StackAt(Preview);
        const bool Shell=Family==Who.ShellStack,Bottle=Who.SupplyAt(Preview)>0 && !Shell,ForShield=Family>=Who.ShieldStack;
        const C Accent=ForShield?Sea:Lime;
        Text(Shell?TEXT("SHELL SHIELD"):Bottle?TEXT("NECTAR"):ForShield?TEXT("SHIELD FRUIT"):TEXT("HEALTH FRUIT"),X+24,SummaryY+38,34,Accent,Tall);
        Text(FString::Printf(TEXT("%d / %d"),Who.StackSize(Family),Who.PerStack),Edge-24,SummaryY+38,20,Paper,Bold,Right);
        const int Before=ForShield?Who.Shield:Who.Health;
        const int After=FMath::Min(100,Before+(Shell?Who.ShellGain:Bottle?Who.NectarGain:FNightFruit::Gain));
        Text(Bottle?FString::Printf(TEXT("+%d HP after %.2f seconds"),Who.NectarGain,NightRules::HealSeconds):
            FString::Printf(TEXT("+%d %s instantly"),Shell?Who.ShellGain:FNightFruit::Gain,ForShield?TEXT("shield"):TEXT("HP")),X+24,SummaryY+81,21,Paper,Bold);
        Text(FString::Printf(TEXT("%d → %d   (+%d %s)"),Before,After,After-Before,ForShield?TEXT("shield"):TEXT("HP")),
            Edge-24,SummaryY+81,20,Accent,Bold,Right,235);
        if(Bottle || Shell)
        {
            Box(X+24,SummaryY+116,W-48,9,Tint(Soft,.22),3);
            if(After)Box(X+24,SummaryY+116,(W-48)*After/100.,9,Accent,3);
            if(Before)Box(X+24,SummaryY+116,(W-48)*Before/100.,9,Tint(Night,.58),3);
        }
        else for(int J=0;J<Who.StackSize(Family);++J)
        {
            const auto Fruit=FNightFruit::FromToken(Who.FruitToken(Family,J));
            const double From=X+22+J*285;
            Pic(FruitPortrait(H,Fruit),From,SummaryY+104,32,32);
            Text(Fruit.Name(),From+40,SummaryY+120,17,Paper,Bold,Left,239);
        }
    }
    const double ButtonX=X+(Special?210:22),ButtonY=Special?40:SummaryY+156;
    if(!Dragging)Tap(TEXT("details"),ButtonX,ButtonY,206,39);
    Box(ButtonX,ButtonY,206,39,Tint(Sea,.16),6);
    Text(P.BagDetails?TEXT("I   Hide details"):TEXT("I   Details"),ButtonX+103,ButtonY+19,19,Sea,Bold,Center);
    if(!Special)Text(TEXT("↑ ↓   Browse     ← →   Move     Enter   Use"),Edge-23,SummaryY+176,16,Paper,Bold,Right,344);
    Text(TEXT("F   Tidebreaker"),Panel,806,21,Current==Hammer?Sea:Paper,Bold,Left,0,2);
    Text(Who.HealAt>=0?TEXT("Drinking Nectar…"):Quick<0?TEXT("G   Quick use"):
        Quick==0?TEXT("G   Nectar"):Quick==Who.ShellToken?TEXT("G   Shell shield"):FString::Printf(TEXT("G   %s"),FNightFruit::FromToken(Quick).Name()),
        Panel+188,806,21,Paper,Bold,Left,380,2);
    if(P.Time()<P.ToastEnd && !P.Message.IsEmpty())Text(P.Message,Panel,849,19,Sun,Bold,Left,600,2);
    if(!P.BagDetails)return;
    const double A=Panel+26,B=Panel+636;
    Cut(Panel,97,662,544,Tint(Night,.97),12,14);
    if(Who.SupplyAt(Preview))
    {
        if(Who.StackAt(Preview)==Who.BounceStack)
        {
            Text(TEXT("BOUNCEBERRY"),A,167,44,Lilac,Tall);
            Text(TEXT("Select with a number or the wheel. Click to throw."),A,230,21,Paper,Bold);
            Text(TEXT("Aim down and move to launch. Repeat in the air."),A,281,20,Paper);
            Text(TEXT("6.5 m radius   /   No damage   /   Safe landing"),A,350,22,Lilac,Bold);
            Text(TEXT("Affects you, teammates and opponents."),A,401,20,Paper);
            return;
        }
        const bool Shell=Who.StackAt(Preview)==Who.ShellStack;
        const bool Bottle=Who.SupplyAt(Preview)>0 && !Shell;
        Text(FString::Printf(TEXT("SLOT %d"),Preview+1),A,143,18,Sea,Bold);
        Text(Shell?TEXT("SHELL SHIELD"):Bottle?TEXT("NECTAR"):Who.StackAt(Preview)>=Who.ShieldStack?TEXT("SHIELD FRUIT"):TEXT("HEALTH FRUIT"),A,193,44,Paper,Tall);
        Text(Bottle?FString::Printf(TEXT("+%d HP after %.2f seconds per bottle"),Who.NectarGain,NightRules::HealSeconds):
            Shell?FString::Printf(TEXT("+%d shield instantly per shell"),Who.ShellGain):
            FString::Printf(TEXT("+%d %s instantly per fruit"),FNightFruit::Gain,Who.StackAt(Preview)>=Who.ShieldStack?TEXT("shield"):TEXT("HP")),A,242,23,Paper,Bold);
        Text(TEXT("RECOVERY IF USED NOW"),A,303,17,Soft,Bold);
        const int Stack=Who.StackAt(Preview);
        for(int J=0;J<(Bottle?1:Who.StackSize(Stack));++J)
        {
            const auto Fruit=Bottle || Shell?FNightFruit{}:FNightFruit::FromToken(Who.FruitToken(Stack,J));
            const bool IsShield=Shell || Fruit.Blue;
            const int Before=IsShield?Who.Shield:Who.Health;
            const int After=FMath::Min(100,Before+(Shell?Who.ShellGain:Bottle?Who.NectarGain:FNightFruit::Gain));
            const C Accent=IsShield?Sea:Lime;
            const double Line=351+J*92;
            Sign(Bottle?Heal:IsShield?Shield:Heart,A+14,Line,24,Accent);
            Text(Shell?TEXT("Shell shield"):Bottle?TEXT("Nectar"):Fruit.Name(),A+40,Line,21,Paper,Bold,Left,300);
            Text(FString::Printf(TEXT("%d  →  %d   (+%d %s)"),Before,After,After-Before,
                IsShield?TEXT("shield"):TEXT("HP")),B,Line,20,Accent,Bold,Right,259);
            Box(A,Line+25,B-A,9,Tint(Soft,.23),3);
            if(After>0)Box(A,Line+25,(B-A)*After/100.,9,Accent,3);
            if(Before>0)Box(A,Line+25,(B-A)*Before/100.,9,Tint(Night,.56),3);
        }
        Text(TEXT("G   Quick use"),A,543,22,Sea,Bold);
        Text(TEXT("First heal in slot order, then shield at full health."),A,586,19,Soft,Normal,Left,B-A);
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
