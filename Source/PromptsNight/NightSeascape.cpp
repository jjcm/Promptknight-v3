#include "NightSeascape.h"
#include "NightAtlas.h"
#include "NightBrooks.h"
#include "NightIsland.h"
#include "Containers/ArrayView.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"

using namespace Reef;
void ShoalArt::Ocean(FReefMesh& Sea,float Level)
{
    // Keep water levels continuous from inland coves to the outer reef.
    // Search the resident height grid. Only cells that touch the ocean
    // need triangles, with an extra margin along the shallow edges.
    constexpr int Steps=512;
    constexpr double Half=192000.;
    constexpr double Pitch=2.*Half/Steps;
    TArray<int> Ids;
    Ids.Init(INDEX_NONE,(Steps+1)*(Steps+1));
    auto Point=[&](int I,int J,double Z){return V(I*Pitch-Half,J*Pitch-Half,Z);};
    auto Depth=[&](int I,int J)
    {
        V Pos=Point(I,J,0.);
        return -ANightIsland::Height(Pos.X,Pos.Y);
    };
    auto Wave=[&](int I,int J,double Sand)
    {
        int& K=Ids[I+J*(Steps+1)];
        if(K==INDEX_NONE)
        {
            K=Sea.P.Num();
            // Let the surf turn up the two banks rather than drawing a
            // white breaking wave straight across the whole river mouth.
            if(FMath::Abs(Sand)<310.)
            {
                const double Gap=NightBrooks::BankDistance(FVector2D(Point(I,J,Level)),200.);
                const double Open=FMath::SmoothStep(-170.,760.,-Gap);
                Sand=FMath::Max(Sand,Open*(105.+.24*FMath::Max(0.,Sand)));
            }
            Sea.Vertex(Point(I,J,Level),V::UpVector,
              FPaint(0xffffff,FMath::SmoothStep(-15.,575.,Sand),FMath::Clamp(Sand/184.,0.,1.)));
        }
        return K;
    };
    // The next row begins with the same depth samples. Keep one
    // scanline to avoid surveying each snow bank and cove twice.
    double Row[Steps+1];
    for(int I=0;I<=Steps;++I)Row[I]=Depth(I,0);
    for(int J=0;J<Steps;++J)
    {
        double A=Row[0],C0=Depth(0,J+1);
        Row[0]=C0;
        for(int I=0;I<Steps;++I)
        {
            const double B=Row[I+1],D=Depth(I+1,J+1);
            Row[I+1]=D;
            if(FMath::Max(FMath::Max(A,B),FMath::Max(C0,D))>-380.)
            {
                int I0=Wave(I,J,A),I1=Wave(I+1,J,B),I2=Wave(I,J+1,C0),I3=Wave(I+1,J+1,D);
                Sea.Tri(I0,I3,I2);Sea.Tri(I0,I1,I3);
            }
            A=B;C0=D;
        }
    }
    // Keep even the farthest water corner on the fogged side of the sky cutoff.
    constexpr double Far=1280000.;
    const FPaint Deep(0xffffff,1.,1.);
    for(int S:{-1,1})
    {
        Sea.Quad(V(Half*S,-Far,Level),V(Far*S,-Far,Level),V(Far*S,Far,Level),V(Half*S,Far,Level),Deep);
        Sea.Quad(V(-Half,Half*S,Level),V(Half,Half*S,Level),V(Half,Far*S,Level),V(-Half,Far*S,Level),Deep);
    }
}

void ShoalArt::Horizon(USceneComponent* Parent,bool Bay,float Turn,float Level,float Exposure,FReefMesh* Surveyed)
{
    auto Apply=[=](FReefMesh& Model,const TCHAR* Name,float Bright,float Blur)
    {
        auto* Shape=Model.Render(Parent,Name,false);
        Shape->bUseAsOccluder=false;
        if(auto* Style=Shape->CreateDynamicMaterialInstance(0))
        {
            if(!Bay)if(auto* Island=Cast<ANightIsland>(Parent->GetOwner()))
            {
                if(FCString::Strcmp(Name,TEXT("Sunset"))==0)Island->LightRig.Sky=Style;
                else Island->LightRig.Water=Style;
            }
            Style->SetScalarParameterValue(TEXT("Turn"),Turn);
            Style->SetScalarParameterValue(TEXT("Gain"),Bright*Exposure);
            if(Bay)Style->SetScalarParameterValue(TEXT("ZoomSky"),1.57f);
            if(Blur>0)Style->SetScalarParameterValue(TEXT("Blur"),Blur);
        }
    };
    FReefMesh Dome,Local;
    FReefMesh& Sea=Surveyed?*Surveyed:Local;
    // The stage sits directly above the island. Separate the two cylindrical
    // horizons in depth even on the frame the camera changes worlds.
    const double Limit=Bay?2240000.:2470000.;
    Dome.Lathe(V::ZeroVector,-190000.,Limit,Limit,Limit,FPaint(0xFFFFFF),36);
    Dome.Lathe(V::ZeroVector,Limit,Limit,Limit,0,FPaint(0xFFFFFF),36);
    Apply(Dome,TEXT("Sunset"),1.04f,Bay?1.47f:0.f);
    if(!Bay)
    {
        if(Sea.P.IsEmpty())Ocean(Sea,Level);
    }
    else
    {
        constexpr int N=72;
        for(double R:{0.,1600.,4800.,17400.,24600.,44400.,79300.,124800.,221300.,614000.,1901000.})
        {
            const int K=Sea.P.Num();
            for(int J=0;J<N;++J)
            {
                const double T=J*UE_DOUBLE_TWO_PI/N;
                Sea.Vertex(V(cos(T)*R,sin(T)*R,Level),V::UpVector,FPaint(0xFFFFFF,FMath::SmoothStep(1600.,23000.,R),1.f));
                if(K)
                {
                    const int A=K+J,B=K+(J+1)%N;
                    Sea.Tri(A-N,B,A);
                    if(K>N)Sea.Tri(A-N,B-N,B);
                }
            }
        }
    }
    Apply(Sea,TEXT("Lagoon"),Bay?.55f:1.025f,0.f);
}

namespace ShoalArt
{
namespace TideArt
{
    constexpr double Round=UE_DOUBLE_TWO_PI;
    static V Around(double A){return V(cos(A),sin(A),0);}
    static V Sky(double Value){return V(0,0,Value);}
    static FQuat Face(double A){return FQuat(V::UpVector,A);}

    // Solitary stones come first. Everything after Bar is a composed group.
    enum class EHolm:uint8{Sentinel,Table,Skerry,Bar,Sails,Organ,Crook,Twins,Fluke,Bazaar,Arch,Helm};
    enum class EVein:uint8{Rose,Basalt,Chalk};
    // A holm grows what the shore facing it grows. Evergreen belongs to the menu.
    enum class ESeason:uint8{Evergreen,Gold,Salt,Dusk,Frost,Blossom,Maple,Amber};

    /** Wide runs along the horizon and Deep along the line of sight, both half sizes in cm. Size scales the finished work. */
    struct FHolm
    {
        double Bearing,Range,Wide,Deep,Tall;
        EHolm Form;
        EVein Vein=EVein::Rose;
        ESeason Season=ESeason::Evergreen;
        double Size=1.;
        double Heading() const {return FMath::DegreesToRadians(Bearing);}
        V Site() const {return Around(Heading())*Range;}
    };

    /** The waters off all eight shores. Range and Size stand each group about ten degrees high from its own beach. */
    constexpr FHolm Chart[]={
        // Windward looks down a flagged channel to three stone sails.
        {5.6,222000,3700,2500,5200,EHolm::Sails,EVein::Chalk,ESeason::Gold,2.},
        {25.5,184000,1150,420,130,EHolm::Bar,EVein::Rose,ESeason::Gold,1.8},
        {33,231000,5200,3400,6800,EHolm::Table,EVein::Chalk,ESeason::Gold,1.7},
        {38,246000,2600,2200,8600,EHolm::Sentinel,EVein::Chalk,ESeason::Salt,1.7},
        // Saltglass has basalt pipes, then a long stretch of open water.
        {59.5,186000,760,560,640,EHolm::Skerry,EVein::Basalt,ESeason::Salt,1.8},
        {74,190000,1650,1150,2300,EHolm::Organ,EVein::Basalt,ESeason::Salt,2.4},
        {84,172000,640,480,520,EHolm::Skerry,EVein::Basalt,ESeason::Salt,1.8},
        // Moon Steps.
        {106.5,196000,1900,1000,4700,EHolm::Crook,EVein::Chalk,ESeason::Dusk,2.2},
        {114,181000,1350,460,150,EHolm::Bar,EVein::Rose,ESeason::Dusk,1.8},
        // Beacon Hill. The tallest stones stand opposite the sun and take all of its light.
        {133.5,232000,3000,2400,9200,EHolm::Sentinel,EVein::Rose,ESeason::Frost,1.3},
        {138.2,247000,3600,2800,11800,EHolm::Sentinel,EVein::Rose,ESeason::Frost,1.35},
        {143,226000,3400,2400,6300,EHolm::Table,EVein::Rose,ESeason::Frost,1.35},
        {157,190000,700,520,560,EHolm::Skerry,EVein::Rose,ESeason::Frost,1.8},
        // Pearl Keep, then Koi Gardens.
        {172.5,203000,3900,1300,5000,EHolm::Twins,EVein::Rose,ESeason::Blossom,2.},
        {183,178000,700,520,560,EHolm::Skerry,EVein::Basalt,ESeason::Blossom,1.8},
        {207.5,192000,3600,2000,3300,EHolm::Fluke,EVein::Basalt,ESeason::Blossom,1.9},
        {222,187000,1000,700,880,EHolm::Skerry,EVein::Rose,ESeason::Blossom,1.8},
        // Night Market.
        {240,181000,820,600,760,EHolm::Skerry,EVein::Rose,ESeason::Maple,1.7},
        {251.5,171000,1900,1000,900,EHolm::Bazaar,EVein::Rose,ESeason::Maple,1.5},
        {258,223500,1500,1250,6100,EHolm::Sentinel,EVein::Rose,ESeason::Maple,1.7},
        {262,203500,2600,900,4200,EHolm::Arch,EVein::Rose,ESeason::Maple,2.2},
        {289,262000,3400,2400,6300,EHolm::Table,EVein::Rose,ESeason::Maple,1.4},
        // Sunwash. The great wheel stands on the sun line with open water either side.
        {317.2,188000,900,620,760,EHolm::Skerry,EVein::Rose,ESeason::Amber,1.8},
        {321,203000,8600,2700,6200,EHolm::Helm,EVein::Rose,ESeason::Amber,1.28},
        {328.1,212500,3000,2200,5200,EHolm::Table,EVein::Chalk,ESeason::Amber,1.5},
        {331.5,226000,1700,1500,7400,EHolm::Sentinel,EVein::Chalk,ESeason::Amber,1.5}};

    /** Players can get this far past the beach, so nothing here stands any closer. */
    constexpr double Reachable=8000.;

    /** The surveyed beach, one point to a degree, each found by coming in from open water. */
    static const TArray<V>& Shoreline()
    {
        static const TArray<V> Line=[]
        {
            TArray<V> Beach;
            Beach.Reserve(360);
            for(int J=0;J<360;++J)
            {
                const V D=Around(J*Round/360.);
                auto Wet=[&](double Reach){return NightReach::Height(D.X*Reach,D.Y*Reach)<=0.;};
                double R=NightReach::Half,Step=750.;
                while(R>90000. && Wet(R-Step))R-=Step;
                for(;Step>20.;Step*=.5)if(Wet(R-.5*Step))R-=.5*Step;
                Beach.Add(D*R);
            }
            return Beach;
        }();
        return Line;
    }

    /** Distance out to sea from the nearest beach. Anything ashore is negative. */
    static double Offing(V Spot)
    {
        const TArray<V>& Beach=Shoreline();
        const int N=Beach.Num();
        Spot.Z=0.;
        double Best=MAX_dbl;
        for(int J=0;J<N;++J)
            Best=FMath::Min(Best,double(FMath::PointDistToSegmentSquared(Spot,Beach[J],Beach[(J+1)%N])));
        // Only the stretch of beach on this bearing can say which side of it Spot is on.
        const int Here=int((atan2(Spot.Y,Spot.X)/Round+1.)*N)%N;
        const V From=Beach[Here],To=Beach[(Here+1)%N];
        return ((To-From)^(Spot-From)).Z>0.?-FMath::Sqrt(Best):FMath::Sqrt(Best);
    }

    /** The chart checked against the survey. A holm that crowds a beach backs out along its own bearing. */
    static const TArray<FHolm>& Holms()
    {
        static const TArray<FHolm> Set=[]
        {
            TArray<FHolm> Stands(Chart,UE_ARRAY_COUNT(Chart));
            for(FHolm& Holm:Stands)
                while(Offing(Holm.Site())<Reachable+1.8*Holm.Size*FMath::Max(Holm.Wide,Holm.Deep))Holm.Range+=250.;
            return Stands;
        }();
        return Set;
    }

    /** Haze along a heading, in the colours the sky and the water use. The sun stands at -.6807. */
    static C Air(double Yaw)
    {
        const float Warmth=FMath::Pow(float(.5+.5*cos(Yaw+.6807)),3.8f);
        return FMath::Lerp(C(.313f,.237f,.46f),C(1.f,.46f,.26f),Warmth);
    }

    struct FCut{double Rise,Reach;};
    struct FRib{V At;double Wide,Deep;};

    // Stone profiles from the tide up. A course that widens again is an overhang.
    constexpr FCut SentinelCuts[]={{0,1.2},{.018,1.12},{.07,1},{.3,.84},{.335,.73},{.6,.67},{.63,.58},
                                   {.845,.55},{.85,.66},{.9,.69},{.955,.56},{1,.3}};
    constexpr FCut TableCuts[]={{0,1.16},{.03,1.08},{.1,1},{.44,.9},{.48,.78},{.8,.74},{.805,.82},{.87,.84},{.95,.72},{1,.48}};
    constexpr FCut FinCuts[]={{0,1.2},{.03,1.08},{.12,1},{.34,.92},{.58,.74},{.78,.5},{.92,.27},{1,.09}};
    constexpr FCut SkerryCuts[]={{0,1.16},{.1,1.04},{.3,.92},{.62,.74},{.66,.8},{.8,.74},{1,.4}};
    constexpr FCut BarCuts[]={{0,1.1},{.35,.97},{.7,.8},{1,.45}};

    /** One surface in shadow and in sun. */
    struct FGlaze
    {
        C Dim,Lit;
        FGlaze(uint32 Low,uint32 High):Dim(Dye(Low)),Lit(Dye(High)){}
        FGlaze(C Low,C High):Dim(Low),Lit(High){}
        C At(float Key) const {return FMath::Lerp(Dim,Lit,FMath::Clamp(Key,0.f,1.f));}
    };

    /**
     * One ring of a turned lantern. Out and Up count in radii from its middle, and Tilt is how
     * far the ring faces away from level.
     */
    struct FLanternRing
    {
        double Out,Up,Tilt;
        int Points;
        FPaint Paint;
    };
    /**
     * Turns a profile, from one end of a lantern in towards its middle. Way is 1 at the top
     * and -1 at the bottom. Two bands share the ring between them, so the light runs on
     * without a seam. A profile that starts again on the last ring of another leaves a rib
     * there. Rings may differ in points: whichever has fallen behind steps next.
     */
    static void TurnLantern(FReefMesh& Mesh,V At,double Radius,double Way,std::initializer_list<FLanternRing> Profile)
    {
        int Last=0,Before=0;
        for(const FLanternRing& Ring:Profile)
        {
            const int Here=Mesh.P.Num(),Points=Ring.Points;
            for(int K=0;K<Points;++K)
            {
                const V D=Around(K*Round/Points);
                Mesh.Vertex(At+(D*Ring.Out+Sky(Way*Ring.Up))*Radius,D*cos(Ring.Tilt)+Sky(Way*sin(Ring.Tilt)),Ring.Paint);
            }
            // A single point has no edge of its own to fill.
            for(int I=Before>1?0:Before,J=0;Before>0 && (I<Before || J<Points);)
            {
                const int A=Last+I%Before,B=Here+J%Points;
                const bool Behind=I<Before && (J==Points || (I+1)*Points<=(J+1)*Before);
                const int Next=Behind?Last+(++I)%Before:Here+(++J)%Points;
                if(Way>0.)Mesh.Tri(A,Next,B);
                else Mesh.Tri(A,B,Next);
            }
            Last=Here;
            Before=Points;
        }
    }

    /** A lantern for long views. FPort::Wick has the joinery for anything a player can stand beside. */
    static void Lamp(FReefMesh& Mesh,V At,double Radius,uint32 Hue,float Finish=.4f)
    {
        const C Low=Dye(Hue,.55f),High=FMath::Lerp(Low,Dye(0xffcf6a),.62f);
        const FPaint Dim(Low,Finish),Lit(High,Finish),Cap(0x4a2436,Finish);
        // Only the paint changes at the belly. The light runs on round it from end to end.
        TurnLantern(Mesh,At,Radius,1.,{{.58,1.,.95,6,Lit},{1.,0.,0.,6,Lit}});
        TurnLantern(Mesh,At,Radius,1.,{{1.,0.,0.,6,Dim},{.58,-1.,-.95,6,Dim}});
        TurnLantern(Mesh,At,Radius,1.,{{0.,1.32,UE_DOUBLE_HALF_PI,1,Cap},{.74,1.,1.,6,Cap}});
    }

    /** Lamps on a sagging line. The line is one flat strip. */
    static void Garland(FPort& Quay,V From,V To,double Sag,int Count,double Radius)
    {
        auto Line=[&](int J)
        {
            const double T=double(J)/(Count+1);
            return FMath::Lerp(From,To,T)-Sky(4.*Sag*T*(1.-T));
        };
        for(int J=0;J<=Count;++J)
        {
            const V Here=Line(J),Next=Line(J+1);
            Quay.Ribbon.Quad(Here,Next,Next+Sky(20.),Here+Sky(20.),FPaint(0x4a2436,0.f));
            if(J)Lamp(Quay.Shell,Here-Sky(1.5*Radius),Radius,J%2?0xff6a38:0xffa63c);
        }
    }

    /** Cloth held along A to B. Only the free end moves, and Sway sets how far. */
    static void Drape(FReefMesh& Cloth,V A,V B,V Fall,uint32 Hue,uint32 Trim,float Sway)
    {
        constexpr int Rows=5;
        const V Normal=((B-A)^Fall).GetSafeNormal();
        for(int J=0;J<Rows;++J)
        {
            const int K=Cloth.P.Num();
            for(int I:{0,1})
            {
                const double T=double(J+I)/Rows;
                const FPaint Style(Dye(J==1 || J==Rows-1?Trim:Hue,.1f),float(T*T)*Sway);
                Cloth.Vertex(A+Fall*T,Normal,Style);
                Cloth.Vertex(B+Fall*T,Normal,Style);
            }
            Cloth.Tri(K,K+3,K+1);Cloth.Tri(K,K+2,K+3);
        }
    }

