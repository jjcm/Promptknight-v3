#include "NightGarden.h"
#include "NightIsland.h"
#include "NightAtlas.h"
#include "Engine/StaticMesh.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"

using namespace Reef;
namespace ShoalArt
{
// Gardens for the ten named villages and the last stretch of every road into
// them. The country in between belongs to the island's own ecosystems.
namespace Flora
{
    constexpr double Tau=UE_DOUBLE_TWO_PI;
    constexpr double Golden=2.39996;
    constexpr int Named=10;
    // Worn earth ends about here, in cm from the centreline of a road.
    constexpr double Kerb=400.;
    // How far a garden reaches past the edge of its village.
    constexpr double Brim=3300.;
    // The most triangles one village may plant. Ten of these and the distant
    // colour stay below 200,000. Planting stops once it is spent, so a plant
    // that changes its cost also moves every plant that comes after it. Finer
    // work waits for Polish, which only gets what the villages leave.
    constexpr int Ration=18500;
    constexpr int Petals=5;
    // Shades a colour and keeps its alpha, which carries light in some materials.
    static C Dimmed(C Hue,float By){return C(Hue.R*By,Hue.G*By,Hue.B*By,Hue.A);}
    static V Heading(double A){return V(cos(A),sin(A),0);}
    static FVector2D Toward(double A){return FVector2D(cos(A),sin(A));}
    static FVector2D Quarter(FVector2D D){return FVector2D(-D.Y,D.X);}
    static V Terrain(V Spot){return ANightIsland::At(Spot.X,Spot.Y);}

    // Shops face the square from evenly spaced spokes. This follows the plots
    // in FNightLandscape::Populate and only ever decides where plants go.
    static int Shops(int Town){return Town==7?2:(Town==0 || Town==3?4:3);}
    static double Facing(int Town,int Shop){return Town*1.49+.48+Shop*Tau/Shops(Town);}

    // Grass leans with the brush strokes in Lawn.ush, which follow the gusts.
    static V Comb(V P)
    {
        const double Gust=sin(P.Y*.00083-P.X*.00047);
        return Heading(.43+.52*sin(P.X*.00031+1.6*sin(P.Y*.00021))+.31*Gust)*.2;
    }

    // What grows in each district, in the order of ANightIsland::Places. Lush
    // says how well the dark ferns of the plant library would suit it.
    struct FSward
    {
        uint32 Root,Blade,Tip,Moss;
        double Tall,Thick,Lush;
    };
    constexpr FSward Swards[]={
        {0x2f6e3c,0x86c24e,0xe2ec86,0x9ccf5a,1.,1.,1.},
        {0x4a5a96,0x9fb6e6,0xf2f8ff,0x7f7ccf,.62,.5,0.},
        {0x1f6647,0x58b56c,0xc9ec9a,0x7fc46a,.9,1.,1.},
        {0x7d3a24,0xd9793a,0xffcf6b,0xb9552e,1.1,.9,.3},
        {0xa2642f,0xdca650,0xffe9a3,0xc98a4a,.9,.4,0.},
        {0x8a6a22,0xe0b23c,0xfff0a0,0xc7a63a,1.25,1.15,0.},
        {0x6fa9ac,0xb6e6da,0xf6fff4,0x9fd8cf,.7,.4,0.},
        {0x3b2f74,0x7a63cf,0x8fe6df,0x6a55b8,.95,.85,.5}};

    // The eight climates blend continuously and so do the plants. Roots and
    // moss also take some of the painted ground, so they grow out of it.
    struct FHerbage
    {
        C Soil,Root{ForceInitToZero},Blade{ForceInitToZero},Tip{ForceInitToZero},Moss{ForceInitToZero};
        double Tall=0,Thick=0,Lush=0;

        explicit FHerbage(V P)
        {
            const NightReach::FClimate Here=NightReach::Climate(FVector2D(P));
            Soil=Here.Paint;
            for(int I=0;I<UE_ARRAY_COUNT(Swards);++I)
            {
                const float W=Here.Weight[I];
                if(W<=0.f)continue;
                const FSward& S=Swards[I];
                Root+=Dye(S.Root)*W;Blade+=Dye(S.Blade)*W;
                Tip+=Dye(S.Tip)*W;Moss+=Dye(S.Moss)*W;
                Tall+=S.Tall*W;Thick+=S.Thick*W;Lush+=S.Lush*W;
            }
            Root=FMath::Lerp(Root,Soil*.72f,.45f);
            Moss=FMath::Lerp(Moss,Soil,.4f);
        }
    };

    enum class EForm:uint8 {Cup,Ray,Spire};
    struct FBlossom {EForm Form;uint32 Petal,Blush,Heart;};
    // A pair for each village, in the order of ANightIsland::Places. A bed
    // leads with one and borrows a few of the other.
    constexpr FBlossom Blossoms[]={
        {EForm::Cup,0xff6d45,0xffb45e,0x6a2440},  {EForm::Ray,0xfff1cf,0xffd48a,0xf09a35},
        {EForm::Spire,0x4c63e6,0x9db6ff,0x2c3796},{EForm::Ray,0xfbfdff,0xd7e4ff,0xf2c64a},
        {EForm::Cup,0xff84a6,0xffd0da,0xffc65a},  {EForm::Spire,0x9a74e8,0xd0b8ff,0x5a3a9a},
        {EForm::Ray,0xf2472c,0xff9a3c,0xffd15c},  {EForm::Cup,0xffa03c,0xffd071,0x7a2c3a},
        {EForm::Ray,0xffd043,0xfff0a0,0x7c3d25},  {EForm::Cup,0xff7f66,0xffc0a0,0xb83a4a},
        {EForm::Spire,0x4f7ff0,0xa9ccff,0x32439a},{EForm::Cup,0xff6150,0xff9c78,0x4c2140},
        {EForm::Spire,0xa683f2,0xdcc8ff,0x5f3fa6},{EForm::Ray,0xff8f8a,0xffc9bd,0xfff0b0},
        {EForm::Ray,0xf0edff,0xcfc6fb,0xffdc7e},  {EForm::Spire,0x55d8d0,0xb8fff2,0x2a7f9a},
        {EForm::Cup,0xfff2ee,0xffcfd6,0xf2a83c},  {EForm::Spire,0x9a86e8,0xcfc4ff,0x5a4aa6},
        {EForm::Ray,0xffc21f,0xff8a1f,0x6b2f14},  {EForm::Cup,0xff5a2e,0xffa45a,0x7a1f2a}};
    // A bed of this kind is tall grass instead of flowers.
    constexpr int Kinds=UE_ARRAY_COUNT(Blossoms);

    // The plant each village clips or heaps up: tea, heather, azalea, gourds,
    // agave, broom, glasswort, night moss, silver box and golden box.
    struct FClip {uint32 Shade,Leaf,Light;};
    constexpr FClip Clipped[]={
        {0x174d33,0x3f9a4a,0xa9dc62},{0x453c86,0x7d6fd0,0xc9bdf7},{0x8e2456,0xe2588f,0xffb3c9},
        {0x8a2f14,0xe8761f,0xffc04a},{0x3c6b60,0x7fae8c,0xf0d98a},{0x7a5a1c,0xc99a2e,0xffe48a},
        {0xb03a52,0xf2766c,0xffc3a6},{0x2c2a66,0x5f55c0,0x9fe6e0},{0x4f7a78,0x93b8a6,0xe9f2dc},
        {0x2f6a34,0x74a83a,0xf2d560}};

    enum class EPiece:uint8 {Dome,Gourd,Agave,Moss,Stone,Fern,Basket,Toadstool,Shard};
    // The library assets give Size as a scale. Everything else is in cm.
    struct FPiece {EPiece Form;FVector2D At;double Turn,Size;};

    // What stands on either side of a road where it enters the village.
    struct FFinial {EPiece Form;int Count;double Size,Spread;};
    constexpr FFinial Finials[]={
        {EPiece::Dome,1,52.,0.},{EPiece::Dome,3,36.,58.},{EPiece::Dome,2,54.,72.},{EPiece::Gourd,5,24.,52.},
        {EPiece::Agave,2,44.,66.},{EPiece::Dome,1,48.,0.},{EPiece::Shard,5,38.,34.},{EPiece::Toadstool,5,34.,48.},
        {EPiece::Dome,1,54.,0.},{EPiece::Dome,1,50.,0.}};

    // A sign in painted pebbles for each village: flame, star, ripples, leaf,
    // shell, pinwheel, crystal, crescent, pearl and sun. Curl is in turns.
    struct FMotif {int Arms,Steps;double Curl,Inner,Outer;};
    constexpr FMotif Motifs[]={
        {2,8,.55,12.,96.},{5,3,0.,14.,96.},{8,2,.125,40.,94.},{3,5,.16,10.,96.},{1,16,1.5,8.,98.},
        {4,4,.2,16.,96.},{6,3,0.,20.,96.},{1,10,.55,84.,84.},{12,1,0.,86.,86.},{8,2,0.,30.,96.}};

    struct FGround
    {
        V P=V::ZeroVector,N=V::UpVector;
        // Rim runs outwards from the edge of the village.
        double Road=0,Rim=0;
    };

    struct FDrift
    {
        FVector2D At,Along;
        double Long,Wide,Phase;
        int Kind;

        FVector2D Spot(double U,double W) const {return At+Along*U+Quarter(Along)*W;}
        // One in the heart, falling away through a wandering edge.
        double Cover(double U,double W) const
        {
            const double Edge=1.15-FMath::Sqrt(FMath::Square(U/Long)+FMath::Square(W/Wide))
                +.15*sin(U*.014+Phase)+.11*sin(W*.023+U*.006-1.7*Phase);
            return FMath::SmoothStep(0.,.62,Edge);
        }
        bool Holds(FVector2D XY) const
        {
            const FVector2D D=XY-At;
            return Cover(D|Along,D|Quarter(Along))>.1;
        }
    };
    template<class FPlant>
    static void Scatter(const FDrift& D,double Gap,FRandomStream& R,FPlant&& Plant)
    {
        const int A=FMath::CeilToInt32(1.35*D.Long/Gap),B=FMath::CeilToInt32(1.35*D.Wide/Gap);
        for(int J=-B;J<=B;++J)
        for(int I=-A;I<=A;++I)
        {
            const double U=(I+.5*(J&1)+R.FRandRange(-.37,.37))*Gap;
            const double W=(J+R.FRandRange(-.37,.37))*Gap;
            const double Heart=D.Cover(U,W);
            if(R.FRand()<Heart)Plant(D.Spot(U,W),Heart);
        }
    }

    // A point on a line, with the direction that leads away from it.
    struct FStation {FVector2D At,Side;bool Fork=false;};

    // The last stretch of a road, from the village outwards.
    struct FTrail
    {
        static constexpr double Stride=200.;
        TArray<FStation> Path;

        double Length() const {return Stride*(Path.Num()-1);}
        FStation Station(double S) const
        {
            const int I=FMath::Clamp(FMath::FloorToInt32(S/Stride),0,Path.Num()-2);
            const FStation &A=Path[I],&B=Path[I+1];
            const double T=S/Stride-I;
            return {FMath::Lerp(A.At,B.At,T),FMath::Lerp(A.Side,B.Side,T).GetSafeNormal(),A.Fork || B.Fork};
        }
        // RoadDistance is coarse on the centreline and accurate beside it. Each
        // step finds both shoulders and moves to the middle. They run apart
        // where another road joins, and close up where this one ends.
        void Trace(FVector2D P,FVector2D Ahead,double Reach)
        {
            for(double S=0.;S<=Reach;S+=Stride)
            {
                const FVector2D Aside=Quarter(Ahead);
                double Half[2]={Kerb,Kerb};
                for(int J=0;J<6;++J)
                {
                    double& Gap=Half[J&1];
                    Gap+=Kerb-ANightIsland::RoadDistance(P+Aside*(J&1?Gap:-Gap));
                }
                const double Width=Half[0]+Half[1];
                if(Width<1.4*Kerb)break;
                const bool Fork=Width>2.9*Kerb;
                if(!Fork)
                {
                    P+=Aside*(.5*(Half[1]-Half[0]));
                    if(Path.Num())Ahead=(Ahead+(P-Path.Last().At).GetSafeNormal()*2.).GetSafeNormal();
                }
                Path.Add({P,Quarter(Ahead),Fork});
                P+=Ahead*Stride;
            }
        }
    };

    // Up to five stations of a clipped row. First counts along the whole row,
    // so neighbouring pieces agree about the bush they share.
    struct FHedge
    {
        TArray<FStation> Line;
        int First=0;
        bool Head=false,Tail=false;
    };

    // One village and everything it tends. The flowers up close and the colour
    // seen from far away are both drawn from this plan, so they always agree.
    struct FParish
    {
        const int Town;
        const FVector2D At;
        const double Flatten;
        double Hem=0;
        // Circles to keep out of, with the radius in Z.
        TArray<V> Plots;
        TArray<FTrail> Trails;
        TArray<FStation> Mosaics;
        TArray<FDrift> Beds;
        TArray<FHedge> Hedges;
        TArray<FPiece> Pieces;
        FRandomStream R;

