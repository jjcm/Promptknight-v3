// The eight windows in the back of the HOTEL blade form a gallery.
// The north stair follows the light from the hills to the coast. On the
// south stair the same views have a different hour and the sun has set.
// All the glass, including the lettering, belongs to the sign panel.
struct FTravelGlass
{
    using Pt=FVector2D;
    const FSignPaint Face;
    const bool Evening;
    const double Scale;

    // Work in a 416 x 134 landscape window. The last frame fits the
    // narrow crest. Light on the south view comes from the other side.
    V Map(Pt P,int Layer)const
    {
        return Face.At((Evening?-1.:1.)*Scale*P.X,Scale*P.Y,Layer*.24);
    }
    void Facet(int Layer,Ink Paint,Pt A,Pt B,Pt C)const
    {
        auto& M=Face.Canvas;
        const int I=M.P.Num();
        for(Pt P:{A,B,C})M.Vertex(Map(P,Layer),Face.Normal,Paint);
        if((((B-A)^(C-A))>0.)==Evening)M.Tri(I,I+2,I+1);
        else M.Tri(I,I+1,I+2);
    }
    void Band(int Layer,Ink Fill,double X0,double X1,double Z0,double Z1)const
    {
        const double W=(X1-X0)*Scale,H=(Z1-Z0)*Scale;
        Face.Bar((Evening?-.5:.5)*(X1+X0)*Scale,.5*(Z0+Z1)*Scale,W,H,Fill,Layer*.24);
    }
    void Wash(int Layer,Ink Low,Ink High,double Bottom,double Top)const
    {
        auto& M=Face.Canvas;
        const int I=M.P.Num();
        for(double Z:{Bottom,Top})
            for(double U:{-208.,208.})
                M.Vertex(Face.At(U*Scale,Z*Scale,Layer*.24),Face.Normal,Z==Bottom?Low:High);
        M.Tri(I,I+1,I+2);
        M.Tri(I+1,I+3,I+2);
    }
    void Stroke(int Layer,Ink Fill,Pt A,Pt B,double Width)const
    {
        const Pt D=(B-A).GetSafeNormal()*Width*.5,N(-D.Y,D.X);
        Facet(Layer,Fill,A-D-N,B+D-N,A-D+N);
        Facet(Layer,Fill,A-D+N,B+D-N,B+D+N);
    }
    // Discs also work for little lenticular clouds, leaves and oranges.
    void Oval(int Layer,Ink Fill,Pt C,double W,double H,int N=12)const
    {
        auto P=[&](int I)
        {
            const double A=I*2.*UE_DOUBLE_PI/N;
            return C+Pt(W*cos(A),H*sin(A));
        };
        const Pt First=P(0);
        for(int I=1;I<N-1;++I)Facet(Layer,Fill,First,P(I),P(I+1));
    }
    void Ridge(int Layer,Ink Fill,std::initializer_list<Pt> Contour,double Floor=-48.)const
    {
        for(const Pt* B=Contour.begin()+1;B!=Contour.end();++B)
        {
            const Pt A=B[-1];
            if(A.Y!=Floor)Facet(Layer,Fill,A,{A.X,Floor},*B);
            if(B->Y!=Floor)Facet(Layer,Fill,{A.X,Floor},{B->X,Floor},*B);
        }
    }
    void Reflection(int Layer,Ink Fill,double X)const
    {
        for(int I=0;I<6;++I)
        {
            const double C=X+(I*7%11-5),W=18.-2.*I,Z=-15.-5.6*I;
            Band(Layer,Fill,C-W,C+W,Z,Z+2.);
            Band(Layer,Fill,-C*.6-W,-C*.6+12.,Z+3.,Z+4.);
        }
    }
    void Pines(int Layer,Ink Fill,double X,double Z,double H)const
    {
        Band(Layer,Fill,X-1.5,X+1.5,Z,Z+.4*H);
        for(int I=0;I<3;++I)
        {
            const double Width=H*(.26-.055*I),Y=Z+H*(.14+.2*I);
            Facet(Layer,Fill,{X-Width,Y},{X+Width,Y},{X,Y+.46*H});
        }
    }
    void Swifts(double X,double Z)const
    {
        for(Pt P:{Pt(X,Z),Pt(X+21.,Z+11.),Pt(X+44.,Z+7.)})
            for(double S:{-1.,1.})
                Facet(16,Ink(0x361f3a),P+Pt(0,2),P+Pt(S*8.,4.),P+Pt(-S,-2));
    }