    /** Stilt house for long views. Its gable faces back along Yaw. */
    static void House(FReefMesh& Mesh,V Base,double Yaw,double Size,uint32 Tile)
    {
        const FQuat Q=Face(Yaw);
        const FPaint Wood(0x5a2c3c,.7f),Plaster(0xffe6c2,.8f),Pane(0xffb352,.4f,0.f,1.7f);
        auto At=[&](double X,double Y,double Z){return Base+Q.RotateVector(V(X,Y,Z)*Size);};
        auto Box=[&](V Spot,V Half,FPaint Paint){Mesh.Box(At(Spot.X,Spot.Y,Spot.Z),Half*Size,Paint,Q);};
        Box(V(0,0,150),V(390,410,15),Wood);
        Box(V(0,0,345),V(300,320,182),Plaster);
        Box(V(-302,0,350),V(6,130,92),Pane);
        Box(V(0,0,770),V(425,20,20),FPaint(0xf0a943,.45f,.4f));
        Lamp(Mesh,At(-385.,232.,520.),46.*Size,0xff7a3c);
        for(double S:{-1.,1.})
        {
            for(double X:{-320.,320.})Box(V(X,S*340.,40.),V(17,17,120),Wood);
            Box(V(0,S*322.,350.),V(190,6,80),Pane);
            Mesh.Box(At(0.,S*205.,628.),V(410,262,15)*Size,FPaint(Tile,.55f),Q*FQuat(V::ForwardVector,-S*.56));
            const V Peak=At(S*300.,0.,752.);
            Mesh.Quad(At(S*300.,-S*320.,527.),At(S*300.,S*320.,527.),Peak,Peak,Plaster);
        }
    }

    /** A slow turntable. It sleeps while its mesh is out of view. */
    static void Revolve(UPrimitiveComponent* Body,FRotator Rate)
    {
        auto* Motor=NewObject<URotatingMovementComponent>(Body->GetOwner(),NAME_None,RF_Transient);
        Motor->bUpdateOnlyIfRendered=true;
        Motor->RotationRate=Rate;
        Motor->SetUpdatedComponent(Body);
        Motor->RegisterComponent();
    }

    /**
     * Cuts scenery that stands in the haze. Its materials are unlit, so every broad facet
     * carries its own share of evening sun, moss, wet stone and foam.
     */
    struct FCarver
    {
        FReefMesh& Mesh;
        FPort& Quay;
        FRandomStream Rng;
        FGlaze Stone{0x463a78,0xe79a78},Moss{0x0f4f5e,0x86c878},Leaf{0x0d3f4a,0x5fae6a};
        // Foam height. At zero each stone takes it from its own range, as the menu does.
        double Soak=420.,Swash=0.;

        FCarver(FReefMesh& Target,FPort& Fittings):Mesh(Target),Quay(Fittings),Rng(0){}

        void Quarry(const FHolm& Holm)
        {
            struct FGrowth{FGlaze Ground,Crown;};
            static const FGlaze Stones[]={{0x463a78,0xe79a78},{0x2b2e60,0xb98f96},{0x595b9c,0xf3dcc0}};
            static const FGlaze Covers[]={{0x0f4f5e,0x86c878},{0x0f4a5c,0x5fb894},{0x1d6a74,0x9fd084}};
            // Season order, from Gold.
            static const FGrowth Growths[]={
                {{0x5a4a3e,0xf0c45c},{0x31503e,0xb9bd52}},
                {{0x7d92c2,0xf2fbf6},{0x1f5a70,0x86d6c8}},
                {{0x352a70,0xa88ae2},{0x2b2468,0x9380e4}},
                {{0x7f8ecb,0xfbfaff},{0x1d3a5c,0x9cc2cc}},
                {{0x245a58,0x9ad07c},{0x7c3a70,0xffa8c0}},
                {{0x5a3246,0xd98c4c},{0x6c2038,0xf2693a}},
                {{0x6c4a3e,0xecb560},{0x2f4c4a,0x9db26c}}};
            Stone=Stones[int(Holm.Vein)];
            if(Holm.Season==ESeason::Evergreen)
            {
                Moss=Covers[int(Holm.Vein)];
                Leaf=FGlaze(0x0d3f4a,0x5fae6a);
                return;
            }
            Moss=Growths[int(Holm.Season)-1].Ground;
            Leaf=Growths[int(Holm.Season)-1].Crown;
        }
        static float Key(V Normal)
        {
            // The island's own key light.
            return FMath::SmoothStep(-.24,.78,Normal|V(.6366,-.5155,.5736));
        }
        float Fleck(){return Rng.FRandRange(-.07,.07);}

        /** The outward hint settles which side of the facet the light falls on. D and E may meet at a point. */
        template<class FTone>
        void Lay(V A,V B,V D,V E,V Out,FTone&& Tone)
        {
            V Normal=((B-A)^(D-A)).GetSafeNormal();
            if((Normal|Out)<0.)Normal=-Normal;
            const V Corners[]={A,B,D,E};
            const int K=Mesh.P.Num(),Count=D.Equals(E)?3:4;
            for(int J=0;J<Count;++J)Mesh.Vertex(Corners[J],Normal,FPaint(Tone(Corners[J],Normal),0.f));
            Mesh.Tri(K,K+2,K+1);
            if(Count>3)Mesh.Tri(K,K+3,K+2);
        }
        void Facet(V A,V B,V D,V E,V Out,const FGlaze& Glaze,float Grain=0.f)
        {
            Lay(A,B,D,E,Out,[&](const V&,const V& Normal){return Glaze.At(Key(Normal)+Grain);});
        }
        /** Each course lightens toward its lip. A Heart rolls the light around the stack, which softens the facets. */
        void Cliff(V A,V B,V D,V E,V Out,float Planted,float Grain,const V* Heart=nullptr)
        {
            Lay(A,B,D,E,Out,[&](const V& Spot,const V& Normal)
            {
                const V Roll=Heart?(Spot-*Heart).GetSafeNormal2D()*.55:V::ZeroVector;
                const float Lip=2.*Spot.Z>A.Z+D.Z?.07f:-.06f;
                const float Light=Key((Normal+Roll).GetSafeNormal())+Grain+Lip;
                const float Dry=FMath::SmoothStep(20.,Soak,Spot.Z);
                const float Soil=FMath::SmoothStep(.42,.64,Normal.Z)*FMath::SmoothStep(150.,420.,Spot.Z);
                const C Rock=FMath::Lerp(Dye(0x1c4560),Stone.At(Light),.45f+.55f*Dry);
                return FMath::Lerp(Rock,Moss.At(Light-.08f),FMath::Max(Planted,Soil));
            });
        }

        /** A stack cut in courses, buttress by gully, over a broken line of foam. Planted from course Cap up. */
        void Crag(V Base,double Yaw,double Wide,double Deep,double Tall,TConstArrayView<FCut> Cuts,int Cap=99,double Lean=0.)
        {
            constexpr int N=14;
            static const FGlaze Foam(0x93a9cf,0xf4fff0);
            const FQuat Q=Face(Yaw);
            const double Wash=Swash>0.?Swash:.0021*Base.Size2D();
            const double Phase=Rng.FRandRange(0.,Round);
            double Rim[N],Turn[N],Crest[N];
            for(int J=0;J<N;++J)
            {
                Rim[J]=(J%2?.84:1.03)+.07*sin(2.*Round*J/N+Phase)+Rng.FRandRange(-.06,.06);
                Turn[J]=(J+Rng.FRandRange(-.22,.22))*Round/N;
                Crest[J]=Rng.FRandRange(-1.,1.)*FMath::Min(.04*Tall,90.);
            }
            Soak=FMath::Clamp(.12*Tall,40.,520.);
            V Rows[2][N];
            for(int I=-1;I<Cuts.Num();++I)
            {
                // The first two rows share a cut. They bracket the waterline.
                const FCut Cut=Cuts[FMath::Max(I,0)];
                const double Bend=Cut.Rise*Cut.Rise;
                const V Stem=Base+Q.RotateVector(V(0.,Lean*Bend,0.));
                const V* Low=Rows[(I+1)&1];
                V* High=Rows[I&1];
                for(int J=0;J<N;++J)
                {
                    const double Reach=Cut.Reach*FMath::Lerp(Rim[J],1.,.3*Cut.Rise);
                    const double Z=I<0?-70.:I==0?Wash*(J%3?1.:.45):FMath::Max(1.5*Wash,Cut.Rise*Tall+Crest[J]*Bend);
                    High[J]=Stem+Q.RotateVector(V(cos(Turn[J])*Deep,sin(Turn[J])*Wide,0.)*Reach)+Sky(Z);
                }
                if(I<0)continue;
                const float Planted=I>=Cap?.86f:0.f;
                const V Top=Stem+Sky(1.01*Tall);
                for(int J=0;J<N;++J)
                {
                    const int M=(J+1)%N;
                    V Out=Low[J]+Low[M]-Stem*2.;
                    Out.Z=0.;
                    if(I==0)Facet(Low[J],Low[M],High[M],High[J],Out,Foam);
                    else Cliff(Low[J],Low[M],High[M],High[J],Out,Planted,Fleck(),&Stem);
                    if(I==Cuts.Num()-1)Cliff(High[J],High[M],Top,Top,V::UpVector,Planted,Fleck(),&Stem);
                }
            }
        }

        /** Sweeps stone along ribs drawn on the plane that faces the island. */
        void Loft(V Base,double Yaw,TConstArrayView<FRib> Ribs)
        {
            constexpr int N=8;
            const FQuat Q=Face(Yaw);
            double Rim[N];
            for(double& Edge:Rim)Edge=Rng.FRandRange(.88,1.1);
            Soak=420.;
            V Rows[2][N];
            for(int I=0;I<Ribs.Num();++I)
            {
                const FRib& Rib=Ribs[I];
                const V Run=(Ribs[FMath::Min(I+1,Ribs.Num()-1)].At-Ribs[FMath::Max(I-1,0)].At).GetSafeNormal();
                const V Side=(V::ForwardVector^Run).GetSafeNormal();
                const V Core=Base+Q.RotateVector(Rib.At);
                const V* Low=Rows[(I+1)&1];
                V* High=Rows[I&1];
                for(int J=0;J<N;++J)
                {
                    const double T=Round*(J+.5)/N;
                    const V Reach=Side*(cos(T)*Rib.Wide)+V::ForwardVector*(sin(T)*Rib.Deep);
                    High[J]=Core+Q.RotateVector(Reach*(Rim[J]*Rng.FRandRange(.95,1.05)));
                }
                for(int J=0;J<N;++J)
                {
                    const int M=(J+1)%N;
                    if(I)Cliff(Low[J],Low[M],High[M],High[J],High[J]+High[M]-Core*2.,0.f,Fleck());
                    if(I==Ribs.Num()-1)Cliff(High[J],High[M],Core,Core,Q.RotateVector(Run),0.f,0.f);
                }
            }
        }

        void Beam(V A,V B,double R0,double R1,const FGlaze& Glaze,int Sides=4)
        {
            V Side,Front;
            (B-A).GetSafeNormal().FindBestAxisVectors(Side,Front);
            for(int J=0;J<Sides;++J)
            {
                const double T=Round*J/Sides+.4,Next=Round*(J+1)/Sides+.4;
                const V D0=Side*cos(T)+Front*sin(T),D1=Side*cos(Next)+Front*sin(Next);
                Facet(A+D0*R0,A+D1*R0,B+D1*R1,B+D0*R1,D0+D1,Glaze);
            }
        }

        /** Wind-shaped pine. Three flat pads hold together at a few pixels. */
        void Pine(V Foot,double Size)
        {
            static const FGlaze Bark(0x2f2447,0x8a5a52);
            const V Wind=Around(1.75)*Size;
            const V Knee=Foot+Wind*.2+Sky(.52*Size),Tip=Foot+Wind*.5+Sky(.86*Size);
            Beam(Foot-Sky(120.),Knee,.06*Size,.04*Size,Bark,3);
            Beam(Knee,Tip,.04*Size,.02*Size,Bark,3);
            auto Pad=[&](V Heart,double Radius)
            {
                constexpr int N=7;
                const V Crown=Heart+Sky(.42*Radius),Keel=Heart-Sky(.16*Radius);
                for(int J=0;J<N;++J)
                {
                    const V A=Heart+Around(Round*J/N)*Radius,B=Heart+Around(Round*(J+1)/N)*Radius;
                    Facet(A,B,Crown,Crown,V::UpVector,Leaf,Fleck());
                    Facet(A,B,Keel,Keel,-V::UpVector,Leaf);
                }
            };
            Pad(Tip,.36*Size);
            Pad(Knee+Wind*.34+Sky(.1*Size),.27*Size);
            Pad(Knee-Wind*.16+Sky(.2*Size),.21*Size);
        }

        void Palm(V Foot,double Size,double Yaw)
        {
            static const FGlaze Bark(0x4a2f48,0xc08a62);
            const V Lean=Around(Yaw)*Size;
            const V Knee=Foot+Lean*.14+Sky(.5*Size),Head=Foot+Lean*.4+Sky(.95*Size);
            Beam(Foot-Sky(60.),Knee,.05*Size,.036*Size,Bark,3);
            Beam(Knee,Head,.036*Size,.026*Size,Bark,3);
            for(int J=0;J<7;++J)
            {
                // Fronds are twisted a little, so the crown still has weight when seen side on.
                const V D=Around(Yaw+(J+Rng.FRandRange(-.2,.2))*Round/7.);
                const V Half=(V(-D.Y,D.X,0.)*.8+Sky(J%2?.6:-.6))*(.085*Size);
                const V Elbow=Head+D*(.25*Size)+Sky(.1*Size),Tip=Head+D*(.5*Size)-Sky(.17*Size);
                Facet(Head-Half*.3,Head+Half*.3,Elbow+Half,Elbow-Half,V::UpVector,Leaf);
                Facet(Elbow-Half,Elbow+Half,Tip,Tip,V::UpVector,Leaf,-.12f);
            }
        }

        /** The lamp caps of the violet marsh, run wild on its outer sandbar. */
        void Toadstool(V Foot,double Size,double Yaw)
        {
            const V Head=Foot+Around(Yaw)*(.14*Size)+Sky(.72*Size);
            const FPaint Cap(Dye(0x9a78f0,.28f),.5f),Gill(Dye(0xbfeaff,.5f),.6f);
            Quay.Shell.Rod(Foot-Sky(40.),Head+Sky(.05*Size),.045*Size,FPaint(0xcdb8e8,.7f),5);
            // The rim carries the light, because from the beach the gills are almost edge on.
            Quay.Shell.Lathe(Head,0.,0.,0.,.38*Size,Gill,9);
            Quay.Shell.Lathe(Head,0.,.07*Size,.38*Size,.42*Size,Gill,9);
            Quay.Shell.Lathe(Head,.07*Size,.22*Size,.42*Size,.28*Size,Cap,9);
            Quay.Shell.Lathe(Head,.22*Size,.3*Size,.28*Size,0.,Cap,9);
        }

        /** A gabled house with its lit window turned to the island. */
        void Cabin(V Floor,double Yaw,double Size,uint32 Tile)
        {
            static const FGlaze Wall(0x6b5b8e,0xffe3ba),Pane(0xffc766,0xffd68a);
            const FGlaze Roof(Dye(Tile)*.28f,Dye(Tile));
            const FQuat Q=Face(Yaw);
            const V Ahead=Q.GetAxisX(),Right=Q.GetAxisY();
            auto At=[&](double X,double Y,double Z){return Floor+Q.RotateVector(V(X,Y,Z)*Size);};
            for(double S:{-1.,1.})
            {
                Facet(At(-.5,S*.42,-.4),At(.5,S*.42,-.4),At(.5,S*.42,.55),At(-.5,S*.42,.55),Right*S,Wall);
                Facet(At(S*.5,-.42,-.4),At(S*.5,.42,-.4),At(S*.5,.42,.55),At(S*.5,-.42,.55),Ahead*S,Wall);
                Facet(At(S*.5,-.42,.55),At(S*.5,.42,.55),At(S*.5,0.,1.),At(S*.5,0.,1.),Ahead*S,Wall);
                Facet(At(-.64,S*.6,.46),At(.64,S*.6,.46),At(.64,0.,1.06),At(-.64,0.,1.06),Right*S+V::UpVector,Roof);
            }
            Facet(At(-.52,-.17,.06),At(-.52,.17,.06),At(-.52,.17,.42),At(-.52,-.17,.42),-Ahead,Pane);
        }

        void Pagoda(V Floor,double Yaw,double Size)
        {
            static const FGlaze Wall(0x7a4a74,0xffdcae),Roof(0x14404f,0x3fae9c);
            for(int I=0;I<3;++I)
            {
                const double Half=(.27-.06*I)*Size,Low=(.44*I-(I?.05:.2))*Size,Eave=(.44*I+.24)*Size;
                auto Corner=[&](int J,double Reach,double Z)
                {
                    return Floor+Around(Yaw+(J+.5)*Round/4.)*(Reach*1.4142)+Sky(Z);
                };
                for(int J=0;J<4;++J)
                {
                    const V Out=Around(Yaw+(J+1)*Round/4.);
                    Facet(Corner(J,Half,Low),Corner(J+1,Half,Low),Corner(J+1,Half,Eave),Corner(J,Half,Eave),Out,Wall);
                    Facet(Corner(J,1.75*Half,Eave-.03*Size),Corner(J+1,1.75*Half,Eave-.03*Size),
                          Corner(J+1,.6*Half,Eave+.2*Size),Corner(J,.6*Half,Eave+.2*Size),Out+V::UpVector,Roof);
                }
            }
            Beam(Floor+Sky(1.28*Size),Floor+Sky(1.75*Size),.045*Size,0.,FGlaze(0x9a5a3a,0xffd277));
        }

        void Pipe(V Foot,double Radius,double Tall,double Twist)
        {
            static const FGlaze Salt(0x9c9fd0,0xfff2dc);
            const float Grain=1.7f*Fleck();
            V Low[6],High[6];
            for(int J=0;J<6;++J)
            {
                const V D=Foot+Around(Twist+J*Round/6.)*Radius;
                Low[J]=D-Sky(70.);
                High[J]=D+Sky(Tall);
            }
            for(int J=0;J<6;++J)
            {
                const int M=(J+1)%6;
                Cliff(Low[J],Low[M],High[M],High[J],Low[J]+Low[M]-(Foot-Sky(70.))*2.,0.f,Grain);
            }
            for(int J:{0,3})Facet(High[J],High[J+1],High[J+2],High[(J+3)%6],V::UpVector,Salt,Grain);
        }

        /** Falling water in the gully that a mesa turns to the island. */
        void Falls(const FHolm& Holm,double Half)
        {
            static const FGlaze Water(0xa9bde4,0xfffaf0);
            const FQuat Q=Face(Holm.Heading());
            auto At=[&](int I,double S)
            {
                const FCut& Cut=TableCuts[I];
                return Holm.Site()+Q.RotateVector(V(-.97*Cut.Reach*Holm.Deep,S*Half*(1.6-.7*Cut.Rise),Cut.Rise*Holm.Tall));
            };
            for(int I=0;I<7;++I)Facet(At(I,-1.),At(I,1.),At(I+1,1.),At(I+1,-1.),-Q.GetAxisX(),Water,.15f);
        }

        /** Land at the edge of sight. Only the outline survives the haze. */
        void Ridge(double From,double To,double Range,double Tall)
        {
            constexpr int N=44;
            static const FGlaze Far(0x2c2a66,0x8f6a9a);
            const int First=Mesh.P.Num();
            auto Foot=[&](int J){return Around(FMath::DegreesToRadians(FMath::Lerp(From,To,double(J)/N)))*Range-Sky(60.);};
            auto Rise=[&](int J)
            {
                const double T=double(J)/N,Swell=FMath::Max(0.,sin(T*Round*.5));
                return Sky(Tall*FMath::Sqrt(Swell)*(.6+.24*sin(9.*T+From)+.13*sin(23.*T+To)+.07*sin(51.*T)));
            };
            for(int J=0;J<N;++J)
            {
                const V A=Foot(J),B=Foot(J+1);
                Facet(A,B,B+Rise(J+1),A+Rise(J),-A,Far);
            }
            Veil(First,FMath::DegreesToRadians(.5*(From+To)),.5f);
        }

