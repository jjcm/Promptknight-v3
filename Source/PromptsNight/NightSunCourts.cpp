#include "NightStructure.h"
#include "NightLandscape.h"
#include "NightSunshade.h"

// The two courts sit on the hotel's levelled cut. Keep an open promenade
// underneath the balconies between the outer wall and the garden furniture.
namespace ShoalArt
{
namespace SunCourtsArt
{
using V=FVector;
using Ink=Reef::FPaint;
const Ink Grout(0x453034,.82f),Frame(0x933931,.59f),Dark(0x123843,.29f,.16f),
    Pearl(0xffe1bd,.34f,.09f),Jade(0x1e776c,.32f,.08f),Shell(0xeec492,.53f),
    Ebony(0x181b39,.24f,.22f),Gold(0xe19c3b,.29f,.60f),Citrine(0xffcc58,.29f,.30f,.14f),
    Sea(0x13ac9b,.32f,.21f),Ruby(0xbc333c,.30f,.22f);

struct FCourts
{
    FNightBuild& K;
    static constexpr double BoardY=-2480.;
    static constexpr double PoolY=2440.;

    // A knight with a swept mane, a gold bit and a contrasting halter.
    // The silhouette faces the opposite rank, regardless of lot rotation.
    void Horse(int Id,V Base,double Side,Ink Stone,Ink Band)
    {
        auto& Mesh=K.Art(Id);
        auto At=[&](double Across,double Ahead,double Z)
        {
            return K.At(Base+V(Across,-Side*Ahead,Z));
        };
        auto Tilt=[&](double Angle){return K.Turn(FQuat(V::ForwardVector,Side*Angle));};
        auto Shape=[&](double Across,double Ahead,double Z,V Size,Ink Tone,double Angle)
        {
            Mesh.Globe(At(Across,Ahead,Z),Size,Tone,12,Tilt(Angle));
        };
        Shape(0,-11,88,V(22.,23.,43.),Stone,-.23);
        Shape(0,-7,111,V(18.,21.,38.),Stone,.34);
        Shape(0,10,132,V(20.,30.,21.),Stone,.14);
        Shape(0,31,122,V(15.,26.,15.),Stone,.56);
        Shape(0,47,112,V(16.,13.,14.),Stone,.56);
        Shape(0,38,118,V(16.8,5.,16.),Band,.56);
        for(double S:{-1.,1.})
        {
            Shape(S*11.,-1,151,V(5.,6.,14.),Stone,-.27);
            Shape(S*18.8,16,135,V(2.8,4.6,4.4),Gold,.27);
            Shape(S*21.,17,135,V(1.4,2.2,2.6),Ebony,.27);
            Shape(S*12.,52,116,V(2.7,3.5,2.5),Dark,.15);
            Mesh.Rod(At(S*16,39,118),At(S*20,-2,125),1.9,Gold,6);
            Mesh.Rod(At(S*20,-2,125),At(S*12,-9,145),2.,Band,6);
            Mesh.Globe(At(S*17,39,118),V(3.4),Gold,8);
        }
        for(int I=0;I<6;++I)
        {
            const double T=I/5.;
            Shape(0.,-11.-24.*T-8.*sin(T*UE_DOUBLE_PI),140.-57.*T,
                V(10.,19.-9.*T,8.),I==0?Gold:Band,-.48);
        }
        K.Block(Id,Base+V(0,Side*10.,101.),V(21.,22.,47.));
        K.Block(Id,Base+V(0,-Side*33.,125.),V(16.,25.,16.),FQuat(V::ForwardVector,Side*.48));
    }

    void Piece(int File,int Rank,TCHAR Kind,bool White)
    {
        const V L(-630.+180.*File,BoardY+630.-180.*Rank,4.);
        const int Id=K.Panel(ENightPart::Prop,Kind=='P'?65:105);
        const Ink Stone=White?Pearl:Ebony;
        const Ink Band=White?Ruby:Sea;
        const bool Pawn=Kind=='P',Knight=Kind=='N',Royal=Kind=='Q'||Kind=='K';
        const int Sides=Pawn?12:16;
        const double R=Pawn?39.:48.;
        const V Root=K.At(L);
        auto& Mesh=K.Art(Id);
        auto Turned=[&](double Low,double High,double Foot,double Head,Ink Tone)
        {
            Mesh.Lathe(Root,Low,High,Foot,Head,Tone,Sides,0.,2.*UE_DOUBLE_PI,K.Heading);
        };
        // Each coloured fillet is part of a continuous turned profile.
        Turned(0.,5.,R-3.,R,Stone);
        Turned(5.,10.,R,R,Gold);
        Turned(10.,17.,R,R-4.,Stone);
        Turned(17.,22.,R-4.,R-13.,Stone);
        Turned(22.,27.,R-13.,R-13.,Band);
        Turned(27.,32.,R-13.,R-8.,Gold);
        const double Neck=Pawn?62.:Knight?50.:Royal?122.:98.;
        const double Stem=Pawn?14.:Royal?16.:Kind=='B'?14.:22.;
        Turned(32.,40.,R-8.,R-16.,Stone);
        Turned(40.,Neck,R-16.,Stem,Stone);
        Turned(Neck,Neck+5.,Stem,Stem+10.,Gold);
        Turned(Neck+5.,Neck+11.,Stem+10.,Stem+6.,Band);
        Turned(Neck+11.,Neck+11.,Stem+6.,0.,Stone);
        K.Block(Id,L+V(0,0,16),V(R*.82,R*.82,16.));
        K.Block(Id,L+V(0,0,(Neck+43.)*.5),V(Stem+3.,Stem+3.,(Neck-21.)*.5));
        if(Knight)
        {
            Horse(Id,L,White?1.:-1.,Stone,Band);
            return;
        }
        const V Tip=L+V(0,0,Neck+11.);
        const V Cap=K.At(Tip);
        if(Pawn)
        {
            Mesh.Globe(Cap+V(0,0,18),V(24.,24.,24.),Stone,12);
            K.Block(Id,Tip+V(0,0,20),V(20.,20.,22.));
        }
        else if(Kind=='R')
        {
            Turned(109.,119.,25.,39.,Stone);
            Turned(119.,126.,39.,39.,Stone);
            Turned(126.,129.,39.,39.,Gold);
            Turned(129.,129.,39.,0.,Stone);
            for(int J=0;J<8;++J)
            {
                const FQuat A(V::UpVector,J*UE_DOUBLE_PI/4.);
                K.Box(Id,Tip+A.RotateVector(V(30.,0.,28.)),V(8.,7.,9.),Stone,A);
            }
            K.Block(Id,Tip+V(0,0,18),V(32.,32.,18.));
        }
        else if(Kind=='B')
        {
            Mesh.Globe(Cap+V(0,0,26),V(23.,23.,31.),Stone,14);
            Mesh.Drum(Cap+V(0,0,39),22.,5.,Gold,14,K.Turn(FQuat(V::ForwardVector,.66)));
            Mesh.Globe(Cap+V(0,0,57),V(7.),Band,10);
            K.Block(Id,Tip+V(0,0,28),V(19.,19.,29.));
        }
        else
        {
            Turned(133.,157.,20.,32.,Stone);
            Turned(157.,165.,32.,33.,Gold);
            Turned(165.,165.,33.,0.,Band);
            Mesh.Globe(Cap+V(0,0,32.),V(25.,25.,17.),Stone,14);
            for(int J=0;J<8;++J)
            {
                const FQuat A(V::UpVector,J*UE_DOUBLE_PI/4.);
                const V Pin=Tip+A.RotateVector(V(Kind=='K'?33.:39.,0.,Kind=='K'?39.:54.));
                K.Rod(Id,Tip+A.RotateVector(V(28.,0.,26.)),Pin,4.,Gold,7);
                Mesh.Globe(K.At(Pin),V(5.5),Citrine,8);
            }
            const bool King=Kind=='K';
            if(King)
            {
                K.Box(Id,Tip+V(0,0,65.),V(5.,5.,19.),Gold);
                K.Box(Id,Tip+V(0,0,70.),V(15.,4.7,4.6),Citrine);
            }
            else Mesh.Globe(Cap+V(0,0,51.),V(9.),Gold,10);
            K.Block(Id,Tip+V(0,0,21.),V(26.,26.,21.));
            K.Block(Id,Tip+V(0,0,King?63.:50.),V(8.,8.,King?21.:8.));
        }
    }


