#include "NightCanvas.h"
#include "Internationalization/BreakIterator.h"
#include "NightProfiling.h"
#include "NightPilot.h"
#include "NightBook.h"
#include "NightOnline.h"
#include "NightFighter.h"
#include "Wardrobe.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "ImageUtils.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/CompositeFont.h"
#include "Rendering/SlateRenderer.h"

UTexture2D* ANightHUD::Icon(const FString& Name)
{
    if(auto* Tex=Textures.Find(Name))return *Tex;
    if(Name.IsEmpty() || !UWardrobe::IsKey(Name.ToLower()))return nullptr;
    NIGHT_TIMED_SCOPE(IconLoad);
    FString File=UNightBook::IsTrialKey(Name) && !UWardrobe::IsHouse(Name)?
             UWardrobe::CustomRoot()/(Name+TEXT(".png")):FPaths::ProjectContentDir()/TEXT("Ink")/(Name+TEXT(".png"));
    UTexture2D* Texture=nullptr;
    if(IFileManager::Get().FileExists(*File))
    {
        Texture=FImageUtils::ImportFileAsTexture2D(File);
        if(Texture)
        {
            Texture->NeverStream=true;
            Texture->AddressX=TA_Clamp;
            Texture->AddressY=TA_Clamp;
            Texture->Filter=TF_Bilinear;
        }
    }
    Textures.Add(Name,Texture);
    return Texture;
}