        /** Settles sea air over the work since First. It gathers low on the water. */
        void Veil(int First,double Yaw,float Share)
        {
            const C Haze=Air(Yaw);
            for(int K=First;K<Mesh.P.Num();++K)
            {
                const float Low=1.f+.35f*float(FMath::Exp(-Mesh.P[K].Z/1200.));
                Mesh.Colors[K]=FMath::Lerp(Mesh.Colors[K],Haze,FMath::Min(1.f,Share*Low));
            }
        }

        /**
         * Carves a holm as authored, then sets it at full scale. The haze is baked here for the view from
         * the nearest beach. M_Mist, which the menu uses, would spend its whole range short of these stones.
         */
        void Raise(const FHolm& Holm)
        {
            const V Base=Holm.Site();
            const double Off=Offing(Base);
            const int First=Mesh.P.Num(),Fitted=Quay.Shell.P.Num(),Hung=Quay.Ribbon.P.Num();
            Swash=.0021*Off/Holm.Size;
            Carve(Holm);
            auto Grow=[&](FReefMesh& Model,int K)
            {
                for(;K<Model.P.Num();++K)Model.P[K]=Base+(Model.P[K]-Base)*Holm.Size;
            };
            Grow(Mesh,First);
            Grow(Quay.Shell,Fitted);
            Grow(Quay.Ribbon,Hung);
            for(int K=Hung;K<Quay.Ribbon.UV.Num();++K)Quay.Ribbon.UV[K].X*=Holm.Size;
            Veil(First,Holm.Heading(),float(.1+.3*FMath::SmoothStep(20000.,90000.,Off)));
        }

        void Carve(const FHolm& Holm)
        {
            // Every holm draws from its own seed, so retouching one leaves the others alone.
            Rng.Initialize(int32(Holm.Bearing*131.+Holm.Range));
            Quarry(Holm);
            const double Yaw=Holm.Heading(),W=Holm.Wide,D=Holm.Deep,H=Holm.Tall;
            const double Hand=Rng.FRand()<.5f?-1.:1.;
            const V Base=Holm.Site();
            const FQuat Q=Face(Yaw);
            // X runs out to sea and Y to the right of someone looking there from the island.
            auto At=[&](double X,double Y,double Z){return Base+Q.RotateVector(V(X,Y,Z));};
            auto Rock=[&](double X,double Y,double Wide,double Deep,double Tall,TConstArrayView<FCut> Cuts,int Cap=99,double Lean=0.)
            {
                Crag(At(X,Y,0.),Yaw,Wide,Deep,Tall,Cuts,Cap,Lean);
            };
            switch(Holm.Form)
            {
            case EHolm::Sentinel:
                Rock(0.,0.,W,D,H,SentinelCuts,8,Hand*.25*W);
                Rock(-.35*D,-Hand*1.02*W,.6*W,.6*D,.41*H,TableCuts,6);
                for(int J=-1;J<=1;++J)
                {
                    const double X=Rng.FRandRange(-.2,.2)*D,Size=Rng.FRandRange(620.,980.);
                    Pine(At(X,(Hand*.25+J*.24)*W,H-100.),Size);
                }
                break;
            case EHolm::Table:
                Rock(0.,0.,W,D,H,TableCuts,6);
                Rock(.2*D,Hand*.5*W,.4*W,.5*D,1.3*H,SentinelCuts,8);
                Rock(-.3*D,-Hand*1.1*W,.45*W,.5*D,.22*H,SkerryCuts,4);
                for(int J=0;J<3;++J)
                {
                    const double X=Rng.FRandRange(-.2,.2)*D,Size=Rng.FRandRange(640.,960.);
                    Pine(At(X,-Hand*(.08+.16*J)*W,H-90.),Size);
                }
                if(W>5000.)Falls(Holm,170.);
                break;
            case EHolm::Skerry:
            {
                Rock(0.,0.,W,D,H,SkerryCuts,4,.12*W);
                Rock(-.2*D,1.5*W,.42*W,.5*D,.42*H,SkerryCuts,4);
                const V Crown=At(0.,.12*W,H-50.);
                if(W>850.)
                {
                    Pine(Crown,.95*H);
                    break;
                }
                // Keeper's lamps show where the water shoals.
                Quay.Shell.Rod(Crown,Crown+Sky(270.),20.,FPaint(0x4a2436),4);
                Lamp(Quay.Shell,Crown+Sky(330.),66.,0xff8a3c);
                Quay.Shell.Lathe(Crown,425.,520.,150.,0.,FPaint(0x2c7f86,.5f),6);
                break;
            }
            case EHolm::Bar:
                Stone=FGlaze(0x9a7886,0xffe0a8);
                Rock(0.,0.,W,D,H,BarCuts);
                for(int J=0;J<4;++J)
                {
                    const double X=Rng.FRandRange(-.2,.2)*D,Size=Rng.FRandRange(580.,840.),Lean=Rng.FRandRange(-.3,.3);
                    const V Foot=At(X,(J-1.3)*.27*W,.8*H);
                    const double Bow=Yaw+(J<2?-1.4:1.2)+Lean;
                    if(Holm.Season==ESeason::Dusk)Toadstool(Foot,Size,Bow);
                    else Palm(Foot,Size,Bow);
                }
                break;
            case EHolm::Sails:
            {
                // The lean stands one edge up like a mast and bows the other like a leech. Each flies its own pennant.
                struct FFin{double X,Y,Wide,Deep,Rise,Lean;uint32 Flag;};
                constexpr FFin Fins[]={{-1700,500,1500,560,1,1150,0xf0603f},{1300,3000,1250,500,.8,940,0xffc04d},
                                       {2600,-2800,1050,460,.66,780,0x2aa793}};
                for(const FFin& Fin:Fins)
                {
                    Rock(Fin.X,Fin.Y,Fin.Wide,Fin.Deep,Fin.Rise*H,FinCuts,99,Fin.Lean);
                    const V Peak=At(Fin.X,Fin.Y+Fin.Lean,Fin.Rise*H);
                    Quay.Shell.Rod(Peak-Sky(80.),Peak+Sky(430.),20.,FPaint(0x4a2436),4);
                    Drape(Quay.Ribbon,Peak+Sky(410.),Peak+Sky(240.),Around(1.75)*820.-Sky(60.),Fin.Flag,0xffe6b8,4.f);
                }
                break;
            }
            case EHolm::Organ:
                Rock(0.,0.,W,D,260.,SkerryCuts);
                for(int I=-4;I<=4;++I)
                for(int J=-2;J<=2;++J)
                {
                    const double X=J*290.,Y=(I+.5*(J&1))*335.;
                    if(FMath::Square(X/(.72*D))+FMath::Square(Y/(.86*W))>1.)continue;
                    // The back rank stands tallest, then steps down to both hands and to the water.
                    const double Swell=FMath::Exp(-FMath::Square((Y-260.)/760.));
                    const double Step=FMath::Lerp(.22,1.,Swell)*FMath::Lerp(.5,1.,(J+2)/4.);
                    Pipe(At(X,Y,0.),183.,H*Step*Rng.FRandRange(.9,1.08),Yaw);
                }
                break;
            case EHolm::Crook:
            {
                // A stone crescent with a paper moon hung in its hollow.
                Rock(0.,350.,.95*W,D,520.,SkerryCuts,4);
                const FRib Ribs[]={{V(0,150,-80),820,640},{V(0,1100,705),760,600},{V(0,1872,1547),700,560},
                    {V(0,2021,2680),640,520},{V(0,1493,3693),520,440},{V(0,480,4221),400,340},
                    {V(0,-562,4112),270,240},{V(0,-1305,3571),130,120},{V(0,-1572,3153),26,26}};
                Loft(Base,Yaw,Ribs);
                const V Moon=At(0.,-60.,2360.);
                Quay.Shell.Globe(Moon,V(560.),FPaint(0xfff0c4,.5f,0.f,1.1f),16);
                Quay.Shell.Drum(Moon+Sky(552.),160.,60.,FPaint(0xf0a943,.4f,.5f),8);
                Quay.Shell.Rod(Moon+Sky(570.),At(0.,-60.,3990.),24.,FPaint(0x4a2436),4);
                break;
            }
            case EHolm::Twins:
            {
                Rock(0.,-2350.,1400.,1150.,H,SentinelCuts,8,-180.);
                Rock(200.,2300.,1250.,1050.,.84*H,SentinelCuts,8,220.);
                Pagoda(At(0.,-2530.,H-60.),Yaw,1250.);
                Pine(At(80.,2370.,.84*H-90.),920.);
                Pine(At(260.,2700.,.84*H-110.),700.);
                // A lantern bridge hangs between the upper ledges.
                static const FGlaze Rope(0x3a2340,0xa8705c);
                const V From=At(0.,-1570.,.635*H),To=At(200.,1590.,.535*H);
                auto Line=[&](int J){const double T=J/12.;return FMath::Lerp(From,To,T)-Sky(2000.*T*(1.-T));};
                for(int J=0;J<12;++J)
                {
                    const V Here=Line(J),Next=Line(J+1);
                    Facet(Here,Next,Next+Sky(62.),Here+Sky(62.),-Q.GetAxisX(),Rope);
                    Facet(Here+Sky(190.),Next+Sky(190.),Next+Sky(216.),Here+Sky(216.),-Q.GetAxisX(),Rope);
                    if(J%2)Lamp(Quay.Shell,Here-Sky(110.),62.,0xff7a3c);
                }
                break;
            }
            case EHolm::Fluke:
            {
                // A whale of basalt, tail up, with its back awash to the right.
                const FRib Stock[]={{V(0,-1300,-80),760,560},{V(0,-1240,700),600,450},{V(0,-1270,1500),430,330},{V(0,-1300,2250),330,240}};
                Loft(Base,Yaw,Stock);
                for(double S:{-1.,1.})
                {
                    const FRib Lobe[]={{V(0,-1300,2120),300,250},{V(0,-1300+S*620,2620),400,210},{V(0,-1300+S*1350,2920),340,160},
                        {V(0,-1300+S*2050,2880),210,100},{V(0,-1300+S*2560,2560),30,24}};
                    Loft(Base,Yaw,Lobe);
                }
                Rock(-200.,-1300.,1050.,820.,330.,SkerryCuts);
                Rock(-500.,1750.,1350.,900.,640.,BarCuts);
                Rock(-900.,3850.,800.,600.,360.,BarCuts);
                break;
            }
            case EHolm::Bazaar:
            {
                // Five stilt houses on one curved deck, their gables turned to the Night Market.
                struct FStall{double X,Y,Size;uint32 Tile;};
                constexpr FStall Stalls[]={{-420,-1560,.92,0xd9523a},{40,-800,1.06,0x2c9c92},{320,60,1.45,0xcf8a2e},
                                           {60,930,1.02,0xb44a86},{-430,1640,.9,0x3f74ad}};
                const FPaint Deck(0x8a5140,.75f),Pole(0x5a2c3c,.7f);
                for(int J=0;J<UE_ARRAY_COUNT(Stalls);++J)
                {
                    const FStall& Stall=Stalls[J];
                    House(Quay.Shell,At(Stall.X,Stall.Y,0.),Yaw+Stall.Y*.00022,Stall.Size,Stall.Tile);
                    if(!J)continue;
                    const V From=At(Stalls[J-1].X-420.,Stalls[J-1].Y,165.),To=At(Stall.X-420.,Stall.Y,165.);
                    Quay.Shell.Box((From+To)*.5,V((To-From).Size()*.5+70.,85.,13.),Deck,(To-From).ToOrientationQuat());
                }
                Quay.Shell.Box(At(-900.,60.,165.),V(720.,80.,13.),Deck,Q);
                for(double S:{-1.,1.})
                {
                    Quay.Shell.Rod(At(-1580.,60.+S*95.,-80.),At(-1580.,60.+S*95.,390.),13.,Pole,4);
                    Lamp(Quay.Shell,At(-1580.,60.+S*95.,440.),50.,0xffa63c);
                }
                const V Mast=At(320.,60.,1960.);
                Quay.Shell.Rod(At(320.,60.,1090.),Mast+Sky(90.),18.,Pole,4);
                Drape(Quay.Ribbon,Mast+Sky(80.),Mast-Sky(70.),Q.RotateVector(V(0.,430.,-40.)),0xf0603f,0xffd884,2.6f);
                Garland(Quay,Mast,At(-420.,-1560.,740.),260.,6,48.);
                Garland(Quay,Mast,At(-430.,1640.,730.),260.,6,48.);
                Garland(Quay,Mast,At(-1580.,60.,560.),330.,7,48.);
                break;
            }
            case EHolm::Arch:
            {
                for(double S:{-1.,1.})Rock(0.,S*2200.,980.,780.,430.,SkerryCuts,4);
                const FRib Ribs[]={{V(0,-2250,-80),760,620},{V(0,-2150,900),640,560},{V(0,-1800,2100),560,500},
                    {V(0,-1050,3080),520,470},{V(0,0,3480),500,450},{V(0,1050,3150),520,470},
                    {V(0,1750,2200),560,500},{V(0,2080,950),620,540},{V(0,2200,-80),720,600}};
                Loft(Base,Yaw,Ribs);
                Pine(At(0.,-180.,3920.),860.);
                break;
            }
            case EHolm::Helm:
            {
                // Footings, trestles and two mill villages for the great wheel. Helm turns the wheel itself.
                static const FGlaze Timber(0x2c1838,0x9a4f48);
                for(double X:{-1950.,1950.})
                {
                    for(double S:{-1.,1.})
                    {
                        Rock(X,S*2950.,680.,560.,480.,SkerryCuts,4);
                        Beam(At(X,S*2950.,200.),At(.86*X,S*120.,H),190.,140.,Timber);
                    }
                    Beam(At(.936*X,-1660.,2950.),At(.936*X,1660.,2950.),110.,110.,Timber);
                }
                Beam(At(-1800.,0.,H),At(1800.,0.,H),330.,330.,Timber,8);
                Beam(At(-1800.,0.,H),At(-2200.,0.,H),330.,0.,FGlaze(0x9a5a3a,0xffd277),8);
                Rock(200.,-6900.,1900.,1500.,2300.,TableCuts,6);
                Rock(-300.,6300.,1600.,1300.,1700.,TableCuts,6);
                Cabin(At(-420.,-7200.,2240.),Yaw-.25,640.,0xd8563f);
                Cabin(At(-300.,-6350.,2230.),Yaw+.2,560.,0x2c9c92);
                Cabin(At(-700.,6050.,1640.),Yaw-.15,600.,0xcf8a2e);
                Pine(At(260.,-7550.,2210.),900.);
                Pine(At(100.,-6780.,2220.),720.);
                Pine(At(-180.,6820.,1620.),820.);
                break;
            }
            }
        }
    };

    /** The Helm is a tide mill built like a ship's wheel. Each handle lifts its lantern out of the swell in turn. */
    static void Helm(USceneComponent* Root,V Hub,double Yaw,double Size)
    {
        FReefMesh Frame,Fire;
        // The wheel turns, so its colours belong to its parts and never to a direction.
        const C Haze=Air(Yaw);
        auto Tint=[&](C Tone){return FPaint(FMath::Lerp(Tone,Haze,.15f),0.f);};
        const FPaint Plum=Tint(Dye(0x35193f)),Rose=Tint(Dye(0x6d2f4a)),Gilt=Tint(Dye(0xffc45a));
        auto At=[](double X,double R,double A){return V(X,cos(A)*R,sin(A)*R);};
        auto Band=[&](double In,double Out,double Half,int Steps)
        {
            for(int J=0;J<Steps;++J)
            {
                const double A=J*Round/Steps,B=(J+1)*Round/Steps;
                auto Strip=[&](double X0,double R0,double X1,double R1,FPaint Paint)
                {
                    Frame.Quad(At(X0,R0,A),At(X1,R1,A),At(X1,R1,B),At(X0,R0,B),Paint);
                };
                Strip(-Half,In,-Half,Out,Plum);
                Strip(-Half,In,Half,In,Rose);
                Strip(-Half,Out,Half,Out,Rose);
                Strip(-Half-15.,FMath::Lerp(In,Out,.36),-Half-15.,FMath::Lerp(In,Out,.64),Gilt);
            }
        };
        Band(4780.,5250.,260.,48);
        Band(2330.,2560.,190.,32);
        constexpr uint32 Cloths[]={0xf0603f,0xffe2ae,0x2aa793,0xffe2ae};
        for(int K=0;K<8;++K)
        {
            const double A=K*Round/8.;
            const V D=At(0.,1.,A);
            const FQuat Grip=FQuat::FindBetweenNormals(V::UpVector,D);
            Frame.Box(D*3080.,V(95.,2820.,80.),Rose,FQuat(V::ForwardVector,A));
            Frame.Lathe(D*5300.,0.,300.,110.,215.,Gilt,6,0.,Round,Grip);
            Frame.Lathe(D*5300.,300.,700.,215.,120.,Rose,6,0.,Round,Grip);
            Lamp(Fire,D*6180.,215.,K%2?0xff6a38:0xffa63c);
            auto Cloth=[&](double U,double S)
            {
                // The luff runs along this spoke and the leech stops short of the next, so the sky shows between sails.
                const double R=FMath::Lerp(FMath::Lerp(2680.,4700.,U),FMath::Lerp(3500.,4620.,U),S);
                return At(-230.*sin(U*.5*Round)*sin(S*.4*Round),R,A+.035+.5*S);
            };
            for(int I=0;I<3;++I)
            for(int J=0;J<3;++J)
                Frame.Quad(Cloth(I/3.,J/3.),Cloth((I+1)/3.,J/3.),Cloth((I+1)/3.,(J+1)/3.),Cloth(I/3.,(J+1)/3.),
                           Tint(Dye(Cloths[K%4])*(1.f-.1f*J)));
        }
        auto* Wheel=Frame.Render(Root,TEXT("Glow"),false);
        Fire.Section(Wheel,1,TEXT("Enamel"));
        Wheel->SetRelativeTransform(FTransform(Face(Yaw),Hub,V(Size)));
        Revolve(Wheel,FRotator(0.,0.,3.));
    }