        explicit FParish(int Index):Town(Index),At(ANightIsland::Places()[Index].At),
            Flatten(ANightIsland::Places()[Index].Flatten),R(640193+977*Index)
        {
            Survey();
            Entrances();
            Signature();
            Approaches();
        }

        // Somewhere to plant: dry, not too steep, off the road and clear of
        // every building.
        bool Read(FGround& G,FVector2D XY,double Verge) const
        {
            if(!Open(XY-At))return false;
            for(const V& Plot:Plots)
                if((XY-FVector2D(Plot)).SizeSquared()<Plot.Z*Plot.Z)return false;
            G.Rim=(XY-At).Size()-Hem;
            G.Road=ANightIsland::RoadDistance(XY);
            G.P=ANightIsland::At(XY.X,XY.Y);
            if(G.Road<Verge || G.P.Z<60.)return false;
            G.N=ANightIsland::Normal(XY.X,XY.Y);
            return G.N.Z>.84;
        }
        bool Taken(FVector2D XY) const
        {
            return Beds.ContainsByPredicate([&](const FDrift& D){return D.Holds(XY);});
        }
        // Ground that is already under a hedge or an ornament.
        bool Covered(FVector2D XY) const
        {
            for(const FPiece& Piece:Pieces)
                if((Piece.At-XY).SizeSquared()<FMath::Square(32.))return true;
            for(const FHedge& Hedge:Hedges)
            {
                const FStation& Middle=Hedge.Line[Hedge.Line.Num()/2];
                const FVector2D D=XY-Middle.At;
                if(FMath::Abs(D|Middle.Side)<46. && D.SizeSquared()<FMath::Square(150.))return true;
            }
            return false;
        }
    private:
        // Distance to the line that runs out through the nearest back door.
        double Lane(FVector2D From) const
        {
            if(Town>=8)return 1.e6;
            const double Step=Tau/Shops(Town);
            double Turn=atan2(From.Y,From.X)-Facing(Town,0);
            Turn-=Step*FMath::RoundToDouble(Turn/Step);
            return FMath::Abs(From.Size()*sin(Turn));
        }
        // Stay out of the shops, off the beds along their walls, and clear of
        // each back door and the cache behind it. The two fortresses keep
        // everything inside their own lots.
        bool Open(FVector2D From) const
        {
            const double Out=From.Size(),Wall=.69*Flatten;
            if(Town>=8 || Out>Flatten+650.)return Out>Hem+40.;
            const double Beside=Lane(From);
            if(Out<.86*Flatten || (Beside<640. && Out<Wall+440.))return false;
            return Beside>190. || Out>Wall+640.;
        }
        void Survey()
        {
            const auto& Lots=NightReach::Lots();
            Hem=Town<8?Flatten:FMath::Max(Flatten,double(Lots[Town].Radius))+60.;
            for(int I=0;I<Lots.Num();++I)
            {
                const V Origin=Lots[I].Origin;
                const double Keep=Lots[I].Radius+160.;
                if(I!=Town && (FVector2D(Origin)-At).Size()<Hem+Brim+Keep)Plots.Add(V(Origin.X,Origin.Y,Keep));
            }
            // Look around a ring outside the village. A road crosses it
            // wherever a run of rays comes close to a centreline.
            constexpr int Rays=180;
            const double Ring=Hem+260.;
            auto Near=[&](int K){return ANightIsland::RoadDistance(At+Toward(K*Tau/Rays)*Ring)<330.f;};
            int First=0;
            while(First<Rays && Near(First))++First;
            for(int K=First,Run=0;K<=First+Rays;++K)
            {
                if(K<First+Rays && Near(K)){++Run;continue;}
                if(Run>1)
                {
                    const FVector2D Out=Toward((K-.5*(Run+1))*Tau/Rays);
                    FTrail Trail;
                    Trail.Trace(At+Out*Ring,Out,Brim-300.);
                    if(Trail.Path.Num()>4)Trails.Add(MoveTemp(Trail));
                }
                Run=0;
            }
        }
        void Sow(FVector2D XY,FVector2D Along,double Long,double Wide,int Kind)
        {
            const double Phase=R.FRandRange(0.,Tau);
            FGround G;
            if(Read(G,XY,Kerb+20.) && !Taken(XY))Beds.Add({XY,Along,Long,Wide,Phase,Kind});
        }
        // A bed that runs along one shoulder of a road.
        void Border(const FTrail& Trail,double S,double Hand,double Long,double Wide,int Kind)
        {
            const FStation Here=Trail.Station(S);
            if(!Here.Fork)Sow(Here.At+Here.Side*(Hand*(Kerb+30.+1.2*Wide)),Quarter(Here.Side),Long,Wide,Kind);
        }
        // The first piece stands in the middle and the rest face away from it.
        void Cluster(EPiece Form,FVector2D XY,int Count,double Size,double Spread)
        {
            const double Start=R.FRandRange(0.,Tau);
            for(int K=0;K<Count;++K)
            {
                const double Turn=Start+K*Golden,Grown=Size*(K?.82:1.)*R.FRandRange(.74,1.08);
                const FVector2D Spot=XY+Toward(Turn)*(K?Spread*FMath::Sqrt((K+.5)/Count):0.);
                FGround G;
                if(Read(G,Spot,Kerb+45.))Pieces.Add({Form,Spot,Turn,Grown});
            }
        }
        // Matching beds and finials frame each road in, with a mosaic of
        // painted pebbles to one side. A border flanks every back door.
        void Entrances()
        {
            const FFinial& Finial=Finials[Town];
            for(int T=0;T<Trails.Num();++T)
            {
                const FTrail& Trail=Trails[T];
                const FStation Gate=Trail.Station(395.),Rest=Trail.Station(690.);
                for(double Hand:{-1.,1.})
                {
                    Border(Trail,110.,Hand,250.,88.,2*Town);
                    if(!Gate.Fork)
                        Cluster(Finial.Form,Gate.At+Gate.Side*(Hand*(Kerb+115.)),Finial.Count,Finial.Size,Finial.Spread);
                }
                const FVector2D Out=Rest.Side*(T&1?1.:-1.),XY=Rest.At+Out*(Kerb+150.);
                FGround G;
                if(Rest.Fork || !Read(G,XY,Kerb+110.) || Taken(XY))continue;
                Mosaics.Add({XY,Out});
                Plots.Add(V(XY.X,XY.Y,125.));
            }
            for(int S=0;Town<8 && S<Shops(Town);++S)
            {
                const FVector2D Out=Toward(Facing(Town,S)),Along=Quarter(Out);
                for(int K:{-1,1})
                    Sow(At+Out*(.69*Flatten+515.)+Along*(K*345.),Along,150.,62.,2*Town+(K>0?1:0));
            }
        }
        // Further out the beds are smaller and come one at a time.
        void Approaches()
        {
            for(const FTrail& Trail:Trails)
            for(int Far:{0,1})
            for(double Hand:{-1.,1.})
            {
                const double S=1150.+1100.*Far+R.FRandRange(-160.,330.);
                const double Long=R.FRandRange(140.,205.),Wide=R.FRandRange(56.,76.);
                const bool Bare=R.FRand()>.62f;
                if(!Bare && S+Long<Trail.Length())Border(Trail,S,Hand,Long,Wide,2*Town+1-Far);
            }
        }
        // Slow gaps in anything that circles the village.
        bool Fallow(double A,double Rim) const
        {
            return sin(3.*A+1.7*Town+.0019*Rim)+.5*sin(7.*A-Town)<-.6;
        }
        // A clipped row at a fixed distance from the village. Roads, beds and
        // the garden path from each back door break it. Fields also bend with
        // each other and leave gaps to walk through.
        void Row(double Rim,bool Field)
        {
            const double Radius=Hem+Rim;
            const FVector2D Gate=Trails.Num()?Trails[0].Path[0].At-At:FVector2D(1.,0.);
            const double Start=atan2(Gate.Y,Gate.X);
            const int Count=FMath::RoundToInt32(Tau*Radius/64.);
            TArray<FStation> Line;
            for(int K=0;K<=Count;++K)
            {
                const double A=Start+K*Tau/Count;
                const FVector2D Out=Toward(A),XY=At+Out*(Radius+(Field?34.*sin(5.*A+Town):0.));
                FGround G;
                if(K<Count && !(Field && Fallow(A,Rim)) && Lane(XY-At)>175. && Read(G,XY,Kerb+125.) && !Taken(XY))
                {
                    Line.Add({XY,Out});
                    continue;
                }
                const int Last=Line.Num()-1;
                for(int I=0;Last>=4 && I<Last;I+=4)
                {
                    const int End=FMath::Min(I+4,Last);
                    FHedge& Hedge=Hedges.AddDefaulted_GetRef();
                    for(int J=I;J<=End;++J)Hedge.Line.Add(Line[J]);
                    Hedge.First=I;
                    Hedge.Head=I==0;
                    Hedge.Tail=End==Last;
                }
                Line.Reset();
            }
        }
        // Beds laid end to end around the village.
        void Ribbon(double Rim,double Gap,double Long,double Wide,int Kind,bool Field)
        {
            const double Radius=Hem+Rim;
            const int Count=FMath::RoundToInt32(Tau*Radius/Gap);
            for(int K=0;K<Count;++K)
            {
                const double A=(K+.5)*Tau/Count;
                const FVector2D Out=Toward(A);
                if(!Field || !Fallow(A,Rim))Sow(At+Out*Radius,Quarter(Out),Long,Wide,Kind);
            }
        }
        // Evenly scattered clearings with space for a group of plants.
        template<class FPlant>
        void Nooks(int Count,double Low,double High,double Space,FPlant&& Plant)
        {
            TArray<FVector2D> Sites;
            for(int K=0;K<6*Count && Sites.Num()<Count;++K)
            {
                const FVector2D Out=Toward(Town+K*Golden);
                const FVector2D XY=At+Out*(Hem+FMath::Lerp(Low,High,FMath::Frac(K*.618034+.37)));
                FGround G;
                if(!Read(G,XY,Kerb+Space+60.) || Taken(XY) || Sites.ContainsByPredicate([&](FVector2D Site)
                    {return (Site-XY).SizeSquared()<FMath::Square(2.6*Space);}))continue;
                Sites.Add(XY);
                Plant(XY,Out);
            }
        }
        // The idea that belongs to each village and to no other.
        void Signature()
        {
            const int Lead=2*Town;
            switch(Town)
            {
            case 0:
                // Tea grows in clipped rows along the contour, with a picker's
                // basket left beside a few of them.
                for(int K=0;K<5;++K)Row(430.+210.*K,true);
                for(int K=4;K<Hedges.Num();K+=17)
                {
                    const FStation Bush=Hedges[K].Line[1];
                    Cluster(EPiece::Basket,Bush.At+Bush.Side*82.,1,.66,0.);
                }
                break;
            case 1:
                // An alpine rockery. Heather creeps between small sunken stones.
                Nooks(10,220.,1350.,130.,[&](FVector2D XY,FVector2D Out)
                {
                    Sow(XY+Out*95.,Quarter(Out),125.,50.,Lead);
                    Cluster(EPiece::Stone,XY-Out*40.,2,.36,70.);
                    Cluster(EPiece::Dome,XY-Out*25.,4,38.,95.);
                });
                break;
            case 2:
                // Azaleas pruned like clouds over moss, with iris in front.
                Nooks(10,200.,1400.,150.,[&](FVector2D XY,FVector2D Out)
                {
                    Sow(XY+Out*165.,Quarter(Out),130.,48.,Lead+1);
                    Cluster(EPiece::Dome,XY,4,54.,105.);
                    Cluster(EPiece::Moss,XY+Out*60.,3,46.,120.);
                    Cluster(EPiece::Fern,XY-Out*125.,2,2.1,60.);
                });
                break;
            case 3:
                // Gourds heaped on the verge with marigolds behind.
                Nooks(11,110.,1200.,110.,[&](FVector2D XY,FVector2D Out)
                {
                    Sow(XY+Out*125.,Quarter(Out),120.,46.,Lead+1);
                    Cluster(EPiece::Gourd,XY,6,24.,66.);
                });
                break;
            case 4:
                // Agaves with open sand around them and daisies in the lee.
                Nooks(11,180.,1500.,130.,[&](FVector2D XY,FVector2D Out)
                {
                    Sow(XY+Quarter(Out)*150.,Out,95.,44.,Lead);
                    Cluster(EPiece::Agave,XY,3,42.,104.);
                });
                break;
            case 5:
                // Bands of tall golden grass, cornflowers running between them.
                for(int K=0;K<5;++K)Ribbon(340.+190.*K,310.,160.,42.,K&1?Lead:Kinds,true);
                break;
            case 6:
                // Crystals push up through the salt beside coral glasswort.
                Nooks(11,180.,1450.,130.,[&](FVector2D XY,FVector2D Out)
                {
                    Sow(XY+Out*150.,Quarter(Out),110.,44.,Lead);
                    Cluster(EPiece::Shard,XY,4,37.,44.);
                    Cluster(EPiece::Dome,XY+Out*58.,3,27.,76.);
                });
                break;
            case 7:
                // Fairy rings of glowing toadstools around a few moonflowers.
                Nooks(7,250.,1350.,190.,[&](FVector2D XY,FVector2D Out)
                {
                    const double Wide=R.FRandRange(105.,150.);
                    Sow(XY,Out,Wide*.52,Wide*.44,Lead);
                    for(int J=0;J<11;++J)
                        Cluster(EPiece::Toadstool,XY+Toward(J*Tau/11.)*Wide,1,J%3?19.:28.,0.);
                    Cluster(EPiece::Moss,XY+Out*Wide,4,42.,130.);
                });
                break;
            case 8:
                // A formal garden. Silver hedges end in domes and hold a band of
                // roses between them.
                Row(330.,false);
                Row(900.,false);
                Ribbon(615.,330.,150.,44.,Lead,false);
                for(const FHedge& Hedge:Hedges)
                {
                    if(Hedge.Head)Cluster(EPiece::Dome,Hedge.Line[0].At,1,50.,0.);
                    if(Hedge.Tail)Cluster(EPiece::Dome,Hedge.Line.Last().At,1,50.,0.);
                }
                break;
            case 9:
                // Flower beds fan out from the bell fortress like sunrays.
                for(int K=0;K<24;++K)
                {
                    const FVector2D Out=Toward(K*Tau/24.);
                    const double Long=K&1?270.:500.;
                    Sow(At+Out*(Hem+230.+Long),Out,Long,K&1?36.:46.,Lead+(K&1));
                }
                break;
            }
        }
    };