    // Limestone promenade. The saw cuts are staggered, with a narrow
    // border of glazed lozenges in the colour of the matching garden.
    // Like the court mosaics these have no raised collision lip.
    void Walks()
    {
        const Ink Sills[]={Ink(0xd4a16f,.71f),Ink(0xdfad7d,.69f),Ink(0xe0b381,.68f),
            Ink(0xc59872,.7f),Ink(0xeec591,.67f),Ink(0xdbab7d,.65f)};
        auto Walk=[&](V From,double Distance,double Bear,int Steps,Ink Accent)
        {
            const int Id=K.Paving();
            const FQuat R(V::UpVector,Bear);
            const double Long=Distance/Steps;
            auto Tile=[&](double Start,double End,double Near,double Far,double H,Ink Paint)
            {
                const V C=From+R.RotateVector(V((Start+End)*.5,(Far+Near)*.5,0.));
                const V U=R.RotateVector(V((End-Start)*.5,0,0)),W=R.RotateVector(V(0,(Far-Near)*.5,0));
                const V Here=C+V(0,0,H);
                K.Art(Id).Quad(K.At(Here-U-W),K.At(Here+U-W),K.At(Here+U+W),K.At(Here-U+W),Paint);
            };
            K.Box(Id,From+R.RotateVector(V(Distance*.5,0.,-18.)),V(Distance*.5,140.,20.),Grout,R);
            for(int Stripe=0;Stripe<4;++Stripe)
            {
                const double Y=-114.+57.*Stripe;
                for(int J=0;J<Steps+(Stripe%2);++J)
                {
                    const double Start=(J-.5*(Stripe%2))*Long,End=Start+Long;
                    Tile(FMath::Max(0.,Start)+.9,FMath::Min(End,Distance)-.9,Y+.9,Y+56.1,3.25,
                        Sills[(J*5+Stripe*3+J/3+2*(Stripe%3))%6]);
                }
            }
            for(double D:{-1.,1.})
            {
                const double Y=D*127.;
                Tile(0.,Distance,Y-12.,Y+12.,3.,Accent);
                for(int J=0;J<Steps;++J)
                {
                    const V C=From+R.RotateVector(V((J+.5)*Long,Y,3.35));
                    const V U=R.RotateVector(V(17.,0,0)),W=R.RotateVector(V(0,7.,0));
                    K.Art(Id).Quad(K.At(C-U),K.At(C-W),K.At(C+U),K.At(C+W),Shell);
                }
            }
        };
        Walk(V(-2680.,-1480.,0.),5360.,0.,41,Dark);
        Walk(V(-2680.,1480.,0.),5360.,0.,41,Jade);
        for(double S:{-1.,1.})
        {
            // Both side walks land at the outer ends of the valet
            // beds, preserving the straight route along the gallery.
            Walk(V(S*2830.,-1620.,0.),1709.,UE_DOUBLE_PI*.5,13,Dark);
            for(double D:{-1.,1.})
            {
                const Ink Accent=D<0?Dark:Jade;
                const int Id=K.Paving();
                auto Brick=[&](double U,double W,double X,double Y,Ink Paint)
                {
                    K.Box(Id,V(S*U,D*W,-6.),V(X,Y,9.4),Paint);
                };
                for(int J=0;J<3;++J)
                    Brick(2685.,1390.+90.*J,4.5,44.,Sills[2*J]);
                // Each arch has its own approach. Pull paving into the
                // grass in shorter slabs where the planting starts.
                for(int J=0;J<4;++J)
                {
                    Brick(1390.,1671.+100.*J,101.,48.,J%2?Shell:Sills[1]);
                    Brick(1537.,1671.+100.*J,41.,48.,J%2?Sills[1]:Shell);
                    Brick(1274.,1671.+100.*J,9.,47.,Accent);
                    Brick(1592.,1671.+100.*J,9.,47.,Accent);
                }
                Brick(1510.,2420.,323.,347.,Grout);
                auto& M=K.Art(Id);
                for(int I=-3;I<=3;++I)
                    for(int J=-3;J<=3;++J)
                    {
                        const V C=V(1510.*S+91.*I,D*2420.+98.*J,4.5);
                        const V X(44.,0.,0.),Y(0.,47.5,0.);
                        M.Quad(K.At(C-X-Y),K.At(C+X-Y),K.At(C+X+Y),K.At(C-X+Y),
                            FMath::Max(FMath::Abs(J),FMath::Abs(I))==3?Accent:Sills[(37+I*3+J*4+I*J)%6]);
                    }
                for(int J=-1;J<=1;++J)
                {
                    double U=1187.;
                    for(int I=0;I<4;++I)
                    {
                        const double Size=I==3?(D<0.?44.:103.):48.;
                        Brick(U-Size-2.,2420.+J*88.,Size,42.,I%2?Sills[3]:Shell);
                        U-=104.;
                    }
                }
            }
        }
        const int Curb=K.Paving();
        // A few worn steps meet the exact edges of the two mosaics.
        for(int I=-3;I<=3;++I)
        {
            K.Box(Curb,V(106.*I,-1662.,-6.),V(51.,40.,9.),Sills[3+I%3]);
            const double X=93.*I;
            const double Dist=2440.-sqrt(668.*668.-X*X)-11.;
            K.Box(Curb,V(X,(1620.+Dist)*.5,-6.),V(45.,(Dist-1625.)*.5,9.),Sills[3+I%3]);
        }
    }

