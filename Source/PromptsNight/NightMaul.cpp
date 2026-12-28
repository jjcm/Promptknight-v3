#include "NightMaul.h"

using namespace Reef;
namespace ShoalArt
{
namespace MaulArt
{
    constexpr double Tau=UE_DOUBLE_TWO_PI;
    constexpr double Hub=65.,Squat=.96;
    constexpr double Heel=-11.4,Throat=33.6;
    // Columns round the struck plates, the forged head and its scalloped hems.
    // The last two have one in the middle of every corner and every flat.
    constexpr int Facets=36,Girdle=40,Scallop=48;
    // Where along its length a stroke starts to close on a round tip.
    constexpr double Taper=.94;
    struct FTurning { double Along,Radius; FPaint Dye; };
    struct FStroke { V At,Up; double Wide,Tall; };

    static FPaint Blend(FPaint A,FPaint B,double T)
    {
        const float U=float(FMath::Clamp(T,0.,1.));
        return FPaint(FMath::Lerp(A.Color,B.Color,U),FMath::Lerp(A.Rough,B.Rough,U),FMath::Lerp(A.Metal,B.Metal,U));
    }

    // One smooth sheet over a grid. The outside is column cross row. Shared
    // vertices take area-weighted normals, so broad faces stay flat and the
    // narrow bevels carry the highlight. Start a new sheet for a hard crease.
    // Light has the last word on every normal, for a strip that is lit rounder
    // than it is cut.
    template<class FForm,class FGlaze,class FLight>
    static void Drape(FReefMesh& Out,int Rows,int Columns,bool Closed,FForm&& Form,FGlaze&& Glaze,FLight&& Light)
    {
        const int Base=Out.P.Num(),FirstIndex=Out.I.Num();
        bool Trimmed=false;
        for(int Row=0;Row<Rows;++Row)
        for(int K=0;K<Columns;++K)
            Out.Vertex(Form(Row,K),V::ZeroVector,Glaze(Row,K));
        auto Face=[&](int A,int B,int D)
        {
            // Poles and tapered tips collapse an edge. Leave out the sliver.
            const V Area=(Out.P[D]-Out.P[A])^(Out.P[B]-Out.P[A]);
            if(Area.SizeSquared()<1.e-10){Trimmed=true;return;}
            Out.Tri(A,B,D);
            for(int Id:{A,B,D})Out.N[Id]+=Area;
        };
        for(int Row=0;Row+1<Rows;++Row)
        for(int K=0;K<(Closed?Columns:Columns-1);++K)
        {
            const int Near=Base+Row*Columns+K,Next=Base+Row*Columns+(K+1)%Columns;
            Face(Near,Next+Columns,Next);
            Face(Near,Near+Columns,Next+Columns);
        }
        for(int Row=0;Row<Rows;++Row)
        {
            // The pole of a dome and the point of a stroke are a whole row drawn in to
            // one spot. Every face that ends there shares its normal, or the point would
            // break up into facets.
            const int First=Base+Row*Columns;
            V Pole(0.);
            if(Out.P[First].Equals(Out.P[First+1],.0001) && Out.P[First].Equals(Out.P[First+Columns-1],.0001))
                for(int K=0;K<Columns;++K)Pole+=Out.N[First+K];
            for(int K=0;K<Columns;++K)
                Out.N[First+K]=Light((Pole.IsZero()?Out.N[First+K]:Pole).GetSafeNormal(1.e-16),Row,K);
        }
        if(Trimmed)
        {
            // A taper can leave unused columns with no incident faces.
            // Compact this sheet after computing normals, without welding
            // vertices across creases or disturbing earlier sheets.
            TArray<int,TInlineAllocator<128>> Used;
            Used.SetNumZeroed(Out.P.Num()-Base);
            for(int J=FirstIndex;J<Out.I.Num();++J)Used[Out.I[J]-Base]=1;
            int Next=Base;
            for(int K=Base;K<Out.P.Num();++K)if(Used[K-Base])
            {
                Used[K-Base]=Next;
                if(Next!=K)
                {
                    Out.P[Next]=Out.P[K];
                    Out.N[Next]=Out.N[K];
                    Out.Colors[Next]=Out.Colors[K];
                    Out.UV[Next]=Out.UV[K];
                }
                ++Next;
            }
            for(int J=FirstIndex;J<Out.I.Num();++J)Out.I[J]=Used[Out.I[J]-Base];
            Out.P.SetNum(Next,EAllowShrinking::No);
            Out.N.SetNum(Next,EAllowShrinking::No);
            Out.Colors.SetNum(Next,EAllowShrinking::No);
            Out.UV.SetNum(Next,EAllowShrinking::No);
        }
    }
    template<class FForm,class FGlaze>
    static void Drape(FReefMesh& Out,int Rows,int Columns,bool Closed,FForm&& Form,FGlaze&& Glaze)
    {
        Drape(Out,Rows,Columns,Closed,Form,Glaze,[](V Smooth,int,int){return Smooth;});
    }