    // One plant, drawn into a bed that wears M_Wind. The material reads two
    // numbers from UV0. X is how far a vertex sinks between 30 and 44 metres
    // from the camera, so plants fold into the turf and never pop. Y is its
    // share of the breeze.
    struct FSprig
    {
        FReefMesh& Bed;
        const V P,N;
        // Notes the heart of every bloom, for a gardener who may finish it later.
        TArray<int>* const Hearts;
        FSprig(FReefMesh& Mesh,V Base,V Normal,TArray<int>* Ledger=nullptr)
            :Bed(Mesh),P(Base),N(Normal),Hearts(Ledger){}

        V Soil(V Aside,double Depth) const {return P+Aside-V(0,0,(Aside|N)/N.Z+Depth);}
        int Mark(V At,V Face,C Hue,double Sway=0)
        {
            const double Rise=((At-P)|N)/N.Z;
            Bed.Vertex(At,Face.GetSafeNormal(),FPaint(Hue,Rise>0.?Rise+4.5:0.,Sway));
            return Bed.P.Num()-1;
        }
        // Broad blades with a belly on one side. They keep their shape at a
        // distance where thin ones shimmer, and cost two triangles. Each is lit
        // as though it were creased, with the belly on the bright side.
        void Tuft(FRandomStream& R,int Blades,double Height,double Slim,double Splay,C Root,C Tip,V Lean)
        {
            const double Turn=R.FRandRange(0.,Tau);
            for(int I=0;I<Blades;++I)
            {
                const V D=Heading(Turn+I*Golden+R.FRandRange(-.3,.3)),Face=N+D*.3;
                const V Crease=V(-D.Y,D.X,0)*(I&1?.35:-.35);
                const double Tall=Height*R.FRandRange(.64,1.14);
                const double Wide=Tall*Slim*R.FRandRange(.8,1.25)*(I&1?1.:-1.);
                const double Bend=Splay*R.FRandRange(.25,1.),Sway=.35+.028*Tall;
                const C End=Tip*float(R.FRandRange(.86,1.1));
                const V Foot=Soil(D*(Height*R.FRandRange(.04,.24)),3.8);
                const V Reach=(D*Bend+Lean)*Tall+V(0,0,Tall+3.8),Across(-D.Y*Wide,D.X*Wide,0);
                const int K=Mark(Foot-Across,Face-Crease,Dimmed(Root,.85f));
                Mark(Foot+Across,Face+Crease,Root);
                if(I%5<3)
                {
                    Mark(Foot+Reach*.52+V(0,0,Tall*.12)+Across*.92,Face+Crease,FMath::Lerp(Root,End,.58f),Sway*.4);
                    Mark(Foot+Reach,Face,End,Sway);
                    Bed.Tri(K,K+2,K+1);Bed.Tri(K,K+3,K+2);
                }
                else
                {
                    Mark(Foot+Reach,Face,End,Sway);
                    Bed.Tri(K,K+2,K+1);
                }
            }
        }
        // A pad of moss, a lobe of turf or a pebble. The rim is buried, so
        // where it meets the ground is always soft and irregular. The crown
        // sits off the middle, because an even one looks like a tent.
        void Cushion(FRandomStream& R,double Radius,double Height,C Rim,C Crest)
        {
            constexpr int Sides=6;
            const double Turn=R.FRandRange(0.,Tau),Round=.7+1.2*Height/Radius;
            const int Hub=Mark(Soil(Heading(Turn)*(.15*Radius),-Height),N,Crest);
            for(int I=0;I<Sides;++I)
            {
                const V D=Heading(Turn+I*Tau/Sides);
                Mark(Soil(D*(Radius*R.FRandRange(.76,1.2)),2.8),N+D*Round,Rim);
                Bed.Tri(Hub,Hub+1+(I+1)%Sides,Hub+1+I);
            }
        }
        // Five folded leaves for shaded corners. The halves of a leaf share
        // only the crown, so its midrib grows sharper towards the point.
        void Rosette(FRandomStream& R,double Length,C Shade,C Light)
        {
            constexpr int Leaves=5;
            const double Turn=R.FRandRange(0.,Tau);
            const int Hub=Mark(Soil(V::ZeroVector,1.5),N,Shade);
            for(int I=0;I<Leaves;++I)
            {
                const V D=Heading(Turn+(I+R.FRandRange(-.17,.17))*Tau/Leaves),Side(-D.Y,D.X,0);
                const double Long=Length*R.FRandRange(.8,1.16);
                const V Fold=Soil(D*(Long*.5),-Long*.46),Point=Soil(D*Long,-Long*.3);
                for(double Hand:{-1.,1.})
                {
                    const V Face=N-Side*(.55*Hand)+D*.2;
                    const float Lit=Hand<0.?1.f:.84f;
                    const int K=Mark(Fold+Side*(Hand*Long*.27),Face,Dimmed(Light,Lit),.35);
                    Mark(Point,Face+D*.3,Dimmed(FMath::Lerp(Light,Shade,.25f),Lit),.6);
                    if(Hand<0.)Bed.Tri(Hub,K+1,K);
                    else Bed.Tri(Hub,K,K+1);
                }
            }
        }
        void Stem(V Foot,V Stalk,V Across,C Root,C Leaf,double Sway)
        {
            const V Edge=Across.GetSafeNormal()*.5;
            const int K=Mark(Foot-Across,N-Edge,Root);
            Mark(Foot+Across,N+Edge,Root);
            Mark(Foot+Stalk,N,Leaf,Sway);
            Bed.Tri(K,K+2,K+1);
        }
        // A seed head. It is folded down the middle, so it never vanishes when
        // seen edge on, and lit as though it were round.
        void Kite(V Foot,V Stalk,double From,double To,V Across,C Low,C Belly,C Tip,double Sway)
        {
            const double Waist=FMath::Lerp(From,To,.36);
            const V Edge=Across.GetSafeNormal()*.85,Fold=(Across^Stalk).GetSafeNormal()*(.5*Across.Size());
            const int K=Mark(Foot+Stalk*From,N,Low,Sway*From);
            Mark(Foot+Stalk*Waist-Across+Fold,N-Edge,Belly,Sway*Waist);
            Mark(Foot+Stalk*Waist+Across+Fold,N+Edge,Belly,Sway*Waist);
            Mark(Foot+Stalk*To,N,Tip,Sway*To);
            Bed.Tri(K,K+3,K+1);Bed.Tri(K,K+2,K+3);
        }
        // A flower spike, closed all round, so it looks solid from above. The
        // hem hangs lower, closer and darker on two sides. That tapers it
        // towards the stalk without a triangle underneath.
        void Spire(V Foot,V Stalk,V D,V Side,double Wide,const FBlossom& Kind,double Sway)
        {
            constexpr int Sides=4;
            const V Out[Sides]={D,Side,-D,-Side};
            static constexpr double Hem[Sides]={.5,.68,.54,.73};
            const C Body=Dye(Kind.Petal),Lip=Dye(Kind.Blush),Deep=FMath::Lerp(Body,Dye(Kind.Heart),.55f);
            const int Tip=Mark(Foot+Stalk*1.16,N,Lip,Sway*1.16);
            for(int I=0;I<Sides;++I)
            {
                const C Hue=I&1?FMath::Lerp(Body,Lip,I>1?.3f:0.f):Deep;
                Mark(Foot+Stalk*Hem[I]+Out[I]*(Wide*(I&1?1.05:.72)),Out[I]+N*.35,Hue,Sway*Hem[I]);
                Bed.Tri(Tip,Tip+1+(I+1)%Sides,Tip+1+I);
            }
        }
        // A succulent leaf, channelled along a crisp midrib. The halves keep
        // their own corners, and their light rolls over towards the margins.
        void Spear(V Foot,V Stalk,V Across,C Low,C Belly,C Tip,double Sway)
        {
            constexpr double Waist=.36;
            const V Edge=Across.GetSafeNormal(),Top=(Stalk^Across).GetSafeNormal(),Lift=Top*(.36*Across.Size());
            for(double Hand:{-1.,1.})
            {
                const V Face=Top+N*.3-Edge*(.5*Hand);
                const float Lit=Hand<0.?1.f:.84f;
                const int K=Mark(Foot,Face,Dimmed(Low,Lit));
                Mark(Foot+Stalk*Waist+Across*Hand+Lift,Top+N*.3-Edge*(.1*Hand),Dimmed(Belly,Lit),Sway*Waist);
                Mark(Foot+Stalk,Face,Dimmed(Tip,Lit),Sway);
                if(Hand<0.)Bed.Tri(K,K+2,K+1);
                else Bed.Tri(K,K+1,K+2);
            }
        }
        // Five petals that wind over one another round a deep heart, or five
        // rays that arch back from a raised eye. Each one is a sheet of its
        // own. It is dark where it tucks under its neighbour, pale at the lip
        // and ridged by its light. The last corner is only the tip, planted
        // without a triangle. Unfurl draws it if there are any to spare.
        void Bloom(V Neck,V Axis,double Radius,const FBlossom& Kind,double Sway,double Turn)
        {
            // Aside is an angle. Far and Up are shares of the radius, and the
            // normal leans outwards by Flare and round the head by Roll.
            struct FCorner {double Aside,Far,Up,Flare,Roll;};
            static constexpr FCorner Cup[]={{-.68,.84,.44,-.4,-.4},{.7,.97,.66,-.4,.3},{.12,1.06,.7,.25,0.}};
            static constexpr FCorner Arch[]={{-.43,.9,-.17,.2,-.4},{.43,.98,-.06,.2,.4},{.06,1.13,-.2,.6,0.}};
            const bool Ray=Kind.Form==EForm::Ray;
            const V U=(Axis^V::ForwardVector).GetSafeNormal(),W=Axis^U;
            const C Body=Dye(Kind.Petal),Lip=Dye(Kind.Blush);
            const C Hues[]={Dimmed(Body,.8f),FMath::Lerp(Body,Lip,.5f),Lip};
            const int Hub=Mark(Neck+Axis*(Ray?Radius*.1:0.),Axis,Dye(Kind.Heart),Sway);
            if(Hearts)Hearts->Add(Hub);
            for(int I=0;I<Petals;++I)
            {
                // No two petals of a head are quite the same length.
                const double Middle=Turn+I*Tau/Petals,Grown=1.+.07*sin(2.4*I+3.*Turn);
                for(int J=0;J<3;++J)
                {
                    const FCorner& At=(Ray?Arch:Cup)[J];
                    const double A=Middle+At.Aside;
                    const V D=U*cos(A)+W*sin(A),Around=W*cos(A)-U*sin(A);
                    Mark(Neck+(D*(At.Far*Grown)+Axis*At.Up)*Radius,Axis+D*At.Flare+Around*At.Roll,Hues[J],Sway);
                }
                Bed.Tri(Hub,Hub+2+3*I,Hub+1+3*I);
            }
        }
        // One or two heads over a single leaf, all inclined towards the sun.
        int Flower(FRandomStream& R,const FBlossom& Kind,double Vigour,C Root,C Leaf,V Lean)
        {
            const V Sun(.637,-.516,.574);
            const bool Spike=Kind.Form==EForm::Spire;
            const int Heads=R.RandRange(1,2);
            const double Turn=R.FRandRange(0.,Tau);
            for(int I=0;I<Heads;++I)
            {
                const V D=Heading(Turn+I*2.9),Side(-D.Y,D.X,0);
                const double Tall=Vigour*R.FRandRange(.8,1.15)*(Spike?1.12:1.),Sway=.45+.028*Tall;
                const double Size=R.FRandRange(.8,1.2),Twist=R.FRandRange(0.,Tau);
                const V Foot=Soil(D*R.FRandRange(2.,7.),3.);
                const V Stalk=(D*.17+Lean)*Tall+V(0,0,Tall+3.);
                Stem(Foot,Stalk,Side*.9,Root,Leaf,Sway);
                if(Spike)Spire(Foot,Stalk,D,Side,Tall*.1*Size,Kind,Sway);
                else Bloom(Foot+Stalk,(V::UpVector+Sun*.5+D*.3).GetSafeNormal(),(2.+.19*Vigour)*Size,Kind,Sway,Twist);
            }
            Tuft(R,1,Vigour*.74,.12,.9,Root,Leaf,Lean);
            return Heads;
        }
        // Long arching grass, half of it in seed.
        void Reed(FRandomStream& R,double Height,C Root,C Tip,C Seed,V Lean)
        {
            Tuft(R,6,Height,.045,.86,Root,Tip,Lean*1.4);
            if(R.FRand()<.5f)return;
            const V D=Heading(R.FRandRange(0.,Tau)),Side(-D.Y,D.X,0);
            const double Tall=Height*R.FRandRange(1.,1.2),Sway=.5+.028*Tall;
            const V Foot=Soil(D*3.,3.),Stalk=(D*.16+Lean*1.5)*Tall+V(0,0,Tall+3.);
            Stem(Foot,Stalk,Side*.7,Root,Tip,Sway);
            Kite(Foot,Stalk,.66,1.14,Side*2.7,Tip,Seed,Seed,Sway);
        }
        // One cross-section of a hedge, from a buried foot over a rounded
        // brow to the crown. Lean tips its light along the row and Back draws
        // in the top where a row ends. Sun is 0 in a gap and 1 on a full bush.
        int Rib(V Side,double Wide,double High,const FClip& Hue,V Lean,V Back,float Sun)
        {
            const C Shade=Dye(Hue.Shade),Leaf=Dye(Hue.Leaf);
            const C Flank=FMath::Lerp(Shade,Leaf,.65f+.35f*Sun),Crown=FMath::Lerp(Leaf,Dye(Hue.Light),.4f+.6f*Sun);
            const V Brow=Side*(.86*Wide);
            const int K=Mark(Soil(Side*-Wide,3.),N*.15-Side+Lean*.5,Shade);
            Mark(Soil(Back*.6-Brow,-.78*High),N*.66-Side*.75+Lean,Flank,.15);
            Mark(Soil(Back,-High),N+Lean,Crown,.3);
            Mark(Soil(Back*.6+Brow,-.78*High),N*.66+Side*.75+Lean,Flank,.15);
            Mark(Soil(Side*Wide,3.),N*.15+Side+Lean*.5,Shade);
            return K;
        }
        // A clipped bush. Its shoulder overhangs the foot, so it sits on the
        // ground like something planted. The flank runs down to one deep point,
        // and what that saves goes into a second ring that rounds the crown.
        void Dome(FRandomStream& R,double Radius,double Height,const FClip& Hue)
        {
            constexpr int Sides=8;
            const C Shade=Dye(Hue.Shade),Leaf=Dye(Hue.Leaf),Light=Dye(Hue.Light);
            const double Turn=R.FRandRange(0.,Tau);
            const int Hub=Mark(P+V(0,0,Height),N,Light,.3);
            const int Root=Mark(P-V(0,0,1.2*Radius),-N,C::Black),Ring=Root+1,Brow=Ring+Sides;
            double Wide[Sides];
            for(int I=0;I<Sides;++I)
            {
                const V D=Heading(Turn+I*Tau/Sides);
                Wide[I]=Radius*R.FRandRange(.92,1.1);
                Mark(Soil(D*Wide[I],-.46*Height),D+N*.3,FMath::Lerp(Shade,Leaf,float(.52+.1*sin(2.1*I+3.*Turn))),.15);
            }
            for(int J=0;J<Sides/2;++J)
            {
                const int A=2*J,B=A+1,Next=(A+2)%Sides,Here=Brow+J,Beyond=Brow+(J+1)%(Sides/2);
                const V D=Heading(Turn+(A+.5)*Tau/Sides);
                Mark(Soil(D*(.32*(Wide[A]+Wide[B])),-.88*Height),N+D*.53,FMath::Lerp(Leaf,Light,.5f),.25);
                Bed.Tri(Hub,Beyond,Here);
                Bed.Tri(Here,Ring+B,Ring+A);Bed.Tri(Here,Ring+Next,Ring+B);Bed.Tri(Here,Beyond,Ring+Next);
                Bed.Tri(Root,Ring+A,Ring+B);Bed.Tri(Root,Ring+B,Ring+Next);
            }
        }
        // Four plump lobes round the dimple that holds the stalk. Each keeps
        // its own light, so the creases between them stay sharp.
        void Gourd(FRandomStream& R,double Radius,double Height,const FClip& Hue)
        {
            constexpr int Lobes=4;
            const C Shade=Dye(Hue.Shade),Leaf=Dye(Hue.Leaf),Light=Dye(Hue.Light);
            const double Turn=R.FRandRange(0.,Tau);
            const V Dimple=P+V(0,0,.9*Height);
            const int Hub=Mark(Dimple,N,FMath::Lerp(Shade,Leaf,.4f),.3);
            const int Root=Mark(P-V(0,0,Radius),-N,C::Black);
            for(int I=0;I<Lobes;++I)
            {
                const V D=Heading(Turn+(I+.5)*Tau/Lobes),Side(-D.Y,D.X,0);
                const int K=Mark(Soil(D*(.52*Radius),-Height),N+D*.3,Light,.25);
                Mark(Soil(D*(1.06*Radius),-.46*Height),D+N*.3,FMath::Lerp(Leaf,Light,.35f),.15);
                for(double Hand:{-1.,1.})
                    Mark(Soil((D+Side*Hand)*(.622*Radius),-.6*Height),D*.35+Side*(.8*Hand)+N*.45,FMath::Lerp(Shade,Leaf,.5f),.15);
                Bed.Tri(K,K+1,K+2);Bed.Tri(K,K+3,K+1);
                Bed.Tri(K,Hub,K+3);Bed.Tri(K,K+2,Hub);
                Bed.Tri(Root,K+2,K+1);Bed.Tri(Root,K+1,K+3);
            }
            Stem(Dimple-V(0,0,1.5),V(2.4,1.6,7.+.1*Height),V(1.7,0,0),Dye(0x5d6b2a),Dye(0xa9b04a),.3);
        }
        // Five leaves lie open, each a little higher than the last, and three
        // stand up in the middle.
        void Agave(FRandomStream& R,double Length,const FClip& Hue)
        {
            const double Turn=R.FRandRange(0.,Tau);
            for(int I=0;I<8;++I)
            {
                const V D=Heading(Turn+I*Golden),Side(-D.Y,D.X,0);
                const double Long=Length*R.FRandRange(.88,1.06)*(I>4?.84:1.);
                const V Stalk=(I>4?V(D.X*.5,D.Y*.5,.86):V(D.X*.9,D.Y*.9,.34+.045*I))*Long;
                Spear(Soil(D*3.,3.),Stalk,Side*(Long*.14),Dye(Hue.Shade),Dye(Hue.Leaf),Dye(Hue.Light),.25);
            }
        }
        // Flat on the ground with one corner curled up, or carried on the wind
        // if it has any sway.
        void Petal(FRandomStream& R,double Size,double Height,C Hue,double Sway)
        {
            const V D=Heading(R.FRandRange(0.,Tau)),Side(-D.Y,D.X,0),Face=N+Side*.32+D*.13;
            const int K=Mark(Soil(D*Size,-Height),Face,Hue,Sway);
            Mark(Soil(Side*(Size*.62)-D*(Size*.5),-Height),Face,Hue,Sway);
            Mark(Soil(Side*(-.62*Size)-D*(Size*.5),-Height-.4*Size),Face,Hue*.82f,Sway);
            Bed.Tri(K,K+2,K+1);
        }
        // It hangs on the breeze. One wing takes more of a gust than the other,
        // which rocks it.
        void Moth(double Height,double Turn,C Wing)
        {
            const V D=Heading(Turn),Side(-D.Y,D.X,0),At=P+V(0,0,Height);
            const int K=Mark(At+D*3.4,N,Wing*.3f,5.5);
            Mark(At-D*2.6,N,Wing*.3f,5.5);
            Mark(At+D*2.2+Side*7.+V(0,0,4.6),N-Side*.5,Wing,6.4);
            Mark(At+D*2.2-Side*7.+V(0,0,4.6),N+Side*.5,Wing,4.6);
            Bed.Tri(K,K+1,K+2);Bed.Tri(K,K+3,K+1);
        }
        // The reverse of every other plant. It waits below ground and comes up
        // while the real flowers fold away, so a garden keeps its colour from
        // the hills and from the air. A negative X does this in M_Wind.
        void Swell(FRandomStream& R,V Along,V Size,C Crest,C Blush,C Skirt)
        {
            constexpr int Sides=6;
            constexpr double Buried=6.;
            const V Axis=V(Along.X,Along.Y,0).GetSafeNormal(),Side(-Axis.Y,Axis.X,0);
            const float Climb=float(-Size.Z-Buried);
            const int Hub=Bed.P.Num();
            Bed.Vertex(P-V(0,0,Buried),N,FPaint(Crest,Climb,0.f));
            for(int I=0;I<Sides;++I)
            {
                const double A=(I+R.FRandRange(-.3,.3))*Tau/Sides,Wide=R.FRandRange(.72,1.2);
                const V D=(Axis*(cos(A)*Size.X)+Side*(sin(A)*Size.Y))*Wide;
                Bed.Vertex(Terrain(P+D)-V(0,0,Size.Z+Buried+2.),(N+D.GetSafeNormal()*.55).GetSafeNormal(),
                    FPaint(I&1?Skirt:Blush,Climb,0.f));
                Bed.Tri(Hub,Hub+1+(I+1)%Sides,Hub+1+I);
            }
        }
    };