    // The bench has its own iron frame and can stay standing after the
    // pergola above it has gone. The gaps below its seat are open.
    void Seat(V Root,double S,double Span,Ink Coat)
    {
        const int Bench=K.Panel(ENightPart::Prop,115);
        const Ink Walnut(0x6b3521,.7f),Honey(0xb96634,.61f);
        auto Slat=[&](V Offset,V Half,Ink Dye,double Tilt=0.)
        {
            K.Box(Bench,Root+Offset,Half,Dye,FQuat(V::RightVector,Tilt));
        };
        K.Block(Bench,Root+V(0,0,46),V(33.,Span,5.));
        K.Block(Bench,Root+V(33.*S,0,77.),V(4.,Span,31.),FQuat(V::RightVector,S*.13));
        for(int I=-2;I<=2;++I)
            Slat(V(I*13.,0,48.),V(5.7,Span,2.5),I%2?Honey:Walnut);
        for(int I=0;I<5;++I)
            Slat(V((30.+I*1.42)*S,0,55.+I*11.),V(2.6,Span,4.9),I==4?Gold:I%2?Honey:Walnut,.13*S);
        for(double End:{-1.,1.})
        {
            const double Y=(Span-14.)*End;
            K.Block(Bench,Root+V(0,Y,24.),V(28.,5.,21.));
            for(double D:{-1.,1.})
            {
                const V F=Root+V(D*24.,Y,4.);
                K.Rod(Bench,F,Root+V(D*16.,Y,46.),4.2,Coat);
                Slat(V(D*24.,Y,6.),V(7.,7.,2.),Gold);
                Slat(V(D*16.,Y,53.),V(3.2,3.2,18.),Coat);
            }
            Slat(V(0,Y,41.),V(32.,5.,3.),Coat);
            Slat(V(0,Y,72.),V(29.,5.1,2.7),Gold);
            Slat(V(35.*S,Y,75.),V(2.5,4.,29.),Coat,.13*S);
        }
    }

    void Bough(int Id,V At,int Serial,bool Peach)
    {
        auto& Flora=K.Ribbon(Id);
        const Ink Pine(0x235b34,.08f),Fern(0x529839,.16f),Bud(0x8cb73e,.18f),
            Wine(Peach?0xc83725:0x972875,.115f),Blush(Peach?0xff8956:0xe786bc,.15f,.04f,.06f);
        const double Phase=1.83*Serial;
        for(int J=0;J<7;++J)
        {
            const double A=Phase+J*2.4;
            const V Start=At+Ray(A)*(J+1.)+V(0,0,4.);
            const V Side=Ray(A+UE_DOUBLE_PI*.5)*12.;
            const V Ridge=Start+Ray(A)*21.+V(0,0,13.);
            const V Tip=Start+Ray(A)*(37.+3.*(J%4))+V(0,0,-6.+15.*cos(Phase+J));
            Flora.Quad(K.At(Start),K.At(Ridge-Side-V(0,0,5.)),K.At(Tip),K.At(Ridge),J%2?Fern:Pine);
            Flora.Quad(K.At(Tip),K.At(Ridge+Side-V(0,0,5.)),K.At(Start),K.At(Ridge),J%3?Bud:Fern);
        }
        if(Serial%4==2)return;
        const double A=7.+Serial*.62;
        const V Tip=At+Ray(A)*13.-V(0,0,43.+23.*sin(Phase));
        Flora.Rod(K.At(At),K.At(Tip),1.6,Pine,4);
        for(int J=0;J<6;++J)
        {
            const double T=J*.2,Size=11.-T*7.;
            const V P=FMath::Lerp(At,Tip,T)+Ray(Phase+J*2.4)*(Size*.43);
            Flora.Globe(K.At(P),V(Size,Size,Size*1.6),J<2?Wine:Blush,6);
        }
    }

    void Arbour(double S)
    {
        const int Id=K.Panel(ENightPart::Timber,230);
        const Ink Wood(0xad5029,.65f),Pale(0xd87b41,.66f),Vine(0x45552b,.82f);
        const Ink Lacquer=S<0.?Jade:Dark;
        const V Rest(1510.*S,-2420.*S,0);
        auto At=[&](double U,double W,double Z){return Rest+V(S*U,W,Z);};
        for(double D:{-1.,1.})
        {
            for(double Side:{-1.,1.})
            {
                const double U=176.*D,W=Side*268.;
                K.Block(Id,At(U,W,134.),V(13.,13.,134.));
                K.Box(Id,At(U,W,25.),V(21.,21.,23.),Frame);
                K.Box(Id,At(U,W,51.),V(22.,22.,4.),Shell);
                K.Box(Id,At(U,W,60.),V(17.,17.,5.),Gold);
                K.Box(Id,At(U,W,152.),V(11.,11.,89.),Lacquer);
                K.Box(Id,At(U,W,242.),V(14.,14.,6.),Gold);
                K.Box(Id,At(U,W,253.),V(18.,18.,5.),Shell);
                K.Box(Id,At(U,W,265.),V(22.,22.,7.),Wood);
                K.Rod(Id,At(U,W,197.),At(U,W-Side*89.,273.),9.,Pale,6);
                if(D==Side)
                {
                    V Previous=At(U+14.,W,16.);
                    for(int I=1;I<=22;++I)
                    {
                        const double A=.76*I;
                        const V Spot=At(U+15.*cos(A),W+15.*sin(A),16.+I*12.);
                        K.Rod(Id,Previous,Spot,2.4,Vine,5);
                        Previous=Spot;
                        if(I%6==0 || I==21)Bough(Id,Spot,I,S>0.);
                    }
                }
            }
            K.Box(Id,At(D*176.,0,279.),V(11.,326.,8.),Wood);
            K.Box(Id,At(D*176.,0,287.),V(12.,325.,2.),Pale);
            K.Block(Id,At(D*176.,0,280.),V(11.,326.,9.));
            for(int I=0;I<=10;++I)
            {
                const V Spot=At(184.*D,-291.+58.*I,293.+4.*sin(I*5.));
                if(I%5!=3 || D<0.)
                {
                    K.Rod(Id,At(176.*D,-291.+58.*I,284.),Spot+V(0,0,4.),3.1,Vine,5);
                    Bough(Id,Spot,I+(D>0.?5:0),S>0.);
                }
            }
        }
        for(int J=-6;J<=6;++J)
        {
            const double W=48.*J;
            K.Solid(Id,At(0,W,296.),V(220.,7.,7.),Wood);
            for(double D:{-1.,1.})
            {
                K.Box(Id,At(210.*D,W,295.),V(10.,7.6,7.6),Gold);
                K.Box(Id,At(222.*D,W,296.),V(3.,7.6,8.),Lacquer);
            }
        }
        Seat(At(107.,0.,0.),S,164.,Lacquer);
    }


