#include "NightEvents.h"
#include "NightIsland.h"
#include "ReefGeometry.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"

// A continuous natural floor inside a vaulted spur. Broad openings on
// both ends, a lateral exit below the keystone, and a walkable crown.
//
// The art is a karst tor laid over the boxes: three bedded walls that are walked
// round their footprints, a stepped cap whose benches are the roof boxes, an arched
// vault that dips into the walls, two overhanging brows, and pinnacles that lean on
// the outer faces. Every piece is one woven grid, so the engraver gets continuous
// stone, and pieces close against each other by running into one another the way
// real beds do. Headless hosts use the same collision volumes as clients.
void ANightEvent::Cave()
{
    using namespace Reef;
    struct FKarst
    {
        // Sunlit, mid and shaded stone; the cap, its highlights and its fringe; what blooms on it; the crystal.
        uint32 Lit,Mid,Deep,Cap,CapLit,CapDeep,Bloom,Seam;
        // Ledge overhang, scallop width, scallop sharpness, fissure depth, dip of the beds, pinnacle height, fringe length.
        float Lip,Wave,Jag,Cut,Dip,Spire,Drape;
        // Girth and finish of what trails from the brows, facets of a crystal, growth on the cap (0 blades, 1 hummocks, 2 cubes).
        float Thread,Sheen;
        int Sides,Tuft;
    };
    static constexpr FKarst Looks[8]=
    {
        {0xa99fb0,0x63556d,0x2b2540,0x4f9a3a,0xa2d65a,0x24603a,0x2e7d43,0x6afda7,1.25f,.8f,.55f,.6f,0.f,.8f,1.1f,3.5f,.9f,6,1},    // Tea Terraces: many crisp terraces, tea bushes
        {0xc9dcee,0x72819c,0x303c5c,0xe6f0fa,0xffffff,0xa9c4e2,0xf6fbff,0x92faff,.7f,.7f,1.5f,1.3f,.9f,1.25f,.7f,11.f,.14f,6,1},   // Snowcap Ridge: frost-shattered teeth, drifts, icicles
        {0xc3a5b6,0x765873,0x392846,0x6fae4a,0xb9dc72,0x35733f,0xff9fcb,0xffb3dd,1.f,1.15f,.5f,.5f,-.4f,.9f,1.2f,3.5f,.9f,6,0},    // Blossom Wood: soft lobes, petals, wisteria
        {0xd99266,0x934e3f,0x43212e,0xd9792b,0xf7b24a,0x8e3a26,0xe5402f,0xffbd52,.9f,.6f,.8f,1.4f,.5f,1.05f,.9f,3.5f,.9f,5,0},     // Maple Vale: narrow fractured columns, leaf litter
        {0xe9a068,0xac5442,0x592334,0xe3a94f,0xf6cf7e,0xb86f35,0x8a9a4a,0xffd74d,1.6f,1.3f,.4f,.4f,-.7f,1.1f,.55f,3.f,.9f,4,0},    // Saffron Dunes: wind-cut undercuts, sand spills, dry scrub
        {0xdcb281,0x986551,0x4b2b33,0xd8b040,0xf5dc79,0x9a7426,0xfff0a0,0xffda75,.8f,1.4f,.45f,.5f,.3f,.7f,1.f,3.5f,.9f,6,0},      // Goldwind Downs: long rolling lobes, tall grass
        {0xa9d6d6,0x508492,0x1e4156,0xe9f3ee,0xffffff,0xaed3d6,0xdff6f2,0x4bffff,1.1f,.9f,.3f,.9f,0.f,.6f,.4f,8.f,.4f,4,2},        // Mirror salt flats: squat blocks, salt crust and cubes
        {0x9c88ba,0x544269,0x231a3c,0x4e7f8f,0x8fd6c4,0x2e3f6e,0xd98bff,0xc69dff,1.3f,1.f,.6f,.8f,-.5f,1.15f,1.6f,3.5f,.9f,3,0}    // Moonlit Marsh: drooping shelves, long vines, shards
    };
    const int Region=Number&7;
    const FKarst& Look=Looks[Region];
    // The two portals share a clear central lane but carry very different
    // loads of rock. Deterministic shoulder positions are used for collision
    // before any render-only work, including on a headless host.
    struct FShoulder {V Base; double Radius,Width,Height,Drift,Pitch;};
    TArray<FShoulder,TInlineAllocator<16>> Shoulders;
    FRandomStream Shape(50731+Number);
    const auto Floor=[&](double X,double Y)
    {
        const V P=WorldPoint(V(X,Y,0));
        return ANightIsland::Height(P.X,P.Y)-Origin.Z;
    };
    // Trace the crest on seven stations above the floor. Adjacent sloping
    // blocks meet at each station, avoiding steps in a running route.
    double Lies[7],Tops[7];
    for(int I=-3;I<=3;++I)
    {
        const double X=I*441.;
        const double Loft=1.-FMath::Abs(I)/3.;
        const double H=Floor(X,0);
        const double Ceiling=H+439.+Loft*165.;
        // Keep both portals and the side exit clear below the roof.
        for(int Side:{-1,1})
        {
            const bool Passage=Side<0 && !I;
            if(!Passage)Block(V(X,Side*(682.+Loft*87.),H+212),V(216,289,411));
        }
        Lies[I+3]=H;
        Tops[I+3]=Ceiling+256.+Loft*(27.*sin(.79*Number+I*1.6)+18.*cos(I+Number));
    }
    const auto PathTop=[&](double X)
    {
        const double T=FMath::Clamp(X/441.+3.,0.,6.);
        const int K=FMath::Min(5,int(T));
        return FMath::Lerp(Tops[K],Tops[K+1],T-K);
    };
    for(int K=-1;K<=6;++K)
    {
        const double L=K<0?-1545.:(K-3)*441.,R=K==6?1545.:(K-2)*441.;
        const V A(L,0,PathTop(L)),B(R,0,PathTop(R));
        const auto Tilt=FQuat::FindBetweenNormals(V::ForwardVector,(B-A).GetSafeNormal());
        Block((A+B)*.5-Tilt.RotateVector(V(0,0,126)),V(.5*(B-A).Size()+1.,802.,126.),Tilt);
    }
    struct FSpire {double At,Way,Out,Tall,Girth;};
    static constexpr FSpire Spires[]=
    {
        {-1175.,1.,26.,690.,80.},{-505.,1.,30.,1130.,96.},{285.,1.,20.,560.,74.},{905.,1.,30.,980.,92.},{1325.,1.,18.,760.,78.},
        {-1270.,-1.,28.,1040.,90.},{-655.,-1.,20.,600.,76.},{835.,-1.,26.,860.,84.},{1548.,1.,-325.,640.,74.},{-1548.,-1.,-300.,540.,70.}
    };
    const auto Swell=[](double Px){return FMath::Clamp(1.-FMath::Abs(Px)/1323.,0.,1.);};
    // Two tapered collision steps keep the walkable lip and tall outer
    // pinnacles consistent on render clients and a headless host.
    FRandomStream Pillars=Shape;
    for(const FSpire& S:Spires)
    {
        const double Px=S.At+Pillars.FRandRange(-25,25),Py=S.Way*(971.+87.*Swell(Px)+S.Out);
        const double Base=Floor(Px,Py),Tall=S.Tall*Look.Spire;
        (void)Pillars.FRandRange(0,6);
        Block(V(Px,Py,Base+Tall*.23),V(.73*S.Girth,.76*S.Girth,Tall*.30));
        Block(V(Px+.025*Tall*Look.Dip,Py+.03*Tall*S.Way,Base+Tall*.69),V(.45*S.Girth,.48*S.Girth,.168*Tall));
    }
    for(int Side:{-1,1})
    {
        static constexpr double Heights[8][4]={
            {105.,171.,242.,106.},{432.,286.,98.,195.},{112.,76.,155.,227.},{178.,481.,132.,273.},
            {175.,119.,309.,481.},{78.,164.,99.,67.},{163.,137.,223.,182.},{240.,350.,172.,111.}};
        static constexpr double Body[]={1.23,.85,1.09,.77,.97,1.38,.91,1.15};
        const int Bias=Side<0?-1:1;
        for(int K=0;K<4;++K)
        {
            const double Reach=(K==0 || K==3)?687.:422.;
            const double Px=Side*(K%3==0?1404.:1291.)+53.*cos(Region+.79*K);
            const double Py=(K<2?-1.:1.)*Bias*(Reach+38.*sin(K*2.9+Region));
            const V Root(Px,Py,PathTop(Px)-44.);
            const double Radius=(K%3==0?184.:222.)*Body[Region];
            const double Width=(K%3==0?189.:158.)*Body[Region];
            const double High=Heights[Region][K]*(Side<0?.69+.24*cos(2.3*K+Region):1.);
            const double Drift=FMath::Sign(Py)*High*(Region==1?.20:.067);
            const double Tilt=.17*sin(1.52*K+Region);
            Shoulders.Add({Root,Radius,Width,High,Drift,Tilt});
            Block(Root+V(0,Drift*.4,High*.37+20.),V(Radius*.71,Width*.72,High*.37+21));
            if(High>157.)
            {
                const double Point=Region==1?.37:.64;
                Block(Root+V(0,Drift*.8,High*.855+35.),V(Radius*Point,Width*Point,.126*High+5.));
            }
        }
    }
    // Long outcrops grow from one side of the ridge and break up the
    // straight perimeter. All dimensions are measured from the ground
    // here, so the silhouette survives even on sharply sloping sites.
    struct FButtress {double X,Y,RX,RY,High,Summit;};
    static constexpr FButtress Banks[8][6]=
    {
        // Rolling tea terraces fall away in broad benches.
        {{-1120,1025,651,456,1172,.70},{-198,1281,891,555,989,.69},{964,1009,774,456,620,.75},
         {-1237,-942,479,435,902,.58},{994,-1150,624,586,528,.72},{1378,-969,403,471,352,.65}},
        // Wind-carved glacier with a high, stepped cornice to the east.
        {{-1245,908,542,448,555,.60},{-352,1121,660,542,1024,.43},{814,1128,795,659,1583,.15},
         {-864,-1101,537,590,525,.49},{1221,-861,449,391,1076,.23},{1656,998,386,554,831,.33}},
        // Low blossom banks, overhung by a rounded stone island.
        {{-1148,876,617,411,702,.64},{-344,1262,881,691,642,.64},{822,1118,865,601,863,.65},
         {-1020,-913,512,452,609,.70},{997,-1007,647,517,379,.47},{1354,976,539,435,1067,.77}},
        // Jointed basalt columns emerging from the maple woods.
        {{-1012,889,461,377,1004,.78},{-538,1255,489,411,1428,.65},{1136,911,386,349,1130,.71},
         {-1187,-1058,506,399,1255,.66},{918,-1040,426,492,576,.66},{233,1100,532,524,1045,.66}},
        // Saffron's windblown ramp ends at a solitary hoodoo.
        {{-1207,966,589,450,1118,.77},{-410,1098,718,623,651,.51},{656,981,894,499,483,.44},
         {-868,-1219,521,510,632,.59},{1441,-899,352,410,1381,.67},{994,-1132,529,448,490,.48}},
        // Low grass-covered chalk ridges fan out toward the plain.
        {{-1119,1096,765,574,594,.60},{-181,1104,871,576,785,.58},{880,1186,914,629,923,.62},
         {-1161,-1040,662,532,832,.57},{911,-921,533,465,653,.42},{1449,1194,501,570,374,.61}},
        // Salt blocks: terraced opposite corners leave the centre exposed.
        {{-1435,1087,423,521,471,.78},{-258,893,808,427,364,.72},{1111,980,542,439,971,.79},
         {-1215,-902,582,405,1102,.81},{1194,-1015,488,502,405,.53},{698,1364,515,507,679,.72}},
        // A high, eroded spire splits off toward the marsh.
        {{-893,995,642,521,657,.61},{-372,1197,657,623,1524,.36},{562,894,581,423,1089,.50},
         {-1021,-997,625,504,756,.53},{986,-939,561,442,466,.56},{1350,954,536,441,734,.54}}
    };
    const auto RoundAt=[&](const FButtress& Spur,double H)
    {
        const double T=FMath::Clamp(H,0.,1.);
        double R=FMath::Lerp(1.,Spur.Summit,T);
        if(Region==1 || Region==7)R+=.05*sin(T*PI);
        if(Region==4)R+=.14*FMath::SmoothStep(.73,.84,T)-.19*sin(T*PI);
        if(Region==3 || Region==6)R+=.08*sin(T*PI);
        return R;
    };
    const auto LeanOf=[&](const FButtress& Spur)
    {
        const double Wave=cos(Region+Spur.X*.00514);
        return V(Spur.RX*.26*Wave,FMath::Sign(Spur.Y)*Spur.RY*.18*sin(Spur.X*.021+Region),0.);
    };
    for(const auto& Spur:Banks[Region])
    {
        const double Foot=Floor(Spur.X,Spur.Y);
        for(int Layer=0;Layer<3;++Layer)
        {
            const double R=.824*RoundAt(Spur,(Layer+.57)/3.);
            const double L=Foot+(Layer?Layer*Spur.High/3.-8.:-185.),H=Foot+(Layer+1)*Spur.High/3.-7.;
            Block(V(Spur.X,Spur.Y,.5*(L+H))+LeanOf(Spur)*((Layer+.5)/3.),V(Spur.RX*R,Spur.RY*R,.5*(H-L)));
        }
    }
    if(!LocalArt())return;

    const C Lit=Dye(Look.Lit,0.f),Mid=Dye(Look.Mid,0.f),Deep=Dye(Look.Deep,0.f),Glint=Dye(Look.Seam,0.f);
    const C Cap=Dye(Look.Cap,0.f),CapLit=Dye(Look.CapLit,0.f),CapDeep=Dye(Look.CapDeep,0.f),Bloom=Dye(Look.Bloom,0.f);
    const FPaint Prism(Look.Seam,.23f,.22f,.82f),Bright(Look.Seam,.28f,.3f,2.3f);
    const auto Mix=[](const C& A,const C& B,double T){return A+(B-A)*float(FMath::Clamp(T,0.,1.));};
    // Rock goes to the engraver, everything that grows or glows is one enamel draw.
    FReefMesh M,Dress;

    // The columns swell towards the middle and follow the terrain.
    const auto Bench=[](double Px){return FMath::Clamp(FMath::RoundToInt32(Px/441.),-3,3)+3;};
    const auto Sill=[&](double Px)
    {
        const double T=FMath::Clamp(Px/441.+3.,0.,5.999);
        return FMath::Lerp(Lies[int(T)],Lies[int(T)+1],T-int(T));
    };
    const auto Half=[&](double Px){return 393.+87.*Swell(Px);};
    // 1 across the side exit, whose ceiling runs out level to the lintel.
    const auto Gap=[](double Px){return 1.-FMath::SmoothStep(275.,320.,FMath::Abs(Px));};
    // Scallops: lobes that meet in sharp cusps, the way water flutes limestone.
    const auto Flute=[&](double Along,double Span,double Phase)
    {
        return FMath::Pow(FMath::Abs(sin(UE_DOUBLE_PI*Along/(Span*Look.Wave)+Phase)),double(Look.Jag));
    };
    // Underside of the roof. It crowns a little over the path and drops into the walls as haunches,
    // which only ever fills corners that are far above a head.
    const auto Brow=[&](double Px,double Py)
    {
        const double Edge=FMath::SmoothStep(974.,1440.,FMath::Abs(Px));
        const double Y=FMath::Clamp(Py/590.,-1.,1.);
        const double Span=1.-Y*Y;
        const double A=Py*.0086+Region*1.4;
        const double Fray=19.*sin(A)+13.*sin(A*2.4)+5.*cos(A*6.);
        return Edge*Span*(Fray-15.+28.*sin(Region+1.9*Y));
    };
    const auto Vault=[&](double Px,double Py)
    {
        const double Lean=FMath::Clamp(Py/(Half(Px)+44.),-1.,1.),Arch=Swell(Px),Drop=Py<0?1.-Gap(Px):1.;
        return Sill(Px)+443.+165.*Arch+(22.+18.*Arch)*(1.-Lean*Lean)-Drop*(104.+72.*Arch)*FMath::Square(Lean*Lean)+7.*sin(Px*.013+Py*.021+Number)+Brow(Px,Py);
    };
    // How far a point is from daylight: 1 deep in the tunnel, 0 on any outer face, at the mouths and above the vault.
    const auto Dark=[&](const V& P)
    {
        return (1.-FMath::SmoothStep(1050.,1560.,FMath::Abs(P.X)))*(1.-FMath::SmoothStep(20.,80.,FMath::Abs(P.Y)-Half(P.X)))*
               (1.-FMath::SmoothStep(40.,110.,P.Z-Sill(P.X)-443.-165.*Swell(P.X)));
    };

    // Crystal lodes are chosen first, because their light is painted into the stone around them.
    // Two sit low on the tunnel walls clear of the chest, one hangs from the keystone, the rest are lures.
    struct FLode {V Root,Aim;double Size;};
    const auto Lodge=[&](double Px,double Way,double Size)
    {
        const double Py=Way*(Half(Px)-4.);
        return FLode{V(Px,Py,Floor(Px,Py)+14.),V(.12*Way,-.58*Way,.8),Size};
    };
    const FLode Lodes[]={Lodge(330.,1.,185.),Lodge(-700.,-1.,160.),{V(-120.,-40.,Vault(-120.,-40.)+8.),V(.06,.1,-.99),120.},
                         Lodge(-1120.,1.,95.),Lodge(1010.,-1.,105.),{V(-306.,-1052.,Floor(-306.,-1052.)+24.),V(-.2,-.55,.81),110.}};

    // Painterly stone: cool and deep at the foot and in hollows, warm on sunlit edges and ledges,
    // banded along the dipping beds. Roughness and glow stay inside what the engraver reads as rock.
    const auto Tint=[&](const V& P,const V& N,double Hollow)->FPaint
    {
        const double Dim=Dark(P),Band=sin(P.Z/57.+Look.Dip*P.X/380.+Number)+.5*sin(P.Z/19.+P.Y/230.);
        const double Sun=.43+.3*FMath::Clamp(P.Z/780.,0.,1.)+.2*N.Z+.07*Band-FMath::Clamp(Hollow*.02,-.2,.34)-.2*Dim;
        C Tone=Sun<.5?Mix(Deep,Mid,Sun*2.):Mix(Mid,Lit,Sun*2.-1.);
        // Ledges in the open gather moss, snow, sand or salt, so the stone still reads capped where the cap is culled.
        Tone=Mix(Tone,CapDeep,.6*(1.-Dim)*FMath::SmoothStep(.7,.96,N.Z));
        double Shine=0.;
        for(const FLode& Lode:Lodes)Shine+=FMath::Exp(-V::DistSquared(P,Lode.Root)/FMath::Square(2.4*Lode.Size));
        Tone=Mix(Tone,Glint*.7f,.5*FMath::Min(Shine,1.));
        return FPaint(Tone,float(.9-.06*Dim),0.f);
    };
    const auto Stone=[&](int,int,const V& P,const V& N,double Hollow){return Tint(P,N,Hollow);};

    // One woven grid. Columns ^ rows faces out, so a builder only has to run its threads the right way.
    // Each knot learns how far it lies in a hollow, for paint to pool there. Rock is unwrapped along both
    // threads in cm and laid in bays of a few prints, each one whole part with its own wrap.
    const auto Sheet=[&](FReefMesh& Into,int Rows,int Cols,bool Ring,auto&& Where,auto&& Ink)
    {
        TArray<V> Knot,Face;
        TArray<FVector2D> Lie;
        Knot.SetNumUninitialized(Rows*Cols);
        Face.SetNumUninitialized(Rows*Cols);
        Lie.SetNumUninitialized(Rows*Cols);
        // A ring repeats its first column last, so the wrap has both sides of the seam.
        for(int Q=0;Q<Cols;++Q)for(int R=0;R<Rows;++R)Knot[R*Cols+Q]=Where(R,Ring && Q==Cols-1?0:Q);
        const auto Get=[&](int Tier,int File)->const V&
        {
            File=Ring?(File+Cols-1)%(Cols-1):FMath::Clamp(File,0,Cols-1);
            return Knot[FMath::Clamp(Tier,0,Rows-1)*Cols+File];
        };
        for(int R=0;R<Rows;++R)for(int Q=0;Q<Cols;++Q)
        {
            const int Id=R*Cols+Q;
            // Where rows pinch to a point or a seam, the knot below already knows which way is out.
            Face[Id]=((Get(R,Q+1)-Get(R,Q-1))^(Get(R+1,Q)-Get(R-1,Q))).GetSafeNormal(1.e-4,R?Face[Id-Cols]:V::UpVector);
            Lie[Id]=FVector2D(Q?Lie[Id-1].X+V::Dist(Knot[Id],Knot[Id-1]):0.,R?Lie[Id-Cols].Y+V::Dist(Knot[Id],Knot[Id-Cols]):0.);
        }
        constexpr int Bay=24;
        for(int From=0;From<Cols-1;From+=Bay)
        {
            const int Wide=FMath::Min(From+Bay,Cols-1)-From+1,First=Into.P.Num();
            FWrap Wrap;
            Wrap.First=First;
            for(int R=0;R<Rows;++R)for(int Q=From;Q<From+Wide;++Q)
            {
                const int Id=R*Cols+Q;
                const V Mean=(Get(R,Q-1)+Get(R,Q+1)+Get(R-1,Q)+Get(R+1,Q))*.25;
                Into.Vertex(Knot[Id],Face[Id],Ink(R,Q,Knot[Id],Face[Id],(Mean-Knot[Id])|Face[Id]));
                Wrap.At.Add(Lie[Id]);
                Wrap.Way.Add((Get(R,Q+1)-Get(R,Q-1)).GetSafeNormal(1.e-4,V::ForwardVector));
            }
            // Row by row every face reuses a knot that is already known, so the bay stays one part.
            for(int R=0;R+1<Rows;++R)for(int Q=0;Q+1<Wide;++Q)
            {
                const int A=First+R*Wide+Q;
                Into.Tri(A,A+Wide+1,A+1);
                Into.Tri(A,A+Wide,A+Wide+1);
            }
            if(&Into==&M)Into.Wraps.Add(MoveTemp(Wrap));
        }
    };

    // A wall: the footprint of its boxes walked anticlockwise with eased corners, then raised through
    // three undercut beds to the shoulder and closed over its spine. Faces that players brush past
    // (the tunnel, the side exit) keep within a hand of the boxes and are only pocketed inwards;
    // open faces weather boldly, with scree at the foot, scalloped ledges and fissures.
    const auto Wall=[&](double Centre,double Span,double Way)
    {
        const double Lap=4.*(Span+289.),Rift=1180.*Look.Wave;
        const int Posts=FMath::RoundToInt32(Lap/47.);
        struct {int Col=-1;FVector2D Spot,Out,Core;double Ground=0.,Crest=0.,Bold=0.;} Seen;
        Sheet(M,15,Posts+1,true,[&](int Row,int Col)
        {
            static constexpr double Rise[]={-.1,.05,.12,.15,.34,.38,.41,.435,.62,.665,.69,.715,.9,1.,1.};
            static constexpr double Proud[]={96.,70.,36.,10.,14.,40.,42.,4.,-2.,28.,30.,2.,8.,0.,0.};
            static constexpr double Spans[]={420.,300.,380.,260.};
            const double Run=Lap*Col/Posts;
            if(Col!=Seen.Col)
            {
                // The sheet asks for a whole column at a time, so the plan and one look at the ground serve all its rows.
                double D=Run;
                FVector2D Q;
                if(D<578.)Q=FVector2D(Span,D-289.);
                else if((D-=578.)<2.*Span)Q=FVector2D(Span-D,289.);
                else if((D-=2.*Span)<578.)Q=FVector2D(-Span,289.-D);
                else Q=FVector2D(D-578.-Span,-289.);
                const FVector2D Pin(FMath::Clamp(Q.X,74.-Span,Span-74.),FMath::Clamp(Q.Y,-215.,215.));
                Seen.Out=(Q-Pin).GetSafeNormal();
                Seen.Spot=FVector2D(Centre+Pin.X,Pin.Y)+Seen.Out*84.;
                Seen.Spot.Y+=Way*(682.+87.*Swell(Seen.Spot.X));
                Seen.Core.X=Centre+FMath::Clamp(Q.X,289.-Span,Span-289.);
                Seen.Core.Y=Way*(682.+87.*Swell(Seen.Core.X));
                const FVector2D Feel=Seen.Spot+Seen.Out*70.;
                const double Room=FMath::Max(FMath::Abs(Feel.Y)-Half(Feel.X),FMath::Abs(Feel.X)-1539.);
                const double Door=FMath::Max(FMath::Abs(Feel.X)-225.,Feel.Y);
                Seen.Bold=FMath::Lerp(.3,1.,FMath::Clamp(FMath::Min(Room,Door)/120.,0.,1.));
                Seen.Ground=Floor(Seen.Spot.X+Seen.Out.X*40.,Seen.Spot.Y+Seen.Out.Y*40.);
                Seen.Crest=Lies[Bench(Seen.Spot.X)]+623.;
                Seen.Col=Col;
            }
            if(Row==14)return V(Seen.Core.X,Seen.Core.Y,Seen.Crest);
            const int Bed=(Row+1)/4;
            const double Ledge=Proud[Row]*(Row>4 && Proud[Row]>20.?double(Look.Lip):1.);
            const double Gash=FMath::Max(0.,1.-FMath::Abs(FMath::Frac(Run/Rift+.37*Number)-.5)*Rift/60.)*(Row<13?1.:.4);
            // Never deeper than the vault reaches into the wall, so no fissure opens the hollow above it.
            const double Push=FMath::Max(Seen.Bold*(Ledge+34.*(Flute(Run,Spans[Bed],1.9*Bed+Number)-.6))
                -(1.-Seen.Bold)*30.*(1.-Flute(Run+31.*Row,170.,.9*Row))-46.*Look.Cut*Gash,-30.-58.*(Seen.Bold-.3));
            // Beds dip along the spur and swell and pinch, but the shoulder itself stays on its box.
            const double Tall=Seen.Crest-Seen.Ground,Sway=4.*Rise[Row]*(1.-Rise[Row]);
            return V(Seen.Spot.X+Seen.Out.X*Push,Seen.Spot.Y+Seen.Out.Y*Push,
                     Seen.Ground+Tall*Rise[Row]+Sway*(.05*Look.Dip*Seen.Spot.X+11.*sin(Run/270.+2.1*Bed)));
        },[&](int Row,int,const V& P,const V& N,double Hollow)
        {
            // A luminous mineral seam follows one bedding joint through the dark, in broken runs.
            const double Vein=Row==8?Dark(P)*FMath::SmoothStep(.1,.8,sin(P.X/150.+Number)):0.;
            FPaint Paint=Tint(P,N,Hollow);
            Paint.Color=Mix(Paint.Color,Glint,.7*Vein);
            Paint.Color.A=float(.07*Vein);
            return Paint;
        });
    };
    Wall(0.,1539.,1.);
    Wall(-882.,657.,-1.);
    Wall(882.,657.,-1.);

    // Two fluted eaves and a low ridge. Slight warping along the
    // shoulders leaves just a few centimetres of relief across the path.
    const auto Post=[](int Col){return (Col/69.-.5)*3071.;};
    const auto Fret=[&](double Px,double Way){return 13.*(Flute(Px+Way*90.,330.,Way)-.5);};
    const auto Roof=[&](int Row,int Col)
    {
        static constexpr double Out[]={-40.,18.,8.,26.,15.,-12.};
        const int Tier=Row<7?Row:14-Row;
        const double Px=Post(Col),Way=Row<7?-1.:1.,Top=PathTop(Px);
        if(Tier>5)return V(Px,Way*(Tier==6?430.:0.),Top);
        // Under the eave the slab tucks in below the vault, which closes the side exit and hides in the walls elsewhere.
        const double Low=Vault(Px,Way*762.);
        const double Pz=Tier==0?Low-12.:Tier==1?Low+30.:Tier==2?FMath::Lerp(Low,Top,.58):Top-(Tier==3?44.:Tier==4?9.:0.);
        return V(Px,Way*(802.+Out[Tier]+(Tier?Fret(Px,Way):0.)),Pz);
    };
    Sheet(M,15,70,false,Roof,Stone);

    // Brows over both mouths: a scalloped lip that juts past the end box and curls under to meet the vault.
    const auto Jut=[&](double Dir,double Py)
    {
        return Dir*(31.+(52.+39.*Flute(Py+Dir*140.,560.,Dir)+26.*cos(.011*Py+Number))*Look.Lip)*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(FMath::Square(Py/838.))));
    };
    for(const double Dir:{-1.,1.})
        Sheet(M,6,49,false,[&](int Row,int Col)
        {
            static constexpr double Belly[]={0.,.62,1.,.68,.86,0.},Climb[]={0.,.06,.3,.56,.83,1.};
            // Columns run to +Y, so rows climb on the +X mouth and descend on the other to face out.
            const int Lift=Dir>0?Row:5-Row;
            const double Px=Dir*1535.5,Py=-838.+Col*(1676./48.),Top=Tops[Dir>0?6:0]-(Col%48?0.:12.);
            const double Low=Vault(Px,Py)-9.-12.*Flute(Py,470.,Dir);
            return V(Px+(Lift?Jut(Dir,Py)*Belly[Lift]:-30.*Dir),Py,FMath::Lerp(Low,Top,Climb[Lift]));
        },Stone);

    // The vault, with rows gathered into the haunches. Over the side exit it reaches the lintel instead.
    Sheet(M,13,64,false,[&](int Row,int Col)
    {
        const double Px=-1549.+Col*(3098./63.),Swing=cos(UE_DOUBLE_PI*Row/12.),Reach=Half(Px)+44.;
        const double Py=Swing>0?Swing*Reach:Swing*FMath::Lerp(Reach,814.,Gap(Px));
        return V(Px,Py,Vault(Px,Py));
    },Stone);

    // Continuous dipped strata wrap the asymmetric buttresses. On the
    // frost side the beds erode to points; the salt deposits break square.
    for(const auto& Spur:Banks[Region])
    {
        constexpr int Sections=33;
        const double Foot=Floor(Spur.X,Spur.Y),Phase=Spur.X*.00685+Region;
        const double Power=Region==6?.42:Region==3?.66:.86;
        const V Axis=LeanOf(Spur);
        const auto SideShape=[&](double T){return FMath::Sign(T)*FMath::Pow(FMath::Abs(T),Power);};
        const auto Where=[&](int Row,int Col)
        {
            static constexpr double Rises[]={-.21,-.04,.08,.216,.221,.24,.43,.461,.49,.52,.75,.774,.80,.854,.95,.99,1.,1.};
            static constexpr double Pokes[]={1.02,1.,1.,1.008,1.018,.97,.96,.987,.994,.953,.97,.976,.987,.98,.96,.93,.70,0.};
            const double T=Rises[Row],Angle=UE_DOUBLE_TWO_PI*Col/(Sections-1.);
            const double Fracture=FMath::Pow(FMath::Abs(sin(4.*Angle+Phase+.7*T)),.39);
            const double R=Pokes[Row]*RoundAt(Spur,T)*(1.+.087*cos(3.*Angle+Phase+T)+.041*cos(8.*Angle-Phase)
                +.022*sin(13.*Angle-T)+.176*(Fracture-.79)+.037*sin(19.*T+Phase));
            const double DX=R*SideShape(cos(Angle))*Spur.RX,DY=R*SideShape(sin(Angle))*Spur.RY;
            const double Sway=FMath::Min(1.,Spur.High/600.)*R*(22.*sin(Angle+Phase)+14.*cos(3.*Angle-T)+5.*cos(11.*Angle+3.*Phase));
            const double Roll=FMath::Clamp(Spur.High/9.,28.,144.)*sin(Angle+Phase+.3*T)*T*(1.-T)*3.;
            const double Z=Row==0?Floor(Spur.X+DX,Spur.Y+DY)-156.:Foot+T*Spur.High+Sway+Roll;
            return V(Spur.X+DX,Spur.Y+DY,Z)+Axis*FMath::Max(0.,T);
        };
        Sheet(M,18,Sections,true,Where,[&](int Row,int,const V& P,const V& N,double Hollow)
        {
            FPaint Paint=Tint(P,N,Hollow);
            const double Bend=.43+.27*sin(.009*P.X+.7*Phase)+.17*cos(.015*P.Y-Phase)+.10*sin(.024*P.Y);
            const double Shade=.5+.5*sin(P.Z*.016+Phase+.012*P.X+.65*cos(.015*P.Y));
            Paint.Color=Mix(Paint.Color,Mid,.27*(1.-Shade));
            if(Row==4 || Row==8 || Row==12)Paint.Color=Mix(Paint.Color,Lit,Region==4?.69:.26);
            const double Coat=FMath::SmoothStep(Region==1?.38:.61,.97,N.Z);
            const C Growth=Mix(CapDeep,CapLit,Bend);
            Paint.Color=Mix(Paint.Color,Growth,Row>=15?.9:Coat*.79);
            Paint.Color.A=0.f;
            return Paint;
        });
        // Talus at the base and deposits on the crown soften the edge
        // against the open field. Seed per outcrop so no two crests repeat.
        FRandomStream Pebbles(19283+103*Region+int(Spur.X));
        const bool ByExit=Spur.Y<0.;
        for(int K=0;K<13;++K)
        {
            const double A=K*.487+Pebbles.FRandRange(-.22,.22);
            const double X=Spur.X+1.024*Spur.RX*SideShape(cos(A)),Y=Spur.Y+1.024*Spur.RY*SideShape(sin(A));
            if(FMath::Abs(Y)<589. || (ByExit && FMath::Abs(X)<415.))continue;
            const V Footing(X,Y,Floor(X,Y));
            const double Rubble=Pebbles.FRandRange(16.f,46.f);
            const FQuat Turn=FRotator(22.*cos(X),A*180./PI,7.*sin(Y)).Quaternion();
            M.Globe(Footing,V(Rubble*1.8,Rubble*1.3,Rubble*.83),Tint(Footing,V::UpVector,0.),8,Turn);
            if(Region==6 || Region==1)
            {
                for(int J=0;J<3;++J)
                {
                    const V Base=Footing+V(23.*sin(A+J),27.*cos(J),6.);
                    const double H=Rubble*(J?1.1:2.3),Width=H*.24;
                    const FQuat R=FRotator(21.+J*11.,A*180./PI+J*70.,0.).Quaternion();
                    Dress.Lathe(Base,-12.,H,Width,Width*.65,FPaint(0x8ccfd7,.27f,.04f),6,0,2*PI,R);
                    Dress.Lathe(Base,H,H+Width*2.,Width*.65,0.,FPaint(0xd7ffff,.27f,.04f),6,0,2*PI,R);
                }
            }
        }
        // Short shrubs and wildflowers, or powder and salt feathers.
        const V Peak=V(Spur.X,Spur.Y,Foot+Spur.High)+Axis;
        for(int K=0;K<10;++K)
        {
            const double Angle=Phase+.368*K,Length=Spur.Summit*Pebbles.FRandRange(.46f,.78f);
            const double W=Pebbles.FRandRange(24,49);
            const V P=Peak+Length*V(Spur.RX*cos(Angle),Spur.RY*sin(Angle),0.)-V(0,0,W*.29);
            if(Region==0 || Region==2 || Region==3 || Region==7)
            {
                Dress.Globe(P,V(W*1.15,W,W*.82),FPaint(K%2?Cap:CapDeep,.92f),9);
                if(Region==7 || (K%3 && Region!=0))
                {
                    const V Bulb=P+V(0,0,W*.88);
                    Dress.Globe(Bulb,V(W*.65,W*.74,W*.45),FPaint(Look.Bloom,.85f,0.f,Region==7?.48f:0.f),9);
                }
            }
            else if(Region==6)
                Dress.Box(P,V(W*.48,W*.39,W*.82),FPaint(0xd5f8f8,.41f),FRotator(14.,Angle*60.,18.).Quaternion());
            else if(Region==1)
                Dress.Globe(P,V(W*1.8,W*1.5,W*.74),FPaint(0xeffaff,.92f),9);
            else if(K<5 || Region==5)
                for(int J=0;J<5;++J)Dress.Lathe(P,-8.,W*1.75,7.,0.,FPaint(J%2?CapDeep:Bloom,.86f),5,0,2*PI,
                    FRotator(11.+J*6.,J*137.+K*69.,0.).Quaternion());
        }
    }
    // Pinnacles lean on the outer faces and flank the mouths off-centre. They root inside the walls and
    // taper before the shoulder, so the tall silhouette stands in air that nobody walks through.
    for(const FSpire& S:Spires)
    {
        const double Px=S.At+Shape.FRandRange(-25,25),Py=S.Way*(971.+87.*Swell(Px)+S.Out),Base=Floor(Px,Py);
        const double Tall=S.Tall*Look.Spire,Turn=Shape.FRandRange(0,6);
        Sheet(M,10,11,true,[&](int Row,int Col)
        {
            static constexpr double Rise[]={-.08,.07,.2,.33,.5,.62,.78,.9,.97,1.},Waist[]={1.15,1.04,.88,.98,.72,.8,.55,.5,.3,0.};
            // Stacked beds of three and five facets that turn as they climb, under a slanted chisel tip.
            const double Ang=UE_DOUBLE_TWO_PI*Col/10.,R=S.Girth*Waist[Row]*(1.+.16*cos(3.*Ang+Turn+.7*Row)+.08*cos(5.*Ang-Turn));
            const double Lean=Tall*Rise[Row]*Rise[Row];
            return V(Px+R*cos(Ang)+.06*Look.Dip*Lean,Py+R*sin(Ang)+.07*S.Way*Lean,Base+Tall*Rise[Row]-(Row>6?.5*R*cos(Ang-Turn):0.));
        },Stone);
    }

    // Dripstone. A negative length hangs, and winds the other way round so that it still faces out.
    const auto Drip=[&](V Root,double Len,double Girth)
    {
        const double Bend=Shape.FRandRange(-.5f,.5f);
        Sheet(M,5,8,true,[&](int Row,int Col)
        {
            static constexpr double Run[]={0.,.14,.46,.8,1.},Waist[]={1.7,1.,.6,.3,0.};
            const double Ang=(Len<0?-1.:1.)*UE_DOUBLE_TWO_PI*Col/7.,R=Girth*Waist[Row]*(1.+.14*cos(2.*Ang+9.*Bend));
            return Root+V(R*cos(Ang)+Bend*Girth*Run[Row],R*sin(Ang),Len*Run[Row]);
        },Stone);
    };
    for(int K=0;K<34;++K)
    {
        // Long teeth keep to the haunches and stubs to the crown; none comes down to a head.
        const double Px=Shape.FRandRange(-1430,1430),Py=Shape.FRandRange(-1,1)*(Half(Px)-30.),Near=FMath::Abs(Py)/Half(Px);
        const double Len=Shape.FRandRange(40,90)*(1.+1.6*Near*Near),Girth=Shape.FRandRange(11,19)*(1.+Near);
        Drip(V(Px,Py,Vault(Px,Py)+16.),-FMath::Min(Len,Vault(Px,Py)-Sill(Px)-220.),Girth);
    }
    for(int K=0;K<10;++K)
    {
        // Stalagmites hug the foot of the tunnel walls. The side exit and the chest stay clear.
        const double Px=Shape.FRandRange(-1380,1380),Way=K%2?1.:-1.,Py=Way*(Half(Px)-Shape.FRandRange(12,40));
        const double Len=Shape.FRandRange(60,170),Girth=Shape.FRandRange(14,24);
        if(Way<0?FMath::Abs(Px)<330.:FMath::Abs(Px-91.)<220.)continue;
        Drip(V(Px,Py,Floor(Px,Py)-14.),Len,Girth);
    }
    for(int K=0;K<14;++K)
    {
        // Small scree on the talus of the open faces, half buried.
        const double Way=K%2?1.:-1.,Px=Shape.FRandRange(-1500,1500),Py=Way*(971.+87.*Swell(Px)+Shape.FRandRange(95,150));
        const double Size=Shape.FRandRange(20,42),Spin=Shape.FRandRange(0,180);
        if(Way<0 && FMath::Abs(Px)<420.)continue;
        const V At(Px,Py,Floor(Px,Py)+.2*Size);
        M.Globe(At,V(1.3*Size,Size,.7*Size),Tint(At+V(0,0,Size),V(0,0,.6),0.),8,FRotator(Size-25.,Spin,0.).Quaternion());
    }
    // The sculpted ridgeline has a windward and lee side. Keep distinct
    // shapes even in silhouette, with the climbable route down the middle.
    for(const auto& Hill:Shoulders)
    {
        const int Sides=Region==6?13:Region==3?17:27;
        const auto Where=[&](int Row,int Col)
        {
            const double A=Col*UE_DOUBLE_TWO_PI/(Sides-1.);
            static constexpr double Rise[]={-.28,-.12,.1,.31,.38,.415,.68,.73,.78,.895,.984,1.,1.};
            static constexpr double Widths[]={.87,1.07,.98,.91,.97,.87,.86,.84,.91,.86,.76,.48,0.};
            const double R=Rise[Row],P=FMath::Max(0.,R);
            double Round=Widths[Row];
            if(Region==1)Round*=1.-.94*P*P;
            if(Region==3)Round*=.88+.19*P;
            if(Region==4)Round*=1.-.23*sin(PI*P)+.19*FMath::SmoothStep(.74,.86,P);
            if(Region==7)Round*=1.+.155*sin(2.8*PI*P);
            const double U=Hill.Base.Y*.016;
            const double Folds=(1.+.12*sin(3.*A+U+.9*R)+.057*cos(7.*A-U)+.024*cos(11.*A+R*3.));
            const double X=cos(A)*Round*Folds,Y=sin(A)*Round*Folds;
            const double H=R*Hill.Height+Hill.Pitch*Y*146.+R*Round*15.*cos(A*2.+U);
            return Hill.Base+V(Hill.Radius*X,Hill.Width*Y+Hill.Drift*P,H+42.);
        };
        Sheet(M,13,Sides,true,Where,[&](int Row,int,const V& P,const V& N,double Hollow)
        {
            FPaint Paint=Tint(P,N,Hollow);
            if(Row==4 || Row==8)Paint.Color=Mix(Paint.Color,Lit,Region==4?.67:.24);
            if(Row>=9 || N.Z>.75)Paint.Color=Mix(Paint.Color,Row==9?CapDeep:CapLit,Region==1 || Region==6?.88:.62);
            Paint.Color.A=0.f;
            return Paint;
        });
    }
    // The cap of moss, snow, sand or salt lies a few cm over the ridge, rolls over both eaves and
    // brows and hangs in scalloped tongues. The ridge shares the rock
    // material, with a continuous surface and mapped fine relief.
    Sheet(M,13,72,false,[&](int Row,int Col)
    {
        static constexpr double Wide[]={837.,841.,829.,788.,560.,270.,0.};
        const int Tier=Row<6?Row:12-Row;
        const double Way=Row<6?-1.:1.,Dir=Col?Col==71?1.:0.:-1.,Px=Post(FMath::Clamp(Col-1,0,69));
        const double Py=Way*(Wide[Tier]+(Tier<4?Fret(Px,Way):0.)),Hang=Look.Drape*(10.+58.*Flute(Px+Py,170.,2.*Way));
        const double Pz=PathTop(Px)+(Tier==0?-Hang:Tier==1?-.4*Hang:Tier==2?2.:5.+3.*sin(Px/83.+Py/127.))-32.*FMath::Abs(Dir);
        return V(Px+Dir*(10.+.86*FMath::Abs(Jut(Dir,Py))),Py,Pz);
    },[&](int,int,const V& P,const V& N,double Hollow)
    {
        // Sunlit patches on top, a deeper fringe, and drifts of petals, leaves, frost or salt.
        const double Patch=.5+.5*sin(P.X/190.+1.7*sin(P.Y/140.)+Number);
        C Tone=Mix(Mix(CapDeep,Cap,.25+.75*N.Z-.03*Hollow),CapLit,.7*Patch*N.Z);
        Tone=Mix(Tone,Bloom,1.6*(Patch-.62)*N.Z);
        return FPaint(Tone,.96f);
    });
    // A torn brow of soil and stone rolls over each end. It starts on
    // the roof, curls down into the wall, and carries the local growth.
    auto Shelf=[&](double Dir,double Y)
    {
        // Filter the rock's small ridges out of the overlying loam.
        const double J=FMath::Abs(Jut(Dir,Y)+Jut(Dir,Y-46.)+Jut(Dir,Y+46.))/3.;
        const double Edge=FMath::SmoothStep(681.,845.,FMath::Abs(Y));
        const double Snag=sin(.0062*Y+Region)+.6*cos(.014*Y-2.*Dir)+.35*cos(.035*Y);
        const double Drop=Region==4?94.:Region==1?47.:36.;
        return V(Dir*(1516.+J*.82+(35.+11.*Snag)*(1.-Edge)),Y,
                 Tops[Dir>0?6:0]-Drop-23.*Snag);
    };
    for(double Dir:{-1.,1.})
    {
        Sheet(M,9,68,false,[&](int Row,int Col)
        {
            const double Y=-838.+1676.*Col/67.;
            const V P=Shelf(Dir,Y);
            const int R=Dir>0?Row:8-Row;
            const double Depth=Tops[Dir>0?6:0]-P.Z;
            const double Scallop=Flute(Y+142.*Dir,319.,Region*.94);
            const double Edge=FMath::SmoothStep(520.,839.,FMath::Abs(Y));
            const double Dip=FMath::Max(10.,Depth)+(1.-Scallop)*17.+12.;
            const double Steps[]={-218.,-54.,5.,13.,21.,14.,-8.,-83.,-231.};
            const double Fall[]={1.,1.,.97,.78,.55,.22,.07,-.08,-.03};
            return V(P.X+Dir*(Steps[R]-Edge*37.),P.Y,
                Tops[Dir>0?6:0]+6.-Dip*Fall[R]+(3.+5.*Scallop)*sin(.021*Y+.19*Dir*R)-(R==8?28.:0.));
        },[&](int Row,int,const V& P,const V& N,double Hollow)
        {
            const int R=Dir>0?Row:8-Row;
            const double Bent=.5+.5*sin(P.Y*.014+sin(P.Y*.031));
            FPaint Paint=Tint(P,N,Hollow);
            const C Coat=Mix(CapDeep,CapLit,.16*R+.27*Bent-.09);
            Paint.Color=Mix(Paint.Color,Coat,Region==4?.24+.19*Bent:R>=4?.90:.50);
            if(Region==4)
            {
                const double Ochre=FMath::SmoothStep(-.4,.74,sin(.009*P.Y+Dir)+.58*cos(.028*P.Y));
                if(R==3 || R==2)Paint.Color=Mix(Paint.Color,CapLit,(R==3?.81:.38)*Ochre);
                if(R==4)Paint.Color=Mix(Paint.Color,Deep,.43*Ochre);
            }
            Paint.Color.A=0;
            return Paint;
        });
    }
    Relief(M);
    for(int K=0;K<104;++K)
    {
        // Growth gathers along the eaves and thins towards the middle of each bench.
        const double Px=(K%7-3)*441.+Shape.FRandRange(-185,185),Rim=K%3?Shape.FRandRange(520,770):Shape.FRandRange(60,480);
        const double Size=Shape.FRandRange(.7f,1.4f),Spin=Shape.FRandRange(0,360);
        const V Root(Px,(K%2?Rim:-Rim),PathTop(Px)+3.);
        const FQuat Lean=FRotator(20.*Size-21.,Spin,0.).Quaternion();
        if(Look.Tuft==0)
        {
            if(Rim<419. || (Region==4 && K%4))continue;
            for(int J=0;J<7;++J)
            {
                const FQuat Fold=FRotator(14.+J*6.,Spin+J*137.508,0.).Quaternion();
                const V Plant=Root+V(7.*cos(K+J*2.3),12.*sin(K-J*1.9),-7.);
                const double H=(Region==5?63.:32.)*Size*(.79+.19*cos(J*3.+K));
                Dress.Lathe(Plant,-14.,H,Size*(Region==5?3.:6.),.35,FPaint((K+J)%4?Bloom:CapLit,.95f),4,0,2*PI,Fold);
            }
        }
        else if(Look.Tuft==2)Dress.Box(Root+V(0,0,6.*Size),V(9.*Size),FPaint(Bloom,.3f),Lean);
        else if(K%3==0)Dress.Globe(Root,V(30.,24.,13.)*Size,FPaint(Bloom,.92f),8,Lean);
    }
    for(int K=0;K<36;++K)
    {
        // Vines, roots, icicles or salt trail from both brows and from the lintel of the side exit, above heads.
        const double Dir=K%3?(K%2?1.:-1.):0.,Slide=Shape.FRandRange(-1,1),Len=Look.Drape*Shape.FRandRange(45,105);
        const V Root=Dir!=0.?V(Dir*1535.5+.6*Jut(Dir,700.*Slide),700.*Slide,Vault(Dir*1535.5,700.*Slide)+4.)
                            :V(185.*Slide,-822.,Vault(185.*Slide,-822.)+28.);
        Dress.Lathe(Root,-Len,0.,0.,Look.Thread*(.7+.3*(K%4)),FPaint(K%4?CapDeep:Bloom,Look.Sheen),4);
    }
    // Build drapes in clusters with different lengths and gaps, then
    // fold each blade around a vein. The lower lip stays open for travel.
    for(const double Dir:{-1.,1.})
    {
        FRandomStream Growth(32751+315*Region+int(Dir));
        const uint32 Colors[][3]={
            {0x19462a,0x4c983e,0x91d453},{0x275e8b,0x72c9e4,0xedffff},
            {0x562249,0xd066ae,0xffbfdc},{0x71321c,0xe85c28,0xffbb47},
            {0x8b3b26,0xe18636,0xfbd078},{0x685324,0xb4a034,0xffdf69},
            {0x306882,0x82dbda,0xf7fff8},{0x163333,0x138a88,0x9ceedd}};
        const C Shade=Dye(Colors[Region][0],0),Light=Dye(Colors[Region][2],0),BodyTone=Dye(Colors[Region][1],0);
        const FPaint Wood(Colors[Region][0],.84);
        const auto Pick=[&](){return double(Growth.FRand());};
        auto Leaf=[&](V A,double Length,double Width,double Turn,const C& DyeA,bool Hanging)
        {
            const V Along(cos(Turn)*Dir,sin(Turn),0),Across(-Along.Y,Along.X,0);
            const V Rib=A+Along*(Length*.38)+V(0,0,(Hanging?-.26:.27)*Length);
            const V Peak=A+Along*(Length*(Hanging?.48:.84))+V(0,0,(Hanging?-.9:.51)*Length);
            const V L=Rib-Across*Width+V(0,0,Width*.39),R=Rib+Across*Width+V(0,0,Width*.39);
            const C Vein=Mix(DyeA,Light,.35);
            auto Face=[&](V At,V B,V D,C Color)
            {
                const auto Normal=((B-At)^(D-At)).GetSafeNormal();
                const int Index=Dress.P.Num();
                Dress.Vertex(At,Normal,FPaint(Mix(Shade,Color,.31),.88));
                Dress.Vertex(B,Normal,FPaint(Color,.78));
                Dress.Vertex(D,Normal,FPaint(Vein,.74));
                Dress.Tri(Index,Index+2,Index+1);
                Dress.Tri(Index,Index+1,Index+2);
            };
            Face(A,L,Rib,DyeA);Face(A,Rib,R,Vein);
            Face(L,Peak,Rib,Vein);Face(R,Rib,Peak,DyeA);
        };
        for(int Cluster=0;Cluster<11;++Cluster)
        {
            const double At=-735.+147.*Cluster+76.*(Pick()-.5);
            if(Region!=1 && Region!=6 && Pick()<.26)continue;
            const double Size=.46+.87*Pick();
            if(Region==4)continue; // The ochre seam is part of the mapped shelf.
            const int Count=5+int(7.*Pick());
            for(int I=0;I<Count;++I)
            {
                const double Y=At+(Pick()-.5)*185.;
                const double Scale=Size*(.41+.71*Pick());
                const V A=Shelf(Dir,Y)+V(Dir*(4.+8.*Pick()),0,7.+12.*Pick());
                const double Edge=FMath::SmoothStep(230.,600.,FMath::Abs(Y));
                const double Room=FMath::Max(31.,A.Z-Floor(Dir*1535.,Y)-290.);
                const C Hue=Mix(BodyTone,Light,.65*Pick());
                if(Region==1)
                {
                    const double R=Scale*(6.+21.*Pick());
                    const V Root=A+V(Dir*.4*R,0,-6.);
                    const double Len=FMath::Min(Room,Scale*(52.+186.*Pick()));
                    const FQuat Tilt=FRotator(0.,0.,(Pick()-.5)*13.).Quaternion();
                    Dress.Lathe(Root,-Len,-.18*Len,.46,R*.78,FPaint(Hue,.16,.34),6,0,2*PI,Tilt);
                    Dress.Lathe(Root,-.18*Len,15.,R*.78,1.4*R,FPaint(Mix(Hue,BodyTone,.42),.21,.24),6,0,2*PI,Tilt);
                    continue;
                }
                if(Region==6)
                {
                    const double Radius=Scale*(6.+18.*Pick());
                    const FQuat Axis=FRotator(Pick()*58.-18.,Pick()*50.,Pick()*82.-41.).Quaternion();
                    const V Root=A-V(Dir*14.,0.,40.);
                    const double Tall=Scale*(37.+66.*Pick());
                    Dress.Lathe(Root,-22.,Tall,Radius*1.3,Radius,FPaint(Hue,.18,.26),5,0,2*PI,Axis);
                    Dress.Lathe(Root,Tall,Tall+1.28*Radius,Radius,0.,FPaint(Light,.19,.24),5,0,2*PI,Axis);
                    continue;
                }
                const bool Meadow=Region==5,Flowers=Region==2,Marsh=Region==7;
                for(int K=0;K<(Meadow?9:5);++K)
                {
                    const double Spin=4.6*(Pick()-.5);
                    Leaf(A,Scale*(31.+64.*Pick()),Scale*(Meadow?3.:8.+10.*Pick()),Spin,
                         Mix(Shade,Hue,.45+.5*Pick()),K%3==0);
                }
                if(Meadow || Pick()>(Marsh?.53:Flowers?.75:.36))continue;
                const int Links=4+int(Pick()*6.);
                const double Len=FMath::Min(Room,Scale*(48.+Pick()*(Marsh?286.:Flowers?219.:141.))*(.92+.25*Edge));
                const double Drift=(Pick()-.5)*92.;
                V Old=A;
                for(int J=1;J<=Links;++J)
                {
                    const double U=double(J)/Links;
                    const V AtLeaf=A+V(Dir*(12.+14.*sin(PI*U)),Drift*U+9.*sin(4.1*U),-U*Len);
                    Dress.Rod(Old,AtLeaf,Scale*(2.9-2.*U),Wood,4);
                    const double AngleA=(J%2?1.:-1.)*(.44+Pick());
                    const double LengthA=(22.+28.*Pick())*(1.-.51*U)*Scale;
                    const C Visible=Mix(Shade,Hue,.35+Pick()*.64);
                    Leaf(AtLeaf,LengthA,LengthA*.32,AngleA,Visible,true);
                    if(Flowers || (Marsh && Pick()<.27))
                    {
                        const int Petals=Flowers?6:3;
                        for(int P=0;P<Petals;++P)
                        {
                            const double Turn=2.*PI*P/Petals+U;
                            const C Pink=Mix(Bloom,Dye(0xffdcff,0),.14+.69*Pick());
                            Leaf(AtLeaf,LengthA*.79,LengthA*.16,Turn,Pink,true);
                        }
                    }
                    Old=AtLeaf;
                }
            }
        }
    }
    for(const FLode& Lode:Lodes)
        for(int K=0;K<7;++K)
        {
            // One tall crystal and a fan of lesser ones from the same root, bright at the tips.
            const FQuat Lean=FQuat::FindBetweenNormals(V::UpVector,(Lode.Aim+(K?.62:0.)*Shape.VRand()).GetSafeNormal());
            const double Tall=Lode.Size*(K?double(Shape.FRandRange(.28f,.72f)):1.),R=.16*Tall+6.;
            const V Foot=Lode.Root+(K?.13*Lode.Size:0.)*Shape.VRand();
            Dress.Lathe(Foot,-24.,Tall,R,.84*R,Prism,Look.Sides,0,2*PI,Lean);
            Dress.Lathe(Foot,Tall,Tall+1.7*R,.84*R,0.,Bright,Look.Sides,0,2*PI,Lean);
        }
    Draw(Dress);
    for(int K=0;K<3;++K)
    {
        // The two wall lodes and the keystone cluster light the tunnel. Unshadowed and short-ranged.
        auto* Lamp=Reef::Make<UPointLightComponent>(RootComponent);
        Lamp->SetCastShadows(false);
        Lamp->SetLightColor(Dye(Look.Seam));
        Lamp->SetRelativeLocation(Lodes[K].Root+Lodes[K].Aim*(.8*Lodes[K].Size));
        Lamp->SetAttenuationRadius(K==2?700.f:880.f);
        Lamp->SetIntensity(K==2?1900.f:2800.f);
        Lamp->MaxDrawDistance=9120;
    }
}
