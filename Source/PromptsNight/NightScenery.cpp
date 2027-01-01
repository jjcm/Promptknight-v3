
#include "NightLandscape.h"
#include "NightProfiling.h"
#if !UE_BUILD_SHIPPING
#include "Misc/FileHelper.h"
#endif
#include "Materials/MaterialInstanceDynamic.h"
#include "NightRules.h"
#include "NightSeascape.h"
#include "NightGarden.h"
#include "NightMarket.h"
#include "NightTrails.h"
#include "NightWorkshop.h"
#include "NightStructure.h"
#include "NightTeaHouse.h"
#include "NightChalet.h"
#include "NightDuneHouse.h"
#include "NightTideHouse.h"
#include "NightQuarry.h"
#include "NightHearth.h"
#include "NightWayhouse.h"
#include "NightCitadel.h"
#include "NightPearlKeep.h"
#include "NightCove.h"
#include "NightPlayhouse.h"
#include "NightAerie.h"
#include "NightFoundry.h"
#include "NightOasis.h"
#include "NightHangar.h"
#include "NightPrism.h"
#include "NightOrchid.h"
#include "NightNocturne.h"
#include "NightSledge.h"
#include "NightAtlas.h"
#include "NightBrooks.h"
#include "NightBeds.h"
#include "ReefGeometry.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "NightWeather.h"
#include "NightBrooks.inl"

namespace NightThreshold { void Dress(FNightLandscape& Site,const NightReach::FSite& Lot); }
namespace NightWayside { void Place(FNightLandscape& Site); }
namespace NightFinds { void Place(FNightLandscape& Site); }