    // A turned part. The profile climbs its axis.
    static void Spin(FReefMesh& Out,V Base,V Axis,int Sides,std::initializer_list<FTurning> Profile)
    {
        const FQuat Frame=FQuat::FindBetweenNormals(V::UpVector,Axis);
        const FTurning* Cut=Profile.begin();
        Drape(Out,int(Profile.size()),Sides,true,[&](int Row,int K)
        {
            const double A=Tau*K/Sides;
            return Base+Frame.RotateVector(V(cos(A)*Cut[Row].Radius,sin(A)*Cut[Row].Radius,Cut[Row].Along));
        },[&](int Row,int){return Cut[Row].Dye;});
    }

    // A domed pearl, drop or rivet. It starts just under the surface that
    // carries it, so no triangle is spent on the half that nobody sees. Its
    // outline falls between the first two rings, so both of those are cut fine.
    // The others halve as they climb. They carry the normals of the true dome,
    // and the broad facets of the crown stay hidden. Takes four rows or more.
    // Depth deepens the upper side of a clear stone and lights the lower one.
    static void Cabochon(FReefMesh& Out,V Heart,V Axis,double Radius,double Height,int Sides,int Rows,FPaint Rim,FPaint Crown,double Depth=0.)
    {
        const FQuat Frame=FQuat::FindBetweenNormals(V::UpVector,Axis);
        int Below=0,Wide=0;
        for(int Row=0;Row<Rows;++Row)
        {
            const bool Pole=Row+1==Rows;
            const int First=Out.P.Num(),Count=Pole?1:Sides>>FMath::Max(0,Row-1);
            const double Rise=FMath::Lerp(-.36,UE_DOUBLE_HALF_PI,double(Row)/(Rows-1)),Girth=Pole?0.:cos(Rise);
            for(int K=0;K<Count;++K)
            {
                const double A=Tau*K/Count;
                const V Spoke=Frame.RotateVector(V(cos(A)*Girth,sin(A)*Girth,0.));
                Out.Vertex(Heart+Spoke*Radius+Axis*(sin(Rise)*Height),(Spoke/Radius+Axis*(sin(Rise)/Height)).GetSafeNormal(),
                    Blend(Rim,Crown,1.6*Row/(Rows-1)-Depth*Spoke.Z));
            }
            // Sew to the ring below, which has as many columns, twice as many
            // or all that meet at the pole.
            for(int K=0;Row && K<Wide;++K)
            {
                const int Near=Below+K,Next=Below+(K+1)%Wide;
                const int Over=First+K*Count/Wide,Beyond=First+((K+1)*Count/Wide)%Count;
                Out.Tri(Near,Beyond,Next);
                if(Over!=Beyond)Out.Tri(Near,Over,Beyond);
            }
            Below=First;
            Wide=Count;
        }
    }