    /**
     * Seabirds circling a roost, drawn a little over life so they still read from the beach. Nothing lights them and the
     * whole ring turns, so each is painted with light that could only come from above: pale on the crown and the wrists,
     * shaded under the breast, and running out to dusk at the wingtips.
     */
    static void Gulls(USceneComponent* Root,V Roost,double Reach)
    {
        // One bird in half wingspans: ahead, out to its side and up, then how pale it is. The first four marks lie along
        // its middle and the other six are set down on both sides. Its wings spring from the shoulder and the rump, so
        // they are one skin with the body.
        enum EMark:int{Bill,Crown,Breast,Rump,Tail,Shoulder,Wrist,Cuff,Hand,Tip};
        struct FMark{double X,Y,Z;float Pale;};
        static constexpr FMark Bird[]={
            {.36,0.,-.015,.3f},{.19,0.,.075,1.f},{.07,0.,-.095,.5f},{-.17,0.,.035,.9f},
            {-.41,.085,-.005,.78f},{.17,.075,.02,.86f},{.18,.46,.24,1.f},{-.12,.46,.215,.76f},{-.205,.74,.195,.06f},{-.24,1.,.06,0.f}};
        // The facets of one side: three marks each, then 1 if it looks up and -1 if it looks down.
        static constexpr int Facets[][4]={
            {Bill,Crown,Shoulder,1},{Crown,Rump,Shoulder,1},{Bill,Shoulder,Breast,-1},{Shoulder,Rump,Breast,-1},{Rump,Tail,Breast,-1},
            {Shoulder,Rump,Cuff,1},{Shoulder,Cuff,Wrist,1},{Wrist,Cuff,Hand,1},{Wrist,Hand,Tip,1}};
        constexpr int Flank=Tip+1-Tail; // marks to a side

        FReefMesh Birds;
        FRandomStream Rng{int32(Reach)};
        const C Haze=Air(atan2(Roost.Y,Roost.X));
        const C Pale=FMath::Lerp(Dye(0xfff4e0),Haze,.18f),Dusk=FMath::Lerp(Dye(0x5a5f8c),Haze,.18f);
        for(int K=0;K<13;++K)
        {
            const double Span=Rng.FRandRange(190.,270.);
            const V Out=Around((K+Rng.FRandRange(-.4,.4))*Round/13.),Ahead(-Out.Y,Out.X,0.);
            const double Turn=Reach*Rng.FRandRange(.43,1.),Lift=Reach*Rng.FRandRange(-.14,.17);
            const V Heart=Out*Turn+Sky(Lift);
            const int First=Birds.P.Num();
            auto Plot=[&](const FMark& Mark,double S)
            {
                // Banked into the turn.
                const V Spot=Ahead*Mark.X+Out*(S*Mark.Y)+Sky(Mark.Z+.3*S*Mark.Y);
                Birds.Vertex(Heart+Spot*Span,V::ZeroVector,FPaint(FMath::Lerp(Dusk,Pale,Mark.Pale),0.f));
            };
            for(int J=Bill;J<Tail;++J)Plot(Bird[J],0.);
            for(double S:{-1.,1.})
            for(int J=Tail;J<=Tip;++J)Plot(Bird[J],S);

            auto Lay=[&](int A,int B,int D,V Facing)
            {
                V Area=(Birds.P[B]-Birds.P[A])^(Birds.P[D]-Birds.P[A]);
                if((Area|Facing)<0.)
                {
                    Swap(B,D);
                    Area=-Area;
                }
                Birds.Tri(A,D,B);
                for(int J:{A,B,D})Birds.N[J]+=Area;
            };
            for(int I:{0,1})
            for(const auto& Facet:Facets)
            {
                const V Aside=Out*(I?1.:-1.);
                auto At=[&](int J){return First+Facet[J]+(Facet[J]<Tail?0:I*Flank);};
                Lay(At(0),At(1),At(2),Facet[3]>0?Sky(1.)+Aside*.3:Aside-Sky(.6));
            }
            Lay(First+Rump,First+Tail,First+Tail+Flank,Sky(1.));
            Lay(First+Breast,First+Tail,First+Tail+Flank,Sky(-1.));
            for(int J=First;J<Birds.P.Num();++J)Birds.N[J]=Birds.N[J].GetSafeNormal();
        }
        auto* Flock=Birds.Render(Root,TEXT("Glow"),false);
        Flock->SetRelativeLocation(Roost);
        Revolve(Flock,FRotator(0.,13.,0.));
    }

    /** Flagged posts mark deep water off Windward. Their pitch widens with range, so the pairs step evenly to the eye. */
    static void Channel(FPort& Quay)
    {
        constexpr double Size=1.6,Posts[]={9500.,13000.,17500.,23000.,30000.,38500.};
        constexpr uint32 Dyes[]={0xf0603f,0xffc04d,0x2aa793};
        const FQuat Q=Face(FMath::DegreesToRadians(4.6));
        const FPaint Pole(0x4a2436,.6f);
        // Paced from the farthest point of the beach either side of the axis.
        double Beach=0.;
        for(int J=1;J<=8;++J)Beach=FMath::Max(Beach,Shoreline()[J].Size2D());
        for(int K=0;K<UE_ARRAY_COUNT(Posts);++K)
        for(double S:{-1.,1.})
        {
            auto At=[&](double Y,double Z){return Q.RotateVector(V(Beach+Posts[K],S*1840.+Y*Size,Z*Size));};
            Quay.Shell.Lathe(At(0.,0.),-40.*Size,62.*Size,165.*Size,130.*Size,FPaint(0x8a4238,.7f),7);
            Quay.Shell.Lathe(At(0.,62.),0.,0.,130.*Size,0.,FPaint(0xc98a5a,.7f),7);
            Quay.Shell.Rod(At(0.,40.),At(0.,1010.),15.*Size,Pole,4);
            Quay.Shell.Rod(At(-30.,930.),At(225.,930.),10.*Size,Pole,4);
            Drape(Quay.Ribbon,At(25.,918.),At(210.,918.),-Sky(640.*Size),Dyes[K%3],0xffe6b8,4.5f);
            Lamp(Quay.Shell,At(0.,1064.),52.*Size,0xff9a42);
        }
    }

    /** Lanterns set adrift at the stilt market, bound for the stone arch. */
    static void Procession(FPort& Quay)
    {
        const FVector2D Course[]={{251.9,174500.},{253.,180500.},{255.6,187500.},{259.6,196000.},{262.,203500.},{263.2,213000.}};
        const V Bay=Around(FMath::DegreesToRadians(253.))*151500.;
        constexpr int Count=36;
        FRandomStream Rng(90217);
        for(int J=0;J<Count;++J)
        {
            const double T=5.*J/(Count-1);
            const int I=FMath::Min(int(T),4);
            const FVector2D Leg=FMath::Lerp(Course[I],Course[I+1],T-I);
            const V Site=Around(FMath::DegreesToRadians(Leg.X))*Leg.Y;
            // Size follows the view from the bay, which keeps the far end of the line from breaking up.
            const double Radius=.0034*(Site-Bay).Size()+Rng.FRandRange(-6.,10.);
            const double X=Rng.FRandRange(-340.,340.),Y=Rng.FRandRange(-340.,340.);
            Lamp(Quay.Ribbon,Site+V(X,Y,.6*Radius),Radius,J%3?0xff8a3c:0xff5a4a,1.8f);
        }
    }

    /** Jade shallows under the nearer holms. Every rim repeats the surveyed sea around it, so no edge shows. */
    static void Shoals(USceneComponent* Root)
    {
        constexpr int Spokes=20;
        constexpr double Slope[]={0.,0.,.1,.28,.58,1.};
        FReefMesh Water;
        double Level=1.;
        for(const FHolm& Holm:Holms())
        {
            const V Site=Holm.Site();
            const double Off=Offing(Site),W=1.12*Holm.Size*Holm.Wide,D=1.12*Holm.Size*Holm.Deep;
            if(Off>62000.)continue;
            const bool Surf=Holm.Form<=EHolm::Bar;
            const double Spread=FMath::Min(5200.,(Off-FMath::Max(W,D)-Reachable)/1.16);
            const FQuat Q=Face(Holm.Heading());
            const int K=Water.P.Num();
            Level+=.7;
            for(int I=0;I<UE_ARRAY_COUNT(Slope);++I)
            for(int J=0;J<Spokes;++J)
            {
                const double T=J*Round/Spokes,Run=Slope[I]*Spread,Foot=I?1.:0.;
                const double Drift=Run*(1.+.1*sin(3.*T+Holm.Bearing)+.06*sin(5.*T-Holm.Bearing));
                const V Spot=Site+Q.RotateVector(V(cos(T)*(D*Foot+Drift),sin(T)*(W*Foot+Drift),Level));
                // Horizon paints the open sea with this same curve.
                const double Open=FMath::SmoothStep(-15.,575.,-NightReach::Height(Spot.X,Spot.Y));
                const double Shelf=FMath::Max(Surf?0.:.2,FMath::SmoothStep(-.12,1.,Slope[I]));
                const double Shore=Surf?FMath::Min(1.,Run/2200.):1.;
                Water.Vertex(Spot,V::UpVector,FPaint(0xffffff,float(FMath::Min(Open,Shelf)),float(Shore)));
                if(I)
                {
                    const int A=K+I*Spokes+J,B=K+I*Spokes+(J+1)%Spokes;
                    Water.Tri(A-Spokes,B,A);
                    if(I>1)Water.Tri(A-Spokes,B-Spokes,B);
                }
            }
        }
        auto* Shape=Water.Render(Root,TEXT("Lagoon"),false);
        Shape->bUseAsOccluder=false;
        // The same exposure as the sea these patches lie on.
        if(auto* Style=Shape->CreateDynamicMaterialInstance(0))Style->SetScalarParameterValue(TEXT("Gain"),1.025f);
    }

    /** The fleet's six trades. Outline is most of what reaches the beach, so each has a hull of its own as well as a rig. */
    enum class ERig:uint8{Junk,Fan,Claw,Moon,Tea,Lantern};

    /** Berths for the island's eighteen boats, three to a company and no two in it alike. The sun lane off Sunwash stays empty. */
    struct FBerth{double Bearing,Range;ERig Rig;};
    constexpr FBerth Berths[]={
        {10.5,189000,ERig::Junk},{13.4,197000,ERig::Claw},{16.6,204000,ERig::Moon},
        {79.6,179000,ERig::Fan},{81.6,189000,ERig::Tea},{86.5,194000,ERig::Junk},
        {149.5,197000,ERig::Tea},{152.4,204000,ERig::Claw},{155.8,209000,ERig::Fan},
        {188.5,186000,ERig::Moon},{191.2,193500,ERig::Lantern},{194.6,199000,ERig::Tea},
        {245.4,181500,ERig::Lantern},{247.8,188000,ERig::Claw},{243.4,193000,ERig::Junk},
        {334.6,189000,ERig::Moon},{337.6,197000,ERig::Lantern},{341,203500,ERig::Fan}};

    /** Hull lines, drawn from the quarter to the stem: station, half beam, then the heights of keel and rail. */
    struct FMould{double X,Beam,Keel,Rail;};
    constexpr int Moulds=7;
    constexpr FMould Hulls[][Moulds]={
        // The junk climbs aft to a square poop.
        {{-448,76,-30,268},{-372,104,-72,214},{-250,128,-87,132},{-60,138,-87,96},{150,128,-87,94},{320,92,-74,122},{455,26,-8,186}},
        // The fan opens over a crescent with both horns clear of the water.
        {{-452,10,236,306},{-372,50,70,212},{-230,94,-60,132},{0,110,-87,100},{230,94,-60,128},{372,50,64,200},{452,10,216,284}},
        // The claw drives a canoe half as broad as the rest. Its foredeck comes up to meet the tack.
        {{-446,9,60,214},{-330,42,-40,126},{-150,64,-80,92},{60,68,-80,90},{180,58,-72,100},{290,40,-36,138},{446,8,96,236}},
        // The moon boat sits low aft and carries a swan's neck forward.
        {{-430,62,-36,128},{-310,100,-80,100},{-110,118,-87,86},{90,112,-87,90},{260,78,-66,128},{375,40,12,204},{458,10,190,300}},
        // The tea house and the lamplighters work square punts, one long and one stout.
        {{-455,84,-12,120},{-360,112,-62,92},{-180,124,-74,78},{0,126,-74,76},{180,124,-74,78},{360,108,-62,94},{458,70,-12,128}},
        {{-380,118,-20,110},{-300,136,-64,88},{-150,146,-74,78},{0,148,-74,76},{150,146,-74,78},{300,136,-64,88},{380,118,-20,110}}};
    static_assert(UE_ARRAY_COUNT(Hulls)==int(ERig::Lantern)+1);

