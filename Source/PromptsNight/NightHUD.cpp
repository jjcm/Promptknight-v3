#include "NightHUD.h"
#include "NightProfiling.h"
#include "NightUpdate.h"
#include "NightCanvas.h"
#include "NightPilot.h"
#include "NightRules.h"
#include "NightFighter.h"
#include "NightBook.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "RenderCommandFence.h"
#include "NightStage.h"
#if !UE_BUILD_SHIPPING
namespace NightRelay {void ReviewCar(ANightPilot& Pilot,ANightState& State);}
#endif

FString ANightHUD::Target(FVector2D At,FVector2D* Normalized) const
{
    for(int I=Buttons.Num()-1;I>=0;--I)
    {
        const auto& Hit=Buttons[I];
        if(!Hit.Contains(At))continue;
        if(Normalized)*Normalized=(At-Hit.Lo)/(Hit.Hi-Hit.Lo);
        return Hit.Name;
    }
    return {};
}
namespace
{
FVector2D BoundChart(FVector2D Center,double Width)
{
    const double Slack=.5*(NightRules::MapWidth-Width);
    return {FMath::Clamp(Center.X,-Slack,Slack),FMath::Clamp(Center.Y,-Slack,Slack)};
}
}

void FNightChartView::Place(FVector2D Lo,FVector2D Hi,bool Large,bool Selecting,bool FreeMini,FVector2D& Center,double& Width)
{
    if(Large!=Big || Selecting!=Planning || (!Large && !FreeMini))Pinned=0.;
    Frame.Lo=Lo;
    Frame.Hi=Hi;
    Visible=true;
    Big=Large;
    Planning=Selecting;
    if(!Big)
    {
        // Three detents double the scale. Keep following the glider on descent.
        Width=FMath::Clamp(Width*FMath::Exp2(-Steps/3.),7500.,double(NightRules::MapWidth));
        if(Pinned>0.)Center=PinnedEye;
    }
    else if(Pinned>0.)
    {
        Center=PinnedEye;
        Width=Pinned;
    }
    Eye=Center=BoundChart(Center,Width);
    Span=Width;
}

void FNightChartView::Zoom(FVector2D At,int Wheel)
{
    if(!Visible || !Frame.Contains(At) || !Wheel)return;
    if(!Big)
    {
        Steps=FMath::Clamp(Steps+Wheel,-6,6);
        if(Steps<=0)Pinned=0.;
        return;
    }
    // Zoom about the pointer on the big chart. Only the shore can move it.
    const FVector2D UV=(At-Frame.Lo)/(Frame.Hi-Frame.Lo);
    const double Old=Pinned>0.?Pinned:Span;
    const FVector2D From=Pinned>0.?PinnedEye:Eye;
    Pinned=FMath::Clamp(Old*FMath::Exp2(-Wheel/3.),15000.,double(NightRules::MapWidth));
    PinnedEye=BoundChart(From+FVector2D(.5-UV.Y,UV.X-.5)*(Old-Pinned),Pinned);
}

bool FNightChartView::CanPan() const
{
    return Visible && (Big?(Pinned>0. && Pinned<NightRules::MapWidth):Steps>0);
}

void FNightChartView::Pan(FVector2D Delta)
{
    if(!CanPan())return;
    // Grab the terrain under the cursor. North is +X in world space.
    // Accumulate mouse events without changing the last drawn projection.
    const FVector2D Shift=Delta/(Frame.Hi-Frame.Lo);
    const FVector2D From=Pinned>0.?PinnedEye:Eye;
    if(!Big)Pinned=Span;
    PinnedEye=BoundChart(From+FVector2D(Shift.Y,-Shift.X)*Pinned,Pinned);
}