using namespace Reef;
namespace ShoalArt
{
    void Barley(FNightLandscape& Site,FVector Origin,double Yaw);
    void Fell(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant);
    void Monolith(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant);
    void Frond(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);
    void Thresh(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);
    void FireflyInn(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);
    void Skyhotel(FNightLandscape& Site,FVector Origin,double Yaw);
    void SunGate(FNightLandscape& Site);
    void SunCourts(FNightLandscape& Site,FVector Origin,double Yaw);
    void Bonbon(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);
    void ChaletClub(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);
    void Cutglass(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);
    void Kettle(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);
    void Frosthorn(FNightLandscape& Site,FVector Origin,double Yaw);
    void Cobalt(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);
    void Dustbow(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant);
    void Coppergate(FNightLandscape& Site,FVector Origin,double Yaw);
    void Opalguard(FNightLandscape& Site,FVector Origin,double Yaw);
    void Emberhall(FNightLandscape& Site,FVector Origin,double Yaw);
    void Rainspire(FNightLandscape& Site,FVector Origin,double Yaw);
    void Miraj(FNightLandscape& Site,FVector Origin,double Yaw);
    void Icechute(FNightLandscape& Site,FVector Origin,double Yaw,int Region,int Variant);
    void Bayou(FNightLandscape& Site,FVector Origin,double Yaw);
static FQuat Spin(double A){return FQuat(V::UpVector,A);}
static V Axis(double A){return V(cos(A),sin(A),0);}
static const uint32 Hues[]={0xff8749,0x2eb59c,0xfb5b77,0x6982d2,0xd9a845,0x5088a8,0xcc75a4,0x3d7089};

struct FVillage
{
    FNightLandscape& Island;
    FPort Port;
    FRandomStream Rng;
    explicit FVillage(FNightLandscape& In):Island(In),Rng(721881){}
    int Crate(V Base,double Yaw,double Scale,int Tint,int Standing=INDEX_NONE)
    {
        FNightBuild Kit(Island,V::ZeroVector,0.);
        const int Prop=Kit.Panel(ENightPart::Prop);
        if(Standing!=INDEX_NONE)Kit.RestOn(Prop,Standing);
        auto& Craft=Kit.Art(Prop);
        const FQuat Q=Spin(Yaw);
        const V P=Base+V(0,0,58*Scale);
        auto Box=[&](V Pos,V Half,uint32 Hex){Craft.Box(P+Q.RotateVector(Pos*Scale),Half*Scale,FPaint(Hex,.42,.21),Q);};
        // The core used to end on the lid itself. On Beacon Hill the
        // exposed dark face fought the bright wood at every camera angle.
        // Seat both end caps into the load and keep the cleats proud.
        auto Place=[&](V At){return P+Q.RotateVector(At*Scale);};
        // A shallow roundover in the board itself catches the light as
        // the camera rolls. Give each plank its own grain without a thin
        // second layer of paint that can flicker at shallow angles.
        auto Plank=[&](int Row,FPaint Wood)
        {
            constexpr int Runs=9,Lines=6;
            const double Y=(Row-2)*24.9;
            const double Phase=1.64*Row+Tint*3.66;
            auto Pin=[&](double X,double R)
            {
                return Place(V(X,Y+R,58.79+.21*(1.-FMath::Square(R/10.85))*(1.-FMath::Square(X/78.9))));
            };
            const int Root=Craft.P.Num();
            for(int I=0;I<=Runs;++I)
            for(int J=0;J<=Lines;++J)
            {
                const double X=78.9*(2.*I/Runs-1.);
                const double Wave=(J==0 || J==Lines)?0.:1.*sin(Phase+.065*X+J*.92);
                const double R=10.85*(2.*J/Lines-1.)+Wave;
                const double Grain=.974+.052*sin(J*2.7+Phase+.012*X)+.027*cos(J+Phase+.071*X);
                FPaint Finish=Wood;
                Finish.Color*=float(Grain);
                const V Normal=Q.RotateVector(V(0.,.00345*R,1.).GetSafeNormal());
                Craft.Vertex(Pin(X,R),Normal,Finish);
                if(!I || !J)continue;
                const int D=Root+I*(Lines+1)+J,A=D-Lines-2;
                Craft.Tri(A,D,A+Lines+1);
                Craft.Tri(A,A+1,D);
            }
            for(int Side:{-1,1})
            {
                const double X=Side*78.9;
                const V A=Pin(-X,10.85*Side),B=Pin(X,10.85*Side);
                const V M=Place(V(-X,Y+12.*Side,57.42)),N=Place(V(X,Y+12.*Side,57.42));
                const V H=V(0,0,3.86*Scale);
                Craft.Quad(A,B,N,M,Wood);
                Craft.Quad(M,N,N-H,M-H,FPaint(0xb37350,.79));
                const V E=Pin(X,-10.85*Side),F=Place(V(80.*Side,Y-12.*Side,57.42));
                const V G=Place(V(80.*Side,Y+12.*Side,57.42));
                Craft.Quad(B,E,F,G,Wood);
                Craft.Quad(F-H,G-H,G,F,FPaint(0xc4845b,.71));
                const V J=Place(V(X,Y-12.*Side,57.42));
                auto Close=[&](V U,V W,V T)
                {
                    const V Normal=((W-U)^(T-U)).GetSafeNormal();
                    const int L=Craft.P.Num();
                    for(auto At:{U,W,T})Craft.Vertex(At,Normal,Wood);
                    Craft.Tri(L,L+2,L+1);
                };
                Close(E,J,F);
                Close(B,G,N);
                Craft.Quad(G-H,N-H,N,G,Wood);
                Craft.Quad(J-H,F-H,F,J,Wood);
            }
        };
        Box(V(0),V(75,56,54),0x53394e);
        Box(V(0,0,6),V(77,58,46),Hues[Tint]);
        constexpr uint32 Boards[]={0xe4bb92,0xf6d6a7,0xf7dfb6,0xeec99d,0xf1d4ab};
        for(int J=0;J<5;++J)
        {
            Plank(J,FPaint(Boards[(J+Tint)%5],.72));
            Box(V(0,(J-2)*24.9,-56.4),V(80,11.92,2.6),Boards[(J+Tint)%5]);
        }
        for(int K:{-1,1})
        {
            Box(V(0,0,49*K),V(79,61,6),0x8e5747);
            // Rebated iron binding. Two rolled edges, fastened with
            // slotted brass studs and a stamped keeper on each side.
            Box(V(K*48,0,0),V(6,65,61.5),0x384567);
            for(int Edge:{-1,1})
                Box(V(K*48+4.96*Edge,0,61.66),V(.69,64.2,.51),0x637ba0);
            Box(V(0,K*59,30),V(23,1.8,6),0x203552);
            Box(V(0,K*60.9,30),V(19,1.15,2.6),0xf2bf72);
            Box(V(0,K*62.5,29),V(13.7,.83,1.43),0xd88352);
            Box(V(77.8*K,0,-1),V(1.8,23,11),0x213552);
            for(int Bar=0;Bar<4;++Bar)
                Box(V(79.9*K,(Bar-1.5)*9,Bar==0?-.8:0.),V(.75,Bar==1?2.86:1.5,6.),0xf6d6a7);
            for(int Side:{-1,1})
            {
                Box(V(K*48,Side*63,22),V(8.5,3.4,8.5),0x252e4a);
                Box(V(K*48,Side*66.7,22),V(5,1.5,4.5),0xd8924b);
                Box(V(K*48,Side*68.,22),V(2.7,.83,2.32),0xffcf7a);
                const V Stud=Place(V(K*48,Side*47,61.48));
                Craft.Lathe(Stud,-.32*Scale,1.28*Scale,4.14*Scale,3.7*Scale,FPaint(0x926039,.36,.55),12,0,2*PI,Q);
                Craft.Lathe(Stud,1.28*Scale,2.65*Scale,3.7*Scale,2.76*Scale,FPaint(0xfeb657,.36,.55),12,0,2*PI,Q);
                Craft.Lathe(Stud,2.65*Scale,2.65*Scale,2.76*Scale,0,FPaint(0xffda86,.36,.49),12,0,2*PI,Q);
                Craft.Box(Stud+V(0,0,2.79*Scale),V(2.03,.47,.29)*Scale,FPaint(0x70423c,.61),Spin(Yaw+Tint*1.3+K*Side*.33));
            }
        }
        Kit.Block(Prop,P,V(79,63,59)*Scale,Q);
        return Prop;
    }
    void Tower(V Base,int Tint)
    {
        Port.Light(Base);
        Island.Block(Base+V(0,0,510),V(204,204,564));
        for(int J=0;J<6;++J)
        {
            V P=Base+Axis(J*PI/3.)*283;
            Island.Block(P+V(0,0,13),V(73,122,49),Spin(J*PI/3.));
        }
    }

