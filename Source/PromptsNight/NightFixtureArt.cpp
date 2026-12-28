#include "NightEvents.h"
#include "NightAtlas.h"
#include "NightIsland.h"
#include "ReefGeometry.h"
#include "Engine/World.h"
#include "Components/BoxComponent.h"

namespace NightFixtures
{
using namespace Reef;
const FPaint Trim(0xffdf9b,.42,.31),Blue(0x143c56,.45,.41),Deep(0x252842,.52,.16),
    White(0xfff1d7,.58),Tire(0x211f36,.86),Gold(0xffb644,.35,.61),Red(0xd43445,.58,.21),
    Cyan(0x54fffd,.37,.08,1.8),Amber(0xffedaa,.29,.13,1.1),Spruce(0x146a74,.52,.14);
const FQuat AlongX(V::RightVector,PI*.5),AlongY(V::ForwardVector,PI*.5);

// A region has its own number and livery on the road-facing side of its
// garage. Keep the vents, placards and workshop tools on a single mesh.
// All wall art clears the breakable windows, and leaves the rear-right
// chest and the entire drive lane unobstructed.
static void FitOut(ANightEvent& Spot,FPaint Ink)
{
    const int Bay=Spot.Number&7;
    FReefMesh B;
    const FPaint Chrome(0xcad5db,.25,.72),Shadow(0x181c32,.7,.14),Rubber(0x312636,.71),
        Paint(Bay%2?0xff9f31:0x4cdfd9,.47,.21),Wire(0x172234,.73),
        Pipe(0x798995,.35,.5),Mark(0xe2cbae,.73),Slate(0x414157,.73),
        RubberMark(0x888078,.96),Light(0xffecbe,.24,.11,.71);
    const V Up=V::UpVector,Forward=V::ForwardVector;
    auto Stud=[&](V At,V Direction)
    {
        B.Drum(At,1.9,2,Chrome,6,AlongY);
        B.Drum(At+Direction*1.15,.8,1,Deep,4,AlongY);
    };
    for(int S:{-1,1})
    {
        const V Out=V::RightVector*S,In=-Out;
        const V Right=Forward*S;
        const V Center(401,357*S,201);
        // Dial numbers read outwards on both sides. Pairs of louvres at
        // the mouth of the shop pick up the roof sign's wings.
        B.Drum(Center,83,7,Shadow,34,AlongY);
        B.Drum(Center+Out*4.,79,6,Ink,34,AlongY);
        B.Hoop(Center+Out*7.,74,3,Trim,34,6,AlongY);
        B.Hoop(Center+Out*8.,62,1,Paint,34,5,AlongY);
        for(int I=0;I<10;++I)
        {
            const double A=I*(2.*PI/10.);
            Stud(Center+Out*8.+(Right*cos(A)+Up*sin(A))*68.,Out);
        }
        const uint8 Digits[]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f};
        for(int I=0;I<2;++I)
        {
            const int Glyph=Digits[I?Bay+1:0];
            const V P=Center+Out*9.+Right*(I?22.:-22.);
            static constexpr int Seg[7][2]={{0,2},{1,1},{1,-1},{0,-2},{-1,-1},{-1,1},{0,0}};
            for(int K=0;K<7;++K)if(Glyph&(1<<K))
            {
                const bool Horiz=Seg[K][0]==0;
                B.Box(P+Right*Seg[K][0]*14.+Up*Seg[K][1]*15.5,
                    V(Horiz?13.:3.8,2,Horiz?3.8:11.5),I?Light:White);
            }
        }
        for(int K:{-1,1})for(int I=0;I<3;++I)
            B.Box(Center+Right*K*(97.+5.*I)+Up*(23.-I*23.),V(14.+5.*I,2.4,4.),I==1?Gold:Ink);
        const V Grille(-401,S*357,198);
        B.Box(Grille,V(132,4,68),Ink);
        B.Box(Grille+Out*5.,V(126,2,61),Trim);
        for(int N:{-1,1})
        {
            const V Rail=Grille+Out*8.+Right*(61.*N);
            B.Box(Rail,V(56,3,56),Shadow);
            for(int I=0;I<8;++I)
                B.Box(Rail+Out*6.+Up*(45.-13.*I),V(53,7,3.1),I<2?Gold:Ink,FQuat(Right,-.3));
        }
        // Reinforced corners, riveted kick strips and side pipes.
        for(int X:{-1,1})
        {
            const V Post(554*X,365*S,196);
            B.Rod(Post-Up*136.,Post+Up*178.,6,Pipe,10);
            for(int J:{-121,-52,81,129})
            {
                B.Box(Post+Up*J-Out*6.,V(12,7,4),Ink);
                B.Drum(Post+Up*J,8.4,7,Chrome,12);
            }
            for(int K=0;K<3;++K)
            {
                const V Strip(X*(257+23*K),358*S,47);
                B.Box(Strip,V(5,2,36),K?Trim:Paint,FQuat(V::RightVector,X*.41));
            }
            const V Corner(X*640,290*S,179);
            B.Box(Corner,V(4,38,70),Blue);
            for(int K=-2;K<=2;++K)
                B.Box(Corner+V(6*X,0,25*K),V(4,32,6),K==2?Amber:Gold,FQuat(Forward,-.29*S*X));
        }
        B.Box(V(0,359*S,19),V(546,3,4),Trim);
        for(int J=-4;J<=4;++J)Stud(V(115*J,363*S,19),Out);
        // A colour-coded service air line comes down from the ceiling
        // to a spooled hose. Both sides stay clear of the turn-in width.
        const V Reel(-365,294*S,191);
        B.Box(Reel+Out*24.,V(68,7,59),Ink);
        B.Box(Reel+Out*14.,V(54,8,52),Shadow);
        B.Rod(Reel+Up*47.,Reel+Up*185.,4.5,Pipe,10);
        for(int I=0;I<4;++I)
            B.Hoop(Reel+In*(I*6.),44.-I*2.2,4.9,I?Rubber:Slate,22,7,AlongY);
        B.Drum(Reel+In*22.,33,7,Paint,24,AlongY);
        B.Drum(Reel+In*27.,27,4,Ink,24,AlongY);
        B.Drum(Reel+In*30.,12,8,Trim,10,AlongY);
        for(int I=0;I<5;++I)
            Stud(Reel+In*30.+22.*(Forward*cos(I*1.257)+Up*sin(I*1.257)),In);
        V Last=Reel+Forward*41.+In*8.;
        for(int I=1;I<=17;++I)
        {
            const double T=I/17.;
            const V Next=Reel+Forward*(41.+T*57.)+In*(8.+sin(T*PI)*13.)-Up*(T*16.+sin(T*PI)*86.);
            B.Rod(Last,Next,3.7,Wire,7);
            Last=Next;
        }
        B.Box(Last+Up*11.+Out*22.,V(14,20,17),Shadow);
        B.Box(Last+Up*8.,V(7,13,11),Ink);
        B.Rod(Last+Up*2.+In*12.,Last+Up*33.+In*12.,4.9,Chrome,8);
        B.Rod(Last+Up*4.+In*12.,Last+Up*19.+In*12.,5.6,Red,8);

        // Put the pressure gauge, its manifold and the angled tool rack
        // ABOVE the pickup silhouette, not inside it.
        const bool Dial=S==((Bay&1)?1:-1);
        const V Back(394,S*317,206);
        B.Box(Back,V(137,7,79),Shadow);
        B.Box(Back+In*8.,V(130,2,73),Ink);
        for(int J:{-1,1})
        {
            const V Line=Back+Up*J*69.+In*11.;
            B.Box(Line,V(126,2,1.5),Trim);
            for(int K:{-1,1})Stud(Line+Right*K*122.+In*2.,In);
        }
        if(Dial)
        {
            const V Hub=Back+In*17.;
            B.Drum(Hub,57,13,Shadow,30,AlongY);
            B.Drum(Hub+In*7.,49,4,White,30,AlongY);
            B.Hoop(Hub+In*9.,51,3,Chrome,30,6,AlongY);
            for(int J=0;J<=16;++J)
            {
                const double A=(J-8)*.26;
                const V D=Up*cos(A)+Right*sin(A);
                B.Rod(Hub+In*12.+D*(J%2?40.:33.),Hub+In*12.+D*45.,1.6,J<3?Red:Deep,6);
            }
            B.Rod(Hub+In*14.,Hub+In*14.+Right*28.+Up*19.,2.4,Red,6);
            B.Drum(Hub+In*16.,6,4,Chrome,10,AlongY);
            for(int J:{-1,1})for(int K=0;K<4;++K)
                B.Box(Hub+Right*J*94.+Up*(K*20.-30.),V(22,6,5),K<2?Paint:Gold);
        }
        else for(int I=-3;I<=3;++I)
        {
            const V H=Back+In*15.+Right*(I*34.)+Up*43.;
            const V Low=H+Right*9.-Up*(69.+I*8.);
            B.Hoop(H,7.3,2.8,Chrome,11,5,AlongY);
            B.Rod(H-Up*6.,Low,4,Chrome,8);
            B.Rod(H-Up*20.,Low+Up*12.,5.1,I%2?Red:Gold,8);
            for(int J:{-1,1})B.Rod(Low,Low-Up*9.+Right*J*7.,3.6,Chrome,7);
        }
        // Fluids and an upright ratchet case on one bench, salvaged
        // components on the other. This is fixed dressing behind the glass.
        for(int K=0;K<3;++K)
        {
            const V Bottle(-164+K*22,298*S,108);
            const double H=K==0?31.:23.;
            B.Drum(Bottle+Up*.5*H,8.5,H,K==1?Paint:Gold,12);
            B.Drum(Bottle+Up*.51*H,8.8,9,White,12);
            B.Drum(Bottle+Up*H,6,7,Shadow,10);
        }
        if(Dial)
        {
            const V Stand(-60,289*S,114);
            B.Box(Stand,V(34,20,6),Blue);
            B.Box(Stand+Out*17.+Up*25.,V(34,3,23),Red);
            for(int K=0;K<5;++K)
            {
                const V W=Stand+Right*(12*K-24)+Out*10.+Up*15.;
                B.Rod(W,W+Up*(7+K*4),3.4,Chrome,7);
            }
        }
        else for(int K=0;K<3;++K)
        {
            const V Rim(-61,287*S,114+K*10);
            B.Drum(Rim,25.,10.,Pipe,20);
            B.Hoop(Rim+Up*4.,24.,2.,Chrome,20,5);
            B.Drum(Rim+Up*5.,17.,2.,Shadow,16);
        }
        // Flush paired tread marks in the concrete, stopping just beyond
        // the service cross. All four tyres can roll straight across.
        for(int K=0;K<34;++K)
        {
            if((K*11+S+Bay)%7==2)continue;
            const V At(-556.+K*23.,S*(83.+7.*sin(K*.131+Bay)),1.49);
            for(int J:{-1,1})
            {
                const V M=At+V(0,J*6.2,0);
                const V A(5.,0,0),D(J*2.8,5,0);
                B.Quad(M-A-D,M+A-D,M+A+D,M-A+D,RubberMark);
            }
        }
    }
    // Inset painted bay ring. Use one continuous face for the cross.
    const V Floor(0,0,1.58);
    for(int I=0;I<32;++I)
    {
        const double A=I*PI/16.,D=A+PI/16.;
        const V X(cos(A),sin(A),0),Y(cos(D),sin(D),0);
        B.Quad(Floor+X*59.,Floor+X*66.,Floor+Y*66.,Floor+Y*59.,I%8<7?Mark:Paint);
    }
    B.Box(Floor,V(12,45,.22),Mark);
    for(int J:{-1,1})B.Box(Floor+V(28.5*J,0,0),V(16.5,12,.22),Mark);
    Spot.Draw(B,TEXT("Enamel"));
}