    void Paint(int Scene)const;
};

void FTravelGlass::Paint(int Scene)const
{
    // Warm light from one side and cool reflected light from the other.
    constexpr uint32 Sky[][4]={
        {0xffde9c,0x49bab9,0xf09f78,0x57417e}, {0xffc594,0xec6570,0xb56994,0x352653},
        {0xffcf73,0xe76b55,0xff9051,0x682740}, {0xffd177,0x199bc2,0xf47042,0x9c2762},
        {0xfea0aa,0x6969c4,0xb16fc0,0x311e63}, {0xfbd6af,0x4caed9,0x56aabc,0x233863},
        {0x409dba,0x222b61,0x485095,0x161239}, {0xffaf39,0xd34137,0x7d2f49,0x132a50}};
    const Ink Paper(0xffefbf,.44f,.03f,.44f),InkBlue(0x132436,.68f),
        Glaze(0x32af9d,.56f),Deep(0x0e494f,.61f),SideLit(0xec9346),
        Apricot(0xffb66d,.5f,.07f,.19f),Rose(0xd14c59),Rice(0x95c94c);
    const int Column=Evening?2:0;
    const Ink Horizon(Sky[Scene][Column],.75f,0.f,.31f),Heaven(Sky[Scene][Column+1],.74f,0.f,.22f);
    Wash(0,Horizon,Heaven,-48.,86.);
    constexpr double Suns[]={93.,-88.,96.,79.,-119.,-123.,76.,0.};
    const double U=Suns[Scene];
    Oval(1,Paper,{U,40},Scene==7?42.:29.,Scene==7?42.:29.,28);
    for(double I:{0.,1.})
    {
        const double X=U+(I==0.?25.:-43.),Z=I==0.?25.:53.;
        Band(2,Horizon,X-28.,X+30.,Z,Z+2.4);
        Band(2,Paper,X-17.,X+24.,Z-4.,Z-2.9);
    }
    if(Evening||Scene==6)
        for(int I=0;I<17;++I)
        {
            const double X=(I*97+31*I*I)%393-199.,Y=(I*47+17*I*I)%52+29.;
            if(FMath::Abs(X-U)>35.)Oval(3,Paper,{X,Y},1.9,2.6,4);
        }

    switch(Scene)
    {
    case 0: // Tea Terraces. Curved beds wrap around the pavilion.
        Ridge(3,Glaze,{{-208.,37.},{-137.,9.},{-57.,38.},{6.,24.},{58.,-4.},{119.,10.},{158.,37.},{208.,29.}});
        Ridge(4,Deep,{{-208.,14.},{-84.,5.},{-51.,-7.},{72.,-27.},{123.,-9.},{208.,17.}});
        for(int I=0;I<4;++I)
        {
            const int L=5+2*I;
            const double Z=-3.-10.*I,R=27.+31.*I;
            Ridge(L,I<2?Rice:Glaze,{{-208.,Z},{-115.,Z-1.},{R-20.,Z-3.},{R,Z-8.},{R+2.,Z-12.}});
            Ridge(L+1,I<2?Deep:InkBlue,{{-208.,Z-5.},{-116.,Z-4.},{R-25.,Z-6.},{R-5.,Z-9.},{R-2.,Z-13.}});
        }
        for(double X:{-148.,-106.,-64.})Stroke(13,InkBlue,{X,-4.},{X,35.},5.);
        Band(13,InkBlue,-160.,-53.,4.,11.);
        for(int I=0;I<2;++I)
        {
            const double Z=31.+25.*I,W=69.-25.*I;
            Ridge(14+I,InkBlue,{{-106.-W,Z+12.},{-106.-W+11.,Z+7.},{-132.,Z+13.},{-106.,Z+27.},
                  {-80.,Z+13.},{-106.+W-11.,Z+7.},{-106.+W,Z+12.}},Z);
            Band(16,Apricot,-106.-W+7.,-106.+W-7.,Z,Z+3.);
        }
        Band(15,Rose,-127.,-85.,43.,56.);
        for(double X:{-124.,-112.,-100.,-88.})
            Band(17,Apricot,X-2.,X+2.,46.,55.);
        for(double X:{-154.,-58.})
        {
            Band(17,InkBlue,X-1.,X+1.,20.,31.);
            Oval(18,Apricot,{X,18.},4.,6.,8);
        }
        Swifts(17.,52.);
        break;
    case 1: // Blossom Wood. The gate stands across the pond.
        Ridge(3,Ink(0x88476d),{{-208.,30.},{-158.,13.},{-127.,30.},{-85.,13.},{-43.,3.},{1.,15.},{108.,31.},{208.,6.}});
        Wash(4,Ink(0x365a78),Horizon,-48.,-8.);
        Reflection(5,Paper,U);
        for(double X:{49.,125.})
        {
            Band(6,InkBlue,X-5.,X+5.,-18.,38.);
            Band(7,Rose,X-3.,X+3.,-10.,35.);
        }
        Stroke(9,InkBlue,{-207.,-26.},{-178.,37.},11.);
        Band(8,InkBlue,27.,147.,21.,27.);
        Band(8,Rose,22.,152.,36.,43.);
        for(double S:{-1.,1.})
        {
            Facet(9,InkBlue,{85.,42.},{87.+S*81.,40.},{87.+S*85.,55.});
            Stroke(9,InkBlue,{-179.,26.},{-175.+S*29.,53.},6.);
        }
        for(Pt P:{Pt(-186.,48.),Pt(-170.,69.),Pt(-144.,49.),Pt(-135.,57.),Pt(-187.,71.),Pt(-160.,31.)})
        {
            Oval(10,Ink(0xd64461),P,18.,13.);
            Oval(11,Ink(0xff9caa),P+Pt(1.,4.),17.,10.);
            Oval(12,Paper,P+Pt(-7.,10.),4.,2.);
        }
        for(int I=0;I<11;++I)Oval(13,Paper,{-147.+12.*I,9.+I*19%37},3.,1.75,5);
        Ridge(14,InkBlue,{{-208.,1.},{-128.,-31.},{-10.,-48.},{84.,-48.},{208.,-21.}});
        break;
    case 2: // Maple Vale. Red maples and a stepped cut in the basalt.
        Ridge(3,Rose,{{-208.,20.},{-141.,51.},{-36.,21.},{35.,24.},{90.,4.},{157.,16.},{208.,35.}});
        for(int I=0;I<4;++I)
        {
            const double X=4.+I*33.,Z=-17.+I*12.;
            Band(4,InkBlue,X,208.,-48.,Z);
            Band(5,Apricot,X,X+32.,Z-3.,Z);
            Band(5,Ink(0x873b40),X,X+7.,-48.,Z-3.);
        }
        for(Pt P:{Pt(-152.,-27.),Pt(-52.,-37.),Pt(-99.,-22.)})
        {
            const double H=P.X==-99.?77.:53.;
            Stroke(6,InkBlue,P,P+Pt(-2.,H),7.);
            Stroke(6,InkBlue,P+Pt(0.,20.),P+Pt(29.,H-6.),5.);
            for(int I=-1;I<=1;++I)
            {
                const Pt C=P+Pt(I*24.,H-10.*FMath::Abs(I));
                Oval(7,Ink(0xa32335),C,31.,23.,8);
                Oval(8,Ink(I?0xf65a22:0xff8b0e),C+Pt(0.,6.),30.,16.,8);
                Oval(9,Apricot,C+Pt(-5.,14.),18.,6.,7);
            }
        }
        Ridge(10,InkBlue,{{-208.,-16.},{-148.,-23.},{-23.,-35.},{34.,-48.}});
        Swifts(13.,47.);
        break;
    case 3: // Saffron Dunes. Wrung Arch, date palms and the last pool.
        Ridge(3,SideLit,{{-208.,19.},{-98.,13.},{-46.,-2.},{21.,9.},{89.,-9.},{191.,22.},{208.,20.}});
        Ridge(4,Rose,{{-194.,27.},{-191.,40.},{-155.,64.},{-134.,64.},{-105.,60.},{-59.,56.},
            {-36.,42.},{-28.,27.}},27.);
        Ridge(5,Ink(0x84354a),{{-208.,0.},{-191.,40.},{-135.,36.},{-150.,-14.}});
        Ridge(5,Ink(0x84354a),{{-106.,35.},{-81.,35.},{-78.,34.},{-41.,36.},{-28.,-8.},{24.,-22.}});
        Facet(5,Ink(0x84354a),{-145.,35.},{-109.,35.},{-135.,18.});
        Facet(5,Ink(0x84354a),{-118.,32.},{-61.,35.},{-79.,19.});
        Band(6,Apricot,-189.,-38.,40.,44.);
        Band(6,SideLit,-181.,-97.,49.,51.);
        Band(6,Apricot,-201.,-154.,3.,6.);
        Band(6,SideLit,-80.,-30.,-.5,1.5);
        Wash(7,Deep,Glaze,-48.,-11.);
        Reflection(8,Apricot,U);
        for(Pt Tree:{Pt(182.,-22.),Pt(148.,-32.)})
        {
            const Pt C=Tree+Pt(Tree.X==182.?-5.:-16.,Tree.X==182.?78.:58.);
            Stroke(9,InkBlue,Tree,C,5.);
            for(int I=-2;I<=2;++I)
            {
                const Pt Tip=C+Pt(I*14.,15.-8.*I*I);
                const Pt Bend=C+Pt(I*11.-8.,22.-4.*I*I);
                Facet(10,InkBlue,C,Bend,Tip);
            }
        }
        Ridge(11,InkBlue,{{40.,-48.},{136.,-29.},{143.,-23.},{208.,-14.}});
        break;
    case 4: // Mirror Flats. Faceted geodes and broken reflections.
        Wash(3,Deep,Heaven,-48.,-6.);
        Reflection(4,Paper,U);
        for(int I=0;I<6;++I)
        {
            constexpr double Heights[]={42.,69.,89.,75.,49.,32.};
            const double X=-25.+32.*I,Z=Heights[I]-8.,Shift=(I-3.)*11.;
            const Pt A(X-19.,-8.),B(X+19.,-8.),C(X+Shift,Z);
            const Pt J=C+Pt(12.,-18.),Edge=C+Pt(-12.,-14.);
            const Pt Axis=C+Pt(0.,-24.);
            Facet(5,Deep,A,B,J);
            Facet(5,Deep,J,Edge,A);
            Facet(6,Glaze,{X+4.,-8.},B,J);
            Facet(6,Glaze,{X+4.,-8.},J,Axis);
            Facet(7,Ink(0x8fffcf),A,Edge,Axis);
            Facet(8,Paper,Edge,C,Axis);
            Facet(8,Apricot,Axis,C,J);
            const Pt End(X-Shift*.5,-11.-.41*Heights[I]);
            Facet(9,I%2?Glaze:Ink(0x765cbb),{X-13.,-9.},{X+19.,-9.},End);
        }
        for(int I=0;I<8;++I)
            Band(10,Paper,-48.+I*24.,I*24.,-14.-I%3*7.,-13.-I%3*7.);
        break;
    case 5: // Snowcap Ridge. Steam over the high trestle.
        Ridge(3,Ink(0x477799),{{-208.,12.},{-164.,28.},{-89.,10.},{-19.,66.},{6.,36.},{63.,79.},
              {109.,26.},{152.,34.},{208.,15.}});
        Facet(4,Paper,{-57.,35.},{-19.,66.},{-1.,44.});
        Facet(4,Paper,{18.,45.},{63.,79.},{89.,49.});
        Facet(4,Paper,{45.,56.},{72.,30.},{68.,69.});
        for(double X:{-154.,-98.,-42.,14.,70.,126.,182.})
        {
            Band(5,InkBlue,X-4.,X+4.,-48.,-7.);
            Facet(5,InkBlue,{X,-28.},{X-20.,-7.},{X+20.,-7.});
        }
        Band(5,InkBlue,-208.,208.,-10.,-3.);
        for(int I=0;I<4;++I)
        {
            const double X=I*28.-79.;
            Band(6,Rose,X,X+26.,-2.,11.);
            if(I==3)Band(7,InkBlue,X+16.,X+23.,11.,19.);
            for(int J=0;J<3;++J)Band(7,Paper,X+2.+J*8.,X+6.+J*8.,3.,8.);
            Oval(8,Paper,{21.-I*12.,22.+3.*I},6.+2.*I,3.+I);
        }
        Ridge(9,Deep,{{-208.,-3.},{-157.,-13.},{-76.,-48.},{65.,-48.},{156.,-21.},{208.,11.}});
        for(double X:{-187.,-158.,136.,176.,193.})Pines(10,InkBlue,X,-28.,X==176.?76.:53.);
        break;
    case 6: // Moonlit Marsh. Tidewater, roots and floating lanterns.
        Wash(3,InkBlue,Glaze,-48.,-8.);
        Reflection(4,Paper,U);
        for(double X:{-158.,-94.,172.})
        {
            const double H=X==-94.?30.:61.;
            const Pt Fork(X,14.),Knee(X-7.,-7.);
            Band(5,Deep,X-30.,X+36.,-22.,-18.);
            for(double S:{-1.,1.})
            {
                Facet(5,InkBlue,Knee+Pt(-6.,5.),Fork+Pt(4.,0.),Knee+Pt(S*32.,-11.));
                Stroke(5,InkBlue,Fork,{X+S*25.,H},5.);
                Stroke(5,InkBlue,{X-4.,9.},{X+S*32.,H-9.},5.);
                Oval(6,Deep,{X+S*14.,H},26.,17.);
                Oval(7,InkBlue,{X+S*19.,H-4.},23.,12.);
            }
            Stroke(6,InkBlue,Knee,Fork,13.);
            Stroke(6,InkBlue,Fork,{X+9.,H},7.);
            Oval(8,Deep,{X-4.,H+6.},28.,15.);
            for(int I=-4;I<=4;++I)
            {
                const double A=X+I*9.,Drop=18.+(I+4)*11%19;
                Facet(8,InkBlue,{A-3.5,H-9.},{A+4.,H-7.},{A,H-Drop});
                Band(9,Deep,A+5.,A+6.75,H-Drop-3.,H-5.);
            }
        }
        Ridge(8,InkBlue,{{-208.,-10.},{-178.,-17.},{-96.,-17.},{-63.,-20.},{-15.,-48.}});
        Ridge(8,InkBlue,{{53.,-48.},{123.,-27.},{175.,-19.},{208.,-23.}});
        for(int I=0;I<11;++I)
        {
            const double X=(I*21)%41-70.;
            Stroke(10,InkBlue,{X,-38.},{X+(I%2?3.:-4.),-11.-I%5*3.},1.5);
            Oval(11,SideLit,{X+(I%2?3.:-4.),-11.-I%5*3.},1.5,4.,6);
        }
        for(int I=0;I<14;++I)
        {
            const Pt P(-192.+I*83%367,6.+I*61%42);
            Oval(8,SideLit,P,3.,4.5,6);
            Oval(9,Paper,P,1.75,3.,5);
            Band(9,Apricot,P.X-3.,P.X+3.,-15.-I*2.,-13.-I*2.);
        }
        break;
    default: // Goldwind Downs. The summit of the hotel itself.
        for(int I=0;I<13;++I)
        {
            const double A=(I+.25)*UE_DOUBLE_PI/12.5;
            const Pt Ray(cos(A),sin(A));
            const double L=FMath::Min(184.,56./FMath::Max(.1,Ray.Y));
            const Pt Wing(-Ray.Y*4.,Ray.X*4.);
            Facet(3,Apricot,Ray*L+Pt(0,29),Ray*42.+Pt(0.,29.)+Wing,Ray*42.+Pt(0.,29.)-Wing);
        }
        Ridge(4,Deep,{{-208.,6.},{-182.,17.},{-99.,-7.},{-14.,5.},{79.,-22.},{170.,16.},{208.,8.}});
        for(int I=0;I<5;++I)
        {
            const double W=84.-I*13.,Z=I*17.-48.;
            Band(5,InkBlue,-W,W,Z,Z+17.);
            Band(6,Apricot,-W,W,Z+13.,Z+15.);
            for(double X=14.;X<W-2.;X+=16.)
                for(double D:{-1.,1.})Band(6,Paper,X*D-3.,X*D+3.,Z+3.,Z+10.);
        }
        Band(7,InkBlue,-18.,18.,35.,62.);
        Facet(7,InkBlue,{-16.,62.},{0.,81.},{16.,62.});
        Oval(8,Paper,{0.,48.},10.,10.,16);
        Stroke(9,InkBlue,{-5.,52.},{0.,48.},2.);
        Stroke(9,InkBlue,{0.,48.},{6.,52.},2.);
        Swifts(77.,31.);
        break;
    }
}