    void Palm(V Base,double Height,double Angle,int Variant)
    {
        FNightBuild Kit(Island,V::ZeroVector,0.);
        const int Tree=Kit.Panel(ENightPart::Timber,230);
        auto& Craft=Kit.Art(Tree);
        auto& Fronds=Kit.Ribbon(Tree);
        const V Dir=Axis(Angle),Up=V::UpVector;
        const double Scale=Height/853.;
        V Crown=Base;
        for(int J=0;J<16;++J)
        {
            double T=(J+1.)/16.;
            V Next=Base+Dir*(Height*.23*sin(T*1.87))+Up*(Height*T);
            FQuat Q=FQuat::FindBetweenNormals(Up,(Next-Crown).GetSafeNormal());
            double R=(45.-19.*T+9.*FMath::Square(T))*Scale;
            double Length=(Next-Crown).Size();
            auto Bark=FPaint(J%4==0?0x974e41:J%4==2?0xa85d46:0x9e5745,.81);
            Craft.Lathe(Crown,-11,Length+5,R*1.14,R,Bark,11,0,2*PI,Q);
            Craft.Lathe(Crown,-4,4,R*1.07,R*1.21,FPaint(0x522b31),11,0,2*PI,Q);
            Craft.Lathe(Crown,4,11,R*1.21,R*1.145,FPaint(0xbf6c48),11,0,2*PI,Q);
            Crown=Next;
        }
        for(int J=0;J<10;J++)
        {
            auto D=Axis(Angle+J*.628318);
            auto P=Crown+D*(42+7*cos(J*9.14))*Scale-Up*(34+25.*sin(J*6.41))*Scale;
            Craft.Globe(P,Scale*V(22,22,31),FPaint(J%3?0xa3ac41:0xe1aa33),10,FQuat::FindBetweenNormals(Up,(Up-D).GetSafeNormal()));
        }
        for(int J=0;J<17;++J)
        {
            V D=Axis(Angle+J*2.398788),Across=D^Up;
            double L=Scale*Rng.FRandRange(312.,551.);
            double Rise=(J<8?.114:J<14?.55:.839)*L;
            double Camber=Rng.FRandRange(.18,.38);
            const V Origin=Crown-Up*(J<8?32.:0.);
            auto Mid=[&](double T){
                return Origin+D*(T*L)+Across*(.063*L*sin(3.71*T)*T)
                    +Up*(sin(T*2.95)*L*Camber+Rise*T-T*T*L*.47);
            };
            C Dark=Dye(Variant?0x126451:0x0b5754,0),Light=Dye(Variant?0xbacf47:0x6ed58d,.022);
            const int Segments=18;
            for(int K=0;K<Segments;++K)
            {
                double T=K/double(Segments),U=(K+1.)/Segments;
                double InnerT=T+.0004,InnerU=U-.0004;
                C DyeLeaf=FMath::Lerp(Dark,Light,float(.16+.66*T+.108*sin(71.*K+J*17.)));
                for(int Side:{-1,1})
                {
                    double Split=(sin(K*93.14+J*.367+Side*8.6)>.46?.042:.009);
                    V Offset=Across*Side*.174*L-54.*Scale*Up+D*.204*L;
                    V Slice=Offset*(.92+.067*sin(J*2.73+K*97+Side));
                    V A=Mid(InnerT)+Slice*pow(FMath::Max(.001,sin(InnerT*PI)),.61);
                    V B=Mid(InnerU-Split*.28)+Slice*pow(FMath::Max(.001,sin(InnerU*PI)),.61);
                    V RidgeT=Mid(T),RidgeU=Mid(U);
                    V CenterT=FMath::Lerp(RidgeT,A,.51)+Up*Scale*9;
                    V CenterU=FMath::Lerp(RidgeU,B,.51)+Up*Scale*8.8;
                    int Index=Fronds.P.Num();
                    auto Ribbon=[&](V P0,V P1,V P2,V P3,C Color)
                    {
                        FPaint Leaf(Color);
                        if(Side==1)Fronds.Quad(P1,P0,P2,P3,Leaf);
                        else Fronds.Quad(P0,P1,P3,P2,Leaf);
                    };
                    Ribbon(RidgeT,RidgeU,CenterT,CenterU,DyeLeaf);
                    Ribbon(CenterT,CenterU,A,B,FMath::Lerp(DyeLeaf,Light,.24f));
                    for(int M=Index;M<Fronds.P.Num();M++)
                    {
                        double Bend=(Fronds.P[M]-Origin).Size2D()/L;
                        Fronds.UV[M].X=Bend*Bend*.83;
                    }
                    if(K>0)
                    {
                        V D0=(RidgeT-CenterT).GetSafeNormal()*Scale*3.2;
                        Ribbon(RidgeT,RidgeU,RidgeT-D0,RidgeU-D0,FMath::Lerp(Light,Dye(0xccef63,.02),.32f));
                        for(int M=Index+8;M<Index+12;M++)
                        {
                            double Bend=(Fronds.P[M]-Origin).Size2D()/L;
                            Fronds.UV[M].X=Bend*Bend*.83;
                        }
                    }
                }
            }
        }
        // Trace along the actual bending trunk for the camera and hits.
        V Center=Base;
        for(int K=0;K<4;K++)
        {
            double U=(K+1.)/4.;
            V Next=Base+Dir*(Height*.23*sin(U*1.87))+Up*(Height*U);
            FQuat Align=FQuat::FindBetweenNormals(Up,(Next-Center).GetSafeNormal());
            double Girth=Scale*(41.-U*11.);
            Kit.Block(Tree,(Next+Center)*.5,V(Girth,Girth,.5*(Next-Center).Size()+3),Align);
            Center=Next;
        }
    }
};
}