namespace Ink
{
FUI::FUI(ANightHUD& InHUD,UCanvas& Layer)
    :H(InHUD),Canvas(Layer),P(*InHUD.Pilot),State(*P.StateOfPlay()),Book(*P.Book)
{
    S=FMath::Max(.15f,FMath::Min(Canvas.SizeX/1600.f,Canvas.SizeY/900.f));
    Base=(H.Size-Point(1600,900)*S)*.5;
    M=(H.Mouse-Base)/S;
    T=P.Decor;
    L=-Base.X/S;R=1600-L;Y0=-Base.Y/S;Y1=900-Y0;
    Tris.Reserve(240);
}
void FUI::Tap(const FString& Name,double X,double Y,double W,double Height)
{
    if(Name.IsEmpty() || ReadOnly)return;
    H.Buttons.Add(FNightBox{Map({X,Y}),Map({X+W,Y+Height}),Name});
}
bool FUI::Hot(const FString& Name) const
{
    return !ReadOnly && !Name.IsEmpty() && P.Hovered==Name;
}
void FUI::Tri(Point A,Point B,Point D,C CA,C CB,C CD)
{
    auto& U=Tris.AddDefaulted_GetRef();
    U.V0_Pos=Map(A);U.V1_Pos=Map(B);U.V2_Pos=Map(D);
    U.V0_Color=CA;U.V1_Color=CB;U.V2_Color=CD;
    U.V0_UV=U.V1_UV=U.V2_UV=Point(.5,.5);
}
void FUI::Quad(Point A,Point B,Point D,Point E,C Color)
{
    Tri(A,B,D,Color,Color,Color);Tri(A,D,E,Color,Color,Color);
}
void FUI::Flush()
{
    if(!Tris.Num())return;
    FCanvasTriangleItem Shapes(Tris,GWhiteTexture);
    Shapes.BlendMode=SE_BLEND_Translucent;
    Canvas.DrawItem(Shapes);
    Tris.Reset();
}
void FUI::Rect(double X,double Y,double W,double Height,C Color)
{
    if(W<=0 || Height<=0 || Color.A<=0)return;
    Quad({X,Y},{X+W,Y},{X+W,Y+Height},{X,Y+Height},Color);
}
void FUI::Fade(double X,double Y,double W,double Height,C A,C B,bool Across)
{
    Point TL(X,Y),TR(X+W,Y),BL(X,Y+Height),BR(X+W,Y+Height);
    Tri(TL,TR,BR,A,Across?B:A,B);
    Tri(TL,BR,BL,A,B,Across?A:B);
}
void FUI::Cut(double X,double Y,double W,double Height,C Color,double Slash,double Radius)
{
    if(W<=0 || Height<=0 || Color.A<=0)return;
    Radius=FMath::Min(Radius,FMath::Min(W,Height)*.5);
    if(!Radius && !Slash){Rect(X,Y,W,Height,Color);return;}
    const int Steps=Radius>0?FMath::Clamp(FMath::RoundToInt32(Radius*S*.32),3,24):0;
    const Point Mid(X+W*.5,Y+Height*.5);
    Point PrevA,PrevB,FirstA,FirstB;
    for(int Corner=0;Corner<4;++Corner)
    {
        Point Pivot(X+(Corner==0||Corner==3?Radius:W-Radius),Y+(Corner<2?Radius:Height-Radius));
        for(int I=0;I<=Steps;++I)
        {
            double Angle=PI+PI*.5*(Corner+(Steps?I/double(Steps):.5));
            Point D(cos(Angle),sin(Angle));
            auto Shear=[&](Point A){return A+Point(Slash*(.5-(A.Y-Y)/Height),0);};
            Point A=Shear(Pivot+D*Radius);
            Point B=Shear(Pivot+D*(Radius+1./S));
            if(Corner==0 && I==0){FirstA=A;FirstB=B;}
            else
            {
                Tri(Mid,PrevA,A,Color,Color,Color);
                Tri(PrevA,PrevB,B,Color,Tint(Color,0),Tint(Color,0));
                Tri(PrevA,B,A,Color,Tint(Color,0),Color);
            }
            PrevA=A;PrevB=B;
        }
    }
    Tri(Mid,PrevA,FirstA,Color,Color,Color);
    Tri(PrevA,PrevB,FirstB,Color,Tint(Color,0),Tint(Color,0));
    Tri(PrevA,FirstB,FirstA,Color,Tint(Color,0),Color);
}
void FUI::Disk(double X,double Y,double Radius,C Color){Box(X-Radius,Y-Radius,Radius*2,Radius*2,Color,Radius);}
void FUI::Arc(double X,double Y,double Radius,C Color,double A,double B,double Weight)
{
    int Count=FMath::Clamp(int(FMath::CeilToDouble((B-A)*FMath::Sqrt(Radius)*13)),2,160);
    Point O(X,Y);
    Point Prev=Point(sin(2*PI*A),-cos(2*PI*A));
    for(int I=1;I<=Count;++I)
    {
        double U=FMath::Lerp(A,B,double(I)/Count);
        Point D=Point(sin(2*PI*U),-cos(2*PI*U));
        double Lo=FMath::Max(.0,Radius-Weight/2),Hi=Radius+Weight/2;
        Quad(O+Prev*Lo,O+Prev*Hi,O+D*Hi,O+D*Lo,Color);
        for(int Side:{-1,1})
        {
            double Rad=Side<0?Lo:Hi;
            double End=Rad+Side/S;
            Tri(O+Prev*Rad,O+D*Rad,O+Prev*End,Color,Color,Tint(Color,0));
            Tri(O+Prev*End,O+D*Rad,O+D*End,Tint(Color,0),Color,Tint(Color,0));
        }
        Prev=D;
    }
}
void FUI::Line(Point A,Point B,double Width,C Color)
{
    Point D=(B-A).GetSafeNormal();
    Point N(-D.Y,D.X);
    Point W=N*Width*.5;
    Quad(A+W,B+W,B-W,A-W,Color);
    for(double Side:{1.,-1.})
    {
        Point Edge=W*Side,End=Edge+N*(Side/S);
        Tri(A+Edge,B+Edge,A+End,Color,Color,Tint(Color,0));
        Tri(B+Edge,A+End,B+End,Color,Tint(Color,0),Tint(Color,0));
    }
}

void FUI::Pic(UTexture2D* Image,double X,double Y,double W,double Height,C Color,Point UV,Point Span)
{
    if(!Image || W<=0 || Height<=0 || !Image->GetResource())return;
    Flush();
    FCanvasTileItem Tile(Map({X,Y}),Image->GetResource(),Point(W,Height)*S,UV,UV+Span,Color);
    Tile.BlendMode=SE_BLEND_Translucent;
    Canvas.DrawItem(Tile);
}
void FUI::Pic(const FString& Name,double X,double Y,double W,double Height,C Color)
{
    Pic(H.Icon(Name),X,Y,W,Height,Color);
}
void FUI::Sign(ESign What,double X,double Y,double D,C Color)
{
    const auto I=int(What);
    Pic(H.Icon(TEXT("Signs")),X-D*.5,Y-D*.5,D,D,Color,Point((I%8)*.125,(I/8)*.25),Point(.125,.25));
}

FSlateFontInfo FUI::Face(EType Family,double Pixels)
{
    auto& Font=H.Fonts.FindOrAdd(int(Family));
    if(!Font)
    {
        const TCHAR* Files[]={TEXT("Reef-Medium.ttf"),TEXT("Reef-Bold.ttf"),TEXT("BarlowCondensed-ExtraBold.ttf"),TEXT("ArchivoBlack-Regular.ttf"),TEXT("DroidSansMono.ttf")};
        FString Folder=Family==Mono?FPaths::EngineContentDir()/TEXT("Slate/Fonts"):FPaths::ProjectContentDir()/TEXT("Type");
        Font=MakeShared<FCompositeFont>(NAME_None,Folder/Files[int(Family)],EFontHinting::Auto,EFontLoadingPolicy::LazyLoad);
    }
    return FSlateFontInfo(Font,FMath::Max(6.f,float(FMath::RoundToInt(Pixels*S*.75))));
}
Point FUI::Measure(const FString& Value,double Size,EType Family)
{
    auto Font=Face(Family,Size);
    auto& App=FSlateApplication::Get();
    auto Metric=App.GetRenderer()->GetFontMeasureService();
    Point Result(Metric->Measure(FStringView(Value),Font));
    return Result/S;
}
double FUI::Text(const FString& Value,double X,double Y,double Size,C Color,EType Family,EAlign Align,double Limit,double Shadow)
{
    if(Color.A<.002 || Value.IsEmpty())return 0;
    Point Bounds=Measure(Value,Size,Family);
    float Fit=(Limit>0 && Bounds.X>Limit)?float(Limit/Bounds.X):1.f;
    double Lead=Align==Center?-.5:Align==Right?-1.:0.;
    double Adjust=Family==Tall?.02:Family==Heavy?.005:Family==Mono?.016:.025;
    Point P0=Map({X+Bounds.X*Lead*Fit,Y-(.5*Bounds.Y+Size*Adjust)*Fit});
    P0.X=FMath::RoundToDouble(P0.X);
    P0.Y=FMath::RoundToDouble(P0.Y);
    FCanvasTextItem Item(P0,FText::FromString(Value),Face(Family,Size),Color);
    // FCanvasSimpleTextItem checks the UFont cache mode even when it
    // draws from a supplied composite face. Keep one runtime cache owner.
    if(!H.FontBridge)
    {
        H.FontBridge=NewObject<UFont>(&H,NAME_None,RF_Transient);
        H.FontBridge->FontCacheType=EFontCacheType::Runtime;
    }
    Item.Font=H.FontBridge;
    Item.Scale=Point(Fit,Fit);
    if(Shadow>0)Item.EnableShadow(Tint(Night,.88*Color.A),Point(S*Shadow*.4,S*Shadow));
    Flush();
    Canvas.DrawItem(Item);
    return Bounds.X*Fit;
}
// Queue cards are previews. Keep a fixed font size even for the full
// prompt limit, pasted line breaks, emoji and a single unbroken word.
FString FUI::ClipLine(FString Value,double Size,EType Family,double Width)
{
    for(TCHAR& Ch:Value)if(FChar::IsWhitespace(Ch))Ch=TEXT(' ');
    Value.TrimStartAndEndInline();
    if(Measure(Value,Size,Family).X<=Width)return Value;
    const FString Tail(TEXT("…"));
    auto Breaks=FBreakIterator::CreateCharacterBoundaryIterator();
    Breaks->SetStringRef(Value);
    int Low=0,High=Value.Len();
    while(High-Low>1)
    {
        const int Mid=(Low+High)/2;
        const int End=Breaks->MoveToCandidateBefore(Mid+1);
        if(End<=Low){High=Mid;continue;}
        if(Measure(Value.Left(End)+Tail,Size,Family).X<=Width)Low=End;
        else High=End;
    }
    FString Prefix=Value.Left(Low).TrimEnd();
    int Space=0;
    if(Prefix.FindLastChar(TEXT(' '),Space) && Space>=Low-7 && !FChar::IsWhitespace(Value[Low]))
        Prefix=Prefix.Left(Space).TrimEnd();
    return Prefix+Tail;
}
TArray<FString> FUI::Wrap(const FString& Value,double Size,EType Family,double W,int MaxRows)
{
    TArray<FString> Words,Lines;
    Value.ParseIntoArrayWS(Words);
    FString Current;
    for(auto& Word:Words)
    {
        if(!Current.IsEmpty() && Measure(Current+TEXT(" ")+Word,Size,Family).X>W)
        {
            Lines.Add(Current);
            Current.Reset();
        }
        if(!Current.IsEmpty())Current+=TEXT(" ");
        for(TCHAR Ch:Word)
        {
            Current.AppendChar(Ch);
            if(Measure(Current,Size,Family).X>W)
            {
                Lines.Add(Current.LeftChop(1));
                Current=FString::Chr(Ch);
            }
        }
    }
    if(!Current.IsEmpty())Lines.Add(Current);
    if(Lines.Num()>MaxRows)
    {
        Lines.SetNum(MaxRows);
        Lines.Last()=Lines.Last().LeftChop(2)+TEXT("…");
    }
    return Lines;
}
void FUI::Key(const FString& Label,double X,double Y,double Width,double Height)
{
    Box(X-Width*.5,Y-Height*.5+2,Width,Height,Tint(Night,.91),4);
    Box(X-Width*.5,Y-Height*.5,Width,Height,Tint(Paper,.97),4);
    Text(Label,X,Y,16,Night,Bold,Center,Width-5);
}
void FUI::Button(const FString& Name,const FString& Label,double X,double Y,double W,double Height,bool Primary,int Symbol,bool Enabled)
{
    if(Enabled)Tap(Name,X,Y,W,Height);
    bool Hover=Enabled && Hot(Name);
    bool Pressed=Hover && P.MouseHold;
    double Raise=Pressed?3.:Hover?-2.:0.;
    double Slant=Height*.135;
    C Fill=Primary?(Hover?Paper:Lime):(Hover?Hue(0x3e538f):Hue(0x293661,.97));
    C TextColor=Primary?Night:Paper;
    if(!Enabled){Fill=Hue(0x3d476d,.8);TextColor=Soft;}
    Cut(X,Y+(Primary?6:4),W,Height,Primary?Hue(0x567534):Tint(Night,.73),Slant,7);
    Cut(X,Y+Raise,W,Height,Fill,Slant,7);
    double YM=Y+.5*Height+Raise;
    bool HasSign=Symbol>=0;
    double FontSize=Primary?Height*.495:Height*.368;
    EType Family=Primary?Tall:Bold;
    double IconSize=Height*(Primary?.488:.43);
    double Width=Measure(Label,FontSize,Family).X;
    double Max=W-25-(HasSign?IconSize+11:0);
    double GX=X+.5*W-(FMath::Min(Width,Max)+(HasSign?IconSize+11:0))*.5;
    if(HasSign && !Primary)
    {
        Sign(ESign(Symbol),GX+.5*IconSize,YM,IconSize,TextColor);
        GX+=IconSize+11;
    }
    auto Used=Text(Label,GX,YM,FontSize,TextColor,Family,Left,Max);
    if(HasSign && Primary)Sign(ESign(Symbol),GX+Used+12+IconSize*.5+(Hover?4.:0.),YM,IconSize,TextColor);
}
void FUI::Small(const FString& Name,int Symbol,double X,double Y,double Width,bool On)
{
    Tap(Name,X-Width*.5,Y-Width*.5,Width,Width);
    C Shade=Hot(Name)?Paper:On?Lime:Tint(Night,.72);
    Box(X-Width*.5,Y-Width*.5,Width,Width,Shade,Width*.25);
    Sign(ESign(Symbol),X,Y,Width*.57,Hot(Name)||On?Night:Paper);
}
void FUI::Pill(const FString& Value,double X,double Y,C Label,C Fill)
{
    double Width=Measure(Value,16,Bold).X+26;
    Cut(X,Y-14,Width,28,Fill,5,5);
    Text(Value,X+.5*Width,Y,16,Label,Bold,Center);
}
void FUI::Portrait(const FString& Id,double X,double Y,double Width,bool Active,const FString& Tag)
{
    bool Selected=Active || Hot(Tag);
    const bool Preview=Tag.StartsWith(TEXT("star.")) && P.Service && P.Service->LabItem(Id) && !P.Service->HasSyncedSkin(Id);
    auto* Tex=Preview?P.Service->LabPortrait(Id):H.Icon(Id);
    C BaseColor=Id.StartsWith(TEXT("sumi"))?Hue(0xd1614c):Id.StartsWith(TEXT("sol"))?Hue(0x5374ac):
          Id.StartsWith(TEXT("kiko"))?Hue(0xef9e48):Id.StartsWith(TEXT("dash"))?Hue(0x368a97):Hue(0x6753a6);
    Box(X-3,Y-3,Width+6,Width+6,Active?Lime:Selected?Paper:Tint(Paper,.24),11);
    Box(X,Y,Width,Width,BaseColor,8);
    if(Tex)Pic(Tex,X+2,Y+2,Width-4,Width-2);
    else Sign(Star,X+Width*.5,Y+Width*.5,Width*.6,Lime);
    if(!Tag.IsEmpty())Tap(Tag,X-3,Y-3,Width+6,Width+6);
}
void FUI::Field(const FString& Id,const FString& Value,const FString& Hint,double X,double Y,double W,double Height,bool Selected)
{
    Tap(Id,X,Y,W,Height);
    const double Margin=20;
    Box(X-2,Y-2,W+4,Height+4,Selected?Lime:Hot(Id)?Paper:Tint(Soft,.67),13);
    Box(X,Y,W,Height,Hue(0x101733,.97),12);
    FString Line=Value.IsEmpty()?Hint:Value;
    if(Selected && P.SelectingAll)Box(X+10,Y+7,W-20,Height-14,Tint(Sea,.22),8);
    bool Multi=Height>80;
    const float FontSize=Multi?23.f:21.f;
    auto Lines=Multi?Wrap(Line,FontSize,Normal,W-2*Margin,5):TArray<FString>{Line};
    int Rows=Multi?FMath::FloorToInt((Height-15)/29.):1;
    int Start=FMath::Max(0,Lines.Num()-Rows);
    for(int I=Start;I<Lines.Num();++I)
    {
        const double Mid=Y+(Multi?28.+29*(I-Start):.5*Height);
        double Used=Text(Lines[I],X+Margin,Mid,FontSize,Value.IsEmpty()?Soft:Paper,Normal,Left,W-2*Margin);
        if(Selected && !P.SelectingAll && I+1==Lines.Num() && FMath::Frac(T*1.9f)<.61)
            Rect(X+Margin+(Value.IsEmpty()?0.:Used+2.),Mid-12,2.,23.,Lime);
    }
}
}
