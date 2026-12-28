#pragma once
#include "NightStructure.h"

// Shared construction example. The ground room and its open loft have
// separate chest sockets. Gameplay tests break the west wall, then remove
// the last loft support. No floating window, lamp or treasure is permitted.
namespace NightWorkshop
{
inline void Loft(FNightLandscape& Site,FVector Foot,double Yaw)
{
    using V=FVector;
    using T=ENightPart;
    using Paint=Reef::FPaint;
    FNightBuild B(Site,Foot,Yaw);
    const Paint Lime(0xffdfa6),Oak(0x73354a),Tile(0x278e84),Gold(0xffbe50,.39f,.38f);
    const Paint Teak(0xac5945),Lacquer(0x254058),Sea(0x14666d),Trim(0xffe1a1),Brass(0xcd7942,.48f,.38f);
    const int West=B.Panel(T::Timber);
    // The whole facade has one blocking shape and one HP pool. Recess the
    // painted glass to keep the face of the window at the actual strike plane.
    B.Block(West,V(0,-448,150),V(478,16,180));
    B.Box(West,V(0,-451,150),V(478,13,180),Lime);
    for(int S:{-1,1})
    {
        B.Box(West,V(287*S,-435,151),V(191,3,83),Lime);
        B.Box(West,V(441*S,-429,160),V(11,9,170),Oak);
    }
    B.Box(West,V(0,-435,282),V(478,3,48),Lime);
    B.Box(West,V(0,-435,19),V(478,3,49),Sea);
    for(int I=-11;I<=11;++I)B.Box(West,V(39*I,-432,34),V(1.5,1.1,32),Tile);
    B.Box(West,V(0,-430,6),V(455,3,6),Lacquer);
    B.Box(West,V(0,-430,66),V(456,4,4),Oak);
    B.Box(West,V(0,-429,70),V(456,3,1.3),Gold);
    B.Box(West,V(0,-429,290),V(458,4,9),Oak);
    B.Box(West,V(0,-427,281),V(458,3,2),Teak);
    B.Box(West,V(0,-435.7,151),V(96,2.1,83),Lacquer);
    for(int I=0;I<6;++I)
    {
        const double X=-72.5+I*29;
        B.Box(West,V(X,-433.1,154),V(13.2,.9,68),Paint(0xffbd5d,.29f,.05f,.64f));
        B.Box(West,V(X,-432.12,197),V(13.2,.11,24.8),Paint(0xffe6a9,.31f,0,.8f));
        B.Box(West,V(X,-432.12,101),V(13.2,.11,15),Paint(0xf88c42,.32f,.09f,.46f));
    }
    for(int I=-3;I<=3;++I)
        B.Box(West,V(I*29,-433,154),V(1.4,1.,69),Brass);
    for(double Z:{116.,172.})B.Box(West,V(0,-432.3,Z),V(86,.39,1.8),Oak);
    for(int S:{-1,1})
    {
        B.Box(West,V(92*S,-431,154),V(5,5,76),Oak);
        B.Box(West,V(88*S,-428,154),V(1.4,2.5,74),Teak);
        B.Box(West,V(0,-431,154+73*S),V(98,5,5),Oak);
    }
    B.Box(West,V(0,-428,78),V(105,9,3),Teak);
    B.Box(West,V(0,-430,231),V(101,6,2),Gold);

    // A framed mariner's rose. Every part, including the lamp's light
    // source, belongs to West and vanishes with it.
    const FQuat Inset(V::ForwardVector,-PI*.5);
    auto Rose=[&](double X,double Y,double Z,double S)
    {
        auto P=[&](double H,double U,double W){return V(X+H*S,Y+U*S,Z+W*S);};
        B.Box(West,P(0,0,0),V(57,3,67)*S,Oak);
        B.Box(West,P(0,3,0),V(52,1,62)*S,Gold);
        B.Box(West,P(0,4,0),V(49,1,59)*S,Lacquer);
        auto& Dr=B.Art(West);
        Dr.Drum(B.At(P(0,5,0)),42*S,1*S,Sea,36,B.Turn(Inset));
        for(double Radius:{33.,41.})
            Dr.Hoop(B.At(P(0,6,0)),Radius*S,.86*S,Gold,40,5,B.Turn(Inset));
        for(int I=0;I<8;++I)
        {
            const double A=I*PI*.25;
            const V N(FMath::Sin(A),0,FMath::Cos(A)),W(N.Z,0,-N.X);
            const V C=P(0,7,0),Point=C+(I%2?24.:I==0?49.:37.)*S*N;
            const V Seat=C+N*S*8;
            const double Span=(I%2?4.5:7.)*S;
            // A folded seam along each ray catches a different light.
            const V Ridge=C+V(0,1.9*S,0);
            Dr.Quad(B.At(Ridge),B.At(Point),B.At(Seat+W*Span),B.At(C+W*(Span*.63)+N*S*2),I%2?Brass:Trim);
            Dr.Quad(B.At(Ridge),B.At(C-W*(Span*.63)+N*S*2),B.At(Seat-W*Span),B.At(Point),I%2?Tile:Gold);
        }
        Dr.Globe(B.At(P(0,10,0)),V(7,2,7)*S,Gold,12,B.Turn());
        Dr.Globe(B.At(P(0,12,0)),V(4,1.6,4)*S,Tile,12,B.Turn());
    };
    Rose(-211,-428,161,.86);
    Rose(372,-428,164,.92);
    B.Box(West,V(-141,-429,195),V(9,4,23),Sea);
    B.Rod(West,V(-141,-427,180),V(-141,-399,204),2.5,Brass);
    B.Rod(West,V(-141,-428,205),V(-141,-391,205),3.5,Gold);
    B.Rod(West,V(-141,-394,207),V(-141,-394,196),2.,Brass);
    const V Bulb(-141,-394,173);
    auto& Lamp=B.Art(West);
    Lamp.Lathe(B.At(Bulb),15,25,21,6,Sea,8);
    Lamp.Lathe(B.At(Bulb),-23,-16,8,18,Sea,8);
    Lamp.Lathe(B.At(Bulb),-16,15,13,16,Paint(0xffb13f,.44f,0,1.8f),8);
    for(double Z:{-16.,15.})Lamp.Hoop(B.At(Bulb+V(0,0,Z)),Z>0?18.:15.,2.,Gold,16);
    for(int I=0;I<4;++I)
    {
        const V R(FMath::Sin(PI*I*.5),FMath::Cos(PI*I*.5),0);
        B.Rod(West,Bulb+R*14-V(0,0,16),Bulb+R*17+V(0,0,16),1.6,Brass);
    }
    B.Kindle(West,B.At(Bulb),17.);
    // Two jambs form the outside entry. The lintel is a separate part.
    int Beam=B.Panel(T::Timber);
    B.Solid(Beam,V(-464,0,283),V(15,432,40),Oak);
    for(int S:{-1,1})
    {
        const int Jamb=B.Panel(T::Masonry);
        B.Solid(Jamb,V(-464,272*S,114),V(15,160,129),Lime);
        B.RestOn(Beam,Jamb);
    }
    int End=B.Panel(T::Masonry);
    B.Solid(End,V(464,0,150),V(15,432,180),Lime);
    int East=B.Panel(T::Timber);
    B.Solid(East,V(0,448,150),V(478,16,180),Tile);
    int LoftFloor=B.Panel(T::Floor);
    // The stair landing, each plank and every end cap are one floor.
    // Leave a shadow gap between planks. All of the tops sit at Z 316.
    B.Block(LoftFloor,V(300,0,306),V(149,432,10));
    B.Box(LoftFloor,V(300,0,305),V(149,432,9),Oak);
    const Paint Boards[]={Paint(0xb9614c),Paint(0x9f5044),Paint(0xab5545),Paint(0xbc664c),Paint(0xb35a43)};
    FRandomStream Grain(131);
    for(int I=0;I<10;++I)
    {
        const double X=165.9+29.8*I;
        double From=-432.;
        for(int J=0;J<4;++J)
        {
            const double To=J<3?-216.+216*J+Grain.FRandRange(-85.f,85.f):432.;
            const double Y=(From+To)*.5;
            const auto Color=Boards[Grain.RandRange(0,4)];
            B.Box(LoftFloor,V(X,Y,314.98),V(14.55,(To-From)*.5-.48,1.02),Color);
            for(int S:{-1,1})
            {
                const V At(X+9*S,From+5,315.98);
                B.Art(LoftFloor).Drum(B.At(At),.89,.18,Brass,6);
            }
            From=To;
        }
    }
    B.Box(LoftFloor,V(151.,0,304),V(1.5,431,4),Sea);
    B.Box(LoftFloor,V(150.,0,310),V(1.3,431,1.7),Gold);
    // A low coping and brass brackets give the top of the wall a silhouette.
    B.Box(End,V(464,0,328),V(16,432,2),Sea);
    B.Box(End,V(449,0,324),V(1,432,2),Brass);
    for(int I=-3;I<=3;++I)
    {
        B.Box(End,V(449,I*135,323),V(1.4,6,7),Gold);
        B.Box(End,V(464,I*135,330),V(16,6,1),Gold);
    }
    B.Box(End,V(448,0,31),V(1.2,432,40),Sea);
    B.Box(End,V(447,0,74),V(2,432,3),Gold);
    for(int I=-5;I<=5;++I)B.Box(End,V(448,I*83,174),V(1.6,3,94),Teak);
    for(int S:{-1,1})B.Box(End,V(448,417*S,150),V(2,10,151),Oak);
    B.Box(End,V(446,0,253),V(3,432,9),Oak);
    B.RestOn(LoftFloor,End);
    B.RestOn(LoftFloor,West);
    B.RestOn(LoftFloor,East);
    B.Stairs(V(-230,249,0),0.,381.,316.,214.,Gold,Oak);
    // The permanent terracotta inlay never carries the gallery.
    const int Hearth=B.Paving();
    for(int I=-6;I<=6;++I)for(int J=-6;J<=6;++J)
    {
        const int Ring=FMath::Max(FMath::Abs(I),FMath::Abs(J));
        const Paint Dye=Ring==5?Sea:(Ring==4?Tile:Boards[Grain.RandRange(0,4)]);
        B.Box(Hearth,V(69*I,66*J,-.79),V(33.9,32.4,1.),Dye);
        if(Ring==5 && ((I+J)%2==0))
            B.Box(Hearth,V(69*I,66*J,.23),V(7,7,.05),Gold,FQuat(V::UpVector,PI*.25));
    }
    B.Chest(V(271,-297,0),PI);
    B.Chest(V(300,-292,316),PI*.5,LoftFloor);
    B.Walk({V(-650,0,0),V(-230,0,0),V(118,-270,0)});
    B.Walk({V(-650,0,0),V(-355,0,0),V(-355,249,0),V(-230,249,0),
            V(151,249,316),V(300,249,316),V(300,-135,316)});
}
}