    // An oversized match clock faces the board. The White plunger is
    // up. These hands are set pieces, so clients see the same position.
    void MatchClock()
    {
        const int Id=K.Panel(ENightPart::Prop,165);
        const V Base(-1580.,-2420.,0.);
        const Ink Walnut(0x742c20,.42f),Mahogany(0x441920,.37f),Red(0xe74336,.31f,.32f);
        auto& M=K.Art(Id);
        const FQuat Face=K.Turn(FQuat(V::RightVector,UE_DOUBLE_PI*.5));
        for(double S:{-1.,1.})
        {
            const V C=Base+V(0.,S*87.,0.);
            K.Block(Id,C+V(0,0,39.),V(42.,49.,35.));
            K.Box(Id,C+V(0.,0.,9.),V(53.,60.,6.),Dark);
            K.Box(Id,C+V(0.,0.,18.),V(48.,55.,3.),Gold);
            K.Box(Id,C+V(0.,0.,42.),V(41.,49.,21.),Jade);
            K.Box(Id,C+V(0.,0.,65.),V(45.,53.,4.),Gold);
            for(int J=-1;J<=1;++J)
            {
                const V B=C+V(41.,J*28.,41.);
                K.Box(Id,B,V(1.8,7.,7.),Sea,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
            }
        }
        K.Box(Id,Base+V(0.,0.,74.),V(61.,172.,6.),Mahogany);
        K.Box(Id,Base+V(0.,0.,83.),V(58.,169.,3.),Gold);
        K.Box(Id,Base+V(0,0,154),V(47.,159.,68.),Walnut);
        K.Box(Id,Base+V(0,0,225),V(50.,162.,3.),Gold);
        K.Box(Id,Base+V(0,0,233),V(54.,167.,5.),Mahogany);
        K.Block(Id,Base+V(0.,0.,153.),V(49.,163.,85.));
        for(double S:{-1.,1.})
        {
            const V C=Base+V(0.,S*78.,154.);
            const V T=Base+V(0.,S*78.,238.);
            const double H=S>0?31.:15.;
            M.Drum(K.At(T+V(0,0,3)),24.,6.,Dark,18);
            M.Drum(K.At(T+V(0,0,H*.5)),10.,H,Gold,12);
            M.Drum(K.At(T+V(0,0,H)),28.,8.,Gold,20);
            M.Drum(K.At(T+V(0,0,H+6.)),24.,5.,S>0?Pearl:Ebony,20);
            K.Block(Id,T+V(0,0,H*.5+4.),V(18.,18.,H*.5+4.));
            auto Disc=[&](double X,double R,double Depth,Ink Paint)
            {
                M.Drum(K.At(C+V(X,0.,0.)),R,Depth,Paint,36,Face);
            };
            Disc(49.,65.,6.,Mahogany);
            Disc(54.,62.,6.,Gold);
            Disc(57.,55.,3.,S>0?Pearl:Dark);
            const Ink Inked=S>0?Dark:Shell;
            auto Line=[&](double A,double Length,double Start,double W,double X,Ink Dye)
            {
                const FQuat Q(V::ForwardVector,A);
                K.Box(Id,C+V(X,0.,0.)+Q.RotateVector(V(0.,0.,Start+Length*.5)),V(.64,W,Length*.5),Dye,Q);
            };
            for(int I=0;I<60;++I)
            {
                const double A=I*UE_DOUBLE_PI/30.;
                Line(A,I%5?3.:9.,I%5?49.:43.,I%5?.6:1.85,59.,I%15?Inked:Red);
            }
            Line(S>0?5.77:3.98,48.,-7.,1.75,60.4,Inked);
            Line(S>0?5.17:5.04,35.,-6.,2.75,61.7,Inked);
            Line(S>0?.64:4.68,56.,-11.,.82,63.1,Red);
            Disc(63.,5.5,4.,Gold);
            // Winding keys and brass inspection covers on the back.
            Disc(-49.,44.,4.,Mahogany);
            Disc(-51.,36.,4.,Gold);
            Disc(-54.,32.,4.,Dark);
            Disc(-57.,9.,7.,Gold);
            const FQuat Turn(V::ForwardVector,.4*S);
            K.Box(Id,C+V(-62.,0.,0.),V(3.5,7.,20.),Gold,Turn);
            for(double End:{-1.,1.})
                M.Drum(K.At(C+V(-66.,0.,0.)+Turn.RotateVector(V(0.,0.,End*15.))),3.,2.,Mahogany,8,Face);
        }
    }

    // An ice cart with turned wheels, stainless tubs and a
    // separate striped parasol. The hub supports the ribs.
    void Gelato()
    {
        const V Base(1550.,2420.,0);
        const int Cart=K.Panel(ENightPart::Prop,145),Shade=K.Panel(ENightPart::Prop,70);
        K.RestOn(Shade,Cart);
        const Ink Ice(0xffefce,.48f),Mint(0x87dbb0,.58f),Cherry(0xec4e57,.51f),
            Silver(0xb6d6dc,.2f,.66f),Tyre(0x241e25,.71f),Blue(0x32748d,.32f);
        auto& M=K.Art(Cart);
        const FQuat Axis=K.Turn(FQuat(V::RightVector,.5*UE_DOUBLE_PI));
        K.Solid(Cart,Base+V(0,0,84.),V(54.,128.,42.),Cherry);
        K.Box(Cart,Base+V(0,0,49.),V(56.,130.,5.),Ruby);
        K.Box(Cart,Base+V(0,0,114.),V(55.,129.,3.),Gold);
        K.Box(Cart,Base+V(0,0,129.),V(62.,134.,5.),Ice);
        for(double D:{-1.,1.})
        {
            K.Box(Cart,Base+V(54.*D,0,86.),V(1.,113.,22.),Ice);
            K.Box(Cart,Base+V(55.*D,0,86.),V(1.,108.,18.),Jade);
            for(int J=-4;J<=4;++J)
                K.Box(Cart,Base+V(56.*D,24.*J,86.),V(1.,6.,6.),J%2?Gold:Pearl,FQuat(V::ForwardVector,.25*UE_DOUBLE_PI));
            const V Wheel=Base+V(66.*D,-67.,48.);
            M.Hoop(K.At(Wheel),39.,5.,Tyre,26,6,Axis);
            M.Hoop(K.At(Wheel),34.,2.5,Gold,24,5,Axis);
            for(int J=0;J<7;++J)
            {
                const double A=J*UE_DOUBLE_PI/7.;
                const V Spoke(0,34.*cos(A),34.*sin(A));
                K.Rod(Cart,Wheel-Spoke,Wheel+Spoke,1.15,Silver,5);
            }
            M.Drum(K.At(Wheel),9.,16.,Gold,12,Axis);
            K.Block(Cart,Wheel,V(5.,35.,38.));
            const V Leg=Base+V(D*42.,104.,7.);
            K.Rod(Cart,Leg,Leg+V(0,0,39.),4.,Dark);
            M.Drum(K.At(Leg),8.,6.,Tyre,10);
            K.Rod(Cart,Base+V(46.*D,123.,85.),Base+V(46.*D,185.,106.),4.,Silver);
        }
        K.Rod(Cart,Base+V(-65.,-67.,48.),Base+V(65.,-67.,48.),5.5,Dark);
        K.Rod(Cart,Base+V(-46.,185.,106.),Base+V(46.,185.,106.),5.,Tyre);
        K.Block(Cart,Base+V(0.,181.,105.),V(46.,6.,6.));
        for(int I=-1;I<=1;++I)
        {
            const V Lid=Base+V(7.,I*73.,134.);
            M.Drum(K.At(Lid),28.,4.,Silver,18);
            M.Globe(K.At(Lid+V(0,0,2.)),V(24.,24.,11.),Silver,16);
            M.Drum(K.At(Lid+V(0,0,14.)),5.,6.,Dark,10);
            M.Drum(K.At(Lid+V(0,0,18.)),7.,3.,Gold,10);
        }

        // A small enamel cone on the wheel side advertises three
        // flavours. The scalloped skirt follows each rib into its tip.
        const V Sign=Base+V(0.,-129.,79.);
        K.Box(Cart,Sign+V(0.,0.,5.),V(33.,3.,30.),Dark);
        K.Box(Cart,Sign+V(0.,-4.,5.),V(30.,2.,27.),Blue);
        M.Lathe(K.At(Sign+V(0,-8,0)),-17.,9.,1.5,10.,Shell,10);
        for(int I=-1;I<=1;++I)
            M.Globe(K.At(Sign+V(I*7.,-9.,I?12.:19.)),V(7.8),I<0?Mint:I?Cherry:Ice,10);
        const V Stem=Base+V(-43.,17.,0.);
        CanvasParasol(K,Shade,Stem,133.,Ink(0xed4248,.05f),Gold);
    }

    void Chess()
    {
        const int Path=K.Paving();
        const V Centre(0,BoardY,0);
        K.Box(Path,Centre+V(0,0,-16.),V(775.,775.,18.),Grout);
        for(double D:{-1.,1.})
        {
            for(int Axis=0;Axis<2;++Axis)
            {
                const FQuat R(V::UpVector,Axis*UE_DOUBLE_PI*.5);
                auto Trim=[&](double Across,double Along,double Z,V Half,Ink Paint,double Roll=0.)
                {
                    K.Box(Path,Centre+R.RotateVector(V(Across,D*Along,Z)),Half,Paint,R*FQuat(V::UpVector,Roll));
                };
                Trim(0.,726.,2.8,V(731.,4.,.8),Gold);
                Trim(0.,749.,2.7,V(730.,17.,.7),Frame);
                Trim(0.,770.,2.7,V(774.,2.,.7),Gold);
                for(int I=0;I<8;++I)
                    Trim(-630.+180.*I,749.,3.7,V(9.,9.,.45),Shell,.25*UE_DOUBLE_PI);
                Trim(749.,749.,3.1,V(17.,17.,1.1),Jade);
                Trim(749.,749.,4.6,V(10.,10.,.5),Citrine,.25*UE_DOUBLE_PI);
            }
        }
        // Stand by the windows looking out across the board. White to
        // play, one move left. A knight wins the day, of course.
        const TCHAR* Position[8]={
            TEXT("R.....K."),TEXT("P....PPP"),TEXT(".PN....."),TEXT("..BP...."),
            TEXT("...p...."),TEXT("..pq...N"),TEXT(".p....pp"),TEXT("r.b...rk")};
        for(int J=0;J<8;++J)
            for(int I=0;I<8;++I)
            {
                K.Box(Path,Centre+V(-630.+180.*I,630.-180.*J,3.),V(89.2,89.2,1.),(I+J)%2?Shell:Dark);
                const TCHAR Man=Position[J][I];
                if(Man!='.')Piece(I,J,FChar::ToUpper(Man),FChar::IsUpper(Man));
            }
    }

    static V Ray(double A){return V(cos(A),sin(A),0.);}

    // The centreline is a parabola. Arc lift = g * flight time squared / 8.
    // Pass the flight time through to Spray.ush so highlights drift with the
    // water, including the lower, shorter flights from the tier.
    void Pour(int Id,V Start,V End,double Arch,double Gauge)
    {
        auto& Spray=K.Ribbon(Id,ENightOverlay::Spray);
        const V Up=V::UpVector,Axis=(End-Start).GetSafeNormal2D();
        const V Across=Up^Axis;
        const double Phase=.5+.5*sin(Start.X*.025+Start.Y*.032);
        const double Flight=sqrt(8.*Arch/980.);
        auto Dye=[&](V Way,double Strength,double Delay,double U,int Kind)
        {
            const V D=K.Heading.RotateVector(Way);
            const FLinearColor Flow(.5+.5*D.X,.5+.5*D.Y,Strength,Delay-floor(Delay));
            return Ink(Flow,U,Kind);
        };
        constexpr int Chains=28,Sides=9;
        const int First=Spray.P.Num();
        for(int J=0;J<=Chains;++J)
        {
            const double T=double(J)/Chains;
            const V C=FMath::Lerp(Start,End,T)+Up*(T*(1.-T)*Arch*4.);
            const V Velocity=End-Start+Up*((1.-2.*T)*Arch*4.);
            const V Along=Velocity.GetSafeNormal(),In=(Along^Across);
            const double W=Gauge*sqrt((End-Start+Up*(4.*Arch)).Size()/Velocity.Size());
            for(int I=0;I<Sides;++I)
            {
                const double A=I*(2.*UE_DOUBLE_PI/Sides);
                const V N=Across*cos(A)+In*sin(A);
                Spray.Vertex(K.At(C+N*W),K.Heading.RotateVector(N),Dye(Axis,Flight,Phase,T,0));
                if(J)
                {
                    const int A0=First+(J-1)*Sides+I,B0=First+(J-1)*Sides+(I+1)%Sides;
                    Spray.Tri(A0,A0+Sides,B0);
                    Spray.Tri(B0,A0+Sides,B0+Sides);
                }
            }
        }

        // The jets end four centimetres beneath the surface. Keep the
        // bursts on the same panel so smashing the fish stops its jet.
        const V Centre=End+Up*4.;
        for(int I=0;I<10;++I)
        {
            const double A=2.4*I+Phase;
            const double Power=.5+.5*cos(33.*A),Delay=Phase+I*.618;
            const V D=Ray(A);
            if(I<7)
            {
                const V Pad=Centre+D*(6.+I*1.2);
                Spray.Globe(K.At(Pad),V(7.,6.,3.5+2.1*Power),Dye(D,Power,Delay,0.,1),8);
            }
            const double R=1.05+.73*Power;
            Spray.Globe(K.At(Centre+D*4.),V(R,R,1.32*R),Dye(D,Power,Delay,.5+.5*sin(17.*A),2),6);
        }
        for(int I=0;I<2;++I)
        {
            for(int J=0;J<=25;++J)
            {
                const double T=J/25.,A=(I?2.3:.31)+4.93*T+Phase;
                const V D=Ray(A);
                const double W=.08+1.02*sin(T*UE_DOUBLE_PI);
                const int N=Spray.P.Num();
                for(double R:{14.-W,14.+W})
                    Spray.Vertex(K.At(Centre+D*R),Up,Dye(D,Phase,Phase+.5*I,0.,3));
                if(J){Spray.Tri(N-2,N+1,N-1);Spray.Tri(N-2,N,N+1);}
            }
        }
    }

    // A gilded fish leaps out of a piece of carved sea glass. Nine
    // sections along the spine turn a broad belly into a small tail.
    void Sunfish(int Plinth)
    {
        const int Id=K.Panel(ENightPart::Prop,135);
        K.RestOn(Id,Plinth);
        auto& M=K.Art(Id);
        const V C(0,PoolY,0);
        auto At=[&](double X,double Y,double Z){return K.At(C+V(X,Y,Z));};
        const Ink Belly(0xffdc8d,.3f,.38f),Copper(0xc45c25,.31f,.55f),
            Aqua(0x279ea9,.18f,.35f,.08f),Coral(0xe45635,.38f,.2f);
        K.Block(Id,C+V(39,0,248),V(31.,23.,52.),FQuat(V::RightVector,.33));
        K.Block(Id,C+V(-29,0,318),V(71.,29.,34.),FQuat(V::RightVector,.24));
        K.Block(Id,C+V(47,0,289),V(38.,24.,17.),FQuat(V::RightVector,-.81));
        for(int J=-1;J<=1;++J)
        {
            const double X=34.+16.*J;
            M.Globe(At(X,6.*J,216.),V(23.,17.,54.-J*J*14.),Aqua,12,K.Turn(FQuat(V::RightVector,.34)));
            M.Globe(At(X+14.,6.*J,254.-J*J*15.),V(12.,11.,14.),Sea,10);
        }
        const double Ribs[][4]={
            {-100.,319.,11.,11.},{-90.,326.,22.,24.},{-69.,333.,31.,32.},
            {-41.,334.,35.,41.},{-12.,328.,32.,42.},{17.,311.,25.,36.},
            {34.,290.,18.,26.},{44.,267.,11.,15.},{53.,248.,8.,10.}};
        constexpr int Sides=16;
        const int First=M.P.Num();
        for(int J=0;J<9;++J)
        {
            const auto& R=Ribs[J];
            const auto& Before=Ribs[FMath::Max(0,J-1)];
            const auto& After=Ribs[FMath::Min(8,J+1)];
            const V Tangent=V(After[0]-Before[0],0,After[1]-Before[1]).GetSafeNormal();
            const V Rise=Tangent^V::RightVector;
            for(int I=0;I<Sides;++I)
            {
                const double A=I*(2.*UE_DOUBLE_PI/Sides);
                const V Normal=V::RightVector*cos(A)+Rise*sin(A);
                const V P=C+V(R[0],R[2]*cos(A),R[1])+Rise*(R[3]*sin(A));
                const Ink Dye=I>9&&I<15?Belly:(I>1&&I<7)?Copper:Gold;
                M.Vertex(K.At(P),K.Heading.RotateVector(Normal),Dye);
                if(J)
                {
                    const int A0=First+(J-1)*Sides+I,B0=First+(J-1)*Sides+(I+1)%Sides;
                    M.Tri(A0,A0+Sides,B0);
                    M.Tri(B0,A0+Sides,B0+Sides);
                }
            }
        }
        // The caudal fin forks behind the stem, with a raised seam on
        // each leaf. The paired side fins show from both lawns.
        auto Fin=[&](V Root,V Curl,V Point,V Back,V Ridge,Ink Dye)
        {
            V Rim[]={Root,Curl,Point,Back};
            const V Mid=(Root+Curl+Point+Back)*.25;
            for(int J=0;J<4;++J)
            {
                V U=Rim[J],W=Rim[(J+1)%4];
                if((((W-U)^(Mid-U))|Ridge)<0.)Swap(U,W);
                auto Face=[&](V X,V Y,V Z)
                {
                    int Start=M.P.Num();
                    const V Normal=K.Heading.RotateVector(((Y-X)^(Z-X)).GetSafeNormal());
                    M.Vertex(K.At(C+X),Normal,Dye);M.Vertex(K.At(C+Y),Normal,Dye);
                    M.Vertex(K.At(C+Z),Normal,Citrine);
                    M.Tri(Start,Start+2,Start+1);
                };
                Face(U,W,Mid+Ridge);
                Face(W,U,Mid-Ridge);
            }
            K.Rod(Id,C+Root,C+Curl,2.,Gold,6);
            K.Rod(Id,C+Curl,C+Point,1.4,Citrine,6);
        };
        Fin(V(47,0,255),V(107,0,250),V(142,0,292),V(119,0,225),V(0,6,0),Coral);
        Fin(V(51,0,249),V(118,0,233),V(123,0,194),V(77,0,211),V(0,6,0),Gold);
        Fin(V(-53,0,367),V(-14,0,397),V(35,0,386),V(42,0,335),V(0,8,0),Coral);
        for(double S:{-1.,1.})
        {
            Fin(V(-46,30.*S,328),V(-22,55.*S,327),V(26,71.*S,293),V(-22,41.*S,304),
                V(0.,S*4.,6.),Copper);
            M.Globe(At(-74.,27.*S,338.),V(12.,6.,12.),Belly,12);
            M.Globe(At(-77.,31.*S,337.),V(7.,4.,8.),Dark,10);
            M.Globe(At(-79.,34.*S,340.),V(2.),Pearl,7);
            for(int I=0;I<4;++I)
            {
                const V Spot=At(-49.+I*16.,(34.-I*1.5)*S,349.-I*5.);
                M.Globe(Spot,V(7.,2.7,9.),Citrine,8,K.Turn(FQuat(V::RightVector,.45)));
            }
        }
        M.Hoop(At(-100,0,319),10.,4.,Gold,16,6,K.Turn(FQuat(V::RightVector,1.05)));
        Pour(Id,C+V(-96.,0.,320.),C+V(-301.,0.,47.),77.,7.5);
    }


    // The pads float on the quiet water between the jets. Cup the
    // petals up from three rings, opening the ones furthest out.
    void Lotus(int Id,V C,double A)
    {
        const Ink Stem(0x277550,.45f),Leaf(0x50a95f,.42f),Bloom(0xfc8b98,.56f,.05f,.18f),
            Flush(0xbb3d56,.55f),Pollen(0xffc329,.47f,0.f,.22f);
        auto& M=K.Art(Id);
        for(int I=0;I<3;++I)
        {
            const V Foot=I?C+Ray(A+I*1.68)*(29.+6.*I):C;
            const double R=I?15.+I*4.:32.;
            const double Angle=A+I*2.3;
            M.Lathe(K.At(Foot),.3,.8,R,0.,I?Leaf:Stem,13,Angle+.24,Angle+6.16,K.Heading);
        }
        const V Heart=K.At(C+V(0,0,4.));
        for(int I=0;I<15;++I)
        {
            const double Angle=I*2.4+A;
            const double T=I/14.;
            const FQuat Facing=K.Turn(FQuat(V::UpVector,Angle)*FQuat(V::RightVector,T-.94));
            M.Globe(Heart+K.Heading.RotateVector(Ray(Angle)*(6.+T*10.)+V(0,0,7.-T*6.)),
                V(11.,5.,2.6),I>10?Flush:Bloom,6,Facing);
        }
        M.Globe(Heart+V(0,0,9.),V(6.),Pollen,8);
    }

    // The rim is a seat. Keep the shallow water level low enough for
    // a player to step down from the coping or use the tier as a perch.
    // A pair of bronze water birds, facing into each other over the
    // lobby pool. +X follows the beak. Rotate the complete bird so the
    // feather ridges, the feet and the collision stay in the same frame.
    void Heron(int Basin,V Foot,double Facing)
    {
        const int Id=K.Panel(ENightPart::Prop,125);
        K.RestOn(Id,Basin);
        auto& M=K.Art(Id);
        const Ink Iris(0xffbd36,.21f,.12f,.5f),Ivory(0xffe9b9,.28f,.22f),
            Coat(0x137782,.23f,.29f),InkBlue(0x103754,.29f,.32f),
            Verdigris(0x46cbba,.22f,.22f),Wire(0xffc059,.26f,.46f,.18f);
        const FQuat Q(V::UpVector,Facing<0?UE_DOUBLE_PI:0.);
        const auto At=[&](V U){return Foot+Q.RotateVector(U);};
        auto Round=[&](V C,V Half,Ink Dye,double Tilt=0.,int N=12)
        {
            M.Globe(K.At(At(C)),Half,Dye,N,K.Turn(Q*FQuat(V::RightVector,Tilt)));
        };
        auto Taper=[&](V Src,V Dst,double A,double B,Ink Tone)
        {
            const V T=Dst-Src;
            const FQuat Aim=FQuat::FindBetweenNormals(V::UpVector,T.GetSafeNormal());
            M.Lathe(K.At(At(Src)),0.,T.Size(),A,B,Tone,12,0.,2.*UE_DOUBLE_PI,K.Turn(Q*Aim));
        };
        for(auto Size:{V(37,62,72),V(35,72,77),V(31,77,84),V(29,84,87)})
        {
            const Ink Metal=Size.X==37.||Size.X==31.?InkBlue:Wire;
            M.Drum(K.At(Foot+V(0,0,.5*(Size.Y+Size.Z))),Size.X,Size.Z-Size.Y,Metal,20);
        }
        K.Block(Id,At(V(0,0,77)),V(29,29,10));
        for(double S:{-1.,1.})
        {
            const V Ankle(S*8.,S*8.,86.),Heel(-10.+S*11.,S*8.,108.),Hip(-7.+S*12.,S*9.,135.);
            Taper(Ankle,Heel,2.3,2.9,Gold);
            Taper(Heel,Hip,2.9,3.7,Wire);
            Round(Heel,V(3.5),Gold,0.,8);
            for(double Toe:{-1.,0.,1.})Taper(Ankle,Ankle+V(13.,Toe*5.,1.8),2.4,.45,Wire);
        }

        Round(V(0,0,143),V(47,22,22),Ivory,-.17,18);
        K.Block(Id,At(V(0,0,143)),V(39,19,17),Q*FQuat(V::RightVector,-.17));
        // Sections perpendicular to the curved throat, running from the
        // breast through the S of the neck to the crown, without ball joints.
        const V Path[]={{19,145,17},{31,150,16},{40,158,13},{43,165,10},
            {42,170,8.7},{37,176,8.1},{30,182,7.5},{27,187,7.1},{26,192,6.9},
            {27,197,6.9},{30,202,7.2},{35,206,8.1},{43,208,9.2},{50,207,9.2}};
        constexpr int Count=UE_ARRAY_COUNT(Path),Sides=16;
        const int First=M.P.Num();
        for(int J=0;J<Count;++J)
        {
            const V P=Path[J],D=Path[FMath::Min(J+1,Count-1)]-Path[FMath::Max(J-1,0)];
            const V N=V(-D.Y,0,D.X).GetSafeNormal();
            for(int I=0;I<Sides;++I)
            {
                const double A=2.*UE_DOUBLE_PI*I/Sides;
                const V Out=V::RightVector*cos(A)+N*sin(A);
                const Ink Stripe=(I>=3 && I<=5)?Coat:((I==2 || I==6)?Wire:Ivory);
                M.Vertex(K.At(At(V(P.X,0,P.Y)+Out*P.Z)),K.Turn(Q).RotateVector(Out),Stripe);
                if(J)
                {
                    const int A0=First+(J-1)*Sides+I,B0=First+(J-1)*Sides+(I+1)%Sides;
                    M.Tri(A0,A0+Sides,B0);
                    M.Tri(B0,A0+Sides,B0+Sides);
                }
            }
        }
        K.Block(Id,At(V(34,0,163)),V(10,8,14),Q);
        K.Block(Id,At(V(31,0,189)),V(7,6,16),Q);
        Round(V(49,0,209),V(17.,11.,11.),Ivory,.1,16);
        Round(V(46,0,215),V(15.,10.,6.6),InkBlue,.06,14);
        K.Block(Id,At(V(48,0,209)),V(14,10,10),Q);
        Taper(V(60,0,208),V(104,0,193),6.,1.95,Wire);
        Taper(V(60,0,205),V(103,0,192),4.,1.2,Gold);
        for(double S:{-1.,1.})
        {
            Round(V(51,9.2*S,211),V(8.,2.,3.8),InkBlue,.18);
            Round(V(53,10.7*S,211),V(2.9,1.1,2.9),Iris);
            Round(V(53.6,11.6*S,211),V(1.5,.7,1.7),Dark);
            Taper(V(44,S*5.,218),V(4,S*12.,225),3.2,.25,Wire);
            Taper(V(41,S*6.,216),V(6,S*9.,211),3.,.35,Coat);
            Round(V(-9,S*14.,149),V(43.,11.,17.),Coat,-.27,16);
            for(int I=0;I<6;++I)
            {
                const V Tail(-30.+3.5*I,S*(19.+(5-I)*.74),159.-6.5*I);
                Round(Tail,V(37.-I*2.,3.9,6.),Gold,-.19-.057*I);
                Round(Tail+V(1.,S*1.5,1.),V(34.-I*2.,3.2,4.7),I%2?Coat:InkBlue,-.19-.057*I);
            }
            for(int I=0;I<4;++I)
                Round(V(1.+I*6.,S*(24.-I*.75),150.-I*2.),V(6.,2.,10.),I%2?Wire:Verdigris,.61);
        }
        Pour(Id,At(V(103.,0.,193.)),At(V(153.,0.,62.)),25.,2.05);
    }

    void WaterGarden(int Basin,V Base,double Extent)
    {
        const Ink JadeTile(0x11606a,.26f,.22f),Turquoise(0x29beb0,.24f,.09f);
        auto Trim=[&](V At,V Half,Ink Tone){K.Box(Basin,Base+At,Half,Tone);};
        Trim(V(0,0,5),V(Extent+1.,77.,5.),Dark);
        Trim(V(0,0,11),V(Extent+2.,78.,1.5),Gold);
        Trim(V(0,0,35),V(Extent+1.,77.,22.),JadeTile);
        for(double Side:{-1.,1.})
        {
            for(int I=-9;I<=9;++I)
            {
                const double X=I*(Extent-4.)/9.5;
                Trim(V(X,Side*77.7,36),V(17.9,1.,18.),I%2?Sea:Dark);
                K.Box(Basin,Base+V(X,Side*79.,36.),V(10.6,1.1,10.6),I%2?Pearl:Gold,FQuat(V::RightVector,.25*UE_DOUBLE_PI));
                K.Box(Basin,Base+V(X,Side*80.,36.),V(7.,1.,7.),I%2?JadeTile:Turquoise,FQuat(V::RightVector,.25*UE_DOUBLE_PI));
            }
            Trim(V(0,Side*73.,63.),V(Extent+5.,9.,7.),Shell);
            Trim(V(0,Side*73.,71.),V(Extent+6.,10.,2.),Pearl);
            Trim(V(Side*(Extent-5.),0,63.),V(10.,64.,7.),Shell);
            Trim(V(Side*(Extent-4.),0,71.),V(10.,63.,2.),Pearl);
            Trim(V(0,Side*82.,58.),V(Extent+5.,1.5,1.5),Gold);
            Trim(V(0,Side*81.,73.),V(Extent+5.,1.2,.65),Gold);
        }
        K.PoolSurface(Basin,Base+V(0,0,66.),FVector2D(Extent-13.7,64.6));
        for(double Side:{-1.,1.})
            Heron(Basin,Base+V(Side*222.,0,0),-Side);
        Lotus(Basin,Base+V(0,0,66.55),-1.68);
    }

    void Fountain()
    {
        const int Apron=K.Paving();
        const int Basin=K.Panel(ENightPart::Masonry,320),Works=K.Panel(ENightPart::Masonry,225);
        K.RestOn(Works,Basin);
        const V C(0,PoolY,0),World=K.At(C);
        auto Ring=[&](int Id,double Z,double H,double A,double B,Ink Paint)
        {
            K.Art(Id).Lathe(World,Z,H,A,B,Paint,48,0.,2.*UE_DOUBLE_PI,K.Heading);
        };
        constexpr double Slice=UE_DOUBLE_PI/12.;
        // A compass in shell and terracotta surrounds the basin. Each
        // kite is cut in halves along the line of its long diagonal.
        Ring(Apron,-48.,2.,672.,668.,Grout);
        Ring(Apron,2.,2.,668.,0.,Shell);
        Ring(Apron,2.2,2.2,668.,656.,Frame);
        Ring(Apron,2.2,2.2,651.,646.,Gold);
        for(int I=0;I<24;++I)
        {
            const double A=Slice*I;
            auto Sliver=[&](double Up,double Left,double Right,double R0,double R1,Ink Dye)
            {
                auto& M=K.Art(Apron);
                const V Z(0,0,Up);
                M.Quad(K.At(C+Z+Ray(Left)*R0),K.At(C+Z+Ray(Left)*R1),
                    K.At(C+Z+Ray(Right)*R1),K.At(C+Z+Ray(Right)*R0),Dye);
            };
            Sliver(2.4,A+.002,A+Slice-.002,600.,641.,I%2?Jade:Dark);
            Sliver(2.4,A+.003,A+Slice-.003,395.,460.,I%2?Frame:Grout);
            const V Edge=C+Ray(A)*(I%3?534.:585.)+V(0,0,2.8);
            const V In=C+Ray(A)*444.+V(0,0,2.8);
            const V L=C+Ray(A-.109)*482.+V(0,0,2.8),R=C+Ray(A+.109)*482.+V(0,0,2.8);
            const V Mid=(In+Edge)*.5+V(0,0,.55);
            K.Art(Apron).Quad(K.At(Mid),K.At(In),K.At(L),K.At(Edge),I%3?Frame:Dark);
            K.Art(Apron).Quad(K.At(Mid),K.At(Edge),K.At(R),K.At(In),I%3?Gold:Jade);
        }
        // The shallow pool, its collision fan and the narrower collision
        // bars along the raised lip share one damage group.
        Ring(Basin,0.,13.,409.,412.,Grout);
        Ring(Basin,13.,20.,412.,397.,Gold);
        Ring(Basin,20.,54.,397.,397.,Jade);
        Ring(Basin,54.,58.,397.,405.,Gold);
        Ring(Basin,58.,64.,405.,405.,Shell);
        Ring(Basin,64.,69.,405.,400.,Pearl);
        Ring(Basin,69.,69.,400.,352.,Shell);
        Ring(Basin,69.,64.,352.,348.,Pearl);
        Ring(Basin,64.,39.,348.,348.,Dark);
        for(int I=0;I<8;++I)
            K.Block(Basin,C+V(0,0,25.),V(348.,69.3,26.),FQuat(V::UpVector,I*UE_DOUBLE_PI/8.));
        for(int I=0;I<16;++I)
        {
            const double A=I*UE_DOUBLE_PI/8.;
            K.Block(Basin,C+Ray(A)*372.+V(0.,0.,34.),V(25.,79.,35.),FQuat(V::UpVector,A));
        }
        for(int I=0;I<48;++I)
        {
            const double A=I*Slice*.5;
            K.Box(Basin,C+Ray(A)*397.+V(0.,0.,37.),V(2.,10.,10.),I%3?Shell:Gold,
                FQuat(V::UpVector,A)*FQuat(V::ForwardVector,.25*UE_DOUBLE_PI));
            K.Rod(Basin,C+Ray(A)*353.+V(0,0,69.),C+Ray(A)*398.+V(0,0,69.),1.,Grout,5);
        }
        const Ink Bright(0x55c6cf,.18f,.05f,.15f);
        K.PoolSurface(Basin,C+V(0,0,51.),FVector2D(348.,348.),true);
        Ring(Works,49.,63.,93.,93.,Dark);
        Ring(Works,63.,72.,93.,75.,Gold);
        Ring(Works,72.,82.,75.,75.,Jade);
        Ring(Works,82.,97.,75.,42.,Shell);
        Ring(Works,97.,148.,42.,34.,Pearl);
        Ring(Works,148.,158.,34.,58.,Gold);
        Ring(Works,158.,174.,58.,122.,Jade);
        Ring(Works,174.,184.,122.,130.,Dark);
        Ring(Works,184.,191.,130.,130.,Gold);
        Ring(Works,191.,192.,130.,116.,Pearl);
        Ring(Works,192.,185.,116.,116.,Dark);
        Ring(Works,188.,188.,117.,0.,Bright);
        K.Block(Works,C+V(0,0,70),V(64.,64.,19.));
        K.Block(Works,C+V(0,0,123),V(39.,39.,36.));
        for(int I=0;I<4;++I)
            K.Block(Works,C+V(0,0,180.),V(120.,49.7,11.5),FQuat(V::UpVector,I*UE_DOUBLE_PI/4.));
        for(int I=0;I<8;++I)
        {
            const V D=Ray(UE_DOUBLE_PI*(I+.5)/4.);
            K.Rod(Works,C+D*42.+V(0,0,96.),C+D*34.+V(0,0,148.),4.2,Gold,7);
            const V Lip=C+D*129.+V(0,0,186.);
            K.Art(Works).Globe(K.At(Lip),V(11.,11.,9.),Gold,10);
            Pour(Works,Lip,C+D*(I%2?230.:265.)+V(0,0,47.),I%2?39.:57.,5.5);
        }
        for(int I:{0,2,5,7})
            Lotus(Basin,C+Ray(I*UE_DOUBLE_PI*.25)*(I%2?174.:279.)+V(0,0,51.55),I*.83);
        Sunfish(Works);
    }
};
}

void SunspireHerons(FNightBuild& K,int Basin,FVector Base,double Extent)
{
    SunCourtsArt::FCourts{K}.WaterGarden(Basin,Base,Extent);
}

void SunCourts(FNightLandscape& Site,FVector Origin,double Yaw)
{
    FNightBuild K(Site,Origin,Yaw);
    SunCourtsArt::FCourts Court{K};
    Court.Chess();
    Court.Fountain();
    Court.Walks();
    Court.MatchClock();
    Court.Gelato();
    for(double S:{-1.,1.})Court.Arbour(S);
}
}