void FNightLandscape::Populate()
{
    using namespace ShoalArt;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightLoft")))
    {
        const auto& Reference=NightReach::Lots()[0];
        NightWorkshop::Loft(*this,Reference.Origin,Reference.Yaw);
        return;
    }
#endif
    // Wings around the same courtyard can share a walk and outer wall
    // without sharing a chest. Index them by the first socket with that
    // name on this lot. Room indices never move, even on mixed-storey
    // complexes. Each plaza shop is a separate call to Building.
    auto Building=[&](int First)
    {
        auto& Rooms=Architecture.Rooms;
        for(int I=First;I<Rooms.Num();++I)
        {
            Rooms[I].Building=I;
            for(int Earlier=First;Earlier<I;++Earlier)
                if(Rooms[I].Wing==Rooms[Earlier].Wing)
                {
                    Rooms[I].Building=Earlier;
                    break;
                }
        }
    };
    FVillage Art(*this);
    FMarket Market(*this,Canopy,Art.Port);
    FRandomStream R(89146);
    int ID=0;
    for(const auto& Town:Places())
    {
        if(ID>=8)break;
        const V Center(Town.At,Town.Floor);
        int N=ID==7?2:(ID==0 || ID==3?4:3);
        double Yaw=ID*1.49+.48;
        if(ID==1)Art.Tower(Center,0);
        for(int I=0;I<N;++I)
        {
            const double A=Yaw+I*2*PI/N;
            V H=Center+Axis(A)*(Town.Flatten*.69);
            const float Width=ID==7?312:R.FRandRange(350,457);
            const float Depth=R.FRandRange(254,331);
            const float Top=R.FRandRange(295,378);
            const int Door=Architecture.Rooms.Num();
            Market.Shop(H,A+PI,Width,Depth,Top,(ID+I)%8,I%2==0,ID);
            Building(Door);
            const double B=A+PI/N;
            V Stash=Center+Axis(B)*Town.Flatten*.72;
            V Offset=Axis(B+PI*.5)*83.;
            const int Support=Art.Crate(Stash+Offset,B,1.15,(ID+2)%8);
            Art.Crate(Stash-Offset,B+.05,.93,(ID+1)%8);
            if((I+ID)%2)Art.Crate(Stash+Offset+V(0,0,138),B+.13,.93,(ID+3)%8,Support);
            Caches.Add(Stash-Axis(B)*170.);
        }
        // Windward also has a two-storey harbor house in its square.
        const int Pavilion=Architecture.Rooms.Num();
        Market.Decorate(ID,Center,Town.Flatten,N,Yaw);
        Building(Pavilion);
        ID++;
    }
    // Each lot has a rigid approach axis. The painter uses the exact
    // same axis for the last few metres of the path to its front door.
#if !UE_BUILD_SHIPPING
    // The off-line ground painter works in plot coordinates and metres.
    // Export the actual footprints so it can pool scree, soil and snow
    // against a cliff without crossing a doorway or flattening a path.
    const bool MeasureLots=FParse::Param(FCommandLine::Get(),TEXT("NightMeasureLots"));
    const bool TraceRock=FParse::Param(FCommandLine::Get(),TEXT("NightFoundations"));
    FString RockCSV=TEXT("kind,edition,base,top,x1,y1,x2,y2,x3,y3,x4,y4\n");
#endif
    for(const auto& Lot:NightReach::Lots())
    {
#if !UE_BUILD_SHIPPING
        const int FirstBody=Obstacles.Num();
        const int FirstPanel=Architecture.Panels.Num();
        const int FirstPath=Architecture.Walks.Num();
        // Free just this grade for the standardised obstacle in TestOuting.
        if(Lot.Kind==40 && FParse::Param(FCommandLine::Get(),TEXT("NightTrialRun")))continue;
#endif
        // A camp can change its trade independently of the path to its
        // chest. The low two bits keep that socket in its authored place.
        // Earlier atlases used the same edition for both jobs.
        constexpr int CampMark=1<<22;
        const int Trade=(Lot.Edition&CampMark)?(Lot.Edition&(CampMark-1))>>2:Lot.Edition;
        const int FirstRoom=Architecture.Rooms.Num();
        switch(Lot.Kind)
        {
            case 0:case 2:TeaHouse(*this,Lot.Origin,Lot.Yaw,Lot.Edition,Lot.Kind==2);break;
            case 1:case 3:Chalet(*this,Lot.Origin,Lot.Yaw,Lot.Edition,Lot.Kind==3);break;
            case 4:case 5:DuneHouse(*this,Lot.Origin,Lot.Yaw,Lot.Edition,Lot.Kind==5);break;
            case 8:PearlKeep(*this,Lot.Origin,Lot.Yaw);break;
            case 9:SunCitadel(*this,Lot.Origin,Lot.Yaw);break;
            case 20:case 22:Wayhouse(*this,Lot.Origin,Lot.Yaw,Trade,Lot.Kind==22);break;
            case 21:case 23:Sledge(*this,Lot.Origin,Lot.Yaw,Trade,Lot.Kind==23);break;
            case 24:case 25:Hearth(*this,Lot.Origin,Lot.Yaw,Trade,Lot.Kind==25);break;
            case 26:case 27:Quarry(*this,Lot.Origin,Lot.Yaw,Trade,Lot.Kind==27);break;
            case 6:case 7:TideHouse(*this,Lot.Origin,Lot.Yaw,Lot.Edition,Lot.Kind==7);break;
            case 30:Playhouse(*this,Lot.Origin,Lot.Yaw);break;
            case 31:Aerie(*this,Lot.Origin,Lot.Yaw);break;
            case 32:Orchid(*this,Lot.Origin,Lot.Yaw);break;
            case 33:Foundry(*this,Lot.Origin,Lot.Yaw);break;
            case 34:Oasis(*this,Lot.Origin,Lot.Yaw);break;
            case 35:Hangar(*this,Lot.Origin,Lot.Yaw);break;
            case 36:Prism(*this,Lot.Origin,Lot.Yaw);break;
            case 37:Nocturne(*this,Lot.Origin,Lot.Yaw);break;
            case 47:Bayou(*this,Lot.Origin,Lot.Yaw);break;
            case 51:Icechute(*this,Lot.Origin,Lot.Yaw,Lot.Kind-50,Lot.Edition);break;
            case 56:Icechute(*this,Lot.Origin,Lot.Yaw,Lot.Kind-50,Lot.Edition);break;
            case 44:Miraj(*this,Lot.Origin,Lot.Yaw);break;
            case 42:Rainspire(*this,Lot.Origin,Lot.Yaw);break;
            case 40:Emberhall(*this,Lot.Origin,Lot.Yaw);break;
            case 46:Opalguard(*this,Lot.Origin,Lot.Yaw);break;
            case 43:Coppergate(*this,Lot.Origin,Lot.Yaw);break;
            case 54:Dustbow(*this,Lot.Origin,Lot.Yaw,Lot.Kind-50,Lot.Edition);break;
            case 55:Dustbow(*this,Lot.Origin,Lot.Yaw,Lot.Kind-50,Lot.Edition);break;
            case 41:Frosthorn(*this,Lot.Origin,Lot.Yaw);break;
            case 64:Cobalt(*this,Lot.Origin,Lot.Yaw,Lot.Edition);break;
            case 60:Kettle(*this,Lot.Origin,Lot.Yaw,Lot.Edition);break;
            case 61:ChaletClub(*this,Lot.Origin,Lot.Yaw,Lot.Edition);break;
            case 66:Cutglass(*this,Lot.Origin,Lot.Yaw,Lot.Edition);break;
            case 63:Bonbon(*this,Lot.Origin,Lot.Yaw,Lot.Edition);break;
            case 45:Barley(*this,Lot.Origin,Lot.Yaw);break;
            case 50:Fell(*this,Lot.Origin,Lot.Yaw,Lot.Kind-50,Lot.Edition);break;
            case 52:Monolith(*this,Lot.Origin,Lot.Yaw,Lot.Kind-50,Lot.Edition);break;
            case 53:Fell(*this,Lot.Origin,Lot.Yaw,Lot.Kind-50,Lot.Edition);break;
            case 57:Monolith(*this,Lot.Origin,Lot.Yaw,Lot.Kind-50,Lot.Edition);break;
            case 62:Frond(*this,Lot.Origin,Lot.Yaw,Lot.Edition);break;
            case 65:Thresh(*this,Lot.Origin,Lot.Yaw,Lot.Edition);break;
            case 67:FireflyInn(*this,Lot.Origin,Lot.Yaw,Lot.Edition);break;
            case 68:Skyhotel(*this,Lot.Origin,Lot.Yaw);SunGate(*this);SunCourts(*this,Lot.Origin,Lot.Yaw);break;
            default:continue;
        }
#if !UE_BUILD_SHIPPING
        if(MeasureLots)
        {
            // Geometry can change without changing gameplay. Record the cost
            // and a stable reference for each lot's shared collision and loot.
            int Verts=0,Faces=0,Largest=0,Invalid=0;
            uint32 Layout=0;
            auto Add=[&Layout](auto Value){Layout=HashCombineFast(Layout,GetTypeHash(Value));};
            auto Vector=[&Add](FVector P){Add(P.X);Add(P.Y);Add(P.Z);};
            auto Rotation=[&Add](FQuat Q){Add(Q.X);Add(Q.Y);Add(Q.Z);Add(Q.W);};
            for(int Id=FirstPanel;Id<Architecture.Panels.Num();++Id)
            {
                const auto& Part=Architecture.Panels[Id];
                Add(int(Part.Type));Add(Part.Strength);Add(int(Part.NeedsBoth));Add(Part.Supports.Num());
                for(int S:Part.Supports)Add(S-FirstPanel);
                for(const auto* Mesh:{Part.Paint.Get(),Part.Cloth.Get(),Part.Flames.Get()})
                {
                    if(!Mesh)continue;
                    const int Count=Mesh->P.Num();
                    Verts+=Count;
                    Largest=FMath::Max(Largest,Count);
                    Faces+=Mesh->I.Num()/3;
                    if(Mesh->I.Num()%3 || Mesh->N.Num()!=Count || Mesh->UV.Num()!=Count || Mesh->Colors.Num()!=Count)++Invalid;
                    for(const auto& P:Mesh->P)if(P.ContainsNaN())++Invalid;
                    for(const auto& Normal:Mesh->N)if(Normal.ContainsNaN())++Invalid;
                    for(const auto& UV:Mesh->UV)if(UV.ContainsNaN())++Invalid;
                    for(const int Index:Mesh->I)if(!Mesh->P.IsValidIndex(Index))++Invalid;
                }
            }
            for(int B=FirstBody;B<Obstacles.Num();++B)
            {
                const auto& Body=Obstacles[B];
                Vector(Body.Center);Vector(Body.Extent);Rotation(Body.Rotation);Add(Body.Panel-FirstPanel);
            }
            for(int J=FirstRoom;J<Architecture.Rooms.Num();++J)
            {
                const auto& Socket=Architecture.Rooms[J];
                Vector(Socket.Foot);Rotation(Socket.Facing);Add(Socket.Floor-FirstPanel);
            }
            for(int J=FirstPath;J<Architecture.Walks.Num();++J)
            {
                Add(Architecture.Walks[J].Num());
                for(const auto& P:Architecture.Walks[J])Vector(P);
            }
            UE_LOG(LogTemp,Display,TEXT("Night lot %d %d panels %d bodies %d chests %d walks %d layout %08x vertices %d triangles %d largest %d invalid %d"),
                Lot.Kind,Lot.Edition,Architecture.Panels.Num()-FirstPanel,Obstacles.Num()-FirstBody,Architecture.Rooms.Num()-FirstRoom,
                Architecture.Walks.Num()-FirstPath,Layout,Verts,Faces,Largest,Invalid);
        }
        if(TraceRock && Lot.Kind>=50 && Lot.Kind<58)
        {
            const FQuat Turn(V::UpVector,Lot.Yaw);
            for(int B=FirstBody;B<Obstacles.Num();++B)
            {
                const auto& Body=Obstacles[B];
                const V Up=Body.Rotation.GetAxisZ();
                if(Up.Z<.7 || Body.Extent.GetMin()<9.)continue;
                const double Mid=Body.Center.Z-Lot.Origin.Z,Height=Body.Extent.Z/Up.Z;
                if(Mid-Height>42. || Mid+Height<56.)continue;
                RockCSV+=FString::Printf(TEXT("%d,%d,%.2f,%.2f"),Lot.Kind,Lot.Edition,.01*(Mid-Height),.01*(Mid+Height));
                for(int K=0;K<4;++K)
                {
                    const V P=Body.Center-Lot.Origin+Body.Rotation.RotateVector(Body.Extent*V(K==0 || K==3?-1.:1.,K<2?-1.:1.,0.));
                    const V L=Turn.UnrotateVector(P+Up*((24.-P.Z)/Up.Z))*.01;
                    RockCSV+=FString::Printf(TEXT(",%.2f,%.2f"),L.X,L.Y);
                }
                RockCSV+=TEXT("\n");
            }
        }
#endif
        if(Lot.Kind<10 || (Lot.Kind>=30 && Lot.Kind<50) || Lot.Kind>=60)Building(FirstRoom);
        if(Lot.Kind>=40 && Lot.Kind<48)NightThreshold::Dress(*this,Lot);
        if(Lot.Kind>=20 && Lot.Kind<28)
        {
            // Walk in from the path through the centre of camp.
            // Keep the case against one side of the broad central strip.
            FNightBuild Camp(*this,Lot.Origin,Lot.Yaw);
            const double Side=Lot.Edition%2?53.:-53.;
            const double Back=-272.-22.*(Lot.Edition%4);
            Camp.Chest(V(Back,Side,0),0);
            Camp.Walk({V(863,0,0),V(134,0,0),V(Back+137.,Side,0)});
        }
    }
#if !UE_BUILD_SHIPPING
    if(TraceRock && !FFileHelper::SaveStringToFile(RockCSV,*(FPaths::ProjectSavedDir()/TEXT("Outcrops.csv")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))UE_LOG(LogTemp,Error,TEXT("Cannot export rock footprints"));
#endif
    Ecology.Plant(*this);
    ShoalArt::TidePools(*this);
    ShoalArt::LayTrails(*this,Market.Carpentry,Canopy,Art.Port);
    NightFinds::Place(*this);
    NightWayside::Place(*this);
    Orchard.Sow(*this);
    // A boulder's buried origin can be a metre below the trail on
    // the other side of the stone. Ground the pickup at its own coordinates
    // after all cover has been placed, independent of visual scatter.
    FRandomStream Stock(59246);
    for(FVector& Cache:Caches)Cache=SafeAt(FVector2D(Cache),57.,Stock);
    if(FApp::CanEverRender())
    {
        Shops=MoveTemp(Market.Carpentry);
        Port=MoveTemp(Art.Port);
        Naturalize(Canopy);
        PlantMeadow(Grass);
        NightPaving::Lay(Paving);
    }
}

void ANightIsland::Atmosphere()
{
    auto* Key=Make<UDirectionalLightComponent>(Daylight);
    Key->SetWorldRotation(FRotator(-35,141,0));
    Key->SetIntensity(5.4f);
    Key->SetLightColor(C(1,.755,.584));
    Key->SetDynamicShadowDistanceMovableLight(16000);
    Key->SetDynamicShadowCascades(4);
    // Keep gliding crowns attached to the ground beyond the close cascades.
    Key->FarShadowCascadeCount=1;
    Key->FarShadowDistance=53000.f;
    Key->SetShadowDistanceFadeoutFraction(.31f);
    Key->SetLightSourceAngle(2.4f);
    // Resolve short gaps at boots, wheel treads and furniture which fall
    // between shadow-map samples. Use world units to avoid scaling with FOV.
    Key->ContactShadowLengthInWS=true;
    Key->ContactShadowLength=15.f;
    Key->ContactShadowCastingIntensity=.61f;
    Key->MarkRenderStateDirty();
    // A diffuse cool return preserves the read of a dark rig in shade.
    // Only performers receive this light. The terrain keeps its own contrast.
    auto* Return=Make<UDirectionalLightComponent>(Daylight);
    Return->SetLightingChannels(false,false,true);
    Return->SetCastShadows(false);
    Return->SetWorldRotation(FRotator(-26,-46,0));
    Return->SetLightSourceAngle(22.f);
    Return->SetIntensity(1.4f);
    Return->SetLightColor(C(.59f,.83f,1.f));
    Return->SetVolumetricScatteringIntensity(0.f);
    auto* Haze=Make<UExponentialHeightFogComponent>(Daylight);
    Haze->SetRelativeLocation(V(0,0,210));
    Haze->SetFogDensity(.0065f);
    Haze->SetFogHeightFalloff(.023f);
    Haze->SetSecondFogHeightOffset(100.f);
    Haze->SetSecondFogHeightFalloff(.40f);
    Haze->SetFogInscatteringColor(C(.355,.298,.57));
    Haze->SetStartDistance(5410);
    Haze->SetFogMaxOpacity(.48f);
    Haze->SetFogCutoffDistance(2050000);
    // Keep the shadowed volume inside the near sun cascades. Beyond that
    // point the same height fog carries the colour to the horizon.
    Haze->SetVolumetricFogDistance(13800.f);
    Haze->SetVolumetricFogStartDistance(330.f);
    Haze->SetVolumetricFogNearFadeInDistance(1120.f);
    Haze->SetVolumetricFogScatteringDistribution(.58f);
    Haze->SetVolumetricFogAlbedo(FColor(235,244,254));
    Key->SetVolumetricScatteringIntensity(1.95f);
    Key->SetBloomThreshold(.73f);
    Key->SetBloomMaxBrightness(3.f);
    LightRig.Sun=Key;
    LightRig.Fill=Return;
    LightRig.Skylight=NightWeather::SharedSkylight(GetWorld());
    LightRig.Mist=Haze;
}
bool ANightIsland::Background()
{
    using namespace ShoalArt;
    NIGHT_TIMED_SCOPE(Background);
    if(Draft->BackgroundIndex==0)
    {
        NIGHT_TIMED_SCOPE(Horizon);
        Horizon(Landscape,false,0.f,-2.f,1.f,&Draft->Sea);
        Draft->Sea={};
        ++Draft->BackgroundIndex;
        return false;
    }
    if(Draft->BackgroundIndex==1)
    {
        NIGHT_TIMED_SCOPE(Offshore);
        Islands(Landscape,false);
        ++Draft->BackgroundIndex;
        return false;
    }
    FPort Fleet;
    FRandomStream Wind(454814);
    for(int K=0;K<18;K++)
    {
        double A=K*UE_DOUBLE_TWO_PI/18.+.12;
        V Site=Axis(A)*Wind.FRandRange(191000.,212000.);
        Fleet.Skiff(Site,A+1.16,Wind.FRandRange(.73,1.7),Hues[K%8]);
    }
    Fleet.Render(Landscape);
    NightBrooks::DrawWaters(Landscape,LightRig);
    Flocks.Begin(Landscape);
    return true;
}
void ANightIsland::Storm()
{
    FReefMesh Wall;
    Wall.Lathe(V::ZeroVector,-1300,26100,1000,1000,FPaint(0xffffff),1024);
    Boundary=Wall.Render(Landscape,TEXT("Tide"),false);
    Spray=Boundary->CreateDynamicMaterialInstance(0);
    Boundary->SetTranslucentSortPriority(-2);
}