    // A half-round bead bedded just below the surface it follows. The bed grows
    // shallow with the bead, or the surface would cut a closing tip short. A point
    // has one colour, as it has one normal.
    template<class FCourse>
    static void Bead(FReefMesh& Out,int Steps,int Sides,FPaint Foot,FPaint Crown,FCourse&& Course)
    {
        TArray<FStroke,TInlineAllocator<72>> Line;
        for(int J=0;J<=Steps;++J)Line.Add(Course(double(J)/Steps));
        Drape(Out,Steps+1,Sides,false,[&](int Row,int K)
        {
            const FStroke& Here=Line[Row];
            const V Along=Line[FMath::Min(Row+1,Steps)].At-Line[FMath::Max(Row-1,0)].At;
            const V Across=(Here.Up^Along).GetSafeNormal();
            const double A=UE_DOUBLE_PI*K/(Sides-1);
            return Here.At+Across*(Here.Wide*cos(A))+Here.Up*(Here.Tall*sin(A)-FMath::Min(.12,.3*Here.Tall));
        },[&](int Row,int K){return Blend(Foot,Crown,Line[Row].Wide>.0001?sin(UE_DOUBLE_PI*K/(Sides-1)):.6);});
    }
    // Close a stroke on a round tip.
    static double Tip(double T)
    {
        return FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(FMath::Max(0.,(T-Taper)/(1.-Taper)))));
    }
    // Rows keep an even pace as far as the tip and share its curve over the
    // last few steps, so it closes as an arc and not as a wedge.
    static double Stride(double Q,int Steps,int Close=4)
    {
        const double Late=(Q-1.)*Steps+Close;
        return Late<=0.?Taper*Q*Steps/(Steps-Close):Taper+(1.-Taper)*sin(UE_DOUBLE_HALF_PI*Late/Close);
    }

    // The lacquered core draws in at the waist. Both shod ends carry the
    // weight and stand proud of the relief, so neither wall nor floor rubs it.
    static double Waist(double X){return 9.55+.006*X*X;}
    static double Haft(double Z){return 2.4+.5*FMath::SmoothStep(36.,50.,Z);}

    // A soft square about the strike axis, from the flank up to the crown.
    // Power two is a circle. Columns crowd into the corners, where it bends.
    static V Contour(double Turn,double Power)
    {
        const double Y=cos(Turn),Z=sin(Turn);
        const double Reach=pow(pow(FMath::Abs(Y),Power)+pow(FMath::Abs(Z),Power),-1./Power);
        return V(0,Y*Reach,Z*Reach*Squat);
    }
    static double Spread(int K,double Power=3.,int Count=Facets)
    {
        const double A=Tau*K/Count;
        return A+.08*(Power-2.)*sin(4.*A);
    }
    // The rims are seen end on, against the sky. There each column turns the outline
    // by nearly as much as the next, or the corners would show a few broad facets.
    static double Brim(int K)
    {
        const double A=Tau*K/Girdle;
        auto Press=[](double X){return FMath::Sign(X)*pow(FMath::Abs(X),.55);};
        return FMath::Atan2(Press(sin(A)),Press(cos(A)));
    }
    // The same soft square, addressed by distance along the blow and height.
    static V Flank(double X,double W)
    {
        const double Radius=Waist(X),Rise=FMath::Abs(W)/(Radius*Squat);
        return V(X,Radius*pow(1.-Rise*Rise*Rise,1./3.),Hub+W);
    }
}