    // What the ration only lets a gardener rough out, in the order in which the kinds are
    // finished once every village is planted.
    enum class ERough:uint8 {Dome,Gourd,Agave,Stone,Spike,Pad,Count};
    // Where a rough piece stands, and the places of its first corner and its first index.
    struct FRough
    {
        ERough Form;
        int Patch,Town;
        V P,N;
        double Size;
        int Corner,Index;
        bool Finished=false;
    };
    // The uneven outline that the stream gave a rough piece, and a smooth line through its
    // corners. A Share of 1 leads once around.
    struct FOutline
    {
        TArray<double,TInlineAllocator<8>> Wide;
        TArray<C,TInlineAllocator<8>> Hues;
        double Turn=0.;

        FOutline(const FReefMesh& Mesh,V Middle,int First,int Count)
        {
            for(int I=First;I<First+Count;++I)
            {
                Wide.Add((Mesh.P[I]-Middle).Size2D());
                Hues.Add(Mesh.Colors[I]);
            }
            Turn=atan2(Mesh.P[First].Y-Middle.Y,Mesh.P[First].X-Middle.X);
        }
        V Way(double Share) const {return Heading(Turn+Share*Tau);}
        double Reach(double Share) const
        {
            const int Count=Wide.Num(),I=FMath::FloorToInt32(Share*Count);
            const double T=Share*Count-I;
            auto Near=[&](int K){return Wide[(I+K+Count)%Count];};
            const double A=Near(-1),B=Near(0),D=Near(1),E=Near(2);
            return B+.5*T*(D-A+T*(2.*A-5.*B+4.*D-E+T*(3.*(B-D)+E-A)));
        }
        C Tone(double Share) const
        {
            const int Count=Hues.Num(),I=FMath::FloorToInt32(Share*Count);
            return FMath::Lerp(Hues[I%Count],Hues[(I+1)%Count],float(Share*Count-I));
        }
    };

    // Finishes a rough piece. It keeps its place, its size, its colours and whatever the
    // stream gave it. The finished one moves into the corners and the triangles of the rough
    // one and only takes new ones when those are used up. It never takes more new corners
    // than new triangles.
    struct FFinisher : FSprig
    {
        // Corners and triangles of each rough kind, the way FSprig draws them.
        static constexpr int RoughCorners[]={14,21,48,7,5,7},RoughFacets[]={24,25,16,6,4,6};
        static_assert(int(UE_ARRAY_COUNT(RoughCorners))==int(ERough::Count) && int(UE_ARRAY_COUNT(RoughFacets))==int(ERough::Count));
        int Corner,Index;
        const int LastCorner,LastIndex;

        FFinisher(FReefMesh& Mesh,const FRough& Piece)
            :FSprig(Mesh,Piece.P,Piece.N),Corner(Piece.Corner),Index(Piece.Index),
             LastCorner(Piece.Corner+RoughCorners[int(Piece.Form)]),
             LastIndex(Piece.Index+3*RoughFacets[int(Piece.Form)]){}