    /** A boat at sea. */
    static void Regatta(FPort& Quay,V Site,double Course,double Scale,uint32 Hue)
    {
        // The island deals its fleet out evenly, so those boats take berth and trade from the table instead.
        // A boat set down anywhere else stays there, rigged by its dye, unless a holm or a beach is too close.
        constexpr int Boats=UE_ARRAY_COUNT(Berths);
        ERig Rig=ERig((Hue>>8)%UE_ARRAY_COUNT(Hulls));
        const double From=atan2(Site.Y,Site.X),Slot=(From-.12)*Boats/Round;
        const int Deal=FMath::RoundToInt32(Slot);
        if(FMath::Abs(Slot-Deal)<.001)
        {
            const FBerth& Berth=Berths[(Deal+Boats)%Boats];
            const double Heading=FMath::DegreesToRadians(Berth.Bearing);
            Rig=Berth.Rig;
            Course+=Heading-From;
            Site=Around(Heading)*Berth.Range;
        }
        for(const FHolm& Holm:Holms())
        {
            const V Away=Site-Holm.Site();
            const double Clear=1.4*Holm.Size*FMath::Max(Holm.Wide,Holm.Deep)+900.*Scale;
            if(Away.SizeSquared2D()<Clear*Clear)Site=Holm.Site()+Away.GetSafeNormal2D()*Clear;
        }
        while(Offing(Site)<Reachable+520.*Scale)Site+=Site.GetSafeNormal2D()*250.;
        Course+=.15*sin(7.*From);
        // No rig here sails within fifty degrees of the wind, so a boat pointed there has gone about.
        const V Wind=Around(1.75);
        if((Around(Course)|Wind)<-.64)Course+=.5*Round;
        // Sails fill to leeward and the hull heels with them. The last two trades set no sail and ride level.
        const bool Sailing=Rig<ERig::Tea;
        const double Lee=Face(Course).UnrotateVector(Wind).Y<0.?-1.:1.;
        const FQuat Q=Face(Course)*FQuat(V::ForwardVector,Sailing?-.06*Lee:0.);
        auto At=[&](double X,double Y,double Z){return Site+Q.RotateVector(V(X,Y,Z)*Scale);};
        auto Spar=[&](V A,V B,double Radius,FPaint Paint){Quay.Shell.Rod(A,B,Radius*Scale,Paint,4);};
        auto Canvas=[](uint32 Tone,float Shade=1.f){return FPaint(Dye(Tone,.05f)*Shade,0.f);};

        // Topsides and sheer in two broad blocks. A thin gilt line is lost before it reaches the beach.
        constexpr uint32 Strakes[]={0x19657b,0x6b2f52,0xa8532f,0x34469a,0xb23a30,0x1c6b5e};
        constexpr uint32 Sheers[]={0xf0a943,0xffe8be,0x2aa793,0xffe8be,0xf0a943,0xf0603f};
        const FPaint Dark(0x4a2436,.6f),Gilt(0xf0a943,.43f,.44f,.37f),Planks(0xa35544),Topsides(Strakes[int(Rig)]);
        const FMould* Hull=Hulls[int(Rig)];
        // Counted right round the rim, quarter to stem and home again, so every strake closes across both ends.
        auto Rail=[&](int J,double H)
        {
            J%=2*Moulds;
            const FMould& Mould=Hull[J<Moulds?J:2*Moulds-1-J];
            return At(Mould.X*(.88+.12*H),(J<Moulds?-1.:1.)*Mould.Beam*(.69+.31*H),FMath::Lerp(Mould.Keel,Mould.Rail,H));
        };
        auto Strake=[&](double Low,double High,FPaint Paint)
        {
            for(int J=0;J<2*Moulds;++J)Quay.Shell.Quad(Rail(J,Low),Rail(J+1,Low),Rail(J+1,High),Rail(J,High),Paint);
        };
        Strake(0.,.52,FPaint(0x232542));
        Strake(.52,.84,Topsides);
        Strake(.84,1.,FPaint(Sheers[int(Rig)]));
        for(int J=1;J<Moulds;++J)Quay.Shell.Quad(Rail(J-1,1.),Rail(J,1.),Rail(2*Moulds-1-J,1.),Rail(2*Moulds-J,1.),Planks);
        // Riding lights stand where the canvas leaves room, each stepped through the deck. The fan has one at the masthead.
        for(int J:{0,Moulds-1})
        {
            if(Sailing && (Rig==ERig::Fan || (J>0)!=(Rig==ERig::Claw)))continue;
            const FMould& End=Hull[J];
            Spar(At(.97*End.X,0.,End.Rail-40.),At(1.01*End.X,0.,End.Rail+112.),5.,Dark);
            Lamp(Quay.Shell,At(1.01*End.X,0.,End.Rail+142.),40.*Scale,0xff8a3c);
        }
        V Truck=At(84.,0.,773.),Hoist=Sky(-50.*Scale);
        if(Rig==ERig::Junk)
        {
            // Battened lugsails, five panels high, over a cabin set into the poop.
            Quay.Shell.Box(At(-202.,0.,147.),V(91,71,53)*Scale,FPaint(0xcd6d41),Q);
            Quay.Shell.Box(At(-202.,0.,207.),V(109,89,14)*Scale,Dark,Q);
            Quay.Shell.Box(At(-202.,0.,166.),V(60,74,20)*Scale,FPaint(0xffbc55,.3f,.1f,1.3f),Q);
            auto Lug=[&](double X,double Low,double High,double Width,uint32 Cloth,uint32 Trim)
            {
                auto Part=[&](double U,double T)
                {
                    const double Span=Width*(1.-.4*T*T);
                    return At(X+(1.-U)*Span*.25-U*Span+T*74.,Lee*46.*sin(U*.5*Round)*(1.-.33*T),
                              Low+(High-Low-87.)*T+(71.*T-32.)*U);
                };
                for(int I=0;I<5;++I)
                for(int J=0;J<3;++J)
                    Quay.Ribbon.Quad(Part(J/3.,I/5.),Part((J+1)/3.,I/5.),Part((J+1)/3.,(I+1)/5.),Part(J/3.,(I+1)/5.),
                                     Canvas(I==3?Trim:Cloth,I%2?.84f:1.f));
                Spar(At(X,0.,80.),At(X+.104*High,0.,High),7.,Dark);
                Spar(Part(0.,0.),Part(1.,0.),4.5,Dark);
                Spar(Part(0.,1.),Part(1.,1.),5.5,Gilt);
            };
            Lug(4.,264.,773.,363.,Hue,0xffdb8c);
            Lug(285.,162.,492.,172.,0xffd884,Hue);
        }
        else if(Rig==ERig::Fan)
        {
            // One pleated sail, opened like a hand fan from the foot of the mast.
            auto Leaf=[&](int J,double Reach)
            {
                const double T=.44+.335*J;
                const double Pleat=(J%2?18.:-18.)+Lee*52.*sin(J*Round/12.);
                return At(-30.+640.*Reach*cos(T),Pleat*Reach,120.+640.*Reach*sin(T));
            };
            constexpr double Rings[]={.1,.5,.8,1.};
            for(int J=0;J<6;++J)
            for(int I=0;I<3;++I)
                Quay.Ribbon.Quad(Leaf(J,Rings[I]),Leaf(J+1,Rings[I]),Leaf(J+1,Rings[I+1]),Leaf(J,Rings[I+1]),
                                 Canvas(I==1?0xffe8be:Hue,J%2?.88f:1.f));
            for(int J=0;J<7;++J)
            {
                const V Edge=Q.RotateVector(V(-sin(.44+.335*J),0.,cos(.44+.335*J)))*(7.*Scale);
                Quay.Ribbon.Quad(Leaf(J,0.)-Edge,Leaf(J,1.05)-Edge,Leaf(J,1.05)+Edge,Leaf(J,0.)+Edge,Canvas(0x4a2436));
            }
            Truck=At(-30.,0.,830.);
            Spar(At(-30.,0.,80.),Truck,7.,Dark);
            Lamp(Quay.Shell,Truck+Sky(30.*Scale),36.*Scale,0xff8a3c);
        }
        else if(Rig==ERig::Claw)
        {
            // A crab claw between two bowed spars, its float riding to windward.
            auto Bow=[](double T,V Bend,V Tip)
            {
                return V(250.,0.,130.)*FMath::Square(1.-T)+Bend*(2.*T*(1.-T))+Tip*(T*T);
            };
            auto Claw=[&](double T,double S)
            {
                V P=FMath::Lerp(Bow(T,V(200.,0.,560.),V(-250.,0.,800.)),Bow(T,V(-60.,0.,90.),V(-430.,0.,330.)),S);
                const double Belly=sin(S*.5*Round)*T;
                return At(P.X+130.*T*Belly,Lee*64.*Belly,P.Z);
            };
            const V Cord=Q.RotateVector(V(0.,0.,9.))*Scale;
            for(int I=0;I<4;++I)
            {
                const double T=I/4.,Next=(I+1)/4.;
                for(double S:{0.,.5})
                    Quay.Ribbon.Quad(Claw(T,S),Claw(Next,S),Claw(Next,S+.5),Claw(T,S+.5),Canvas(I==3?0xffe8be:Hue,I%2?.88f:1.f));
                for(double S:{0.,1.})
                    Quay.Ribbon.Quad(Claw(T,S)-Cord,Claw(Next,S)-Cord,Claw(Next,S)+Cord,Claw(T,S)+Cord,Canvas(0x4a2436));
            }
            Truck=At(-250.,0.,800.);
            Hoist=Claw(.95,0.)-Truck;
            Spar(At(70.,0.,85.),At(0.,0.,610.),7.,Dark);
            const FQuat Along=Q*FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector);
            // The heel lifts this side about twenty units. The float is set low enough to stay in the water.
            const V Float=At(0.,-330.*Lee,-6.);
            Quay.Shell.Lathe(Float,-340.*Scale,0.,3.*Scale,28.*Scale,Topsides,5,0.,Round,Along);
            Quay.Shell.Lathe(Float,0.,340.*Scale,28.*Scale,3.*Scale,Topsides,5,0.,Round,Along);
            for(double X:{-150.,150.})Spar(At(X,0.,98.),At(X,-330.*Lee,8.),6.,Dark);
        }
        else if(Rig==ERig::Moon)
        {
            // One round sail. Its pale moon sits forward of centre, which leaves the dye a crescent.
            constexpr int Arc=14;
            auto Disc=[&](int J,double Reach,double Shift)
            {
                const double T=J*Round/Arc,X=Reach*cos(T)+Shift,Z=Reach*sin(T)+.25*Shift;
                return At(-20.+280.*X,Lee*(6.+58.*(1.-X*X-Z*Z)),470.+280.*Z);
            };
            for(int J=0;J<Arc;++J)
                Quay.Ribbon.Quad(Disc(J,1.,0.),Disc(J+1,1.,0.),Disc(J+1,.66,.3),Disc(J,.66,.3),Canvas(Hue,J%2?.88f:1.f));
            for(int J=0;J<Arc;J+=2)
                Quay.Ribbon.Quad(Disc(J,.66,.3),Disc(J+1,.66,.3),Disc(J+2,.66,.3),Disc(0,0.,.3),Canvas(0xfff0c4));
            Truck=At(-20.,0.,830.);
            Spar(At(-20.,0.,60.),Truck,7.,Dark);
            Spar(At(-300.,0.,470.),At(260.,0.,470.),5.,Gilt);
        }
        else if(Rig==ERig::Tea)
        {
            // A tea house afloat: two lit tiers under swept roofs, the upper let into the lower.
            const FPaint Plaster(0xffe6c2,.8f),Pane(0xffb352,.4f,0.f,1.7f);
            auto Tier=[&](double Long,double Wide,double Floor,double Eave,double Ridge,int Count)
            {
                Quay.Shell.Box(At(-20.,0.,.5*(Floor+Eave)),V(Long,Wide,.5*(Eave-Floor))*Scale,Plaster,Q);
                for(double S:{-1.,1.})
                {
                    // Each side is laid out by its own right hand, which keeps every face turned outward.
                    auto Swept=[&](int J,double T)
                    {
                        const bool Horn=J%3==0;
                        return At(-20.+S*(J<2?-1.:1.)*(Horn?1.22:.7)*Long,S*(Wide+38.)*(1.-T),
                                  FMath::Lerp(Eave-6.,Ridge,T)+(Horn?34.:0.));
                    };
                    for(int J=0;J<3;++J)
                        Quay.Shell.Quad(Swept(J+1,0.),Swept(J,0.),Swept(J,1.),Swept(J+1,1.),FPaint(Hue,.55f));
                    const double Wall=-20.+S*Long;
                    const V Apex=At(Wall,0.,Ridge+16.);
                    Quay.Shell.Quad(At(Wall,-S*(Wide+38.),Eave),At(Wall,S*(Wide+38.),Eave),Apex,Apex,Plaster);
                    for(int J=0;J<Count;++J)
                    {
                        const double X=-20.+Long*((2.*J+1.)/Count-1.),Half=S*.68*Long/Count,Y=S*(Wide+4.);
                        const double Low=FMath::Lerp(Floor,Eave,.42),High=FMath::Lerp(Floor,Eave,.86);
                        Quay.Shell.Quad(At(X+Half,Y,Low),At(X-Half,Y,Low),At(X-Half,Y,High),At(X+Half,Y,High),Pane);
                    }
                }
            };
            Tier(250.,88.,62.,186.,270.,4);
            Tier(118.,52.,226.,318.,380.,2);
            Truck=At(-20.,0.,540.);
            Spar(At(-20.,0.,360.),Truck,5.,Dark);
        }
        else
        {
            // The lamplighters' float. One great paper lantern hangs in a red gate.
            const FPaint Madder(0xd8432f,.5f);
            for(double S:{-1.,1.})
            {
                Spar(At(218.*S,0.,50.),At(196.*S,0.,590.),17.,Madder);
                Quay.Shell.Box(At(152.*S,0.,592.),V(164,32,18)*Scale,Dark,Q*FQuat(V::RightVector,-.1*S));
            }
            Quay.Shell.Box(At(0.,0.,512.),V(236,13,14)*Scale,Madder,Q);
            Spar(At(0.,0.,470.),At(0.,0.,512.),6.,Dark);
            const V Core=At(0.,0.,292.);
            const C Dyed=Dye(Hue,.36f);
            const FPaint Hem(Dyed,.5f),Belly(FMath::Lerp(Dyed,Dye(0xffcf6a,.36f),.62f),.5f);
            // The dye changes at two ribs, and the paper is a little full on either side of them.
            const double Girth=146.*Scale;
            TurnLantern(Quay.Shell,Core,Girth,1.,{{.48,1.164,1.25,8,Hem},{.877,.712,.38,8,Hem}});
            TurnLantern(Quay.Shell,Core,Girth,1.,{{.877,.712,.82,8,Belly},{1.,0.,0.,8,Belly},{.877,-.712,-.82,8,Belly}});
            TurnLantern(Quay.Shell,Core,Girth,1.,{{.877,-.712,-.38,8,Hem},{.48,-1.164,-1.25,8,Hem}});
            TurnLantern(Quay.Shell,Core,Girth,1.,{{0.,1.315,UE_DOUBLE_HALF_PI,1,Dark},{.575,1.164,1.1,8,Dark}});
            Truck=At(0.,0.,730.);
            Spar(At(0.,0.,575.),Truck,5.,Dark);
        }
        // The pennant is lashed to the head of its spar.
        Drape(Quay.Ribbon,Truck,Truck+Hoist,Wind*(200.*Scale)-Sky(14.*Scale),0xff5267,0xffd884,float(1.2*Scale));
    }

    /**
     * A fair surface over a grid of corners, for boats that are seen from near by. The light is worked out for all of
     * it at once and the paint goes on afterwards, so two colours can meet without a fold between them. A step in J
     * crossed with a step in K has to point outwards, as Enamel is one-sided.
     */
    struct FFairing
    {
        int Rows,Cols;
        TArray<V,TInlineAllocator<160>> Corners,Light;

        /** Place gives the corner in row J and column K. The last column of a Closed one lies on its first. */
        template<class FPlace>
        FFairing(int Down,int Along,bool Closed,FPlace&& Place):Rows(Down),Cols(Along)
        {
            for(int J=0;J<=Rows;++J)for(int K=0;K<=Cols;++K)Corners.Add(Place(J,K));
            Light.SetNumZeroed(Corners.Num());
            for(int J=0;J<Rows;++J)for(int K=0;K<Cols;++K)
            {
                const int Cell[]={Id(J,K),Id(J,K+1),Id(J+1,K+1),Id(J+1,K)};
                const V Facing=(Corners[Cell[2]]-Corners[Cell[0]])^(Corners[Cell[1]]-Corners[Cell[3]]);
                for(int Corner:Cell)Light[Corner]+=Facing;
            }
            for(int J=0;J<=Rows;++J)
            {
                V* Line=&Light[Id(J,0)];
                // A row that is drawn together into a point is lit from all round it.
                if(Corners[Id(J,0)].Equals(Corners[Id(J,(Cols+1)/2)],.01))
                {
                    V Sum=V::ZeroVector;
                    for(int K=0;K<=Cols;++K)Sum+=Line[K];
                    for(int K=0;K<=Cols;++K)Line[K]=Sum;
                }
                if(Closed)Line[0]=Line[Cols]=Line[0]+Line[Cols];
                for(int K=0;K<=Cols;++K)Line[K]=Line[K].GetSafeNormal();
            }
        }
        int Id(int J,int K) const {return J*(Cols+1)+K;}

        /** Paints the cells from row J0 to row J1 and from column K0 to column K1. */
        void Lay(FReefMesh& Mesh,const FPaint& Paint,int J0,int J1,int K0,int K1) const
        {
            const int Wide=K1-K0+1;
            for(int J=J0;J<=J1;++J)for(int K=K0;K<=K1;++K)
            {
                const int Here=Mesh.P.Num();
                Mesh.Vertex(Corners[Id(J,K)],Light[Id(J,K)],Paint);
                if(J==J0 || K==K0)continue;
                // Half of a cell is lost where its row runs together.
                if(!Corners[Id(J,K-1)].Equals(Corners[Id(J,K)],.01))Mesh.Tri(Here-Wide-1,Here,Here-1);
                if(!Corners[Id(J-1,K-1)].Equals(Corners[Id(J-1,K)],.01))Mesh.Tri(Here-Wide-1,Here-Wide,Here);
            }
        }
        void Lay(FReefMesh& Mesh,const FPaint& Paint) const {Lay(Mesh,Paint,0,Rows,0,Cols);}
    };

    /** A round bar that follows Way from row to row. Side is more or less square to that. A row without girth is a tip. */
    template<class FWay,class FGirth>
    static void Whittle(FReefMesh& Mesh,int Rows,int Sides,V Side,const FPaint& Paint,FWay&& Way,FGirth&& Girth)
    {
        const FFairing Bark(Rows,Sides,true,[&](int J,int K)
        {
            const V Ahead=(Way(FMath::Min(J+1,Rows))-Way(FMath::Max(J-1,0))).GetSafeNormal();
            const double T=K*Round/Sides;
            return Way(J)+(Side*cos(T)+(Side^Ahead)*sin(T))*Girth(J);
        });
        Bark.Lay(Mesh,Paint);
    }
}

void Islands(USceneComponent* Root,bool Harbor)
{
    using namespace TideArt;
    FReefMesh Stone;
    FPort Craft;
    FCarver Carver(Stone,Craft);
    if(Harbor)
    {
        // The menu keeps its open middle. These stones only catch the edges of a wide lens.
        constexpr FHolm Wings[]={
            {-48,58000,4200,3000,5200,EHolm::Table},
            {-37,47000,2600,2000,6100,EHolm::Sentinel,EVein::Basalt},
            {-27,54000,3800,2600,4700,EHolm::Table},
            {-19.5,61000,3000,2300,6900,EHolm::Sentinel},
            {18.5,66000,3400,2500,5600,EHolm::Table},
            {25.5,57000,2700,2100,8600,EHolm::Sentinel},
            {34,50000,3600,2600,4300,EHolm::Table,EVein::Basalt},
            {46,61000,3000,2400,7600,EHolm::Sentinel}};
        for(const FHolm& Holm:Wings)Carver.Carve(Holm);
        Stone.Render(Root,TEXT("Mist"),false)->SetRelativeLocation(V(0,0,-31));
        return;
    }
    for(const FHolm& Holm:Holms())
    {
        const double Top=Holm.Tall*Holm.Size;
        Carver.Raise(Holm);
        if(Holm.Form==EHolm::Helm)Helm(Root,Holm.Site()+Sky(Top),Holm.Heading(),Holm.Size);
        if(Holm.Form==EHolm::Organ || Holm.Form==EHolm::Fluke)Gulls(Root,Holm.Site()+Sky(1.35*Top),2800.*Holm.Size);
    }
    Carver.Ridge(48.,92.,470000.,17000.);
    Carver.Ridge(146.,190.,430000.,14000.);
    Carver.Ridge(214.,246.,410000.,12000.);
    Channel(Craft);
    Procession(Craft);
    Shoals(Root);
    // Nothing this far out can shade the playfield, so all of it stays out of the shadow cascades.
    Stone.Render(Root,TEXT("Glow"),false);
    Craft.Shell.Render(Root,TEXT("Enamel"),false);
    Craft.Ribbon.Render(Root,TEXT("Breeze"),false);
}
void FPort::Render(USceneComponent* Root)
{
    if(!Shell.P.IsEmpty())Shell.Render(Root);
    if(!Ribbon.P.IsEmpty())Ribbon.Render(Root,TEXT("Breeze"));
}
void FPort::Wick(V At,double Radius,uint32 Hue,int Sides)
{
    using namespace TideArt;
    const FPaint Gold(0xfbd67d,.26,.58,1.);
    const FPaint Frame(0x552837,.44,.49);
    // The paper glows brightest round its heart, and deepens to either end.
    const C Red=Dye(Hue,.62),Crown=FMath::Lerp(Red,Dye(0xffce6a,1),.4f),
        Heart=FMath::Lerp(Red,Dye(0xffb840,1),.66f),Hem=FMath::Lerp(Red,Dye(0xffb840,1),.46f);
    auto Turn=[&](double Way,std::initializer_list<FLanternRing> Profile){TurnLantern(Shell,At,Radius,Way,Profile);};

    // The belly is widest and gets the most points. Sites are budgeted at 24 triangles to a
    // side and 20 over, and a lantern never asks for more than that.
    const int Belly=Sides*11/8,Ends=Sides;
    // A turned collar closes each end. The drop hides the middle of the lower one, which gets
    // no point of its own there.
    const int Foot=Shell.P.Num();
    Turn(-1.,{{.54,1.2,.99,Ends,Frame},{.62,1.04,.12,Ends,Frame}});
    for(int K=2;K<Ends;++K)Shell.Tri(Foot,Foot+K-1,Foot+K);
    Turn(1.,{{0.,1.2315,UE_DOUBLE_HALF_PI,1,Frame},{.54,1.2,.99,Ends,Frame},{.62,1.04,.12,Ends,Frame}});
    // Next to them two gilt hoops cover the creases in the paper. Each is one flat band, lit as
    // if it were round.
    for(double Way:{-1.,1.})Turn(Way,{{.906,.895,1.2,Belly,Gold},{.938,.824,-.36,Belly,Gold}});
    // The paper is stretched over two ribs between the hoops, and rolls in at both ends. It is
    // a little full in each of its three lengths. The light goes evenly round a length, and
    // starts again below the rib.
    const C High=FMath::Lerp(Crown,Heart,.65f),Low=FMath::Lerp(Heart,Hem,.29f);
    Turn(1.,{{.6,1.06,1.3,Ends,Red},{.912,.862,.78,Belly,Crown},{.99,.275,-.1,Belly,High}});
    Turn(1.,{{.99,.275,.46,Belly,High},{.99,-.275,-.46,Belly,Low}});
    Turn(1.,{{.99,-.275,.1,Belly,Low},{.912,-.862,-.78,Belly,Hem},{.6,-1.06,-1.3,Ends,Red}});
    // A gilt drop hangs out of the lower collar.
    Turn(-1.,{{0.,1.855,UE_DOUBLE_HALF_PI,1,Gold},{.116,1.69,.2,5,Gold},{.05,1.19,-.14,3,Gold}});
}

