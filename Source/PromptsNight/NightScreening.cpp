#include "NightCanvas.h"
#include "NightPilot.h"
#include "NightForge.h"
#include "Engine/Texture2D.h"

namespace Ink
{
// The full and compact preview use identical atlas coordinates. Preserve the
// calibrated aspect ratio even for very uneven front / side camera splits.
void FUI::SourceView(int Camera,double X,double Y,double W,double Height)
{
    const auto& J=*P.Forge;
    if(!J.Take || Camera<1 || Camera>2)return;
    const bool Full=J.TakeRate==24;
    const int Cols=Full?10:6,Rows=Full?12:10,Frame=J.Frame();
    const double Cell=Full?768.:512., Depth=Full?432.:288.;
    const double Split=FMath::RoundToDouble(J.SplitAt*Cell);
    const double Lo=Camera==1?0.:Split,Hi=Camera==1?Split:Cell;
    const double Trim=Full?1.:2.5;
    const double DX=Hi-Lo-2*Trim,DY=Depth-2*Trim;
    const double Fit=FMath::Min(W/DX,Height/DY);
    Pic(J.Take,X+(W-DX*Fit)*.5,Y+(Height-DY*Fit)*.5,DX*Fit,DY*Fit,C::White,
        {(Frame%Cols+(Lo+Trim)/Cell)/Cols,(Frame/Cols+Trim/Depth)/Rows},
        {DX/(Cols*Cell),DY/(Rows*Depth)});
}

void FUI::WatchTake()
{
    auto& J=*P.Forge;
    Rect(L,Y0,R-L,Y1-Y0,Hue(0x09112a));
    Fade(L,Y0,R-L,Y1-Y0,Hue(0x202a56),Hue(0x090e24));
    Small(TEXT("back"),Back,79,65,52);
    Text(TEXT("SOURCE VIDEO"),131,47,21,Sea,Tall);
    Text(J.TakeName,130,81,41,Paper,Tall,Left,451);
    Text(J.Title.ToUpper(),798,54,33,Paper,Tall,Center,367);
    Text(FString::Printf(TEXT("Two cameras    ·    %d fps"),J.TakeRate),798,87,18,Soft,Normal,Center);
    if(J.Newer())
        Button(TEXT("latest"),TEXT("LATEST TAKE"),1127,37,195,55,true,Next);
    else
        Text(J.Line,1322,63,19,Soft,Bold,Right,325);
    Box(1352,48,179,31,Tint(Night,.52),11);
    Box(1352,48,179.*FMath::Max(.05f,J.Progress),31,Tint(Sea,.27),11);
    Text(FString::Printf(TEXT("%d%%    IN STUDIO"),FMath::RoundToInt(J.Progress*100)),1441,64,20,Sea,Tall,Center);

    // Lay the two panels side by side, sharing a common vertical scale.
    const double FilmY=159.,FilmH=536.,Both=FilmH*16./9.;
    double LeftEdge=800.-Both*.5-10.;
    for(int Cam=1;Cam<=2;++Cam)
    {
        const double Size=Both*(Cam==1?J.SplitAt:1.-J.SplitAt);
        Box(LeftEdge-3,FilmY-3,Size+6,FilmH+6,Tint(Paper,.13),3);
        SourceView(Cam,LeftEdge,FilmY,Size,FilmH);
        Text(Cam==1?TEXT("01    FRONT"):TEXT("02    SIDE"),LeftEdge,137,20,Soft,Tall);
        LeftEdge+=Size+20.;
    }
    Tap(TEXT("footage"),800.-Both*.5-10,FilmY,Both+20,FilmH);

    const int End=J.Frames()-1;
    const int At=J.Frame();
    const double A=108.,Len=1384.,Now=A+Len*At/End;
    Tap(TEXT("takebar"),A,718,Len,54);
    Box(A,741,Len,6,Tint(Paper,.19),3);
    Box(A,741,Now-A,6,Sea,3);
    for(int I=0;I<=End;++I)
    {
        const bool Major=(I%J.TakeRate)==0;
        const bool Quarter=I%(J.TakeRate/4)==0;
        const double X=A+Len*I/End;
        if(Quarter || Hot(TEXT("takebar")))Rect(X-.7,Major?720:Quarter?727:732,1.4,Major?15:Quarter?8:3,Tint(Soft,Quarter?.85:.35));
    }
    Disk(Now,744,Hot(TEXT("takebar"))?13:10,Lime);
    Small(TEXT("prevframe"),Prev,134,814,49);
    Small(TEXT("footage"),J.TakePaused?Play:Pause,205,814,64,true);
    Small(TEXT("nextframe"),Next,276,814,49);
    Tap(TEXT("previewspeed"),323,790,98,49);
    Box(323,790,98,49,Hot(TEXT("previewspeed"))?Tint(Sea,.2):Tint(Night,.79),11);
    Text(J.Playback>.8f?TEXT("1×"):J.Playback>.4f?TEXT("0.5×"):TEXT("0.25×"),372,815,22,Sea,Bold,Center);
    Text(FString::Printf(TEXT("FRAME    %03d / %03d"),At+1,J.Frames()),800,804,32,Paper,Tall,Center);
    Text(FString::Printf(TEXT("%04.2f s    /    5.00 s"),double(At)/J.TakeRate),800,838,18,Soft,Mono,Center);
    Text(TEXT("Space    Play / pause"),1492,800,19,Paper,Bold,Right);
    Text(TEXT("Left / right    Step one frame"),1492,830,18,Soft,Normal,Right);
}
}