        // A broad bush gets more sides than a small one.
        static int Around(double Radius){return Radius>40.?16:12;}
        // What a piece costs on top of its rough form, in triangles.
        static int Price(const FRough& Piece)
        {
            static constexpr int Whole[]={0,71,64,16,12,10};
            const int Kind=int(Piece.Form);
            return (Piece.Form==ERough::Dome?5*Around(Piece.Size):Whole[Kind])-RoughFacets[Kind];
        }
        void Finish(const FRough& Piece)
        {
            const FClip& Hue=Clipped[Piece.Town];
            switch(Piece.Form)
            {
            case ERough::Dome:Topiary(Piece.Size,Hue);break;
            case ERough::Gourd:Pumpkin(Piece.Size,Hue);break;
            case ERough::Agave:Succulent(Hue);break;
            case ERough::Stone:Cobble(Piece.Size,true);break;
            case ERough::Spike:Spike();break;
            default:Cobble(Piece.Size,false);
            }
        }
    private:
        int Put(V At,V Face,C Hue,double Sway=0)
        {
            const int K=Mark(At,Face,Hue,Sway);
            if(Corner==LastCorner)return K;
            Bed.P[Corner]=Bed.P.Pop(EAllowShrinking::No);
            Bed.N[Corner]=Bed.N.Pop(EAllowShrinking::No);
            Bed.Colors[Corner]=Bed.Colors.Pop(EAllowShrinking::No);
            Bed.UV[Corner]=Bed.UV.Pop(EAllowShrinking::No);
            return Corner++;
        }
        void Facet(int A,int B,int D)
        {
            if(Index==LastIndex){Bed.Tri(A,B,D);return;}
            Bed.I[Index++]=A;
            Bed.I[Index++]=B;
            Bed.I[Index++]=D;
        }
        // Closes a ring with a hub and a ring of half as many corners between them. That
        // leaves the most for the outline. 2 for every side.
        void Crown(int Hub,const int* High,const int* Low,int Sides)
        {
            for(int J=0;J<Sides/2;++J)
            {
                const int A=2*J,B=A+1,Next=(A+2)%Sides,Here=High[J],Beyond=High[(J+1)%(Sides/2)];
                Facet(Hub,Beyond,Here);
                Facet(Here,Low[B],Low[A]);Facet(Here,Low[Next],Low[B]);Facet(Here,Beyond,Low[Next]);
            }
        }
        // The clipped bush. Belly, shoulder and brow lie on one ellipse over the widest line,
        // and each of them stands over the gaps of the one below. The shears leave it a little
        // lighter here and darker there. 5 for every side.
        void Topiary(double Radius,const FClip& Hue)
        {
            constexpr int Rows=3,Most=16;
            static constexpr double Far[]={1.,.84,.47},High[]={.46,.753,.937},Sway[]={.15,.2,.27};
            const int Sides=Around(Radius);
            const double Height=.7*Radius;
            const FOutline Rim(Bed,P,Corner+2,8);
            const C Light=Dye(Hue.Light),Brow=FMath::Lerp(Dye(Hue.Leaf),Light,.5f);
            const int Hub=Put(P+V(0,0,Height),N,Light,.3),Root=Put(P-V(0,0,1.2*Radius),-N,C::Black);
            int Ring[Rows][Most]={};
            for(int Row=0;Row<Rows;++Row)
            for(int I=0;I<(Row<2?Sides:Sides/2);++I)
            {
                const double Share=(Row==0?double(I):Row==1?I+.5:2.*I+1.)/Sides;
                const V D=Rim.Way(Share);
                const C Tone=Row==0?Rim.Tone(Share):Row==1?FMath::Lerp(Rim.Tone(Share),Brow,.62f):FMath::Lerp(Brow,Light,.3f);
                const float Shorn=float(1.+.05*sin(3.*Share*Tau+2.1*Row+5.*Rim.Turn));
                Ring[Row][I]=Put(Soil(D*(Rim.Reach(Share)*Far[Row]),-High[Row]*Height),
                    Row==0?D+N*.3:N+D*(Row==1?.95:.38),Dimmed(Tone,Shorn),Sway[Row]);
            }
            for(int I=0;I<Sides;++I)
            {
                const int Next=(I+1)%Sides;
                Facet(Root,Ring[0][I],Ring[0][Next]);
                Facet(Ring[1][I],Ring[0][Next],Ring[0][I]);
                Facet(Ring[1][I],Ring[1][Next],Ring[0][Next]);
            }
            Crown(Hub,Ring[2],Ring[1],Sides);
        }
        // The gourd with its four lobes blown up round. A lobe keeps its own light from one
        // crease to the other, so the creases stay sharp. The stalk is cut short. 71.
        void Pumpkin(double Radius,const FClip& Hue)
        {
            constexpr int Lobes=4,Across=5;
            // From the middle of a lobe to its crease.
            static constexpr double Belly[]={1.06,1.02,.88},Low[]={.46,.48,.57},Brow[]={.64,.6,.46},High[]={.99,.96,.78};
            static constexpr double Out[]={1.,.86,.35},Aside[]={0.,.5,.8};
            const double Height=.86*Radius;
            const V Lead=Bed.P[Corner+3]-P,Dimple=P+V(0,0,.9*Height);
            const double Turn=atan2(Lead.Y,Lead.X);
            const C Shade=Dye(Hue.Shade),Leaf=Dye(Hue.Leaf),Light=Dye(Hue.Light);
            const C Flank[]={FMath::Lerp(Leaf,Light,.35f),FMath::Lerp(Leaf,Light,.16f),FMath::Lerp(Shade,Leaf,.5f)};
            const C Top[]={Light,FMath::Lerp(Leaf,Light,.78f),FMath::Lerp(Shade,Leaf,.64f)};
            const int Hub=Put(Dimple,N,FMath::Lerp(Shade,Leaf,.4f),.3),Root=Put(P-V(0,0,Radius),-N,C::Black);
            for(int I=0;I<Lobes;++I)
            {
                const double Middle=Turn+I*Tau/Lobes;
                const V D=Heading(Middle),Side(-D.Y,D.X,0);
                int Lower[Across]={},Upper[Across]={};
                for(int J=0;J<Across;++J)
                {
                    const int Off=J-Across/2,K=FMath::Abs(Off);
                    const V Way=Heading(Middle+Off*Tau/(Lobes*(Across-1)));
                    const V Lean=D*Out[K]+Side*(Aside[K]*FMath::Sign(Off));
                    Lower[J]=Put(Soil(Way*(Belly[K]*Radius),-Low[K]*Height),Lean+N*(.28+.07*K),Flank[K],.15);
                    Upper[J]=Put(Soil(Way*(Brow[K]*Radius),-High[K]*Height),N+Lean*(K==2?.9:.42),Top[K],.25);
                }
                for(int J=0;J+1<Across;++J)
                {
                    // Both halves of a lobe are cut towards its middle.
                    if(J<Across/2)
                    {
                        Facet(Upper[J+1],Lower[J+1],Lower[J]);
                        Facet(Upper[J],Upper[J+1],Lower[J]);
                    }
                    else
                    {
                        Facet(Upper[J],Lower[J+1],Lower[J]);
                        Facet(Upper[J],Upper[J+1],Lower[J+1]);
                    }
                    Facet(Hub,Upper[J+1],Upper[J]);
                    Facet(Root,Lower[J],Lower[J+1]);
                }
            }
            const V Foot=Dimple-V(0,0,1.5),Stalk(2.4,1.6,7.+.1*Height);
            int Stub[3]={},Cut[3]={};
            for(int J=0;J<3;++J)
            {
                const V Way=Heading(J*Tau/3.);
                Stub[J]=Put(Foot+Way*2.6,Way+N*.3,Dye(0x5d6b2a));
                Cut[J]=Put(Foot+Stalk+Way*1.6,Way+N*.6,Dye(0xa9b04a),.3);
            }
            for(int J=0;J<3;++J)
            {
                const int Next=(J+1)%3;
                Facet(Cut[J],Stub[Next],Stub[J]);Facet(Cut[J],Cut[Next],Stub[Next]);
            }
            Facet(Cut[2],Cut[1],Cut[0]);
        }
        // The agave. Every leaf arches over and swells before it runs out into its point. The
        // halves still keep their own corners along the midrib. 64.
        void Succulent(const FClip& Hue)
        {
            constexpr int Leaves=8,Steps=4;
            struct FLeaf {V Foot,Reach,Aside;};
            static constexpr double Along[]={0.,.3,.66,1.},Wide[]={0.,1.,.7,0.};
            TArray<FLeaf,TInlineAllocator<Leaves>> Rosette;
            for(int I=0;I<Leaves;++I)
            {
                const int K=Corner+6*I;
                Rosette.Add({Bed.P[K],Bed.P[K+2]-Bed.P[K],(Bed.P[K+4]-Bed.P[K+1])*.5});
            }
            const C Belly=Dye(Hue.Leaf),Tip=Dye(Hue.Light),Tones[]={Dye(Hue.Shade),Belly,FMath::Lerp(Belly,Tip,.5f),Tip};
            for(const FLeaf& Leaf:Rosette)
            {
                const V Edge=Leaf.Aside.GetSafeNormal(),Top=(Leaf.Reach^Leaf.Aside).GetSafeNormal(),Way=Leaf.Reach.GetSafeNormal();
                const double Arch=.24*Leaf.Reach.Size(),Lift=.36*Leaf.Aside.Size();
                for(double Hand:{-1.,1.})
                {
                    int Keel[Steps]={},Hem[Steps]={};
                    for(int J=0;J<Steps;++J)
                    {
                        const double T=Along[J];
                        const V At=Leaf.Foot+Leaf.Reach*T+Top*(Arch*T*(1.-T)),Face=Top-Way*(.24*(1.-2.*T))+N*.3;
                        const C Tone=Dimmed(Tones[J],Hand<0.?1.f:.84f);
                        Keel[J]=Put(At,Face-Edge*(.5*Hand),Tone,.25*T);
                        if(Wide[J]>0.)
                            Hem[J]=Put(At+Leaf.Aside*(Wide[J]*Hand)+Top*(Lift*Wide[J]),Face-Edge*(.1*Hand),Tone,.25*T);
                    }
                    auto Fold=[&](int A,int B,int D)
                    {
                        if(Hand<0.)Facet(A,D,B);
                        else Facet(A,B,D);
                    };
                    Fold(Keel[0],Hem[1],Keel[1]);
                    Fold(Keel[1],Hem[1],Hem[2]);Fold(Keel[1],Hem[2],Keel[2]);
                    Fold(Keel[2],Hem[2],Keel[3]);
                }
            }
        }
        // A cushion with a smooth rim. A stone also gets a brow, so it looks worn and not
        // pitched like a tent. 10, or 16 for a stone.
        void Cobble(double Radius,bool Stone)
        {
            constexpr int Most=10;
            const int Sides=Stone?8:Most;
            const FOutline Rim(Bed,P,Corner+1,6);
            const V Top=Bed.P[Corner],Slip(Top.X-P.X,Top.Y-P.Y,0);
            const C Crest=Bed.Colors[Corner];
            const double Height=((Top-P)|N)/N.Z,Round=.7+1.2*Height/Radius;
            const int Hub=Put(Top,N,Crest);
            int Low[Most]={},Brow[Most/2]={};
            for(int I=0;I<Sides;++I)
            {
                const double Share=double(I)/Sides;
                const V D=Rim.Way(Share);
                Low[I]=Put(Soil(D*Rim.Reach(Share),2.8),N+D*Round,Rim.Tone(Share));
            }
            if(!Stone)
            {
                for(int I=0;I<Sides;++I)Facet(Hub,Low[(I+1)%Sides],Low[I]);
                return;
            }
            for(int J=0;J<Sides/2;++J)
            {
                const double Share=(2.*J+.5)/Sides;
                const V D=Rim.Way(Share);
                Brow[J]=Put(Soil(D*(.62*Rim.Reach(Share))+Slip*.6,-.76*Height),N+D*.6,FMath::Lerp(Rim.Tone(Share),Crest,.7f));
            }
            Crown(Hub,Brow,Low,Sides);
        }
        // A flower spike with a second ring of florets over the gaps of its hem. It swells
        // before it tapers, where the rough one is a pyramid. 12.
        void Spike()
        {
            constexpr int Sides=4;
            const V Tip=Bed.P[Corner];
            const C Lip=Bed.Colors[Corner],Body=Bed.Colors[Corner+2];
            const double Sway=Bed.UV[Corner].Y;
            V Hem[Sides],Out[Sides],Base=V::ZeroVector;
            C Hues[Sides];
            double Give[Sides];
            for(int I=0;I<Sides;++I)
            {
                Hem[I]=Bed.P[Corner+1+I];
                Hues[I]=Bed.Colors[Corner+1+I];
                Give[I]=Bed.UV[Corner+1+I].Y;
                Base+=Hem[I]/double(Sides);
            }
            // The hem hangs at four heights along the stalk, but it leaves it level.
            const V Rise=Tip-Base;
            for(int I=0;I<Sides;++I)Out[I]=Hem[I]-Base-Rise*((Hem[I].Z-Base.Z)/Rise.Z);
            const int Peak=Put(Tip,N,Lip,Sway);
            int Lower[Sides]={},Upper[Sides]={};
            for(int I=0;I<Sides;++I)Lower[I]=Put(Hem[I],Out[I].GetSafeNormal()+N*.35,Hues[I],Give[I]);
            for(int I=0;I<Sides;++I)
            {
                const V Way=Out[I]+Out[(I+1)%Sides];
                Upper[I]=Put(Base+Rise*(I&1?.58:.47)+Way*.62,Way.GetSafeNormal()+N*.5,FMath::Lerp(Body,Lip,I&1?.3f:.6f),
                    .5*(Sway+.5*(Give[I]+Give[(I+1)%Sides])));
            }
            for(int I=0;I<Sides;++I)
            {
                const int Next=(I+1)%Sides;
                Facet(Peak,Upper[Next],Upper[I]);
                Facet(Upper[I],Lower[Next],Lower[I]);Facet(Upper[I],Upper[Next],Lower[Next]);
            }
        }
    };