void Tidebreaker(FReefMesh& Out,uint32 Accent,FReefMesh& Grip,FReefMesh& Shaft)
{
    using namespace MaulArt;
    // M_Lacquer projects its brush grain from world space above a roughness
    // of .25. Hold every coat to .42 or the grain swims through each swing.
    const FPaint Brass(0xf0a53c,.3f,.5f,.1f),Gilt(0xffd079,.25f,.46f,.14f),Bronze(0x84472a,.38f,.4f);
    const FPaint Dawn(0xe04d2e,.27f,.04f),Ember(0xb0292d,.26f,.04f),Wine(0x561531,.3f,.06f);
    const FPaint Steel(0x8299a3,.3f,.6f),Pale(0xe6efe9,.24f,.55f),Foam(0xfff0cf,.28f,.04f,.1f);
    const FPaint Jade(0x188c81,.22f,.06f),Abyss(0x0b4454,.25f,.08f);
    const FPaint Hide(0x1f7377,.4f),Seam(0x0d3540,.42f),Cord(0xf4dca9,.42f),Twine(0xbf8f58,.42f);
    const uint32 Hue=(Accent&0xffffff)?(Accent&0xffffff):0x7dffe0;
    const FPaint Pearl(Hue,.2f,.04f,1.3f),Vein(Hue,.26f,.08f,.7f);
    // The edge of a clear stone, where the light has furthest to come.
    const FPaint Deep(Vein.Color*.42f,Vein.Rough,Vein.Metal);
    // Worn metal. The high edges of the relief are bright and the hollows keep their patina.
    const FPaint Glint=Blend(Gilt,Foam,.3),Patina=Blend(Brass,Bronze,.55);
    auto Grow=[](auto& Data,int Extra){Data.Reserve(Data.Num()+Extra);};
    Grow(Out.P,5054);Grow(Out.N,5054);Grow(Out.Colors,5054);Grow(Out.UV,5054);Grow(Out.I,24060);

    // Lacquer core, lit from above like the evening and shaded at the shoes.
    Drape(Out,7,Girdle,true,[&](int Row,int K)
    {
        const double X=5.*Row-15.;
        return V(X,0,Hub)+Contour(Spread(K,3.,Girdle),3.)*Waist(X);
    },[&](int Row,int K)
    {
        const double Sky=sin(Spread(K,3.,Girdle));
        return Blend(Sky<0.?Blend(Ember,Wine,-Sky):Blend(Ember,Dawn,Sky),Wine,Row%6?0.:.65);
    });

    for(double End:{-1.,1.})
    {
        const double Lip=End>0.?19.8:21.;
        // Turning with the end keeps the outside of every ring facing out.
        auto Plate=[&](double X,double Radius,double Turn,double Power=3.)
        {
            return V(End*X,0,Hub)+Contour(End*Turn,Power)*Radius;
        };
        // Each shoe laps further along the four corners, where the head meets
        // a wall first. The hollows between them frame the crown and flanks. Its
        // hem is rolled over, and behind the roll it is drawn up to the shoulder.
        // From there it drops all but straight into the groove. The floor has other
        // columns, and a slanted wall would meet it in a ragged line.
        Drape(Out,6,Scallop,true,[&](int Row,int K)
        {
            constexpr double Run[]={0.,.1,.48,1.},Lift[]={-.2,.62,1.05,.94};
            const double Turn=Spread(K,3.,Scallop);
            if(Row>3)return Plate(Row==4?16.72:16.8,Row==4?12.36:11.95,Turn);
            const double Edge=14.5-2.6*pow(.5-.5*cos(4.*Turn),1.25);
            return Plate(Edge+Run[Row],Waist(Edge)+Lift[Row],Turn);
        },[&](int Row,int){return Row%5==0?Bronze:Row==1?Brass:Row==2?Glint:Row==3?Patina:Gilt;});
        // Lacquer fills the groove behind it and runs in under both walls.
        Drape(Out,2,Girdle,true,[&](int Row,int K){return Plate(Row?17.73:16.6,12.15,Brim(K));},
              [&](int,int){return Wine;});
        // The rim turns over its shoulder in a true quarter round.
        Drape(Out,8,Girdle,true,[&](int Row,int K)
        {
            constexpr double Girth[]={12.05,12.4,12.4,12.26,11.88,11.35,10.65,10.3};
            const double Reach[]={17.65,17.85,Lip-1.4,Lip-.7,Lip-.19,Lip,Lip-.15,19.1};
            return Plate(Reach[Row],Girth[Row],Brim(K));
        },[&](int Row,int){return Row%7==0?Bronze:(Row==2 || Row==6)?Brass:Row==4?Glint:Gilt;});
        for(int J=0;J<4;++J)
        {
            // A round-headed rivet on every lobe.
            const V Corner=Contour(Tau*(J+.5)/4.,3.);
            const V Normal=V(-.33*End,Corner.Y,1.085*Corner.Z).GetSafeNormal();
            Cabochon(Out,V(End*13.55,0,Hub)+Corner*11.5,Normal,.86,.46,16,4,Bronze,Glint);
        }
        if(End>0.)
        {
            // A whirlpool cut in the striking plate rolls a glint through the
            // swing. The plate stands clear of its shoe and lands first.
            constexpr double Cut[]={0.,0.,0.,.05,.3,.3,.1,0.,0.};
            Drape(Out,2,Facets,true,[&](int Row,int K){return Plate(19.3,Row?9.6:10.55,Spread(K));},
                  [&](int,int){return Vein;});
            Drape(Out,9,Facets,true,[&](int Row,int K)
            {
                constexpr double Reach[]={19.1,20.1,20.5,20.55,20.45,20.45,20.6,21.,21.};
                constexpr double Girth[]={9.7,9.55,9.,8.,6.2,4.3,2.9,2.3,0.};
                constexpr double Power[]={3.,3.,2.9,2.6,2.25,2.05,2.,2.,2.};
                constexpr double Twist[]={0.,0.,0.,0.,.26,.56,.8,.88,.88};
                return Plate(Reach[Row]+Cut[Row]*cos(Tau*K/4.),Girth[Row],Spread(K,Power[Row])-Twist[Row],Power[Row]);
            },[&](int Row,int K){return Row<2?Steel:Blend(Steel,Pale,Cut[Row]>0.?.5+.5*cos(Tau*K/4.):.9);});
        }
        else
        {
            // The stern is the end its owner sees. One swell peels off a corner
            // of the shoe and winds in to a pearl, all sunk below the rim.
            Drape(Out,4,Facets,true,[&](int Row,int K)
            {
                constexpr double Reach[]={19.25,18.95,18.8,18.8},Girth[]={10.5,8.6,5.,0.};
                constexpr double Power[]={3.,2.7,2.1,2.};
                return Plate(Reach[Row],Girth[Row],Spread(K,Power[Row]),Power[Row]);
            },[&](int Row,int){return Blend(Abyss,Jade,Row/2.);});
            constexpr int Coils=64;
            Bead(Out,Coils,5,Bronze,Glint,[&](double Q)
            {
                // The swell starts slim and out of sight inside the rim, below
                // zero, and slides out from under it. Reach is where it runs
                // and Bend is how square it is there.
                auto Run=[](double At){return At<0.?10.5-15.*At:10.5-7.6*pow(At,.85);};
                auto Bend=[&](double At){return FMath::Min(1.,FMath::Square(Run(At)/10.5));};
                // Rows close up toward the middle, where it winds tightest, and
                // crowd into the corners, where a square turns twice as fast.
                const double T=Stride(Q,Coils),Even=FMath::Lerp(-.065,1.,T*(.72+.28*T));
                const double S=Even-.14*Bend(Even)*sin(6.*Tau*Even)/(1.5*Tau),Reach=Run(S);
                const V Swirl=Contour(Tau*(.625-1.5*S),2.+Bend(S))*Reach;
                return FStroke{V(-18.75-.5*pow(Reach/10.5,3.),0,Hub)+Swirl,V(-1,0,0),
                    (S<0.?.95+8.*S:.95-.6*S)*Tip(T),(.8-.4*FMath::Max(0.,S))*Tip(T)};
            });
            Cabochon(Out,V(-19.2,0,Hub),V(-1,0,0),1.95,1.45,32,5,Deep,Pearl,.3);
        }
    }

    // One breaking wave on each flank, running with the blow.
    for(double Side:{-1.,1.})
    {
        auto Curl=[](double Turn,double Reach){return V(4.6+cos(Turn)*Reach,.6+sin(Turn)*Reach,0);};
        auto Over=[](double S){return 4.4-2.4*pow(S,2.2);};
        auto Under=[](double S){return 4.45+1.65*FMath::Exp(-3.*S);};
        auto Lay=[&](V Mark,double Wide,double T,double Lift=0.)
        {
            V At=Flank(Mark.X,Mark.Y);
            V Up=(Flank(Mark.X,Mark.Y+.1)-At)^(Flank(Mark.X+.1,Mark.Y)-At);
            At.Y*=Side;
            Up.Y*=Side;
            Up=Up.GetSafeNormal();
            return FStroke{At+Up*Lift,Up,Wide*Tip(T),(.28+.42*Wide)*Tip(T)};
        };
        // Both strokes start under the lip of a shoe. They are stoutest there, as a
        // branch is at its trunk, and so grow out of the lip and do not just stop
        // against it.
        auto Root=[&](V Mark,double Wide,double Away)
        {
            const double Weld=FMath::Exp(-FMath::Square(Away/.9));
            FStroke Here=Lay(Mark,Wide+.32*Weld,0.);
            Here.Tall+=.38*Weld;
            return Here;
        };
        // Sea glass fills the hollow. Its rim runs under the main stroke, then
        // crosses to the undertow. It changes over where the two strokes all
        // but touch, so that no bare edge shows between them.
        Drape(Out,3,20,true,[&](int Row,int K)
        {
            const double U=Side>0.?1.-K/20.:K/20.;
            const double Rim=FMath::Lerp(Over(.8*U),Under(FMath::Max(0.,2.278*U-1.139)),FMath::SmoothStep(.64,.76,U));
            const FStroke Seat=Lay(Curl(Tau*(1./3.-U),.5*Row*Rim),0.,0.);
            return Seat.At+Seat.Up*.16;
        },[&](int Row,int){return Blend(Jade,Abyss,.5*Row);});
        constexpr int Swell=54,Ebb=27;
        // The swell rises from under the stern shoe, stands and rolls over. Its rows
        // gather at the root, where it bends the most.
        Bead(Out,Swell,5,Bronze,Glint,[&](double Q)
        {
            constexpr double Stand=Taper*13./(Swell-4);
            const double T=Stride(Q,Swell);
            if(T<Stand)
            {
                const double Rise=T/Stand,Far=Rise*(.35+.65*Rise);
                const V Path=FMath::CubicInterp(V(-14.2,-3.6,0),V(17,-2,0),Curl(Tau/3.,Over(0.)),V(14,8,0),Far);
                return Root(Path,FMath::Lerp(.3,.82,Far),17.*Far);
            }
            // Rows close up as the curl tightens. Past the crossing it lies on
            // the glass, and climbs onto it before the glass can swallow its tip.
            const double U=(T-Stand)/(1.-Stand),S=U*(.82+.18*U),Clear=FMath::SmoothStep(.5,.68,S);
            return Lay(Curl(Tau*(1./3.-1.25*S),Over(S)),FMath::Lerp(.82,.36,S)-.05*Clear,T,.14*Clear);
        });
        // The undertow draws back below it and closes the ring. Its tip runs in
        // under the swell, so two steps are enough to end it.
        Bead(Out,Ebb,5,Bronze,Gilt,[&](double Q)
        {
            constexpr double Draw=Taper*7./(Ebb-2);
            const double T=Stride(Q,Ebb,2);
            if(T<Draw)
            {
                const double Rise=T/Draw,Far=Rise*(.4+.6*Rise);
                const V Path=FMath::CubicInterp(V(14.2,-3.9,0),V(-6.5,-.2,0),Curl(-Tau/6.,Under(0.)),V(-6.4,-1.5,0),Far);
                return Root(Path,FMath::Lerp(.3,.6,Far),6.5*Far);
            }
            const double S=(T-Draw)/(1.-Draw);
            return Lay(Curl(-Tau*(1./6.+.439*S),Under(S)),FMath::Lerp(.6,.28,S),T);
        });
        const FStroke Eye=Lay(Curl(0.,0.),0.,0.);
        Cabochon(Out,Eye.At+Eye.Up*.35,Eye.Up,1.2,.9,28,5,Deep,Pearl,.3);
        for(V Drop:{V(9.9,5.2,.6),V(11.4,4.,.46),V(12.4,2.3,.34)})
        {
            const FStroke Seat=Lay(Drop,0.,0.);
            Cabochon(Out,Seat.At,Seat.Up,1.04*Drop.Z,.62*Drop.Z,12,4,Foam,Foam);
        }
    }

    // A crest saddle caps the haft where it comes through the head. It swells
    // from the stern to a rolled lip that breaks the gap between the shoes, so
    // the profile leans into the blow from either side.
    Bead(Out,11,9,Bronze,Glint,[&](double Q)
    {
        // Close to the point both girths grow in step with the run, which draws
        // it out like a thorn. Rows gather there. The lacquer is drawn a hair
        // proud of its own curve between rows, so the saddle sits up as much.
        const double T=pow(Q,1.35),X=-13.4+18.7*T;
        return FStroke{V(X,0,Hub+Squat*Waist(X)+.03),V::UpVector,2.*T*pow(T*T+.03,-.21),3.16*T*pow(T*T+.06,.25)};
    });
    // Each end of the roll turns in over its lip to a dark cove and a round
    // boss. The saddle ends inside it, too narrow to break through the cove.
    Spin(Out,V(5.3,0,76),V::RightVector,24,
        {{-1.96,1.02,Bronze},{-2.2,1.42,Brass},{-1.99,1.76,Glint},{-1.5,1.9,Gilt},
         {1.5,1.9,Gilt},{1.99,1.76,Glint},{2.2,1.42,Brass},{1.96,1.02,Bronze}});
    for(double Side:{-1.,1.})
        Cabochon(Out,V(5.3,1.87*Side,76),V(0,Side,0),1.26,.68,18,4,Bronze,Glint);

    // The socket throws two langets down the haft, fore and aft, against the
    // bending load of a blow. Its flare finishes well inside the core. Columns
    // crowd toward the langets, whose tips bend hardest. The cut edge of the hem
    // runs in as far as the sleeve, so no gap shows round the windows.
    Drape(Out,9,36,true,[&](int Row,int K)
    {
        constexpr double Run[]={0.,.15,.7},Lift[]={0.,.3,.5};
        constexpr double High[]={48.9,51.,52.9,54.4,55.8,57.9},Girth[]={3.5,3.81,4.64,5.71,6.36,6.9};
        const double A=Tau*K/36.-.16*sin(Tau*K/18.);
        const double Foot=47.4-5.4*pow(FMath::Abs(cos(A)),5.);
        const double Radius=!Row?2.45:Row<3?Haft(Foot)+Lift[Row]:Girth[Row-3];
        return V(cos(A)*Radius,sin(A)*Radius,Row<3?Foot+Run[Row]:High[Row-3]);
    },[&](int Row,int){return Row%8==0?Bronze:Row==7?Blend(Brass,Bronze,.28):(Row==2 || Row==5)?Gilt:Brass;});
    // A captive piston. Join the hub to the collar with a continuous
    // brass core under a lacquered shroud. The upper sleeve retracts
    // just inside the lower ferrule on a short strike.
    Spin(Shaft,V(0.),V::UpVector,18,
        {{0.,2.11,Bronze},{.9,2.15,Gilt},{3.1,2.14,Brass},{4.,2.15,Gilt},{7.,2.15,Wine},
         {10.,2.16,Ember},{13.,2.16,Wine},{14.,2.19,Brass},{16.,2.18,Gilt},{18.,2.16,Bronze}});
    // The sleeve begins in a rolled lip and ends out of sight in the socket.
    Spin(Out,V(0.),V::UpVector,18,
        {{41.45,2.17,Bronze},{41.55,2.45,Brass},{41.9,2.6,Glint},{42.4,2.58,Brass},
         {43.2,2.51,Wine},{51.5,2.61,Ember}});

    // One hide strap climbs the grip with a pale cord bedded in its seam. The
    // cord sits low, clear of the palm. Both ends run out beneath a ferrule.
    constexpr int Sides=20,Wraps=12,Laps=(Wraps+1)*Sides+1;
    constexpr double Pitch=(Throat-Heel)/Wraps;
    // Straight out from the haft at a row, leaning up or down by Tilt.
    auto Spoke=[&](int Row,double Tilt=0.){const double A=Tau*Row/Sides;return V(cos(A),sin(A),Tilt);};
    auto Wind=[&](int Row,double Share,double Radius)
    {
        const double Z=Heel+Pitch*(double(Row)/Sides-1.+Share),Held=FMath::Clamp(Z,Heel,Throat);
        return Spoke(Row)*(Held==Z?Radius:FMath::Min(Radius,2.32))+V(0,0,Held);
    };
    // The light rolls off both edges of the strap, as it would on padded hide.
    Drape(Grip,Laps,3,false,[&](int Row,int K){return Wind(Row,.82-.41*K,K==1?2.47:2.32);},
          [&](int,int K){return K==1?Hide:Seam;},
          [&](V,int Row,int K){return Spoke(Row,.45*(1-K)).GetSafeNormal();});
    // The cord is a flat strip lit as a round one, with its edges just under
    // those of the strap. Its two plies follow the diagonal of every quad.
    const FPaint Ply=Blend(Cord,Twine,.75);
    Drape(Grip,Laps,2,false,[&](int Row,int K){return Wind(Row,K?.8:1.02,2.3);},
          [&](int Row,int K){return (Row+K)%2?Cord:Ply;},
          [&](V,int Row,int K){return Spoke(Row,K?-1.1:1.1).GetSafeNormal();});
    // Collar and pommel are turned to a full round. Both keep the reach they
    // had, and their lips close on whatever runs through them. The light in
    // the butt is strongest at its centre.
    Spin(Grip,V(0.),V::UpVector,24,
        {{33.4,2.2,Bronze},{33.52,2.61,Brass},{33.95,2.85,Gilt},{34.6,2.9,Glint},{35.25,2.85,Gilt},{35.68,2.61,Brass},{35.8,2.05,Bronze}});
    Spin(Grip,V(0.),V::UpVector,26,
        {{-12.97,1.25,Bronze},{-12.86,2.29,Brass},{-12.57,2.7,Gilt},{-12.11,2.9,Glint},{-11.66,2.85,Gilt},{-11.38,2.64,Brass},{-11.2,2.2,Bronze}});
    Spin(Grip,V(0.),V::UpVector,26,{{-13.,0.,Pearl},{-13.,1.3,Vein}});
}
}