static void TravelPosters(Kit& K,int Id,int Side)
{
    // The neon letters on the street side survive a distant flyby.
    // These prints are visible only from within the two stairwells.
    const TGuardValue<bool> Trim(K.Landmark,false);
    const V Right=K.Turn().RotateVector(V(0,Side,0)),Normal=K.Turn().RotateVector(V(-Side,0,0));
    K.Small(Id,[&](Reef::FReefMesh& M)
    {
        const Ink Nav(0x0b2035,.35f,.17f),Gold(0xf7c268,.35f,.5f,.2f),CreamInk(0xffedbc,.5f,0.f,.76f);
        const char* const Names[]={"TEA TERRACES","BLOSSOM WOOD","MAPLE VALE","SAFFRON DUNES",
            "MIRROR FLATS","SNOWCAP RIDGE","MOONLIT MARSH","GOLDWIND DOWNS"};
        for(int I=0;I<8;++I)
        {
            const double S=I==7?.69:1.;
            const V Back=K.At(V(Side*2553.,0.,(I+1)*Step+409.));
            M.Box(Back,V(7.6,224.*S,102.*S),Brass,K.Turn());
            const FSignPaint Board{M,Back+Normal*8.,Right,Normal};
            Board.Bar(0,0,441.*S,198.*S,Nav);
            Board.Bar(0,19.*S,420.*S,138.*S,Gold,.4);
            FTravelGlass{{M,Board.At(0,0,.8),Right,Normal},Side<0,S}.Paint(I);
            const double H=23.*S,Start=-H*(7.*FCStringAnsi::Strlen(Names[I])-2.)/16.;
            const FSignPaint Title{M,Board.At(0,-72.*S,1.),Right,Normal};
            Title.Label(Names[I],Start,-H*.5,H,CreamInk);
            for(double D:{-1.,1.})
            {
                Title.Bar(D*(184.*S-Start)*.5,0.,164.*S+Start,2.*S,Gold);
                Title.Disc(D*191.*S,0.,6.*S,Gold,0.,8);
                for(double Top:{-1.,1.})Board.Disc(D*215.*S,Top*92.*S,2.5*S,Brass,.6,7);
            }
        }
    });
}
