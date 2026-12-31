#include "NightStructure.h"
#include "NightLandscape.h"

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

    // A run of water uses the same world phases as the wind in the
    // banners. Weight it down at the nozzle, let it break up at the end.
    void Pour(int Id,V Start,V End,double Arch,double Gauge)
    {
        auto& Spray=K.Ribbon(Id);
        const V Up=V::UpVector,Axis=(End-Start).GetSafeNormal2D();
        const V Across=Up^Axis;
        const Ink Glass(0x54d6e5,.12f,.03f,.38f),White(0xc8f9ff,.22f,.04f,.45f);
        auto Mid=[&](double T)
        {
            return FMath::Lerp(Start,End,T)+Up*(T*(1.-T)*Arch*4.);
        };
        constexpr int Chains=14,Sides=7;
        const int First=Spray.P.Num();
        for(int J=0;J<=Chains;++J)
        {
            const double T=double(J)/Chains;
            const V C=Mid(T),Along=(Mid(T+.01)-Mid(T-.01)).GetSafeNormal(),In=(Along^Across);
            for(int I=0;I<Sides;++I)
            {
                const double A=I*(2.*UE_DOUBLE_PI/Sides);
                const V N=Across*cos(A)+In*sin(A);
                Ink Dye=(I==1||I==4)?White:Glass;
                Dye.Rough=float(.025+.16*T);
                const double W=Gauge*(1.-.41*T+.08*sin(11.*T));
                Spray.Vertex(K.At(C+N*W),K.Heading.RotateVector(N),Dye);
                if(J)
                {
                    const int A0=First+(J-1)*Sides+I,B0=First+(J-1)*Sides+(I+1)%Sides;
                    Spray.Tri(A0,A0+Sides,B0);
                    Spray.Tri(B0,A0+Sides,B0+Sides);
                }
            }
        }
        for(int I=0;I<6;++I)
        {
            const V Pad=End+V(0,0,5.)+Ray(2.4*I)*(8.+I*1.3);
            Spray.Globe(K.At(Pad),V(9.,9.,5.+(I%3)*2.),White,6);
            Spray.Globe(K.At(End+V(0,0,12.+I*3.)+Ray(2.4*I)*(17.+I*1.4)),V(2.,2.,3.),White,6);
        }
        for(int I=0;I<2;++I)
            Spray.Hoop(K.At(End+Up*(4.5-I)),29.+I*13.,1.4-I*.4,Glass,18,4,K.Heading,.32+I*2.,4.8+I*2.);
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
        const Ink Bright(0x55c6cf,.18f,.05f,.15f),Deep(0x1589a4,.23f,.06f,.12f);
        Ring(Basin,52.,50.,349.,307.,Bright);
        Ring(Basin,50.,51.,307.,278.,Deep);
        Ring(Basin,51.,51.,278.,137.,Bright);
        Ring(Basin,51.,51.,137.,0.,Deep);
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

void SunCourts(FNightLandscape& Site,FVector Origin,double Yaw)
{
    FNightBuild K(Site,Origin,Yaw);
    SunCourtsArt::FCourts Court{K};
    Court.Chess();
    Court.Fountain();
}
}