void FPort::Light(V Base,double S)
{
    using namespace TideArt;
    // Beacon Hill's lantern flower: four breaking waves, a scaled stem, eight
    // petals and a paper sun in a gilded cage. The quay stones, waves and deck
    // follow the colliders in FVillage::Tower, so cover and footing read true.
    const FPaint Gold(0xf3ac4e,.34,.6,.35),Ivory(0xffeacb,.38),Wine(0x651a35,.36);
    // Only the full-size tower stands in Beacon Hill's snow, where its waves are ice.
    // The lobby borrows it at about half scale for a warm harbour.
    const bool Alpine=S>=1.;
    const FPaint Snow(0xf1f6ff,.88),Ice(0xa6dcfa,.16,.04,.22);
    auto At=[&](V P){return Base+P*S;};
    // A smooth patch with shared vertices. U cross W faces outwards.
    auto Sheet=[&](FReefMesh& M,int Rows,int Cols,auto&& Point,auto&& Coat)
    {
        constexpr double Tiny=.002;
        for(int J=0;J<=Rows;++J)for(int K=0;K<=Cols;++K)
        {
            const double U=double(J)/Rows,W=double(K)/Cols;
            const V Rise=Point(U+Tiny,W)-Point(U-Tiny,W),Run=Point(U,W+Tiny)-Point(U,W-Tiny);
            const int Here=M.P.Num();
            M.Vertex(At(Point(U,W)),(Rise^Run).GetSafeNormal(1.e-12),Coat(U,W));
            if(J>0 && K>0)
            {
                M.Tri(Here-Cols-2,Here,Here-1);
                M.Tri(Here-Cols-2,Here-Cols-1,Here);
            }
        }
    };
    // A round bar along a planar path. Side is the normal of that plane.
    auto Bar=[&](int Rows,int Cols,V Side,auto&& Path,auto&& Girth,FPaint Paint)
    {
        Sheet(Shell,Rows,Cols,[&](double U,double W)
        {
            const V Ahead=(Path(U+.01)-Path(U-.01)).GetSafeNormal();
            return Path(U)+(Side*cos(W*Round)+(Side^Ahead)*sin(W*Round))*Girth(U);
        },[&](double,double){return Paint;});
    };
    // Turned work. Each line of its Profile is a radius, and a height along the axis
    // of Stand. They go from the foot up round the outside. No radius is a tip.
    auto Turned=[&](V Seat,const FQuat& Stand,int Cols,std::initializer_list<FVector2D> Profile,const FPaint& Paint)
    {
        const FVector2D* Line=Profile.begin();
        const FFairing Work(int(Profile.size())-1,Cols,true,[&](int J,int K)
        {
            const double Turn=-K*Round/Cols;
            return At(Seat+Stand.RotateVector(V(Line[J].X*cos(Turn),Line[J].X*sin(Turn),Line[J].Y)));
        });
        Work.Lay(Shell,Paint);
    };
    // Breeze reads its sway from UV.X: none at the knot, all at the free end.
    auto Loosen=[&](int First,V Knot,V Pull,double Give)
    {
        for(int K=First;K<Ribbon.P.Num();++K)
            Ribbon.UV[K].X=S*Give*FMath::Clamp(((Ribbon.P[K]-At(Knot))|Pull)/(S*Pull.SizeSquared()),0.,1.);
    };
    auto Stem=[](double H){return 166.+38.*pow(FMath::Clamp((850.-H)/790.,0.,1.),1.5);};

    const FPaint Bronze(0x804039,.35,.61),Peacock(0x125663,.28,.28),Turquoise(0x26baa5,.22,.16,.18);
    const FPaint Brass(0xffdc88,.26,.53,.12),Ink(0x292342,.41,.18);
    auto Patina=[](FPaint Paint,double Light)
    {
        const float Alpha=Paint.Color.A;
        Paint.Color*=float(Light);
        Paint.Color.A=Alpha;
        return Paint;
    };
    auto Drip=[&](V Knot,double Length,double Fat)
    {
        const double H=Length/Fat;
        const FPaint Clear(0x65bde0,.18,.08,.16),Tip(0xe8ffff,.22,.03,.35);
        TurnLantern(Shell,At(Knot),Fat*S,-1.,{{0.,H,UE_DOUBLE_HALF_PI,1,Tip},{.09,.95*H,.32,7,Tip},
            {.23,.63*H,.12,8,Ice},{.48,.22*H,.25,9,Clear},{.82,.04*H,.55,10,Ice},{1.,-.4,.3,10,Snow}});
    };

    // Six quay stones, level with the ledge a player can jump onto.
    for(int K=0;K<6;++K)
    {
        const double A=K*Round/6.;
        const V Out=Around(A),Across=Around(A+Round/4.);
        if(Alpine)
        {
            // The cap returns under its bullnose. The darker blocks beneath
            // it are bedded into the cap and stop short of their neighbours.
            auto Stone=[&](V Foot,double X,double Y,double Top,double Radius,FPaint DyeStone)
            {
                constexpr double Inset[]={.15,0.,.055,.22,.54,.9};
                constexpr double Drop[]={0.,10.,6.,2.6,.7,0.};
                const int Rows=int(UE_ARRAY_COUNT(Drop));
                const FFairing Block(Rows,20,true,[&](int J,int L)
                {
                    if(J==Rows)return At(Foot+Sky(Top));
                    const int Corner=(L%20)/5;
                    const double T=-.25*Round*(Corner+.5),Turn=-.25*Round*(Corner+.25*(L%5));
                    const double R=Radius*(1.-Inset[J]);
                    return At(Foot+Out*((X-Radius)*(cos(T)>0.?1.:-1.)+R*cos(Turn))
                        +Across*((Y-Radius)*(sin(T)>0.?1.:-1.)+R*sin(Turn))+Sky(J?Top-Drop[J]:0.));
                });
                Block.Lay(Shell,DyeStone);
            };
            for(int J=-1;J<=1;++J)
                Stone(Out*282.+Across*(81.*J)+Sky(-36),71.,39.4,82.,8.,
                    Patina(FPaint(0x675779,.68),1.+.15*sin(4.3*K+2.6*J)));
            Stone(Out*283.+Sky(41),73.,122.,21.,11.,FPaint(0xb8a7b1,.61));

            // A cast bronze boss in the centre of each block. Its pale glass
            // button and the two little keys repeat the stair lights above.
            const FQuat Look=FQuat::FindBetweenNormals(V::UpVector,Out);
            const V Boss=Out*352.+Sky(22);
            Turned(Boss,Look,20,{{15.,-2.},{16.,1.2},{14.5,4.},{10.,5.},{8.,3.}},Bronze);
            Turned(Boss,Look,18,{{10.,3.7},{8.,6.},{0.,7.6}},Turquoise);
            for(double Side:{-1.,1.})
                Turned(Boss+Across*(Side*81.),Look,8,{{4.6,-1.},{4.4,2.8},{2.8,4.},{0.,4.}},Brass);
            continue;
        }
        for(int J=-1;J<=1;++J)
            Shell.Box(At(Out*282.+Across*(81.*J)+Sky(4)),V(71,39.6,40)*S,
                      FPaint(Dye(0x6c5f7c,0)*float(1.+.13*sin(4.3*K+2.6*J)),.74),Face(A));
        Shell.Box(At(Out*283.+Sky(53)),V(73,122,9)*S,FPaint(0xa495a8,.66),Face(A));
    }
    if(Alpine)
    {
        // The snow banks against the flutes and wears thin across the steps.
        // A dark stone footing closes the six notches beneath it.
        Turned(V::ZeroVector,FQuat::Identity,56,{{236.,-28.},{238.,35.},{246.,53.},{244.,60.},{214.,70.}},FPaint(0x493858,.71));
        Sheet(Shell,8,96,[&](double U,double W)
        {
            const double A=-Round*W,Bank=.54*cos(4.*A+.9)+.3*sin(7.*A+1.)+.16*sin(13.*A);
            const double R=FMath::Lerp(235.,200.,U)+(38.+10.*Bank)*sin(PI*pow(FMath::Max(.0,U),.66));
            const double High=44.+47.*U+18.*sin(.81*PI*U)+Bank*(11.*U+16.*sin(PI*U));
            return Around(A)*R+Sky(High);
        },[&](double U,double W)
        {
            const double Pale=FMath::SmoothStep(.02,.88,U)+.063*cos(17.*W+U*5.);
            return FPaint(FMath::Lerp(Dye(0x8ca3d1,0),Dye(0xfffbfc,.02),float(Pale)),.88);
        });
    }
    else Shell.Lathe(Base,62*S,88*S,240*S,204*S,Wine,32);

    // Waves run up the box's four corners, then curl back in foam: jade in the
    // harbour, glacier blue in the hills. The profile is held as radius and height.
    auto Swell=[](double U)
    {
        const double Climb=FMath::Clamp(U/.7,0.,1.),Curl=FMath::Max(0.,U-.7)/.3;
        if(Curl<=0.)return V(198.+88.*pow(1.-Climb,2.2),0,62.+438.*pow(Climb,1.4));
        const double Reach=34.-20.*Curl,Turn=PI-4.6*Curl;
        return V(232.+Reach*cos(Turn),0,500.+Reach*sin(Turn));
    };
    // The foam on a wave is one piece, from a round foot on the ledge to the heart of
    // the curl. A row is its place on the crest, its thickness, and how far it goes on
    // past that end. The curl winds three quarters of the way round, so it gets half of them.
    constexpr double Spray[][3]={{0.,0.,16.},{0.,10.4,12.2},{0.,15.8,2.},{.05,14.4,0.},{.11,11.4,0.},{.2,9.8,0.},{.3,9.2,0.},{.4,8.6,0.},
        {.5,8.,0.},{.6,7.4,0.},{.7,6.8,0.},{.73,6.6,0.},{.76,6.4,0.},{.79,6.3,0.},{.82,6.1,0.},{.85,5.9,0.},{.88,5.8,0.},{.91,5.8,0.},
        {.94,6.3,0.},{.97,7.6,0.},{1.,9.,0.},{1.,7.2,5.4},{1.,0.,9.}};
    constexpr int Sprays=UE_ARRAY_COUNT(Spray);
    for(int K=0;K<4;++K)
    {
        const double A=(K+.5)*Round/4.;
        const V Out=Around(A),Across=Around(A+Round/4.);
        auto Crest=[&](double U){const V P=Swell(U);return Out*P.X+Sky(P.Z);};
        for(double Side:{-1.,1.})
        {
            auto Depth=[&](double W){return Side>0.?W:1.-W;};
            auto Wave=[&](double U,double W)
            {
                // Three rails make a hollow flank: wall, flute and lip. It is broad
                // where a player takes cover and closes to a blade under the curl.
                const V P=Swell(.7*U);
                const double Q=Depth(W),Bare=FMath::Max(0.,1.-U),Wall=Stem(P.Z);
                const V Root=Around(A+Side*(.012+.46*pow(Bare,1.2)))*(Wall-6.);
                const V Flute=Out*FMath::Lerp(Wall,P.X,.4)+Across*(Side*(1.5+22.*Bare));
                const V Lip=Out*P.X+Across*(Side*(2.+4.*Bare));
                const V Here=FMath::Lerp(FMath::Lerp(Root,Flute,Q),FMath::Lerp(Flute,Lip,Q),Q)+Sky(P.Z);
                if(!Alpine)return Here;
                const double Fluting=sin(3.*PI*Q+.86*sin(6.*U+K))*sin(PI*Q);
                return Here+Across*(Side*(3.8+5.*Fluting)*Bare*sin(PI*Q));
            };
            Sheet(Shell,Alpine?22:10,Alpine?11:4,Wave,[&](double U,double W)
            {
                if(Alpine)
                {
                    const double Q=Depth(W),Gate=sin(3.*PI*Q+.86*sin(6.*U+K));
                    const double Pale=.18+.48*Q+.2*U+.19*Gate+.072*sin(U*9.3+Side+K);
                    C Wash=FMath::Lerp(Dye(0x172e70,.015),Dye(0x41b5d1,.042),float(FMath::Clamp(Pale,0.,1.)));
                    Wash=FMath::Lerp(Wash,Dye(0xcbfaff,.062),float(FMath::SmoothStep(.62,1.,Pale)));
                    return FPaint(Wash,.21,.045);
                }
                return FPaint(FMath::Lerp(Dye(Alpine?0x22347a:0x0c4c5a,0),Dye(Alpine?0x7fcdec:0x3dbfa4,0),
                    float(.12+.6*Depth(W)+.25*U)),.22,.06);
            });
            if(Alpine)
            {
                // A second line of foam swells out of the hollow, then
                // disappears back into the glass. Its height varies by face.
                Bar(16,7,Across,[&](double U)
                {
                    const double T=.089+(.62+.089*sin(K+2.*Side))*U;
                    return Wave(T,Depth(.65+.11*sin(4.*U+Side)))+Across*(Side*(1.4*sin(PI*U)-.9));
                },[](double U){return .65+2.45*sin(PI*U);},Ice);
            }
        }
        const V Inward=(Crest(1.)-Crest(.99)).GetSafeNormal();
        Whittle(Shell,Sprays-1,Alpine?14:8,Across,Alpine?Snow:Ivory,[&](int J)
        {
            return At(Crest(Spray[J][0])+(J<3?Out:Inward)*Spray[J][2]);
        },[&](int J){return Spray[J][1]*S;});
        if(Alpine)
        {
            const V Eye=Crest(1.)+Inward*1.;
            for(double Side:{-1.,1.})
                Shell.Globe(At(Eye+Across*(8.4*Side)),V(4.7,2.9,4.7)*S,Brass,12,Face(A));
            Drip(Crest(.92),36.+13.*cos(2.7*K),5.8);
        }
    }

    // Fish-scale tiles warm from wine to apricot as they climb. One ivory swell
    // crosses them and crests above each breaking wave.
    for(int K=0;K<4;++K)
    {
        const double Lo=62.+197.*K,Hi=Lo+197.;
        Shell.Lathe(Base,Lo*S,Hi*S,(Stem(Lo)-8.)*S,(Stem(Hi)-8.)*S,FPaint(0x551431,.5),Alpine?56:20);
    }
    constexpr int Courses=13,Lanes=16;
    for(int J=0;J<Courses;++J)for(int K=0;K<Lanes;++K)
    {
        const double Turn=(K+.5*(J%2))*Round/Lanes,Climb=1.-double(J)/(Courses-1);
        C Glaze=FMath::Lerp(Dye(0x8c1c3c,0),Dye(0xe4443f,0),float(FMath::SmoothStep(0.,.56,Climb)));
        Glaze=FMath::Lerp(Glaze,Dye(0xff9a58,0),float(FMath::SmoothStep(.5,1.,Climb)));
        if(FMath::Abs(J-4.4-.9*cos(4.*Turn))<.8)Glaze=Dye(0xffe7c2,0);
        Glaze*=float(.95+.08*sin(2.9*J+5.3*K));
        if(Alpine)
        {
            // Each fired scale has a hollow at the shoulder, a rolled
            // scallop, and a return that tucks into the course below. The
            // narrow gap between scales shows the wine-coloured bed.
            const double Fire=sin(2.43*K-1.72*J+.7*sin(K+J));
            const bool Cream=FMath::Abs(J-4.4-.9*cos(4.*Turn))<.8;
            const C Rim=Dye(Cream?0xfff6de:0xffbb71,.025),Clay=Dye(0x521834,0);
            Sheet(Shell,5,J>6?12:10,[&](double U,double W)
            {
                const double X=sin(2.8*(W-.5))/sin(1.4);
                const double Nose=.51+.49*sqrt(FMath::Max(0.,1.-.98*X*X));
                const double Drop=Nose*sin(1.83*U);
                const double H=860.-57.5*J-(98.+1.6*Fire)*Drop;
                const double Back=FMath::SmoothStep(.79,1.,U);
                const double Belly=(1.-X*X)*(3.1+.9*Fire+1.1*sin(5.*X+Fire)*sin(PI*U));
                const double R=Stem(H)+1.2+8.2*Drop+3.*FMath::Square(U)+Belly-15.*Back;
                return Around(Turn+X*(.5*Round/Lanes-.0027))*R+Sky(H);
            },[&](double U,double W)
            {
                const double X=2.*W-1.,Wet=.92+.1*Fire+.08*sin(4.6*X+U+Fire);
                const double Shine=.32*FMath::SmoothStep(.58,.8,U)+.13*FMath::Square(FMath::Max(0.,cos(6.1*X+Fire)));
                const double Heat=.4+.57*FMath::SmoothStep(.0,.66,U)-.15*pow(FMath::Abs(X),5.);
                C FaceDye=FMath::Lerp(Glaze*float(Heat),Rim,float(Shine*Wet));
                if(U>.9)FaceDye=FMath::Lerp(Clay,Glaze,.45f);
                return FPaint(FaceDye,float(.28-.06*Fire+.06*X*X),.06);
            });
            continue;
        }
        // Each tile flares at its lip, so the rim takes the light and the part
        // tucked under the course above stays dark.
        const int Boss=Shell.P.Num();
        auto Tile=[&](double X,double Drop,C Tint)
        {
            const double H=860.-57.5*J-98.*Drop,Place=Turn+.206*X;
            const V Out=Around(Place);
            Shell.Vertex(At(Out*(Stem(H)+1.+8.*Drop+3.*(1.-X*X))+Sky(H)),
                (Out+Around(Place+Round/4.)*(.3*X)+Sky(.55*Drop-.1)).GetSafeNormal(),FPaint(Tint,.28,.05));
        };
        // People on the ledge stand right beside the lower courses. The lips of those
        // are cut rounder.
        const int Cuts=J>6?10:6,Brink=Cuts+3;
        Tile(0.,.5,Glaze*.8f);
        for(int I=0;I<=Cuts;++I)
        {
            const double Way=PI*double(I)/Cuts;
            Tile(-cos(Way),.45+.55*sin(Way),FMath::Lerp(Glaze,Dye(0xffdfb0,0),.22f));
        }
        for(double Edge:{1.,-1.})Tile(Edge,0.,Glaze*.55f);
        for(int I=0;I<Brink;++I)Shell.Tri(Boss,Boss+1+(I+1)%Brink,Boss+1+I);
    }
    // Four stair lights wind upwards. The last one faces the plaza road.
    for(int K=0;K<4;++K)
    {
        const double A=1.95+1.2*K,H=260.+160.*K;
        const V Out=Around(A),P=Out*(Stem(H)+6.)+Sky(H);
        const FQuat Look=FQuat::FindBetweenNormals(V::UpVector,Out);
        if(Alpine)
        {
            const V Across=Around(A+Round*.25);
            const FPaint Jewel(K==2?0x5ae2d2:0xffae41,.23,.11,1.42);
            Turned(P,Look,32,{{37.,-18.},{37.,6.},{35.,12.},{31.,15.}},Wine);
            Turned(P,Look,32,{{35.,11.},{34.6,15.},{32.,18.},{28.,18.5},{24.,17.},{23.,12.}},Gold);
            Turned(P,Look,32,{{24.,13.},{23.4,17.},{20.,20.},{12.,22.5},{0.,23.5}},Jewel);
            for(int J=0;J<6;++J)
            {
                const double Turn=(J+.5)*Round/6.;
                const V Boss=P+Out*18.+(Across*cos(Turn)+Sky(sin(Turn)))*29.;
                Shell.Globe(At(Boss),V(2.2,2.2,1.65)*S,Brass,8,Look);
            }
            for(double Side:{-1.,1.})
                Bar(9,6,Across,[&](double U)
                {
                    const double X=2.*U-1.;
                    return P+Across*(Side*8.)+Sky(23.*X)+Out*(23.-6.8*X*X);
                },[](double){return 1.35;},Bronze);
            // Curved drip hood. The small snow load slides down one side.
            Bar(17,9,Out,[&](double U)
            {
                const double Arc=(U-.5)*2.68;
                return P+(Across*sin(Arc)+Sky(cos(Arc)))*36.+Out*(9.+5.*sin(PI*U));
            },[](double U){return 1.2+4.3*sin(PI*U);},Peacock);
            Bar(15,8,Out,[&](double U)
            {
                const double Arc=(U-.5)*1.96+.24*sin(1.8*K);
                return P+(Across*sin(Arc)+Sky(cos(Arc)))*(39.+2.*sin(PI*U))+Out*13.;
            },[](double U){return .6+4.6*sin(PI*U);},Snow);
            continue;
        }
        // A case let into the wall, a gilt rim that rolls over its edge, and a pane
        // that is a little domed.
        Turned(P,Look,18,{{31.,-12.},{31.,14.}},Wine);
        Turned(P,Look,18,{{31.3,13.},{30.4,17.6},{26.,20.},{22.2,18.2},{21.2,14.4}},Gold);
        Turned(P,Look,18,{{22.,15.4},{14.,18.},{0.,19.2}},FPaint(0xffb04c,.33,.2,1.5));
    }

    // Broad petals reach under the deck's corners, narrow ones under its sides.
    auto Skew=[](double W){const double X=2.*W-1.;return X*(1.47-.47*X*X);};
    Shell.Lathe(Base,836*S,1060*S,168*S,204*S,FPaint(0x14564f,.5),Alpine?56:20);
    if(Alpine)
    {
        Turned(V::ZeroVector,FQuat::Identity,64,{{166.,813.},{177.,818.},{182.,826.},{182.,838.},{174.,850.}},Peacock);
        Turned(V::ZeroVector,FQuat::Identity,64,{{176.,816.},{181.,818.},{182.,821.},{179.,824.}},Gold);
        Turned(V::ZeroVector,FQuat::Identity,64,{{181.,831.},{185.,834.},{185.,839.},{181.,844.}},Brass);
    }
    for(int K=0;K<8;++K)
    {
        const double A=K*Round/8.;
        const int Broad=K%2;
        auto Petal=[&](double U,double X)
        {
            const double Open=FMath::Max(0.,U),R=176.+6.*Broad+(72.+52.*Broad)*pow(Open,2.1)-7.*X*X*Open;
            const double Wide=3.+(70.+22.*Broad)*pow(FMath::Max(0.,sin(PI*(.3+.7*U))),.8);
            const double Flute=Alpine?sin(PI*U)*(4.2*cos(PI*3.*X)-9.*X*X):0.;
            const double Lip=Alpine?6.*sin(PI*U)*X*X:0.;
            return Around(A-X*Wide/R)*(R+Flute)+Sky(836.+(228.+44.*Broad)*U-(16.+12.*Broad)*pow(Open,7.)+Lip);
        };
        auto Blush=[&](double U,double W)
        {
            C Tint=FMath::Lerp(Dye(0x1d7c6d,0),Dye(0xffebcc,0),float(FMath::SmoothStep(.03,.4,U)));
            Tint=FMath::Lerp(Tint,Dye(0xff8078,0),float(FMath::SmoothStep(.6,1.,U)));
            if(Alpine)
            {
                const double X=Skew(W),Vein=.5+.5*cos(PI*3.*X);
                Tint*=float(.75+.23*Vein+.045*sin(4.*K+7.*U));
                if(FMath::Abs(2.*W-1.)>.96)return Gold;
                if(FMath::Abs(X)<.06 && U>.12)return Brass;
                return FPaint(Tint,.28,.08);
            }
            return FMath::Abs(2.*W-1.)>.9?Gold:FPaint(Tint,.34,.04);
        };
        Sheet(Shell,Alpine?16:8,Alpine?14:6,[&](double U,double W){return Petal(U,Skew(W));},Blush);
        if(Alpine)
        {
            // The lip rolls into a recessed lining, with gold piping on
            // the two exposed edges. It closes at a single gilt bud.
            Sheet(Shell,12,12,[&](double U,double W)
            {
                const double H=.26+.74*U;
                return Petal(H,-Skew(W))-Around(A)*(3.2*sin(PI*W)*sin(PI*U));
            },[&](double U,double W){return Blush(.26+.74*U,W);});
            for(double Side:{-1.,1.})
                Bar(14,7,Around(A+Round*.25),[&](double U){return Petal(U,Side);},
                    [](double U){return 1.76+.68*sin(PI*U);},Gold);
            Shell.Globe(At(Petal(1.,0.)),V(8.,7.8,10.)*S,Brass,14,Face(A));
            continue;
        }
        // Enamel is one-sided, so the lining is the same petal facing inwards.
        Sheet(Shell,5,6,[&](double U,double W){return Petal(.4+.6*U,-Skew(W));},
              [&](double U,double W){return Blush(.4+.6*U,W);});
    }

    // The deck is a rounded square, within a hand's breadth of the box below it.
    // Ring faces like Lathe: outwards as it climbs, up as it closes in.
    auto Brim=[](double A){return 212.*pow(pow(FMath::Abs(cos(A)),6.)+pow(FMath::Abs(sin(A)),6.),-1./6.);};
    // The bearing for a share of the way round it. Nearly all of the turning is in the
    // four corners, so that is where even shares crowd together.
    auto Corner=[](double Share){return Share*Round+.165*sin(4.*Share*Round);};
    auto Ring=[&](double R0,double R1,double Z0,double Z1,FPaint Paint)
    {
        Sheet(Shell,1,Alpine?80:32,[&](double U,double W)
        {
            const double Turn=-Corner(W);
            return Around(Turn)*(Brim(Turn)*FMath::Lerp(R0,R1,U))+Sky(FMath::Lerp(Z0,Z1,U));
        },[&](double,double){return Paint;});
    };
    Ring(.7,1.,1058.,1058.,FPaint(0x6e3a3f,.6,0,.25));
    Ring(1.,1.,1058.,1074.,Gold);
    Ring(1.,.91,1074.,1074.,Ivory);
    if(Alpine)
    {
        // The deck is cut radially around the compass. Dark caulking sits
        // below the boards, never in their plane. The last plank of each
        // quarter fits the gold return at the corner.
        Ring(.915,.02,1072.5,1072.5,Ink);
        constexpr int Boards=32;
        for(int K=0;K<Boards;++K)
        {
            const double Grain=.46+.24*sin(2.96*K)+.17*sin(1.8*K);
            Sheet(Shell,2,5,[&](double U,double W)
            {
                const double A=-Round*(K+.012+.976*W)/Boards;
                return Around(A)*FMath::Lerp(.902*Brim(A),104.,U)+Sky(1074.-.36*pow(FMath::Abs(2.*W-1.),6.));
            },[&](double U,double W)
            {
                const double Warm=Grain+.09*sin(14.*W+2.*U+1.23*K);
                return FPaint(FMath::Lerp(Dye(0x6e3438,0),Dye(0xc3724d,0),float(Warm)),.58);
            });
        }
        auto Inlay=[&](double Outer,double Inner,double H,FPaint Metal)
        {
            Shell.Lathe(Base,H*S,H*S,Outer*S,Inner*S,Metal,96);
        };
        Inlay(165.,149.,1074.5,Peacock);
        Inlay(168.,165.,1074.5,Brass);
        Inlay(149.,146.,1074.5,Gold);
        Inlay(110.,105.,1074.7,Gold);
        Inlay(105.,0.,1074.7,Ink);
        Inlay(73.,71.,1075.2,Bronze);
        for(int J=0;J<64;++J)
        {
            const double A=Round*J/64.;
            const V Ray=Around(A),Side=Around(A+Round*.25)*(J%8?.78:1.9);
            const V Outer=Sky(1075.12)+Ray*163.,Inner=Outer-Ray*(J%4?5.:11.);
            Shell.Quad(At(Inner-Side),At(Outer-Side),At(Outer+Side),At(Inner+Side),J%8?Brass:Ivory);
        }
        // A discontinuous ridge of snow blown up against the rail, with
        // melted patches on the sheltered side and long drips underneath.
        Ring(1.,1.008,1058.,1062.,Bronze);
        Ring(1.008,1.008,1062.,1069.,Peacock);
        Ring(1.008,1.,1069.,1073.,Brass);
        Sheet(Shell,7,88,[&](double U,double W)
        {
            const double A=-Corner(W),Crest=sin(PI*U);
            const double Wind=.53+.31*cos(A-.41)+.23*sin(7.*A)+.12*cos(13.*A+.86);
            const double Radius=.993+.035*sin(1.6*PI*U)-(.063+.051*Wind)*U;
            return Around(A)*(Brim(A)*Radius)+Sky(1072.4+Crest*(6.4+8.3*Wind));
        },[&](double U,double W)
        {
            return FPaint(FMath::Lerp(Dye(0x94b0d6,0),Snow.Color,float(.16+.78*sin(PI*U)+.06*sin(51.*W))),.87);
        });
        for(int K=0;K<8;++K)
        {
            const double A=(K+.5)*Round/8.;
            const V Root=Around(A)*(Brim(A)*.96)+Sky(1060.);
            Drip(Root,72.+26.*sin(2.9*K),9.);
            if(K!=2 && K!=5)
                Drip(Root+Around(A+Round*.25)*(K%2?14.:-18.),33.+11.*cos(1.7*K),5.);
        }
    }
    else Ring(.91,.03,1074.,1074.,FPaint(0x93594a,.62));
    for(double H:{1126.,1170.})
        Bar(Alpine?88:40,Alpine?(H>1150.?12:9):(H>1150.?8:6),Sky(1),
            [&](double U){const double A=Corner(U);return Around(A)*(Brim(A)-7.)+Sky(H);},
            [&](double){return H>1150.?5.5:3.;},Alpine && H<1150.?Bronze:Gold);
    for(int K=0;K<8;++K)
    {
        // A turned post stands under the rail, and a gilt bud on it at each corner.
        const double A=K*Round/8.;
        const V Foot=Around(A)*(Brim(A)-7.)+Sky(1074);
        Turned(Foot,FQuat::Identity,Alpine?14:8,{{6.6,-1.},{6.2,3.6},{4.1,8.},{3.8,94.}},Wine);
        if(Alpine)
        {
            Turned(Foot,FQuat::Identity,14,{{10.,-.6},{10.,7.},{8.5,12.},{6.,14.},{5.,18.},{3.6,19.}},Bronze);
            Turned(Foot,FQuat::Identity,12,{{3.6,45.},{6.,47.},{6.6,53.},{5.9,57.},{3.4,59.}},Gold);
            Turned(Foot,FQuat::Identity,12,{{3.7,82.},{6.2,87.},{7.,92.},{4.,97.}},Brass);
            if(K%2)
            {
                Turned(Foot,FQuat::Identity,18,{{5.,97.},{5.,103.},{10.,110.},{10.6,116.},{7.,122.},{0.,128.}},Gold);
                Turned(Foot,FQuat::Identity,18,{{8.8,108.},{11.2,111.},{11.4,115.},{10.2,118.}},Turquoise);
                Shell.Globe(At(Foot+Sky(126.)),V(4.9)*S,Brass,12);
            }
            // A small open scroll braces each side of the handrail. Keep
            // the bays between posts open to the surrounding roofs.
            for(double Side:{-1.,1.})
                Bar(10,6,Around(A),[&](double U)
                {
                    const double Angle=A+Side*.133*U*U;
                    return Around(Angle)*(Brim(Angle)-7.)+Sky(1140.+30.*(2.-U)*U);
                },[](double U){return 1.8+.6*sin(PI*U);},Gold);
        }
        else if(K%2)Turned(Foot,FQuat::Identity,10,{{4.6,98.},{4.2,103.6},{9.2,109.2},{10.,115.4},{6.6,123.6},{0.,129.4}},Gold);
        // An inlaid compass. The coral point is +X, which is north on the map.
        const V Eye=Sky(Alpine?1075.86:K%2?1074.6:1075.1),Tip=Around(A)*(K%2?92.:Alpine?143.:156.)+Eye;
        auto Leaf=[&](V P,V Q,FPaint Paint)
        {
            const int First=Shell.P.Num();
            for(V Point:{Eye,P,Q})Shell.Vertex(At(Point),V::UpVector,Paint);
            Shell.Tri(First,First+2,First+1);
        };
        const double Shoulder=Alpine?44.:31.;
        Leaf(Around(A-Round/16.)*Shoulder+Eye,Tip,FPaint(K==0?0xff6a54:K%2?0x2c8d82:0xffeacb,.5));
        Leaf(Tip,Around(A+Round/16.)*Shoulder+Eye,FPaint(K==0?0xb92a3d:K%2?0x1b5c64:0xd39a62,.5));
    }
    if(Alpine)Turned(Sky(1074.),FQuat::Identity,28,{{18.,0.},{18.,1.8},{15.,2.8},{9.,3.3},{0.,3.6}},Brass);
    else Shell.Lathe(At(Sky(1075.6)),0,0,15*S,0,Gold,12);

    // The beacon hangs three metres clear of the deck, where nobody can hide in
    // it. Being one-sided, it never blinds a camera that swings up inside.
    auto Sun=[&](double U,double W)
    {
        const double Turn=-W*Round,B=PI*(.02+.96*U);
        const double Pleat=1.-.05*FMath::Square(sin(8.*Turn));
        const double Rib=Alpine?1.-.011*cos(12.*PI*U):1.;
        return Around(Turn)*(136.*pow(sin(B),.72)*Pleat*Rib)+Sky(1496.-100.*cos(B));
    };
    Sheet(Shell,Alpine?24:10,Alpine?96:32,Sun,[&](double U,double W)
    {
        if(Alpine)
        {
            // One hot centre seen through sixteen folds of dyed paper.
            // The narrow ribs are bound into the shade, so the inside of
            // the lamp remains open to a camera rising from the balcony.
            const double Fold=FMath::Square(sin(8.*W*Round));
            const double Heart=FMath::SmoothStep(.0,.97,sin(PI*U));
            const double Ray=FMath::Square(cos(8.*W*Round+.65*cos(PI*U)));
            C Paper=FMath::Lerp(Dye(0xc72525,.32),Dye(0xff9d38,.67),float(Heart));
            Paper=FMath::Lerp(Paper,Dye(0xffea95,.88),float(Heart*(.36+.56*Ray)));
            Paper=FMath::Lerp(Paper,Dye(0xec481e,.39),float(.43*Fold+.09*cos(12.*PI*U)));
            return FPaint(Paper,.38);
        }
        C Paper=FMath::Lerp(Dye(0xff5228,.55),Dye(0xffcf6e,.92),float(pow(FMath::Max(0.,sin(PI*U)),.8)));
        Paper=FMath::Lerp(Paper,Dye(0xff7f30,.7),float(.45*FMath::Square(sin(8.*W*Round))));
        return FPaint(Paper,.42);
    });
    if(Alpine)
    {
        // Cords follow the folds exactly, scallop for scallop. A jewelled
        // lotus closes the foot where the paper gathers into its collar.
        for(double Level:{1./6.,5./6.})
            Bar(96,6,Sky(1),[&](double U){return Sun(Level,U);},[](double){return 2.25;},Bronze);
        Turned(Sky(1394),FQuat::Identity,32,{{17.,-4.},{29.,1.},{35.,3.},{38.,7.},{35.,10.}},Peacock);
        Turned(Sky(1394),FQuat::Identity,32,{{30.,1.},{36.,2.},{39.,5.},{38.,7.}},Brass);
        Shell.Globe(At(Sky(1384)),V(12.,12.,15.)*S,Turquoise,20);
    }
    Turned(Sky(1394),FQuat::Identity,Alpine?32:14,{{0.,-13.},{8.4,-11.6},{16.4,-6.},{19.4,1.},{17.4,6.}},Gold);
    Shell.Drum(At(Sky(1597)),26*S,12*S,Gold,Alpine?32:12);
    Shell.Rod(At(Sky(1600)),At(Sky(Alpine?1744.:1704.)),5*S,Gold,Alpine?14:6);
    // A gilt hoop ties the cage together. It shows from the deck, and over the hat
    // between two ribs, so it is round on every side.
    Turned(V::ZeroVector,FQuat::Identity,Alpine?56:24,{{117.,1654.},{116.,1636.},{121.,1630.2},{124.,1642.},{121.6,1656.},{117.,1654.}},Gold);
    // The ribs of the hat come to a round point at its corners. Each row is a place
    // on the way up the roof, and how thick the rib is there.
    constexpr double Hip[][2]={{-.07,0.},{-.062,3.},{-.02,5.4},{.1,7.},{.26,7.},{.46,7.},{.68,7.},{.98,7.}};
    constexpr int Hips=UE_ARRAY_COUNT(Hip);
    for(int K=0;K<8;++K)
    {
        const double A=(K+.5)*Round/8.;
        const V Out=Around(A),Across=Around(A+Round/4.);
        auto Rib=[&](double U)
        {
            // Its foot goes a little way into the deck.
            const double T=1.008*U-.008;
            return Out*(118.+105.*pow(FMath::Max(0.,cos(.5*PI*T)),.8)+34.*sin(PI*T))+Sky(1074.+580.*T);
        };
        Bar(Alpine?22:10,Alpine?10:7,Across,Rib,[](double U){return 8.-2.5*U;},Gold);
        if(Alpine)
        {
            for(double U:{.047,.787})
            {
                const V Axis=(Rib(U+.008)-Rib(U-.008)).GetSafeNormal();
                const FQuat Look=FQuat::FindBetweenNormals(V::UpVector,Axis);
                Turned(Rib(U),Look,12,{{6.,-14.},{10.,-11.},{11.,0.},{10.,11.},{6.,14.}},Peacock);
                Turned(Rib(U),Look,12,{{10.5,-5.},{11.8,-3.},{11.8,3.},{10.5,5.}},Brass);
            }
        }
        // One side of the hat: flat at the eave, steep at the jewel, with both
        // corners kicked up. The same patch reversed is its lamplit lining.
        auto Roof=[&](double U,double W)
        {
            const double Near=1.-.94*U,Edge=FMath::Abs(2.*W-1.);
            const V Eave=FMath::Lerp(Out,Around(A-Round/8.),W)*(232.-9.*(1.-Edge*Edge));
            const double Curl=Alpine?43.:32.;
            return Eave*Near+Sky(1604.+150.*pow(FMath::Max(0.,1.-Near),1.6)+Curl*pow(Edge*Near,3.));
        };
        Sheet(Shell,Alpine?12:5,Alpine?14:6,Roof,[&](double U,double W)
        {
            if(Alpine)
            {
                const double Velvet=FMath::SmoothStep(.24,.94,U);
                const FPaint Lacquer(FMath::Lerp(Dye(0xe0453d,0),Dye(0x741636,0),float(Velvet)),.31,.08);
                return Patina(Lacquer,.94+.08*cos(1.32*K+5.*W)-.21*pow(FMath::Abs(2.*W-1.),6.));
            }
            return FPaint(FMath::Lerp(Dye(0xd8343f,0),Dye(0x6d1734,0),float(U)),.3,.06);
        });
        Sheet(Shell,Alpine?8:2,Alpine?12:6,[&](double U,double W){return Roof(U,1.-W)-Sky(Alpine?4.:0.);},[&](double U,double W)
        {
            if(Alpine)
            {
                const double Bounce=.13+.65*U+.18*sin(PI*W)+.05*cos(4.*PI*W);
                return FPaint(FMath::Lerp(Dye(0x61213b,.015),Dye(0xff9e49,.26),float(Bounce)),.56);
            }
            return FPaint(FMath::Lerp(Dye(0x71323a,.03),Dye(0xff9d4a,.34),float(U)),.6);
        });
        Bar(Alpine?16:6,Alpine?8:6,Sky(1),[&](double U){return Roof(0.,U)-Sky(Alpine?2.:0.);},
            [&](double){return Alpine?6.:4.;},Gold);
        Whittle(Shell,Hips-1,Alpine?10:6,Across,Gold,[&](int J){return At(Roof(Hip[J][0],0.)+Sky(2));},[&](int J){return Hip[J][1]*S;});
        if(Alpine)
        {
            // Snow settles where the hat is flattest, one pillow between each pair of
            // ribs, and the lamp below keeps two long icicles dripping from its eave.
            Sheet(Shell,7,14,[&](double U,double W)
            {
                const double Drift=sin(2.3*K+5.*W),Wave=cos(4.5*K+13.*W);
                const double Climb=.009+(.38+.087*Drift+.038*Wave)*U;
                const double Depth=pow(FMath::Max(0.,sin(PI*U)*sin(PI*W)),.61);
                return Roof(Climb,.044+.912*W)+Sky(-1.8+(16.+3.*Wave+4.*Drift)*Depth);
            },[&](double U,double W)
            {
                const double White=FMath::SmoothStep(.0,.7,sin(PI*U)*sin(PI*W));
                return FPaint(FMath::Lerp(Dye(0xa8bbde,0),Snow.Color,float(White)),.9);
            });
            Drip(Roof(.015,.27+.063*sin(3.2*K)),55.+25.*sin(4.1*K),6.6);
            Drip(Roof(.015,.73+.046*cos(2.4*K)),37.+17.*cos(2.6*K),5.);
            if(K==1 || K==4 || K==5)Drip(Roof(.013,.4),22.+3.*K,4.1);
        }
        // A small lantern swings from every corner, full in the middle and closed with
        // a gilt cap at both ends.
        const int First=Ribbon.P.Num();
        const V Knot=Roof(-.07,0.),Glow=At(Knot-Sky(48));
        const FPaint Paper(K%2?0xff7a3a:0xffb84a,.5,0,2.3);
        if(Alpine)
        {
            // Alternate the heights and silhouettes. The cord, the folded
            // shade and the silk below it all share one point of suspension.
            const double Hang=K%2?69.:48.,Rad=(K%2?14.5:17.)*S;
            const V Heart=At(Knot-Sky(Hang));
            const FPaint Low(K%2?0xba293a:0xdf5623,.53,0.,1.16),Hot(0xffd978,.44,0.,2.66);
            Ribbon.Rod(At(Knot),Heart+Sky(1.14*Rad),1.8*S,Brass,7);
            TurnLantern(Ribbon,Heart,Rad,1.,{{.46,1.12,1.1,16,Low},{.72,.96,.78,16,Paper},{.94,.52,.31,16,Hot},
                {1.,0.,0.,16,Hot},{.94,-.52,-.31,16,Paper},{.72,-.96,-.78,16,Low},{.46,-1.12,-1.1,16,Low}});
            for(double End:{-1.,1.})
                TurnLantern(Ribbon,Heart,Rad,End,{{0.,1.32,UE_DOUBLE_HALF_PI,1,Gold},{.54,1.19,.76,12,Gold},{.59,1.04,.12,12,Bronze}});
            TurnLantern(Ribbon,Heart,Rad,-1.,{{0.,2.6,UE_DOUBLE_HALF_PI,1,Brass},{.22,2.33,.2,9,Low},
                {.085,1.66,-.1,9,Low},{.16,1.53,.32,9,Gold},{.08,1.21,0.,9,Gold}});
            Loosen(First,Knot,Sky(-Hang-32.),1.);
            continue;
        }
        Ribbon.Rod(At(Knot),At(Knot-Sky(34)),1.8*S,Gold,4);
        TurnLantern(Ribbon,Glow,14*S,1.,{{.46,1.12,1.1,9,Paper},{.88,.66,.55,9,Paper},{1.,0.,0.,9,Paper},{.88,-.66,-.55,9,Paper},{.46,-1.12,-1.1,9,Paper}});
        for(double End:{-1.,1.})
            TurnLantern(Ribbon,Glow,14*S,End,{{0.,1.36,UE_DOUBLE_HALF_PI,1,Gold},{.52,1.09,.9,9,Gold}});
        Loosen(First,Knot,Sky(-64),.9);
    }

    // A brass fish noses into the same wind as the mill and trails two silks. Its body
    // is cast in one piece, from the lips to a forked tail, and the pole ends inside it.
    constexpr double Windward=-.63;
    const V Nose=Around(Windward);
    Shell.Drum(At(Sky(1746)),24*S,14*S,Gold,Alpine?32:12);
    Shell.Globe(At(Sky(1768)),V(20)*S,FPaint(0xffb445,.22,.2,1.8),Alpine?24:10);
    Shell.Rod(At(Sky(1780)),At(Sky(1828)),3.4*S,Gold,Alpine?12:6);
    if(Alpine)
    {
        Turned(Sky(1745.),FQuat::Identity,36,{{18.,-16.},{28.,-6.},{29.,1.},{25.,4.}},Peacock);
        Turned(Sky(1785.),FQuat::Identity,24,{{14.,-4.},{14.,1.},{10.,4.},{4.,6.}},Brass);
    }
    const double Size=Alpine?1.27:1.;
    const FQuat Bearing=Face(Windward);
    auto Carving=[&](double X,double Y,double Z){return Sky(1834)+Bearing.RotateVector(V(X,Y,Z)*Size);};
    auto Fish=[&](double X,double Y,double Z){return At(Carving(X,Y,Z));};
    // How far forward a row is, half of its height and of its breadth, and the level
    // of its middle.
    constexpr double Carp[][4]={{47.,0.,0.,-1.2},{43.5,5.4,3.8,-.8},{34.,12.2,6.8,.4},{19.,16.8,8.,1.4},{1.,16.6,7.6,1.4},{-17.,12.2,5.4,.6},
        {-35.,6.,2.8,0.},{-46.,4.4,1.7,.2},{-58.,12.,1.2,.8},{-66.,22.,.4,1.4}};
    constexpr int Carps=UE_ARRAY_COUNT(Carp);
    const int Frames=Alpine?3:1,Points=Alpine?24:12;
    const FFairing Body((Carps-1)*Frames,Points,true,[&](int J,int K)
    {
        // Round the shoulders and the pinched waist of the tail between
        // the measured frames. The last frame sweeps back into two points.
        const double Turn=K*Round/Points,Rise=sin(Turn);
        const int Row=J/Frames;
        const double T=double(J%Frames)/Frames;
        auto Form=[&](int I)
        {
            if(!T)return Carp[Row][I];
            const double A=Carp[FMath::Max(Row-1,0)][I],B=Carp[Row][I],D=Carp[Row+1][I],E=Carp[FMath::Min(Carps-1,Row+2)][I];
            return B+.5*T*(D-A+T*(2.*A-5.*B+4.*D-E+T*(3.*B-A-3.*D+E)));
        };
        const double Fork=12.*FMath::SmoothStep(Carps-2.,Carps-1.,Row+T)*FMath::Abs(Rise);
        const double Flare=Alpine?FMath::SmoothStep(6.,8.,Row+T):0.;
        const double Tail=1.+Flare*(.14+.07*cos(7.*Rise));
        return Fish(Form(0)-Fork,Form(2)*cos(Turn),Form(3)+Form(1)*Rise*Tail);
    });
    const int Scales=Shell.P.Num();
    Body.Lay(Shell,Gold);
    if(Alpine)
    {
        // The fish is hammered gilt copper with a peacock-blue back and
        // a pale belly. Work the colours into the loft itself.
        for(int J=0;J<=Body.Rows;++J)for(int K=0;K<=Body.Cols;++K)
        {
            const double A=Round*K/Body.Cols,Up=sin(A),T=double(J)/Body.Rows;
            const double Blue=FMath::SmoothStep(.16,.92,Up+.18*sin(11.*T))*.86;
            const double Copper=.28+.22*cos(5.*A+13.*T)+.12*sin(57.*T);
            C Hue=FMath::Lerp(Brass.Color,Dye(0xe76529,.076),float(Copper));
            Hue=FMath::Lerp(Hue,Turquoise.Color,float(Blue));
            Hue=FMath::Lerp(Hue,Dye(0xffefbf,.075),float(.73*FMath::SmoothStep(.48,.95,-Up)));
            Shell.Colors[Scales+Body.Id(J,K)]=Hue;
        }
        Turned(Carving(44.,0.,-1.),FQuat::FindBetweenNormals(V::UpVector,Nose),14,
            {{4.,-1.},{6.2,2.4},{5.2,5.},{2.2,5.8},{0.,4.8}},Gold);
    }
    // The fin on its back leans aft. A row is a point on the back and the one over it.
    constexpr double Fin[4][4]={{24.,14.,15.,23.5},{8.,16.6,-2.,28.5},{-9.,13.4,-18.,25.},{-22.,9.,-31.,15.}};
    for(double Side:{-1.,1.})
    {
        if(Alpine)
        {
            auto Bead=[&](double X,double Y,double Z,V Half,FPaint Metal)
            {
                Shell.Globe(Fish(X,Y*Side,Z),Half*(Size*S),Metal,12,Bearing);
            };
            Bead(33.,6.,3.4,V(5.2,2.7,5.2),Gold);
            Bead(33.,8.,3.4,V(3.6,1.5,3.6),Ink);
            Bead(34.,9.3,4.5,V(.91,.58,.91),Ivory);
            const V Across=Around(Windward+Round*.25);
            Bar(12,7,Across,[&](double U)
            {
                const double T=2.*U-1.;
                return Carving(17.+5.*T*T,Side*(8.2-4.6*T*T),1.2+14.*T);
            },[](double U){return .52+.92*sin(PI*U);},Gold);

            // A cupped swimming fin, and the two faces of the high rayed
            // fin. Its roots are sunk into the back, and the tips meet.
            const FFairing Wing(8,10,true,[&](int J,int K)
            {
                const double T=J/8.,A=K*Round/10.;
                const double Full=J==8?0.:pow(sin(PI*(.09+.91*T)),.68);
                return Fish(14.-32.*T,Side*(5.+11.*sin(.66*PI*T))+1.86*Full*cos(A),
                    -1.-10.*T+5.5*Full*sin(A));
            });
            Wing.Lay(Shell,Peacock);
            Sheet(Shell,5,16,[&](double U,double W)
            {
                const double T=Side>0.?1.-W:W,Arch=sin(PI*T),Ray=cos(8.*PI*T);
                const double X=24.-46.*T-(8.+7.*Arch)*U;
                const double Z=9.+5.*Arch+U*(7.+10.*Arch+1.35*Ray);
                return Carving(X,Side*(1.-U)*(1.5+.7*Ray)*Arch,Z);
            },[&](double U,double W)
            {
                return Patina(U>.85?Gold:Turquoise,.82+.18*cos(8.*PI*W));
            });
            continue;
        }
        const FFairing Blade(1,3,false,[&](int J,int K)
        {
            const int Row=Side>0.?3-K:K;
            return Fish(Fin[Row][2*J],J?0.:1.2*Side,Fin[Row][2*J+1]);
        });
        Blade.Lay(Shell,Gold);
    }
    for(int K=0;K<2;++K)
    {
        const int First=Ribbon.P.Num();
        const double Length=230.-50.*K;
        const V Knot=Sky(1802.-16.*K),Across=Around(Windward+Round/4.);
        Sheet(Ribbon,Alpine?24:8,Alpine?6:1,[&](double U,double W)
        {
            const double Hem=Alpine?15.*pow(FMath::Max(0.,U),7.)*(1.-FMath::Abs(2.*W-1.)):0.;
            const double Full=Alpine?4.*sin(PI*W)*sin(PI*U)+3.*sin(9.*U+W+K)*U:0.;
            return Knot-Nose*(Length*U-Hem)+Across*(20.*sin(4.6*U+2.*K)*U+Full)
                +Sky((W-.5)*(20.-(Alpine?5.:13.)*U)-62.*U*U);
        },[&](double U,double W)
        {
            if(Alpine && (W<.08 || W>.92 || U>.974))return Brass;
            return FPaint(K?0xffc04d:0xff5f4c,.6,0,.2);
        });
        Loosen(First,Knot,Nose*-Length,2.6);
    }
}