void Shelter(ANightEvent& Spot)
{
    // A drive-through workshop. Only the last bay has a shutter.
    Spot.Block(V(0,0,408),V(667,399,27));
    Spot.Block(V(0,0,-49),V(620,357,50));
    for(int S:{-1,1})
    {
        const V Edge=Spot.WorldPoint(V(846*S,0,0));
        const double Drop=FMath::Max(9.,Spot.Origin.Z-ANightIsland::Height(Edge.X,Edge.Y)+17.);
        const auto Slope=FRotator(-S*FMath::RadiansToDegrees(atan2(Drop,232.)),0,0).Quaternion();
        const V Half(.5*FMath::Sqrt(232.*232.+Drop*Drop)+1.,334,10);
        const V At=V(S*736.,0,1.-.5*Drop)-Slope.GetAxisZ()*10.;
        Spot.Block(At,Half,Slope);
        if(Spot.LocalArt())
        {
            FReefMesh Ramp;
            Ramp.Box(At,Half,FPaint(0x8b847f,.84),Slope);
            for(int J:{-1,1})
                Ramp.Box(At+Slope.RotateVector(V(0,158*J,10.8)),V(Half.X-2,7,.5),Gold,Slope);
            Spot.Draw(Ramp,TEXT("Lacquer"));
        }
    }
    for(int S:{-1,1})
    {
        Spot.Block(V(0,S*340,39),V(580,16,60));
        Spot.Block(V(0,S*340,341),V(580,16,41));
        for(int X:{-1,1})
        {
            Spot.Block(V(X*407,S*340,192),V(183,16,198));
            Spot.Block(V(X*609,S*291,165),V(25,55,208));
        }
        Spot.Block(V(S*609,0,361),V(25,347,21));
    }
    if(!Spot.LocalArt())return;
    FReefMesh B;
    static constexpr uint32 Stripes[]={0x126575,0x207baf,0xc14177,0x92273f,0xb7393c,0x29937b,0x238799,0x3e3c83};
    const FPaint Ink(Stripes[Spot.Number&7],.39,.31);
    B.Box(V(0,0,-49),V(620,357,50),FPaint(0xaba5a0,.82));
    for(int Side:{-1,1})
    {
        const int Y=Side*340;
        B.Box(V(0,Y,28),V(602,16,70),Ink);
        B.Box(V(0,Y,342),V(600,15,42),White);
        for(int Sign:{-1,1})
        {
            B.Box(V(Sign*408,Y,198),V(184,14,102),White);
            B.Box(V(Sign*609,291*Side,166),V(25,55,207),Ink);
            for(double Z:{34.,66.,293.,330.})B.Box(V(Sign*609,291*Side,Z),V(26,56,4),Z<90?Trim:Gold);
            for(int K=0;K<8;++K)B.Box(V(Sign*(242+K*44),Y,199),V(2,15,101),FPaint(0xb7ac97));
            B.Box(V(Sign*221,Y,198),V(5,18,101),Blue);
        }
        B.Box(V(Side*609,0,361),V(26,346,21),Blue);
        B.Box(V(0,Y,98),V(601,21,6),Trim);
        B.Box(V(0,Y,302),V(617,21,6),Trim);
        B.Box(V(0,Side*149,1.7),V(540,6,.6),Trim);
        B.Box(V(0,Side*158,1.7),V(540,2,.5),Red);
        for(int I=-2;I<=2;++I)
        {
            B.Box(V(I*205,Side*166,381),V(69,17,5),Deep);
            B.Box(V(I*205,Side*166,375),V(59,10,3),Amber);
        }
        for(int I=-5;I<=5;++I)B.Box(V(I*86,Side*182,2),V(8,20,1),Gold,FQuat(V::UpVector,.57*Side));
        for(int I=0;I<3;++I)
        {
            const V Rim(-431,Side*269,13+I*19);
            B.Hoop(Rim,34,10,Tire,26,9);
            B.Hoop(Rim+V(0,0,5),41,2,Deep,26,6);
        }
        B.Box(V(-93,Side*285,51),V(91,37,50),Red);
        B.Box(V(-93,Side*285,104),V(94,39,4),Deep);
        for(int I=0;I<4;++I)
        {
            B.Box(V(-93,Side*245,24+I*21),V(85,2,8.9),Ink);
            B.Box(V(-93,Side*241,28+I*21),V(34,3,2),Trim);
        }
    }
    B.Box(V(0,0,409),V(664,398,27),Ink);
    B.Box(V(0,0,409),V(671,402,8),Trim);
    B.Box(V(0,0,424),V(667,400,4),Gold);
    for(int I=-9;I<=9;++I)B.Box(V(0,I*41,437),V(661,19,1.7),I%4?Blue:Spruce);
    // An enamel wheel with a luminous service cross on both faces, legible at speed.
    for(int S:{-1,1})
    {
        const V At(S*599,0,501);
        B.Drum(At,97,40,Deep,40,AlongX);
        B.Drum(At,82,45,Ink,40,AlongX);
        for(int X:{-1,1})
        {
            const V Face=At+V(X*26,0,0);
            B.Hoop(Face,82,5,Trim,40,7,AlongX);
            B.Box(Face,V(4,15,49),Cyan);
            for(int Y:{-1,1})B.Box(Face+V(0,Y*32,0),V(4,17,15),Cyan);
        }
        for(int R:{-1,1})for(int I=0;I<3;++I)
            B.Box(At+V(0,R*(137+14*I),-18+I*20),V(16,37+15*I,7),Gold);
        for(int Y:{-241,241})B.Box(V(S*596,Y,360),V(49,16,9),Amber);
    }
    Spot.Relief(B);
    FitOut(Spot,Ink);
}
void Cable(ANightEvent& Spot)
{
    FReefMesh M;
    const auto Q=Spot.GetActorTransform().Inverse();
    auto Trolley=[&](double T){return Q.TransformPosition(NightEvents::CableSpot(Spot.Origin,Spot.End,T))+V(0,0,184);};
    for(double T:{0.,1.})
    {
        const V P=Q.TransformPosition(T>0?Spot.End:Spot.Origin);
        const V Root=P+V(0,93,0);
        Spot.Block(Root+V(0,0,123),V(11,11,123));
        if(!Spot.LocalArt())continue;
        M.Box(Root+V(0,0,13),V(28,28,19),Blue);
        M.Rod(Root,Root+V(0,0,254),12,Blue,12);
        M.Box(P+V(0,45,223),V(12,62,8),Red);
        M.Rod(Root+V(0,0,141),P+V(0,17,222),7,Gold);
        M.Drum(Trolley(T),23,21,Deep,22,AlongY);
        M.Drum(Trolley(T),15,24,Gold,18,AlongY);
        M.Drum(Root+V(0,0,256),13,19,Cyan,14);
        for(int I=0;I<6;++I)M.Drum(Root+V(0,0,45+I*21),13,8,I%2?Red:Trim,12);
        M.Hoop(P+V(0,0,4),63,4,Cyan,32,6);
    }
    if(!Spot.LocalArt())return;
    // Keep the wire close to the trolley as it levels out at the platform.
    constexpr int Segments=66;
    for(int I=0;I<Segments;++I)
    {
        const V A=Trolley(double(I)/Segments),B=Trolley(double(I+1)/Segments);
        M.Rod(A,B,3.8,Deep,8);
        M.Rod(A+V(0,0,21),B+V(0,0,21),1.5,Trim,6);
        if(I%9==3)M.Rod(A,A+.39*(B-A),6,Cyan,8);
    }
    Spot.Draw(M);
}
void Bridge(ANightEvent& Spot)
{
    const double H=Spot.End.X;
    Spot.Block(V(0,0,-11),V(H+22,161,11));
    for(int Sign:{-1,1})for(int S:{-1,1})Spot.Block(V(Sign*(H-41),S*157,61),V(13,13,61));
    if(!Spot.LocalArt())return;
    FReefMesh M;
    const FPaint Pine(0xb87240),Rope(0xe1af62,.82);
    for(int I=-32;I<=32;++I)
    {
        const double X=I*H*2/65.;
        M.Box(V(X,0,-9+(I%3)*.35),V(H/65.-1.8,163+4*cos(I*3.),9),I%6==0?FPaint(0x955131):I%3?Pine:FPaint(0xc98950));
    }
    for(int S:{-1,1})
    {
        auto Strand=[&](double U){return V((H-41)*U,158*S,88+36*U*U);};
        for(int K=0;K<32;++K)
        {
            const V A=Strand(K/16.-1.),B=Strand((K+1)/16.-1.);
            M.Rod(A,B,4,Rope,7);
            if(K%2==1)M.Rod(A,V(A.X,A.Y,-13),3,Rope,6);
        }
        M.Box(V(0,S*139,-25),V(H,12,9),FPaint(0x803e28));
        for(int Sign:{-1,1})
        {
            const V At(Sign*(H-41),S*157,0);
            M.Box(At+V(0,0,36),V(13,13,107),Blue);
            for(double Z:{31.,92.,102.,112.,141.})M.Drum(At+V(0,0,Z),20,7,Z<140?Rope:Gold,10);
            M.Globe(At+V(0,0,161),V(17,17,23),Amber,12);
        }
    }
    Spot.Relief(M);
}
}