    // These two wear M_Breeze instead. Alpha is light and UV0.X is sway.
    static void Toadstool(FReefMesh& Bed,FRandomStream& R,V Base,V Out,double Tall,C Cap,C Rim)
    {
        constexpr int Sides=10;
        const double Turn=R.FRandRange(0.,Tau),Wide=Tall*R.FRandRange(.42,.56);
        const V Neck=Base+Out*(Tall*.13)+V(0,0,Tall);
        const C Stalk=Dye(0xe9e2ff,.02f);
        const int K=Bed.P.Num();
        for(int I=0;I<3;++I)
        {
            const V D=Heading(Turn+I*Tau/3.);
            Bed.Vertex(Base+D*(Tall*.1)-V(0,0,4),D,FPaint(Stalk*.5f,0.f,0.f));
            Bed.Vertex(Neck+D*(Tall*.055),D,FPaint(Stalk,.03f,0.f));
            const int A=K+2*I,B=K+2*((I+1)%3);
            Bed.Tri(A,A+1,B+1);Bed.Tri(A,B+1,B);
        }
        // A bell with a soft shoulder over its lit hem. The shoulder has half as
        // many corners, which leaves more for the outline. The hem dips on two
        // sides, so no cap is quite round.
        const int Hub=K+6,Brow=Hub+1,Hem=Brow+Sides/2;
        Bed.Vertex(Neck+V(0,0,Wide*.5),V::UpVector,FPaint(Cap,.03f,0.f));
        for(int J=0;J<Sides/2;++J)
        {
            const double Angle=(2.*J+.5)*Tau/Sides;
            const V D=Heading(Turn+Angle);
            Bed.Vertex(Neck+D*(.66*Wide*(1.-.05*cos(2.*Angle+Turn)))+V(0,0,Wide*.3),(D*.7+V::UpVector).GetSafeNormal(),
                FPaint(FMath::Lerp(Cap,Rim,.4f),.03f,0.f));
        }
        for(int I=0;I<Sides;++I)
        {
            const double Angle=I*Tau/Sides,Wave=cos(2.*Angle+Turn);
            const V D=Heading(Turn+Angle);
            Bed.Vertex(Neck+D*(Wide*(1.-.05*Wave))-V(0,0,Wide*(.17+.05*Wave)),(D+V::UpVector*.35).GetSafeNormal(),FPaint(Rim,.03f,0.f));
        }
        for(int J=0;J<Sides/2;++J)
        {
            const int A=Hem+2*J,B=A+1,Next=Hem+(2*J+2)%Sides,Here=Brow+J,Beyond=Brow+(J+1)%(Sides/2);
            Bed.Tri(Hub,Beyond,Here);
            Bed.Tri(Here,B,A);Bed.Tri(Here,Next,B);Bed.Tri(Here,Beyond,Next);
        }
    }
    // Five hard faces under a slanting point. Every shoulder breaks at a height
    // of its own and every face takes its own share of the light, so the edges
    // stay as crisp as cut glass.
    static void Shard(FReefMesh& Bed,V Base,V Axis,double Turn,double Tall,C Body,C Tip)
    {
        constexpr int Sides=5;
        static constexpr double Break[Sides]={.74,.6,.7,.64,.79};
        static constexpr float Glint[Sides]={1.f,.76f,.9f,.7f,.84f};
        const double Girth=Tall*.17;
        const V U=(Axis^V::RightVector).GetSafeNormal(),W=Axis^U;
        auto Edge=[&](int Corner){const double A=Turn+Corner*Tau/Sides;return (U*cos(A)+W*sin(A))*Girth;};
        const V Foot=Base-Axis*7.,Peak=Base+Axis*Tall+Edge(0)*.45;
        for(int I=0;I<Sides;++I)
        {
            const int J=(I+1)%Sides,K=Bed.P.Num();
            const V From=Edge(I),To=Edge(J),Face=((From+To).GetSafeNormal()+Axis*.15).GetSafeNormal();
            const V Left=Base+From+Axis*(Tall*Break[I]),Right=Base+To+Axis*(Tall*Break[J]);
            const V Slant=((Right-Left)^(Peak-Left)).GetSafeNormal();
            const C Flat=Dimmed(Body,Glint[I]),Bevel=Dimmed(FMath::Lerp(Body,Tip,.25f),Glint[J]);
            Bed.Vertex(Foot+From*.85,Face,FPaint(Flat*.6f,0.f,0.f));
            Bed.Vertex(Foot+To*.85,Face,FPaint(Flat*.6f,0.f,0.f));
            Bed.Vertex(Left,Face,FPaint(Flat,0.f,0.f));
            Bed.Vertex(Right,Face,FPaint(Flat,0.f,0.f));
            Bed.Vertex(Left,Slant,FPaint(Bevel,0.f,0.f));
            Bed.Vertex(Right,Slant,FPaint(Bevel,0.f,0.f));
            Bed.Vertex(Peak,Slant,FPaint(Tip,0.f,0.f));
            Bed.Tri(K,K+2,K+3);Bed.Tri(K,K+3,K+1);Bed.Tri(K+4,K+6,K+5);
        }
    }

    // Plants one village as it looks from the path. Everything here folds away
    // by 44 metres while a patch is drawn to 66 from its centre, so patches
    // have to stay small.
    struct FGardener
    {
        static constexpr double Cell=2500.;
        const FParish& Home;
        const int Side;
        const FVector2D Corner;
        FRandomStream R;
        TArray<FReefMesh> Patches;
        // The hearts of the blooms in each patch, in the order they came up.
        TArray<TArray<int>> Hearts;
        // Bushes, fruit, stones and pads that may be finished later.
        TArray<FRough> Roughs;
        int Blades=0,Heads=0;