void ANightHUD::DrawHUD()
{
    NIGHT_TIMED_SCOPE(HUD);
    Super::DrawHUD();
    if(!ChartView.Visible)ChartView.Pinned=0.;
    ChartView.Visible=false;
    Pilot=Cast<ANightPilot>(PlayerOwner);
    if(!Pilot || (Pilot->CleanPlate && !Pilot->MalletTarget) || Pilot->IsReview() || !Canvas || !Pilot->Book)return;
    Size=FVector2D(Canvas->SizeX,Canvas->SizeY);
    Mouse=Pilot->LastMouse;
    Buttons.Reset();
    auto* GameState=Pilot->StateOfPlay();
    if(!GameState)return;
    Ink::FUI Page(*this,*Canvas);
    if(Pilot->CleanPlate)
    {
        Page.StrikePlane();
        return;
    }
    Page.Draw();
#if !UE_BUILD_SHIPPING
    static const bool RideViews=FParse::Param(FCommandLine::Get(),TEXT("NightRideViews"));
    if(RideViews)NightRelay::ReviewCar(*Pilot,*GameState);
#endif
    // Let Metal submit the first complete view of the live harbor underneath
    // the same art that macOS used during startup. Poll the fence, never
    // block the game thread. Menu actions can dismiss the reveal immediately.
    auto& Locker=*Pilot->Book;
    if(Pilot->Patch && Locker.SawOpening && GameState->Phase==ENightPhase::Lobby)Pilot->Patch->Confirm();
    if(Locker.SawOpening)return;
    const bool Main=GameState->Phase==ENightPhase::Lobby && Pilot->Screen==ENightScreen::Play &&
        Pilot->Modal==ENightPopup::None && Pilot->PrintStyle<0 && Pilot->Stage;
    if(!Main){Locker.SawOpening=true;FirstScene.Reset();return;}
    // Slate can request more than one draw during the first game tick.
    // Advance once per frame and leave the first pipeline submissions under cover.
    const bool NewFrame=LastDraw!=GFrameCounter;
    LastDraw=GFrameCounter;
    if(NewFrame && ++Presented==4)
    {
        FirstScene=MakeShared<FRenderCommandFence>();
        FirstScene->BeginFence(FRenderCommandFence::ESyncDepth::RHIThread);
    }
    if(NewFrame && Presented>=6 && Reveal<0 && FirstScene && FirstScene->IsFenceComplete() && !Pilot->Stage->Changing)
    {
        FirstScene.Reset();
        if(Pilot->Patch)Pilot->Patch->Confirm();
        Reveal=0;
        UE_LOG(LogTemp,Display,TEXT("Night lobby reached display queue at frame %d"),Presented);
    }
    else if(NewFrame && Reveal>=0)Reveal+=FMath::Min(.04f,GetWorld()->GetDeltaSeconds());
    constexpr float Travel=.465f;
    if(Reveal>=Travel || Presented>=180 || !Icon(TEXT("Cover")))
    {
        Locker.SawOpening=true;
        Textures.Remove(TEXT("Cover"));
        FirstScene.Reset();
        return;
    }
    // The moving band separates the two wordmarks by their entire width.
    // Both cover and stage are rendered at unit scale throughout.
    const double W=Page.R-Page.L, H=Page.Y1-Page.Y0;
    const double Turn=FMath::Min(206.,H*.184);
    const double Arm=374.+Turn*.5;
    const double T=FMath::Clamp(double(Reveal/Travel),0.,1.);
    const double Ease=.38*T+.62*T*T*(3.-2.*T);
    const double X=Page.R+Arm+Turn*.5+48.-Ease*(W+2*Arm+Turn+96.);
    if(X+Arm+Turn*.5>58)Buttons.Reset();
    const auto U=FMath::Clamp(X,0.,1600.);
    Page.Rect(Page.L,Page.Y0,FMath::Max(0.,FMath::Min(0.,X)-Page.L),H,Ink::Night);
    Page.Rect(1600,Page.Y0,FMath::Min(X,Page.R)-1600.,H,Ink::Night);
    Page.Rect(0,Page.Y0,U,-Page.Y0,Ink::Night);
    Page.Rect(0,900,U,Page.Y1-900.,Ink::Night);
    if(U>0.)Page.Pic(Icon(TEXT("Cover")),0,0,U,900,Ink::C::White,{0,0},{U/1600.,1});
    auto Stripe=[&](double A,double B,Ink::C Color)
    {
        Page.Quad({X+A+Turn*.5,Page.Y0},{X+B+Turn*.5,Page.Y0},
                  {X+B-Turn*.5,Page.Y1},{X+A-Turn*.5,Page.Y1},Color);
    };
    Stripe(-Arm,Arm,Ink::Hue(0x0e1634));
    Stripe(-Arm,-Arm+34,Ink::Sea);
    Stripe(-Arm+34,-Arm+182,Ink::Hue(0x274593));
    Stripe(Arm-68,Arm,Ink::Lime);
    Stripe(Arm+14,Arm+24,Ink::Lime);
    if(X>=Page.L-95 && X<=Page.R+95)
        Page.Pic(TEXT("Brand"),X-87,363,172,176);
    Page.Flush();
}
