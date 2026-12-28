#include "NightCanvas.h"
#include "NightPilot.h"

namespace Ink
{
void FUI::MatchReport()
{
    const auto& Rows=P.ReportRows;
    const bool Crew=Rows.Num()>1;
    FNightRoundLine Team;
    for(const auto& Row:Rows)Team.Include(Row);
    const bool Won=P.Position==1;
    const C Accent=Won?Sun:Sea;
    const auto& You=Rows[0];
    Rect(L,Y0,R-L,Y1-Y0,Tint(Night,.79));
    const double Top=125.+(4-Rows.Num())*18;
    const double X=185,Width=1230;
    Sign(Won?Crown:Target,X+24,Top+1,48,Accent);
    Text(Crew?TEXT("SQUAD STATS"):TEXT("MATCH STATS"),X+66,Top,60,Paper,Tall);
    Text(FString::Printf(TEXT("#%d  /  %d"),P.Position,P.FieldSize),X+Width-174,Top,44,Accent,Tall,Right,245);
    Sign(Clock,X+Width-118,Top,29,Paper);
    Text(FString::Printf(TEXT("%d:%02d"),P.PlayedSeconds/60,P.PlayedSeconds%60),X+Width-5,Top,28,Paper,Bold,Right,83);

    // Keep the local fighter on the first line on every client. A shotgun
    // blast is a single shot, however many pellets or targets connected.
    const double At=Top+75;
    auto Highlight=[&](int I,int Symbol,const TCHAR* Label,const FString& Value,C Tone)
    {
        const double Start=X+I*311.;
        Cut(Start,At,297,106,Hue(0x152549,.97),11,13);
        Sign(ESign(Symbol),Start+37,At+54,39,Tone);
        Text(Label,Start+74,At+28,17,Tone,Bold,Left,211);
        Text(Value,Start+74,At+70,45,Paper,Tall,Left,208);
    };
    Highlight(0,Target,TEXT("YOUR ELIMINATIONS"),FString::FromInt(You.Eliminations),Lime);
    Highlight(1,Shield,TEXT("DAMAGE DEALT"),FString::FromInt(You.Damage),Sea);
    Highlight(2,Dual,TEXT("SHOTS HIT"),FString::Printf(TEXT("%d / %d"),You.Hits,You.Shots),Sun);
    Highlight(3,Heal,TEXT("RESCUES"),FString::FromInt(You.Revives+You.Recalls),Lilac);
    const double Head=At+157;
    const double Steps[]={351.,457.,575.,693.,824.,960.,1084.,1197.};
    const TCHAR* Column[]={TEXT("Elims"),TEXT("Downs"),TEXT("Dealt"),TEXT("Taken"),TEXT("Accuracy"),TEXT("Revives"),TEXT("Returns"),TEXT("Chests")};
    Text(TEXT("PLAYER"),X+23,Head,19,Sea,Tall);
    for(int J=0;J<8;++J)Text(Column[J],X+Steps[J],Head,18,Sea,Bold,Right);
    auto LineItem=[&](const FNightRoundLine& Row,int I,bool Total)
    {
        const double Mid=Head+51+I*56;
        const bool Mine=I==0;
        Box(X,Mid-25,Width,50,Total?Tint(Sea,.18):Mine?Hue(0x28447a,.97):Hue(0x152549,.95),8);
        const C Color=Total?Sea:Mine?Lime:Paper;
        if(Mine || Total)Rect(X+2,Mid-18,4,36,Color);
        Text(Total?TEXT("Squad total"):Row.Name,X+23,Mid,21,Color,Bold,Left,204);
        if(Mine)Text(TEXT("YOU"),X+244,Mid,18,Lime,Tall,Center);
        int Values[]={Row.Eliminations,Row.Knockdowns,Row.Damage,Row.Taken,0,Row.Revives,Row.Recalls,Row.Chests};
        for(int J=0;J<8;++J)Text(J==4?Row.Accuracy():FString::FromInt(Values[J]),X+Steps[J],Mid,23,Total?Sea:Paper,Bold,Right,90);
    };
    for(int I=0;I<Rows.Num();++I)LineItem(Rows[I],I,false);
    if(Crew)LineItem(Team,Rows.Num(),true);
    const double Foot=Head+50+(Rows.Num()+int(Crew)-1)*56+79.;
    Text(Crew?TEXT("Returns count teammates brought back at an ambulance."):TEXT("Accuracy counts shots that damaged a player. A shotgun blast counts once."),
         X,Foot,19,Paper,Normal,Left,864);
    Button(TEXT("report"),TEXT("BACK TO RESULTS"),X+Width-319,Foot-34,319,68,true,Back);
}
}