void ANightEvent::Streets()
{
    using namespace Reef;
    using namespace NightFixtures;
    using K=ENightEvent;
    if(Kind==K::Garage){Shelter(*this);return;}
    if(Kind==K::Bridge){Bridge(*this);return;}
    if(Kind==K::Cable){NightFixtures::Cable(*this);return;}
    FReefMesh M;
    if(Kind==K::Door)
    {
        Pivot=Reef::Make<USceneComponent>(RootComponent);
        Block(V(0,0,163),V(12,234,174),FQuat::Identity,Pivot);
        if(!LocalArt())return;
        for(int I=0;I<20;++I)
        {
            M.Box(V(0,0,8+I*17.),V(10,234,8.55),I<2?Gold:I==3?White:Spruce);
            M.Box(V(0,0,6+I*17.),V(12,234,2),I<2?Gold:Blue);
        }
        for(int S:{-1,1})
        {
            M.Box(V(S*14,0,94),V(5,44,6),Deep);
            M.Box(V(S*19,0,94),V(3,33,3),Trim);
            for(int I=0;I<3;++I)for(int Sign:{-1,1})
                M.Box(V(S*14,Sign*27,133+I*36),V(1,32,6),Amber,FQuat(V::ForwardVector,-.463*Sign));
        }
        Draw(M,TEXT("Enamel"),Pivot);
        return;
    }
    if(Kind==K::Window)
    {
        Block(V(0,0,99),V(218,4,98));
        if(!LocalArt())return;
        for(int I=-2;I<=2;++I)M.Box(V(I*87,0,99),V(3,5,97),Blue);
        M.Box(V(0,0,131),V(218,6,3),Blue);
        Draw(M);
        FReefMesh Glass;
        Glass.Box(V(0,0,100),V(217,2.5,96),FPaint(Dye(0x71e1ff,.20)));
        for(int X:{-124,69,87})for(int Side:{-1,1})
            Glass.Box(V(X,3*Side,103),V(X==69?11:4,.1,71),FPaint(Dye(0xc3ffff,.19)),FQuat(V::RightVector,.36));
        Draw(Glass,TEXT("Glass"));
        return;
    }
    if(Kind==K::Barrel)
    {
        Block(V(0,0,61),V(40,40,62));
        if(!LocalArt())return;
        M.Drum(V(0,0,52),46,137,Red,24);
        for(double Z:{-9.,2.,34.,84.,118.})M.Drum(V(0,0,Z),48,5,Deep,24);
        M.Drum(V(0,0,60),46.5,40,Gold,24);
        M.Drum(V(0,0,121),42,3,Red,24);
        M.Drum(V(26,0,125),8,6,Blue,12);
        for(int I=0;I<4;++I)
        {
            const FQuat R(V::UpVector,I*PI*.5);
            M.Box(R.RotateVector(V(46,0,60)),V(1,15,15),Tire,R*FQuat(V::ForwardVector,PI*.25));
            M.Box(R.RotateVector(V(48,0,63)),V(1,2.5,7),Amber,R);
            M.Box(R.RotateVector(V(48,0,52)),V(1,2,2),Amber,R);
        }
    }
    else if(Kind==K::Pad)
    {
        Block(V(0,0,5),V(105,105,11));
        if(!LocalArt())return;
        M.Drum(V(0,0,-17),129,56,Blue,24);
        M.Drum(V(0,0,7),113,15,Deep,24);
        M.Hoop(V(0,0,10),107,6,Cyan,32,6);
        for(int I=0;I<12;++I)
        {
            const FQuat R(V::UpVector,I*PI/6.);
            M.Box(R.RotateVector(V(119,0,11)),V(8,18,4),I%3?Gold:Red,R);
        }
        for(int K0=-1;K0<=1;++K0)for(int S:{-1,1})
            M.Box(V(K0*41,29*S,15),V(8,35,1),K0?Trim:Cyan,FQuat(V::UpVector,.53*S));
    }
    Draw(M);
}