        explicit FGardener(const FParish& Parish):Home(Parish),
            Side(FMath::CeilToInt32(2.*(Parish.Hem+Brim)/Cell)),
            Corner(Parish.At-FVector2D(.5*Side*Cell,.5*Side*Cell)),R(27411+311*Parish.Town)
        {
            Patches.SetNum(Side*Side);
            Hearts.SetNum(Side*Side);
            Clip();
            Pave();
            Sow();
            Strew();
            Mow();
        }
    private:
        int Plot(FVector2D XY) const
        {
            const FVector2D Place=(XY-Corner)/Cell;
            const int X=FMath::Clamp(FMath::FloorToInt32(Place.X),0,Side-1);
            const int Y=FMath::Clamp(FMath::FloorToInt32(Place.Y),0,Side-1);
            return Y*Side+X;
        }
        FSprig Dig(int Lot,V Base,V Normal){return FSprig(Patches[Lot],Base,Normal,&Hearts[Lot]);}
        FSprig Dig(const FGround& G){return Dig(Plot(FVector2D(G.P)),G.P,G.N);}
        FSprig Dig(FVector2D XY)
        {
            return Dig(Plot(XY),ANightIsland::At(XY.X,XY.Y),ANightIsland::Normal(XY.X,XY.Y));
        }
        // Notes a piece just before it is drawn, and so where its corners will begin.
        void Note(ERough Form,const FSprig& Plant,double Size)
        {
            const int Lot=Plot(FVector2D(Plant.P));
            Roughs.Add({Form,Lot,Home.Town,Plant.P,Plant.N,Size,Patches[Lot].P.Num(),Patches[Lot].I.Num()});
        }
        void Pad(FSprig Plant,double Radius,double Height,C Rim,C Crest,ERough Form=ERough::Pad)
        {
            Note(Form,Plant,Radius);
            Plant.Cushion(R,Radius,Height,Rim,Crest);
        }
        bool Full() const
        {
            int Corners=0;
            for(const FReefMesh& Patch:Patches)Corners+=Patch.I.Num();
            return Corners>=3*Ration;
        }
        void Clip()
        {
            const FClip& Hue=Clipped[Home.Town];
            const FBlossom* Bud=Home.Town==0?&Blossoms[1]:Home.Town==8?&Blossoms[16]:nullptr;
            for(const FHedge& Hedge:Home.Hedges)
            {
                if(Full())break;
                const int Count=Hedge.Line.Num(),Lot=Plot(Hedge.Line[Count/2].At);
                FReefMesh& Bed=Patches[Lot];
                int Last=0;
                double Before=0.;
                for(int I=0;I<Count;++I)
                {
                    const FStation& Here=Hedge.Line[I];
                    const int Beat=Hedge.First+I;
                    const bool Head=I==0 && Hedge.Head,End=Head || (I==Count-1 && Hedge.Tail),Gap=!End && (Beat&1)!=0;
                    // Every second bush is a little smaller. The ends round off.
                    const double Grown=(Beat&1?.86:1.)*(1.+.07*sin(2.7*Beat+Home.Town))*(End?.64:1.),High=38.*Grown;
                    const V Out(Here.Side,0),Along(-Here.Side.Y,Here.Side.X,0);
                    // The larger bushes are lit as mounds and the smaller ones
                    // are the gaps between them. Neighbouring pieces only meet
                    // on top of a mound, where nothing leans.
                    const double Lean=End?(Head?-.8:.8):Gap?.38:0.,Back=End?(Head?.3:-.3)*High:0.;
                    const float Sun=End?.35f:Gap?0.f:float(.85+.15*sin(1.7*Beat+2.*Home.Town));
                    FSprig Bush=Dig(Lot,ANightIsland::At(Here.At.X,Here.At.Y),ANightIsland::Normal(Here.At.X,Here.At.Y));
                    const int K=Bush.Rib(Out,34.*Grown,High,Hue,Along*Lean,Along*Back,Sun);
                    for(int J=0;I>0 && J<4;++J)
                    {
                        // Cut from the flank of the larger bush to the crown of
                        // the smaller, so the light on a mound has no corners.
                        const int A=Last+J,B=K+J;
                        if((J<2)==(Grown<Before)){Bed.Tri(A,B,B+1);Bed.Tri(A,B+1,A+1);}
                        else {Bed.Tri(A,B,A+1);Bed.Tri(B,B+1,A+1);}
                    }
                    for(int J=1;End && J<4;++J)
                    {
                        if(Head)Bed.Tri(K,K+J,K+J+1);
                        else Bed.Tri(K,K+J+1,K+J);
                    }
                    // The far side of a gap leans the other way, which keeps
                    // the crease between two mounds sharp.
                    Last=Gap?Bush.Rib(Out,34.*Grown,High,Hue,Along*-Lean,V::ZeroVector,Sun):K;
                    Before=Grown;
                    if(!Bud || End || R.FRand()>.4f)continue;
                    const double Slide=R.FRandRange(-17.,17.),Turn=R.FRandRange(0.,Tau);
                    // The crown falls by .286 to either side. A bloom lies flat
                    // on it, and rays need a little room to arch back.
                    const V Neck=Bush.Soil(Out*Slide,.286*FMath::Abs(Slide)-High-(Bud->Form==EForm::Ray?1.8:.2));
                    const V Axis=Bush.N+Out*(.286*FMath::Clamp(.17*Slide,-1.,1.));
                    Bush.Bloom(Neck,Axis.GetSafeNormal(),5.2,*Bud,.3,Turn);
                    ++Heads;
                }
            }
            for(const FPiece& Piece:Home.Pieces)
            {
                if(Piece.Form>EPiece::Moss)continue;
                FSprig Plant=Dig(Piece.At);
                switch(Piece.Form)
                {
                case EPiece::Dome:
                    Note(ERough::Dome,Plant,Piece.Size);
                    Plant.Dome(R,Piece.Size,.7*Piece.Size,Hue);
                    break;
                case EPiece::Gourd:
                    Note(ERough::Gourd,Plant,Piece.Size);
                    Plant.Gourd(R,Piece.Size,.86*Piece.Size,Hue);
                    break;
                case EPiece::Agave:
                    Note(ERough::Agave,Plant,Piece.Size);
                    Plant.Agave(R,Piece.Size,Hue);
                    break;
                default:
                    const FHerbage Herb(Plant.P);
                    Pad(Plant,Piece.Size,.2*Piece.Size,Herb.Root,Herb.Moss);
                }
            }
        }
        // Painted pebbles, then pale stones along the last bends for anyone
        // who arrives at a run.
        void Pave()
        {
            const FMotif& Motif=Motifs[Home.Town];
            const FBlossom &Lead=Blossoms[2*Home.Town],&Guest=Blossoms[2*Home.Town+1];
            for(const FStation& Rest:Home.Mosaics)
            {
                const double Front=atan2(Rest.Side.Y,Rest.Side.X);
                auto Tile=[&](double A,double Far,double Wide,uint32 Hue)
                {
                    Pad(Dig(Rest.At+Toward(A)*Far),Wide,3.6,Dye(Hue)*.5f,Dye(Hue));
                };
                Tile(0.,0.,17.,Guest.Petal);
                for(int I=0;I<Motif.Arms;++I)
                for(int J=0;J<Motif.Steps;++J)
                {
                    const double T=(J+1.)/Motif.Steps;
                    Tile(Front+(double(I)/Motif.Arms+Motif.Curl*T)*Tau,FMath::Lerp(Motif.Inner,Motif.Outer,T),
                        FMath::Lerp(8.,14.,T),(I+J)&1?Lead.Blush:Lead.Petal);
                }
            }
            for(const FTrail& Trail:Home.Trails)
            for(double S=170.;S<FMath::Min(1900.,Trail.Length()-60.);S+=270.)
            for(double Hand:{-1.,1.})
            {
                const double Slip=R.FRandRange(-45.,45.),Wide=R.FRandRange(9.,15.);
                const FStation Here=Trail.Station(S+Slip);
                FGround G;
                if(Here.Fork || !Home.Read(G,Here.At+Here.Side*(Hand*(Kerb+6.)),Kerb-25.))continue;
                Pad(Dig(G),Wide,.62*Wide,Dye(0x6d6a7c),Dye(0xf1e8d8),ERough::Stone);
            }
        }
        void Sow()
        {
            for(const FDrift& D:Home.Beds)
            {
                if(Full())break;
                const bool Reeds=D.Kind>=Kinds;
                Scatter(D,Reeds?58.:44.,R,[&](FVector2D XY,double Heart)
                {
                    FGround G;
                    if(!Home.Read(G,XY,Kerb+26.) || Home.Covered(XY))return;
                    const FHerbage Herb(G.P);
                    if(Reeds)
                    {
                        // Even in seed this stays under half a crouched player.
                        const double Tall=FMath::Min(39.,R.FRandRange(27.,34.)*Herb.Tall);
                        Dig(G).Reed(R,Tall,Herb.Root,FMath::Lerp(Herb.Blade,Herb.Tip,.35f),Dye(0xffe9b8),Comb(G.P));
                        Blades+=6;
                        return;
                    }
                    // The other blossom creeps in from the edge.
                    const bool Guest=R.FRand()<.1+.24*(1.-Heart),Mossy=R.FRand()<.24f;
                    const double Vigour=R.FRandRange(23.,30.)*(.78+.22*Heart)*FMath::Lerp(1.,Herb.Tall,.35);
                    if(Mossy && Heart>.7)Pad(Dig(G),34.,6.,Herb.Root,Herb.Moss);
                    const FBlossom& Kind=Blossoms[Guest?D.Kind^1:D.Kind];
                    const int Lot=Plot(FVector2D(G.P)),Corners=Patches[Lot].P.Num(),Marks=Patches[Lot].I.Num();
                    const int Count=Dig(G).Flower(R,Kind,Vigour,Herb.Root,Herb.Blade,Comb(G.P)*.6);
                    Heads+=Count;
                    // Every head comes up as a stem of three corners and then a spike of five.
                    for(int K=0;Kind.Form==EForm::Spire && K<Count;++K)
                        Roughs.Add({ERough::Spike,Lot,Home.Town,G.P,G.N,0.,Corners+8*K+3,Marks+15*K+3});
                });
            }
        }
        // Petals lie where they fell, and maple leaves at the market. A few are
        // still in the air, and a moth hangs over each of the larger beds.
        void Strew()
        {
            const int Count=Home.Beds.Num();
            const bool Shedding=Home.Town==2 || Home.Town==3 || Home.Town==8;
            for(int K=0;Shedding && Count>0 && K<170;++K)
            {
                const FDrift& D=Home.Beds[K%Count];
                const FBlossom& Kind=Blossoms[D.Kind];
                const double A=R.FRandRange(0.,Tau),Far=R.FRandRange(.8,1.5),Size=R.FRandRange(3.8,5.8);
                const double Lift=R.FRandRange(50.,150.),Sway=R.FRandRange(5.,8.);
                const bool Flying=R.FRand()<.08f,Pale=R.FRand()<.5f;
                FGround G;
                if(!Home.Read(G,D.Spot(cos(A)*D.Long*Far,sin(A)*(D.Wide+50.)*Far),160.))continue;
                Dig(G).Petal(R,Size,Flying?Lift:1.3,Dye(Pale?Kind.Blush:Kind.Petal),Flying?Sway:0.);
            }
            for(const FDrift& D:Home.Beds)
            {
                const double U=D.Long*R.FRandRange(-.6,.6),W=D.Wide*R.FRandRange(-.5,.5);
                const double Lift=R.FRandRange(46.,72.),Turn=R.FRandRange(0.,Tau);
                FGround G;
                if(D.Long<240. || D.Kind>=Kinds || !Home.Read(G,D.Spot(U,W),Kerb+30.))continue;
                Dig(G).Moth(Lift,Turn,Dye(Blossoms[D.Kind^1].Blush));
            }
        }
        void Stand(const FGround& G,const FHerbage& Herb,double Grown)
        {
            const float Light=float(R.FRandRange(.15,.6));
            const int Count=R.RandRange(4,6);
            Dig(G).Tuft(R,Count,FMath::Min(30.,27.*Herb.Tall)*Grown,.095,.62,
                Herb.Root,FMath::Lerp(Herb.Blade,Herb.Tip,Light),Comb(G.P));
            Blades+=Count;
        }
        // Grass gathers along the roads and around the village and thins out
        // in both directions, so a garden has no visible border.
        void Mow()
        {
            const int Roads=Home.Trails.Num(),Darts=FMath::Min(225*Roads,900);
            for(int K=0;K<Darts && !Full();++K)
            {
                const FTrail& Trail=Home.Trails[K%Roads];
                const double Hand=(K/Roads)&1?1.:-1.,S=Trail.Length()*pow(double(R.FRand()),1.4);
                const double Luck=R.FRand(),Slip=R.FRand(),Wide=R.FRandRange(19.,36.);
                const FStation Here=Trail.Station(S);
                // Now and then a lobe of turf runs out over the worn earth.
                const bool Lobe=R.FRand()<.17f;
                const FVector2D XY=Here.At+Here.Side*(Hand*(Kerb+(Lobe?80.*Slip-95.:155.*Slip*Slip-5.)));
                FGround G;
                if(Here.Fork || !Home.Read(G,XY,Lobe?295.:Kerb-8.))continue;
                const FHerbage Herb(G.P);
                if(Luck>Herb.Thick*(.68+.32*sin(.0093*S+2.4*Hand+Home.Town)))continue;
                if(Lobe)
                    Pad(Dig(G),Wide,3.+.11*Wide,FMath::Lerp(Herb.Soil,Herb.Root,.3f),FMath::Lerp(Herb.Soil,Herb.Moss,.5f));
                else if(!Home.Taken(XY) && !Home.Covered(XY))
                    Stand(G,Herb,1.-.3*S/Trail.Length());
            }
            for(int K=0;K<2600 && !Full();++K)
            {
                const double A=R.FRandRange(0.,Tau),Far=pow(double(R.FRand()),1.3),Luck=R.FRand();
                const FVector2D XY=Home.At+Toward(A)*(Home.Hem-170.+2400.*Far);
                FGround G;
                if(!Home.Read(G,XY,Kerb) || Home.Taken(XY) || Home.Covered(XY))continue;
                const FHerbage Herb(G.P);
                const double Fade=1.-FMath::SmoothStep(700.,2150.,G.Rim);
                const double Clump=FMath::SmoothStep(-.9,.9,sin(.0071*XY.X+.0043*XY.Y)+.7*cos(.0096*XY.Y-.0037*XY.X));
                if(Luck>(.15+.85*Clump)*(.2+.8*Fade)*Herb.Thick)continue;
                if(K%7==0)Pad(Dig(G),38.,6.5,FMath::Lerp(Herb.Soil,Herb.Root,.4f),Herb.Moss);
                else Stand(G,Herb,.72+.28*Fade);
            }
        }
    };

    // Draws the tips of the petals, which Bloom leaves open. It runs once every
    // village is planted and has only the triangles that their rations left, so
    // it never moves a plant. The patches take turns, a bloom at a time. If the
    // triangles run out, the last flowers planted in each patch go without.
    // Returns what it spent.
    static int Unfurl(TArray<FReefMesh>& Patches,int First,const TArray<TArray<int>>& Hearts,int Spare)
    {
        int Spent=0;
        for(int Turn=0,Most=1;Turn<Most;++Turn)
        for(int K=0;K<Hearts.Num();++K)
        {
            Most=FMath::Max(Most,Hearts[K].Num());
            if(!Hearts[K].IsValidIndex(Turn) || Spent+Petals>Spare)continue;
            const int Rim=Hearts[K][Turn]+1;
            for(int I=0;I<Petals;++I)Patches[First+K].Tri(Rim+3*I,Rim+3*I+1,Rim+3*I+2);
            Spent+=Petals;
        }
        return Spent;
    }
    // Finishes rough pieces with triangles that the rations left, one kind after another. It
    // has no part in the planting either, so it never moves a plant. What goes without keeps
    // the form it was planted in, and a second round may still reach it. A piece takes no more
    // new corners than triangles, so all the villages together take fewer than 200,000.
    // Returns what it spent.
    static int Polish(TArray<FReefMesh>& Patches,TArray<FRough>& Roughs,int Spare)
    {
        int Spent=0;
        for(int Kind=0;Kind<int(ERough::Count);++Kind)
        for(FRough& Piece:Roughs)
        {
            if(Piece.Finished || int(Piece.Form)!=Kind)continue;
            const int Price=FFinisher::Price(Piece);
            if(Spent+Price>Spare)continue;
            FFinisher(Patches[Piece.Patch],Piece).Finish(Piece);
            Piece.Finished=true;
            Spent+=Price;
        }
        return Spent;
    }