void FPort::Skiff(V Base,double Angle,double Scale,uint32 Hue)
{
    using namespace TideArt;
    // Boats on the menu and at any quay keep all their joinery. Out at sea one is only seen from far off,
    // so it trades detail for a hull twice the size.
    if(Base.SizeSquared2D()>FMath::Square(140000.) && Offing(Base)>.5*Reachable)
    {
        Regatta(*this,Base,Angle,1.9*Scale,Hue);
        return;
    }
    const FQuat Q=Face(Angle);
    const V Ahead=Q.GetAxisX(),Abeam=Q.GetAxisY();
    auto At=[&](V Local){return Base+Q.RotateVector(Local*Scale);};
    const FPaint Hull(0x19657b),Keel(0x232542),Cream(0xffebae),Dark(0x502943),Gold(0xf0a943,.43,.44,.37);

    // The lines of the hull. U runs from stern to stem and H from keel to rail. The frames stand closer together
    // towards both ends, where the planks turn in hardest, and the side is a little full on its way up.
    constexpr int Frames=16;
    auto Frame=[](int J){const double T=2.*J/Frames-1.;return T*(1.3-.3*T*T);};
    auto Plank=[](double U,double H)
    {
        const double Beam=138.*pow(FMath::Max(0.,1.-U*U),.67);
        return V(U*(405.+56.*H),Beam*(.69+.31*H+.05*sin(PI*H)),-87.+181.*H+(61.+24.*U)*U*U);
    };
    // Straight out from the side, level with the water. Where both sides meet that is dead ahead, or astern.
    auto Flare=[](double U)
    {
        return FMath::Abs(U)>.999?V(1.3*U,0.,0.):V(.4*U*pow(1.-U*U,-.33),1.,0.).GetSafeNormal();
    };
    for(double Side:{-1.,1.})
    {
        // One side is counted from the stem and the other from the stern, so that both face outwards.
        auto Rib=[&](int J){return Frame(Side>0.?Frames-J:J);};
        auto Board=[&](V Local){return At(V(Local.X,Side*Local.Y,Local.Z));};
        constexpr double Levels[]={0.,.3,.57,.62,.76,.91};
        const FFairing Planks(Frames,5,false,[&](int J,int K){return Board(Plank(Rib(J),Levels[K]));});
        Planks.Lay(Shell,Keel,0,Frames,0,2);
        Planks.Lay(Shell,Cream,0,Frames,2,3);
        Planks.Lay(Shell,Hull,0,Frames,3,5);
        // Timber along the side, by its section: how far out from the planks each corner is, and how high up them.
        auto Strip=[&](const double (*Section)[2],int Count,const FPaint& Paint)
        {
            const FFairing Moulding(Frames,Count-1,false,[&](int J,int K)
            {
                const double U=Rib(J);
                return Board(Plank(U,Section[K][1])+Flare(U)*Section[K][0]);
            });
            Moulding.Lay(Shell,Paint);
        };
        // The gilt bead is round, which keeps a glint on it all the way along. The rail over it is worn round as
        // well, and laps over the planks outside and over the deck inside.
        constexpr double Bead[4][2]={{-.5,.883},{1.9,.898},{1.9,.922},{-.5,.937}};
        constexpr double Rail[7][2]={{-1.,.934},{4.,.939},{6.6,.965},{5.,.998},{-.8,1.016},{-6.4,1.008},{-8.6,.955}};
        Strip(Bead,4,Gold);
        Strip(Rail,7,Dark);
    }
    // The deck dips from both rails to its middle, which comes up to join them at either end.
    const FFairing Deck(Frames,2,false,[&](int J,int K)
    {
        const double U=Frame(J);
        const V Edge=Plank(U,1.)-Flare(U)*3.-Sky(.5);
        return At(V(Edge.X,(K-1)*Edge.Y,K==1?FMath::Lerp(94.,Edge.Z,pow(FMath::Abs(U),6.)):Edge.Z));
    });
    Deck.Lay(Shell,FPaint(0xa35544));

    // The cabin roof is rounded over from eave to eave, and rises a little towards both of its ends.
    Shell.Box(At(V(-202,0,147)),V(91,71,53)*Scale,FPaint(0xcd6d41),Q);
    constexpr double Eaves[7][2]={{0.,193.},{87.4,193.},{89.6,196.6},{88.6,204.6},{79.,211.6},{44.,218.4},{0.,221.}};
    constexpr double Beams[7]={-109.,-107.,-56.,0.,56.,107.,109.};
    auto Roof=[&](int J,int K)
    {
        const int M=FMath::Min(K,12-K);
        const bool Rim=J%6==0;
        return At(V(Beams[J]-202.,(K<6?-1.:1.)*Eaves[M][0]*(Rim?.975:1.),
                    FMath::Lerp(207.,Eaves[M][1],Rim?.86:1.)+4.*FMath::Square(Beams[J]/109.)));
    };
    const FFairing Shade(6,12,true,Roof);
    Shade.Lay(Shell,Dark);
    for(double End:{-1.,1.})
    {
        const int First=Shell.P.Num();
        for(int K=1;K<12;++K)Shell.Vertex(Roof(End>0.?6:0,K),Ahead*End,Dark);
        for(int K=1;K<10;++K)Shell.Tri(First,First+(End>0.?K:K+1),First+(End>0.?K+1:K));

        // A round timber closes the planks at stem and stern, up to the head of the rail.
        const FFairing Post(1,4,false,[&](int J,int K)
        {
            const double T=1.9*End*(1.-.5*K);
            return At(Plank(End,J?.96:-.05)+V(End*cos(T),sin(T),0.)*4.6);
        });
        Post.Lay(Shell,Dark);
    }
    for(int S:{-1,1})
    {
        Shell.Box(At(V(-202,S*72,164)),V(70,2,23)*Scale,FPaint(0xffbc55,.29,.17,1.3),Q);
        for(int J=-1;J<=1;J++)
            Shell.Box(At(V(-202+J*43,S*77,164)),V(5,4,32)*Scale,Dark,Q);
        // The lantern hangs clear of the eave on an iron crook out of the roof.
        Wick(At(V(-262,S*95,235)),21*Scale);
        constexpr double Crook[7][2]={{68.,210.},{68.,246.},{70.,266.},{78.,277.},{88.,277.},{95.,269.},{95.,259.}};
        Whittle(Shell,6,5,Ahead,Dark,[&](int K){return At(V(-262.,S*Crook[K][0],Crook[K][1]));},[&](int){return 1.7*Scale;});
    }
    for(int J=0;J<2;++J)
    {
        const FPaint Canvas(J?0xffd884:Hue,0.),Accent(J?Hue:0xffdb8c,0.);
        const double H=J?492.:773.,X=J?285.:4.,W=J?172.:363.;
        const V Peak(X+H*.104,0,H);
        // A mast tapers to a round head. Its stay is made fast to the head of the stem.
        constexpr double Taper[4]={1.,.72,.45,0.},Crown[4]={0.,0.,3.2,4.6};
        const double Heel=(J?5.6:7.3)*Scale;
        Whittle(Shell,3,8,Abeam,Dark,[&](int K){return At(K?Peak+Sky(Crown[K]):V(X,0,85));},[&](int K){return Heel*Taper[K];});
        Whittle(Shell,1,4,Abeam,Keel,[&](int K){return At(K?Peak:V(457,0,178));},[&](int){return 1.9*Scale;});

        // U runs aft along the battens, and T climbs from one to the next. The sail is full as a whole, and each
        // panel again between two battens, where its free edges draw in. Full is 1 in the middle of a panel.
        auto Cloth=[&](double U,double T,double Full)
        {
            const double Low=J?162.:264.,Width=W*(1.-.4*T*T),Belly=sin(PI*FMath::Clamp(U,0.,1.));
            return At(V(X+(1.-U)*Width*.25-U*Width+T*74.+Full*FMath::Lerp(-3.,8.,U),
                        -46.*Belly*(1.-T*.33)-5.-Full*(2.+4.*Belly),
                        Low+(H-Low-87)*T+(T*71-32)*U));
        };
        // Every batten is whittled to a point a little way past the cloth.
        auto Batten=[&](double T,int Sides,double Radius,const FPaint& Paint)
        {
            Whittle(Shell,8,Sides,V::UpVector,Paint,[&](int K)
            {
                return Cloth(K==0?-.022:K==8?1.022:(K-1)/6.,T,0.);
            },[&](int K){return K%8?Radius*Scale:0.;});
        };
        for(int L=0;L<7;L++)
        {
            const FFairing Panel(6,4,false,[&](int B,int K)
            {
                const double Rise=.25*K;
                return Cloth(B/6.,(L+Rise)/7.,4.*Rise*(1.-Rise));
            });
            if(L==4)
            {
                Panel.Lay(Ribbon,Canvas,0,2,0,4);
                Panel.Lay(Ribbon,Accent,2,4,0,4);
                Panel.Lay(Ribbon,Canvas,4,6,0,4);
            }
            else Panel.Lay(Ribbon,L==1 || L==6?Accent:Canvas);
            Batten(L/7.,4,1.9,Dark);
        }
        Batten(1.,6,3.1,Gold);

        // The pennant is lashed to the mast, and only its tail is loose. Breeze reads that from UV.X.
        const int Hoist=Ribbon.P.Num();
        const FFairing Pennant(6,1,false,[&](int B,int K)
        {
            const double T=B/6.;
            return At(Peak+V(-134.*T,5.*T+9.*T*sin(5.*T),(K?17.*T:-31.+23.*T)+5.*T*sin(6.*T)));
        });
        Pennant.Lay(Ribbon,FPaint(0xff5267,0.f));
        for(int K=Hoist;K<Ribbon.P.Num();++K)Ribbon.UV[K].X=.65*FMath::Square((K-Hoist)/2/6.);
    }
}
}