    // These species have no asset. FNursery only keeps their transforms, and
    // Dress draws them. The number on a Drift is a blossom, then plain grass,
    // then whatever each village clips.
    static bool Handmade(FName Species)
    {
        const FName Plain(Species,0);
        return Plain=="Tussock" || Plain=="Moss" || Plain=="Plantain" || Plain=="Drift"
            || Plain=="Toadstool" || Plain=="Shard";
    }
    static void Dress(USceneComponent* Root,const TMap<FName,TArray<FTransform>>& Batches)
    {
        static constexpr uint32 Caps[]={0x8a5cf0,0x35b8b4,0xe06ab0},Rims[]={0xd9b8ff,0xa8fff0,0xffc2e6};
        static constexpr uint32 Prisms[]={0x53fff1,0x60b3fc,0xac83fa};
        FReefMesh Hills[Named],Skirts[Named],Lamps[Named];
        FRandomStream R(90217);
        const auto& Towns=ANightIsland::Places();
        for(const auto& Batch:Batches)
        {
            if(!Handmade(Batch.Key))continue;
            const FName Plain(Batch.Key,0);
            const bool Distant=Plain=="Drift",Fungus=Plain=="Toadstool",Crystal=Plain=="Shard";
            const bool Mossy=Plain=="Moss",Leafy=Plain=="Plantain";
            const int Mix=Batch.Key.GetNumber()-1;
            for(const FTransform& T:Batch.Value)
            {
                const V Base=T.GetLocation(),Size=T.GetScale3D();
                const V Up=T.GetRotation().GetUpVector(),Out=T.GetRotation().GetForwardVector();
                const FVector2D Here(Base);
                int Town=0;
                for(int I=1;I<Named;++I)
                    if(FVector2D::DistSquared(Towns[I].At,Here)<FVector2D::DistSquared(Towns[Town].At,Here))Town=I;
                if(Fungus)
                {
                    const int Hue=R.RandRange(0,2);
                    Toadstool(Lamps[Town],R,Base,Out,Size.X,Dye(Caps[Hue],.07f),Dye(Rims[Hue],.17f));
                    continue;
                }
                if(Crystal)
                {
                    const int Hue=R.RandRange(0,2);
                    Shard(Lamps[Town],Base,(Up+Out*.32).GetSafeNormal(),Base.X,Size.X,Dye(Prisms[Hue],.09f),Dye(0xd3fefa,.16f));
                    continue;
                }
                const FHerbage Herb(Base);
                if(Distant)
                {
                    C Crest=FMath::Lerp(Herb.Soil,Herb.Blade,.6f),Blush=FMath::Lerp(Herb.Soil,Herb.Blade,.3f);
                    if(Mix<Kinds)
                    {
                        Crest=Dye(Blossoms[Mix].Petal);
                        Blush=FMath::Lerp(Herb.Soil,Dye(Blossoms[Mix].Blush),.6f);
                    }
                    else if(Mix>Kinds)
                    {
                        const FClip& Clip=Clipped[Mix-Kinds-1];
                        Crest=FMath::Lerp(Dye(Clip.Leaf),Dye(Clip.Light),.45f);
                        Blush=Dye(Clip.Leaf);
                    }
                    FSprig(Hills[Town],Base,Up).Swell(R,Out,Size,Crest,Blush,FMath::Lerp(Herb.Soil*.88f,Crest,.2f));
                    continue;
                }
                FSprig Plant(Skirts[Town],Base,Up);
                if(Mossy)Plant.Cushion(R,34.*Size.X,9.*Size.X,Herb.Root,Herb.Moss);
                else if(Leafy)Plant.Rosette(R,26.*Size.X,Herb.Root,Herb.Blade);
                else Plant.Tuft(R,6,FMath::Min(30.,28.*Herb.Tall)*Size.X,.092,.62,Herb.Root,
                    FMath::Lerp(Herb.Blade,Herb.Tip,.35f),V(Out.X,Out.Y,0)*.24);
            }
        }
        int Facets=0;
        auto Lay=[&](const FReefMesh& Mesh,const TCHAR* Wear,float Range)
        {
            if(Mesh.P.IsEmpty())return;
            Facets+=Mesh.I.Num()/3;
            auto* Part=Mesh.Render(Root,Wear,false);
            Part->SetCullDistance(Range+float(Part->Bounds.SphereRadius));
            Part->bUseAsOccluder=false;
        };
        for(int I=0;I<Named;++I)
        {
            Lay(Hills[I],TEXT("Wind"),70000.f);
            Lay(Skirts[I],TEXT("Wind"),8400.f);
            Lay(Lamps[I],TEXT("Breeze"),12000.f);
        }
        UE_LOG(LogTemp,Display,TEXT("Distant gardens, collars and lamps add %d triangles"),Facets);
    }
}
void FNursery::Add(FName Species,V Base,FQuat Rotation,V Scale)
{
    Batches.FindOrAdd(Species).Emplace(Rotation,Base,Scale);
}
void FNursery::Add(FName Species,V Base,double Yaw,double Scale)
{
    Add(Species,Base,FQuat(V::UpVector,Yaw),V(Scale));
}
void FNursery::Graft(FName Species,V Base,double Yaw,double Scale,double Align)
{
    V Normal=FMath::Lerp(V::UpVector,ANightIsland::Normal(Base.X,Base.Y),Align).GetSafeNormal();
    Add(Species,Base,FQuat::FindBetweenNormals(V::UpVector,Normal)*FQuat(V::UpVector,Yaw),V(Scale));
}
void FNursery::Grove(V Base,double Spread,FRandomStream& R,bool Large)
{
    using namespace Flora;
    auto Edge=[](FVector2D XY)
    {
        const auto& Towns=ANightIsland::Places();
        double Best=1.e9;
        for(int I=0;I<Named;++I)Best=FMath::Min(Best,(Towns[I].At-XY).Size()-Towns[I].Flatten);
        return Best;
    };
    // Out in the country the wilds look after their own undergrowth.
    if(Edge(FVector2D(Base))>11000.)return;
    // Palms ask for a narrow skirt. Anything wider is a boulder. It lies along
    // its bearing from the plaza and may keep a cache on the seaward side, so
    // nothing taller than moss grows there.
    const bool Stone=Spread>70.,Leafy=FHerbage(Base).Lush>.35;
    const double Bearing=atan2(Base.Y,Base.X),Start=R.FRandRange(-PI,PI);
    const int Sites=Stone?FMath::Clamp(FMath::RoundToInt32(Spread*.08),7,15):(Large?7:4);
    for(int K=0;K<Sites;++K)
    {
        const double A=Start+(K+R.FRandRange(-.27,.27))*Tau/Sites,Turn=A-Bearing;
        const double Vigour=R.FRandRange(.82,1.22),Luck=R.FRand();
        // Soil and seed settle on the lee side. Some of the foot stays bare.
        if(Luck>.68+.3*cos(A-2.3))continue;
        const int Kind=Stone && cos(Turn)>.8?2:K%7;
        const double Girth=Stone?Spread/FMath::Sqrt(FMath::Square(.82*cos(Turn))+FMath::Square(sin(Turn))):Spread*1.02;
        const V P=Terrain(Base+Heading(A)*(Girth*(Kind==2 || Kind==5?.96:1.06)));
        const FVector2D XY(P);
        if(P.Z<35. || Edge(XY)<20. || ANightIsland::RoadDistance(XY)<Kerb+10. || ANightIsland::Normal(P.X,P.Y).Z<.84)continue;
        if(Kind==2 || Kind==5)Graft("Moss",P,A,Vigour,1.);
        else if(Kind==4)Graft("Plantain",P,A,Vigour,1.);
        // A chip off the boulder, ankle high and well sunk.
        else if(Kind==6 && Stone)Graft("Skerry",P-V(0,0,4.5),A+.7,Vigour*.21,.8);
        else if(Kind==6 && Leafy)Graft("Butterbur",P-V(0,0,7),A,Vigour*1.15,.57);
        else if(Kind==0 && Leafy)Graft("Fern",P-V(0,0,4),A,Vigour*1.7);
        else Graft("Tussock",P,A,Vigour*(Stone?1.12:1.),1.);
    }
}
void FNursery::Finish(USceneComponent* Root,bool Stage) const
{
    int Count=0,Groups=0;
    for(const auto& Batch:Batches)
    {
        FName Species=Batch.Key;
        if(Flora::Handmade(Species))continue;
        ++Groups;
        FString Art=Species.ToString();
        FString Path=FString::Printf(TEXT("/Game/Woodland/SM_%s.SM_%s"),*Art,*Art);
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
        if(!Mesh){UE_LOG(LogTemp,Error,TEXT("Missing island art %s"),*Path); continue;}
        auto* Instances=NewObject<UHierarchicalInstancedStaticMeshComponent>(Root->GetOwner(),NAME_None,RF_Transient);
        Instances->SetupAttachment(Root);
        Instances->SetMobility(Stage?EComponentMobility::Movable:EComponentMobility::Static);
        Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Instances->SetCanEverAffectNavigation(false);
        Instances->SetGenerateOverlapEvents(false);
        Instances->SetStaticMesh(Mesh);
        Instances->bAutoRebuildTreeOnInstanceChanges=false;
        Instances->InstancingRandomSeed=2317+Count;
        const bool Low=Species=="Caltha" || Species=="Cyclamen" || Species=="Gravel";
        const bool Bush=Species=="Fern" || Species=="Butterbur" || Species=="Willowherb";
        if(!Stage && (Low||Bush))
        {
            Instances->SetCullDistances(Low?4980:11700,Low?7100:16700);
            if(Low)Instances->SetCastShadow(false);
        }
        Instances->AddInstances(Batch.Value,false,false,false);
        Instances->RegisterComponent();
        Instances->BuildTreeIfOutdated(false,true);
        Instances->bAutoRebuildTreeOnInstanceChanges=true;
        Count+=Batch.Value.Num();
    }
    if(!Stage)Flora::Dress(Root,Batches);
    UE_LOG(LogTemp,Display,TEXT("Island garden. %d instances in %d groups."),Count,Groups);
}

// What can be seen of a village garden from beyond it, the pieces that glow,
// and a handful of plants from the library.
void Naturalize(FNursery& Set)
{
    using namespace Flora;
    for(int Town=0;Town<Named;++Town)
    {
        const FParish Home(Town);
        const FName Clipping("Drift",Kinds+2+Town);
        FRandomStream R(572411+Town);
        auto Mound=[&](FName Colour,FVector2D XY,double Turn,V Size)
        {
            const FQuat Tilt=FQuat::FindBetweenNormals(V::UpVector,ANightIsland::Normal(XY.X,XY.Y));
            Set.Add(Colour,ANightIsland::At(XY.X,XY.Y),Tilt*FQuat(V::UpVector,Turn),Size);
        };
        for(const FDrift& D:Home.Beds)
        {
            const double Bearing=atan2(D.Along.Y,D.Along.X);
            const FName Colour("Drift",D.Kind+1);
            Scatter(D,104.,R,[&](FVector2D XY,double Heart)
            {
                FGround G;
                if(!Home.Read(G,XY,Kerb+45.))return;
                const double Wide=R.FRandRange(38.,66.)*(.7+.3*Heart),Thin=Wide*R.FRandRange(.62,.95);
                const double High=R.FRandRange(8.,14.),Turn=Bearing+R.FRandRange(-.5,.5);
                Mound(Colour,XY,Turn,V(Wide,Thin,High));
            });
        }
        for(const FHedge& Hedge:Home.Hedges)
        {
            const int Count=Hedge.Line.Num();
            const FStation& Middle=Hedge.Line[Count/2];
            Mound(Clipping,Middle.At,atan2(Middle.Side.X,-Middle.Side.Y),V(33.*(Count-1),33.,29.));
        }
        for(const FPiece& Piece:Home.Pieces)
        {
            const V Base=ANightIsland::At(Piece.At.X,Piece.At.Y);
            switch(Piece.Form)
            {
            case EPiece::Dome:case EPiece::Agave:
                if(Piece.Size>33.)Mound(Clipping,Piece.At,Piece.Turn,V(.95*Piece.Size,.9*Piece.Size,.6*Piece.Size));
                break;
            case EPiece::Stone:Set.Graft("Skerry",Base-V(0,0,9),Piece.Turn,Piece.Size,.8);break;
            case EPiece::Fern:Set.Graft("Fern",Base-V(0,0,5),Piece.Turn,Piece.Size,.7);break;
            case EPiece::Basket:Set.Graft("Creel",Base,Piece.Turn,Piece.Size,.6);break;
            case EPiece::Toadstool:Set.Graft("Toadstool",Base,Piece.Turn,Piece.Size,0.);break;
            case EPiece::Shard:Set.Graft("Shard",Base,Piece.Turn,Piece.Size,.4);break;
            default:break;
            }
        }
    }
}

void PlantMeadow(TArray<FReefMesh>& Patches)
{
    using namespace Flora;
    const int First=Patches.Num();
    int Quills=0,Heads=0,Corners=0,Facets=0;
    TArray<TArray<int>> Hearts;
    TArray<FRough> Roughs;
    for(int Town=0;Town<Named;++Town)
    {
        const FParish Home(Town);
        FGardener Gardener(Home);
        int Planted=0;
        // Where each patch of this village went on the island's list.
        TArray<int> Place;
        Place.Init(INDEX_NONE,Gardener.Patches.Num());
        for(int K=0;K<Gardener.Patches.Num();++K)
        {
            FReefMesh& Patch=Gardener.Patches[K];
            if(Patch.P.IsEmpty())continue;
            Corners+=Patch.P.Num();
            Planted+=Patch.I.Num()/3;
            Place[K]=Patches.Add(MoveTemp(Patch));
            Hearts.Add(MoveTemp(Gardener.Hearts[K]));
        }
        for(FRough& Piece:Gardener.Roughs)
        {
            Piece.Patch=Place[Piece.Patch];
            Roughs.Add(Piece);
        }
        Quills+=Gardener.Blades;
        Heads+=Gardener.Heads;
        Facets+=Planted;
        UE_LOG(LogTemp,Display,TEXT("%s garden has %d roads, %d beds, %d hedges, %d ornaments and %d triangles"),
            ANightIsland::Places()[Town].Name,Home.Trails.Num(),Home.Beds.Num(),Home.Hedges.Num(),Home.Pieces.Num(),Planted);
    }
    // Rough pieces may take half of what is left, then the petals open, and whatever they leave
    // goes back to the pieces that are still rough.
    const int Spare=Named*Ration-Facets,Begun=Polish(Patches,Roughs,Spare/2);
    const int Tips=Unfurl(Patches,First,Hearts,Spare-Begun);
    const int Shaped=Begun+Polish(Patches,Roughs,Spare-Begun-Tips);
    Facets+=Tips+Shaped;
    int Fresh=-Corners,Finished=0;
    for(int K=First;K<Patches.Num();++K)Fresh+=Patches[K].P.Num();
    for(const FRough& Piece:Roughs)Finished+=Piece.Finished?1:0;
    Corners+=Fresh;
    UE_LOG(LogTemp,Display,TEXT("Petal tips take %d of the %d triangles the gardens left over"),Tips,Spare);
    UE_LOG(LogTemp,Display,TEXT("Finishing %d of %d bushes, fruit, stones and pads takes another %d triangles and %d vertices"),
        Finished,Roughs.Num(),Shaped,Fresh);
    UE_LOG(LogTemp,Display,TEXT("Island planted with %d grass blades and %d flowers. %d vertices, %d triangles in %d patches"),
        Quills,Heads,Corners,Facets,Patches.Num());
}
}
