// Relief on each side of a guest window. Each reed spans all three
// stepped courses, so the upper boards cannot swallow its brass trim.
static void GuestReeds(Kit& K,int Id,V Centre,double Side,bool Tall)
{
    const Ink Peacock(0x14766e,.36f,.26f),Ceramic(0x11334b,.28f,.14f),
              Amber(0xff972e,.19f,.04f,.47f),CreamGlass(0xffebac,.16f,0,.95f);
    auto P=[&](double U,double Out,double Z)
    {
        return Centre+V(U*Side,Out*Side,Z);
    };
    K.Box(Id,P(0,27.,180.),V(11.,7.,157.),Ceramic);
    K.Box(Id,P(0,34.,180.),V(3.,1.,156.),Brass);

    // Fluted glass on a jade escutcheon. Keep the lamp inside its
    // wall panel, including when the projecting balcony comes off.
    const double Z=Tall?213.:173.;
    auto At=[&](double U,double Out,double H){return K.At(P(U,Out,Z+H));};
    auto& M=K.Art(Id);
    auto Plate=[&](double Bottom,double W0,double Top,double W1)
    {
        constexpr double Front=34.6,Rear=22.;
        M.Quad(At(-W0,Front,Bottom),At(-W1,Front,Top),At(W1,Front,Top),At(W0,Front,Bottom),JadeDark);
        M.Quad(At(-W0,Rear,Bottom),At(-W1,Rear,Top),At(-W1,Front,Top),At(-W0,Front,Bottom),Peacock);
        M.Quad(At(W0,Front,Bottom),At(W1,Front,Top),At(W1,Rear,Top),At(W0,Rear,Bottom),Peacock);
    };
    Plate(-96.,9.,-51.,36.);
    Plate(-51.,36.,48.,39.);
    Plate(48.,39.,86.,9.);
    K.Small(Id,[&](Reef::FReefMesh& Inlay)
    {
        auto Strip=[&](double A,double B,double Width,double Taper,double Depth,
                       double Lo,double Hi,Ink Paint)
        {
            Inlay.Quad(At(A-Width,Depth,Lo),At(B-Taper,Depth+.4,Hi),
                       At(B+Taper,Depth+.4,Hi),At(A+Width,Depth,Lo),Paint);
        };
        for(double Hand:{-1.,1.})
        {
            for(int i=1;i<=3;++i)
            {
                const double U=Hand*i*11.;
                Strip(U*.55,U,4.4,4.8,35.12,-95.+i*21.,83.-i*14.,i==3?Brass:Peacock);
                Strip(U*.55,U,1.2,1.7,35.7,-87.+i*21.,77.-i*14.,i==3?Cream:Ceramic);
            }
        }
    });

    // Keep the luminous panes in distant views. The glass and both
    // collars share the same seven edges where they meet.
    const double Levels[]{-74.,-52.,-44.,29.,39.,45.};
    const double Widths[]{2.,12.,10.,19.,21.,17.};
    constexpr int Panes=7;
    auto Corner=[&](int Edge,double Width,double H)
    {
        const double Angle=UE_DOUBLE_PI*(double(Edge)/Panes-.5);
        return At(sin(Angle)*Width,34.5+cos(Angle)*Width*.67,H);
    };
    for(int i=0;i<5;++i)
    {
        const double Lo=Levels[i],Hi=Levels[i+1],A=Widths[i],B=Widths[i+1];
        for(int J=0;J<Panes;++J)
        {
            const Ink Tone=i==2?(J%2?CreamGlass:Amber):(i%2?JadeDark:Brass);
            M.Quad(Corner(J,A,Lo),Corner(J,B,Hi),Corner(J+1,B,Hi),Corner(J+1,A,Lo),Tone);
        }
    }
    const int Start=M.P.Num();
    M.Vertex(At(0,34.5,45.),V::UpVector,Brass);
    for(int J=0;J<=Panes;++J)
    {
        M.Vertex(Corner(J,17.,45.),V::UpVector,Brass);
        if(J)M.Tri(Start,Start+J,Start+J+1);
    }
}

static void Fanlight(Kit& K,int Id,V At,double Side,bool Balcony)
{
    const Ink SlateBlue(0x124460,.24f,.27f),Bright(0xffde8b,.15f,.2f,.4f);
    const V Out=K.Turn().RotateVector(V(0.,Side,0.)),Across=K.Turn().RotateVector(V(Side,0.,0.));
    auto P=[&](double U,double D,double H){return At+V(U*Side,D*Side,H);};
    // The original vertical rays went through the slab above. The fan
    // sits entirely in the 36 cm between the frame and the next floor.
    K.Box(Id,P(0,20.,340.),V(122.,7.,15.),JadeDark);
    K.Box(Id,P(0,27.,327.),V(127.,2.,2.),Brass);
    K.Small(Id,[&](Reef::FReefMesh& Mesh)
    {
        FSignPaint Sign{Mesh,K.At(P(0,27.4,329.)),Across,Out};
        for(double D:{-1.,1.})for(int I=0;I<3;++I)
            Sign.Bar(D*(72.-I*6.),4.+I*6.,96.-I*14.,I==2?1.9:2.8,I==1?Jade:Brass,.35);
        for(int I=-6;I<=6;++I)
        {
            const double A=I*.23,Wall=I%2?24.:20.;
            auto Ray=[&](double R,double B){return Sign.At(sin(B)*R,cos(B)*R,.8);};
            Mesh.Quad(Ray(10.,A-.042),Ray(Wall,A-.064),Ray(Wall,A+.064),Ray(10.,A+.042),I%2?Bright:Saffron);
        }
        const FQuat Rotation=K.Turn(FQuat(V::ForwardVector,-Side*UE_DOUBLE_PI*.5));
        Mesh.Lathe(Sign.At(0,0,1.2),0.,0.,10.,0.,Bright,14,Side>0.?-UE_DOUBLE_PI:0.,Side>0.?0.:UE_DOUBLE_PI,Rotation);
    });
    if(Balcony)return;
    K.Box(Id,P(0.,14.,35.),V(160.,4.8,19.),SlateBlue);
    K.Small(Id,[&](Reef::FReefMesh& Mesh)
    {
        FSignPaint Sign{Mesh,K.At(P(0,19.3,35.)),Across,Out};
        for(double Z:{-17.,17.})Sign.Bar(0,Z,317.,2.,Brass);
        for(int I=-4;I<=4;++I)
        {
            const double U=I*34.;
            Mesh.Quad(Sign.At(U,-13.),Sign.At(U-16.,0),Sign.At(U,13.),Sign.At(U+16.,0),I%2?Jade:Brass);
            Sign.Disc(U,0.,6.,I%2?Bright:SlateBlue,.4,8);
        }
    });
}

// A different enamel sunrise at each setback. The flutes carry the
// bosses. The wide rays sit behind their bezels on the same pier.
static void PierMedal(Kit& K,int Id,double X,double Side,double Base,int Level)
{
    const Ink Amber(0xffbc4a,.18f,.18f,.48f),Copper(0xd67635,.27f,.55f),
        Teal(0x2cb6aa,.28f,.23f),NightSky(0x123453,.36f,.23f);
    const Ink Enamel=Level<3?NightSky:(Level<6?JadeDark:(Level<8?Velvet:NightSky));
    const V Out=K.Turn().RotateVector(V(0.,Side,0.)),Across=K.Turn().RotateVector(V(Side,0.,0.));
    const V Face=K.At(V(X,1314.*Side,Base+196.));
    const FQuat Turn=FQuat::FindBetweenNormals(V::UpVector,Out);
    auto& M=K.Art(Id);
    M.Lathe(Face,-9.,-9.,0.,39.,Enamel,18,0.,2.*UE_DOUBLE_PI,Turn);
    M.Lathe(Face,-9.,0.,39.,34.,Brass,18,0.,2.*UE_DOUBLE_PI,Turn);
    M.Lathe(Face,0.,0.,34.,0.,Enamel,18,0.,2.*UE_DOUBLE_PI,Turn);

    K.Small(Id,[&](Reef::FReefMesh& Mesh)
    {
        FSignPaint Crest{Mesh,Face,Across,Out};
        for(double D:{-1.,1.})
        {
            for(int I=-4;I<=4;++I)
            {
                const double A=.286*I;
                const double R=60.-2.*FMath::Abs(I)+(I%2==0?13.:0.);
                auto Tip=[&](double Radius,double Angle,double L)
                {
                    return Crest.At(D*sin(Angle)*Radius,D*cos(Angle)*Radius,L);
                };
                const V Left=Tip(R-8.,A-.083,-5.),Right=Tip(R-8.,A+.083,-5.);
                const V Root=Tip(30.,A,-5.),Peak=Tip(R,A,-2.);
                // Fold two metal facets around a projecting central ridge.
                Mesh.Quad(Tip(31.,A-.124,-6.),Left,Peak,Root,I%2?Teal:Saffron);
                Mesh.Quad(Root,Peak,Right,Tip(31.,A+.124,-6.),I%2?Jade:Copper);
            }
        }
        // Sunrise above three bands of water.
        Crest.Disc(0.,5.,16.5,Amber,1.,20);
        Crest.Bar(0.,-7.,45.,16.,Enamel,1.6);
        for(int I=0;I<4;++I)Crest.Bar(0.,-I*6.-.2,55.-I*6.,I==0?3.:2.,I==0?Brass:Teal,2.);
    });
}

// Two different panel owners meet on the exact line Y=1280. Leave the
// inset on the room when the rail is shot away. Never bridge the gap.
static void DoorSaddle(Kit& K,int Floor,double X,double Side,double Base)
{
    K.Box(Floor,V(X,1269.*Side,Base+.4),V(168.,11.,.4),Brass);
    K.Box(Floor,V(X,1269.*Side,Base+.7),V(168.,7.,.3),Teak);
    K.Small(Floor,[&](Reef::FReefMesh& Mesh)
    {
        for(int I=-6;I<=6;++I)
            Mesh.Lathe(K.At(V(X+26.*I,1269.*Side,Base+1.23)),0.,0.,I%2?1.3:2.,0.,Brass,8);
    });
}

// A porcelain runner with a water lily in three nested courses.
// These are painted faces, sharing the breakable deck and its LOD.
static void BalconyMosaic(Kit& K,int Id,double X,double S,double Base,double Half,int Level,int Bay)
{
    const Ink Tile(0xeee1c5,.52f,.24f),Edge(0x214458,.41f,.23f),Petal(0xf8cf62,.36f,.25f),
              Poppy(0xd3563d,.37f,.21f),Mallard(0x1b857e,.36f,.22f),Ice(0x79c9b5,.44f,.25f);
    const bool Warm=(Level/2+Bay+(S>0.?1:0))%2==0;
    const Ink Accent=Warm?Poppy:Mallard;
    K.Small(Id,[&](Reef::FReefMesh& Mesh)
    {
        auto P=[&](double U,double W,double Z){return K.At(V(X+U*S,(1388.+W)*S,Base+Z));};
        auto TileAt=[&](double U,double W,double Z,double A,double B,Ink Dye)
        {
            Mesh.Quad(P(U-A,W-B,Z),P(U+A,W-B,Z),P(U+A,W+B,Z),P(U-A,W+B,Z),Dye);
        };
        // Porcelain squares, keyed with blue diamonds at the joints.
        const double Outer=Half-11.,Rim=Outer-13.,Pitch=Rim/3.;
        TileAt(0.,0.,.24,Outer,107.,Edge);
        TileAt(0.,0.,.43,Outer-3.,104.,Petal);
        TileAt(0.,0.,.6,Outer-5.,102.,Accent);
        TileAt(0.,0.,.78,Rim+2.,94.,Edge);
        for(int I=-3;I<3;++I)
        for(double Sign:{-1.,1.})
        {
            const double U=Pitch*(I+.5),W=46.*Sign;
            TileAt(U,W,.98,Pitch*.5-.62,45.42,Tile);
            if(I==-1 || I==0)continue;
            Mesh.Quad(P(U-29.,W,1.2),P(U,W-30.,1.2),P(U+29.,W,1.2),P(U,W+30.,1.2),Edge);
            Mesh.Quad(P(U-25.,W,1.4),P(U,W-26.,1.4),P(U+25.,W,1.4),P(U,W+26.,1.4),Ice);
            Mesh.Lathe(P(U,W,1.6),0.,0.,10.,0.,Accent,8);
        }
        Mesh.Lathe(P(0.,0.,1.2),0.,0.,85.,0.,Edge,32);
        for(int I=0;I<16;++I)
        {
            // Keep the petal tips clear of the gold fillet.
            const double Angle=I*UE_DOUBLE_PI/8.;
            auto Polar=[&](double R,double D){return P(R*cos(Angle+D),R*sin(Angle+D),1.43);};
            Mesh.Quad(Polar(14.,0.),Polar(45.,-.167),Polar(I%2?61.:75.,0.),Polar(45.,.167),
                I%2?Ice:Petal);
            Mesh.Quad(Polar(77.,0.),Polar(82.,0.),Polar(82.,.373),Polar(77.,.373),Petal);
        }
        Mesh.Lathe(P(0.,0.,1.66),0.,0.,21.,0.,Tile,16);
        Mesh.Lathe(P(0.,0.,1.86),0.,0.,16.,0.,Accent,8);
    });
}
// A wheel-thrown bowl, a collar of broad leaves and five trumpet flowers.
// Align each corolla to its stem. The flutes and the turned lip meet at
// the same ring so the soil stays inside the vessel even from above.
static V PorchFlowers(Kit& K,int Id,V Centre,double S,int Style)
{
    const V Root=K.At(Centre);
    const Ink Blue(0x086985,.22f,.22f),Green(0x139c88,.25f,.22f),Oxide(0xbe4530,.27f,.24f);
    const Ink Glaze=Style==0?Blue:(Style==1?Green:Oxide);
    auto& M=K.Art(Id);
    M.Lathe(Root,0.,4.,12.,14.,Brass,24);
    M.Lathe(Root,4.,10.,14.,13.,Glaze,24);
    M.Lathe(Root,10.,13.,13.,18.,Saffron,24);
    M.Lathe(Root,13.,26.,18.,26.,Glaze,24);
    M.Lathe(Root,26.,30.,26.,25.,Brass,24);
    M.Lathe(Root,30.,30.,25.,22.,Glaze,24);
    M.Lathe(Root,30.,28.,22.,21.,JadeDark,24);
    M.Lathe(Root,28.,28.,21.,0.,Soil,24);
    K.Small(Id,[&](Reef::FReefMesh& Mesh)
    {
        const Ink Celadon(0x75dfbf,.33f,.22f),Lemon(0xffdd65,.48f,.08f,.22f),
            Rose(0xe84253,.58f,.06f,.2f),Melon(0xff8e3f,.5f,.02f,.22f),Pale(0xfff1cb,.5f,.04f,.25f);
        for(int I=0;I<12;++I)
        {
            const double A=I*UE_DOUBLE_PI/6.;
            const V Radial(cos(A),sin(A),0.),Rim(-sin(A),cos(A),0.);
            const V L=Root+Radial*21.+V(0,0,17.),Tip=Root+Radial*26.7+V(0,0,26.);
            Mesh.Quad(L,L+Rim*3.+Radial*3.+V(0,0,5.),Tip,L-Rim*3.+Radial*3.+V(0,0,5.),I%2?Celadon:Cream);
        }

        for(int I=0;I<5;++I)
        {
            const double A=I*2.4+Style*.5,Reach=I?25.:4.;
            const V StemRoot=Root+V(0,0,27.);
            const V Dir=K.Heading.RotateVector(V(cos(A),S*sin(A),0.));
            const V Axis=(Dir*.44+K.Heading.RotateVector(V(0.,-.67*S,1.))).GetSafeNormal();
            const V Bend=StemRoot+Dir*(Reach*.82)+V(0,0,16.+(I%2)*7.);
            const V Tip=StemRoot+Dir*Reach+V(0,0,I?32.+cos(A*3.)*12.:52.);
            Mesh.Rod(StemRoot,Bend,1.2,JadeDark,4);
            Mesh.Rod(Bend,Tip,1.1,Leaf,4);
            const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Axis);
            const Ink Dye=(I+Style)%3==1?Rose:((I+Style)%3==2?Melon:Pale);
            Mesh.Lathe(Tip,-1.,4.,2.,5.,Dye,6,0.,2.*UE_DOUBLE_PI,Q);
            Mesh.Lathe(Tip,4.,6.,5.,0.,Lemon,6,0.,2.*UE_DOUBLE_PI,Q);
            for(int J=0;J<6;++J)
            {
                // A shallow cup with a warm throat and a curling lip.
                // Share the normals between strips. Both the balcony
                // above and the room below can see through the bouquet.
                const double Angle=J*UE_DOUBLE_PI/3.;
                const V Ray=Q.RotateVector(V(cos(Angle),sin(Angle),0.));
                const V Cross=Q.RotateVector(V(-sin(Angle),cos(Angle),0.));
                for(int Face:{-1,1})
                {
                    for(int Ring=0;Ring<3;++Ring)for(int Strand=-1;Strand<=1;++Strand)
                    {
                        const double Far=Ring==0?3.:(Ring==1?7.7:(Strand?10.:12.));
                        const double Offset=Strand*(Ring==0?1.55:(Ring==1?3.86:3.15));
                        const double Z=Ring==0?4.:(Ring==1?5.1:(I%2?7.2:9.));
                        const V Spot=Tip+Ray*Far+Cross*Offset+Axis*(Z+(Strand?.84:0.));
                        const V Normal=(Axis-Ray*(.13+.18*Ring)-Cross*(Strand*.37)).GetSafeNormal();
                        Ink Silk=Dye;
                        Silk.Color=FMath::Lerp(Dye.Color,Ring?Pale.Color:Lemon.Color,
                            Ring==0?.55f:(Ring==1?.02f:.21f));
                        const int Here=Mesh.P.Num();
                        Mesh.Vertex(Spot,Normal*Face,Silk);
                        if(!Ring || Strand<0)continue;
                        if(Face>0)
                        {
                            Mesh.Tri(Here-4,Here,Here-1);
                            Mesh.Tri(Here-4,Here-3,Here);
                        }
                        else
                        {
                            Mesh.Tri(Here-4,Here-1,Here);
                            Mesh.Tri(Here-4,Here,Here-3);
                        }
                    }
                }
            }
        }
    });
    return Centre+V(0,0,27.);
}

// Draw a folded brass feather along each of the seven balustrade axes.
// Local U grows clockwise as seen from above. Depth grows out to the
// street, leaving the 96 cm stone sill as the only gameplay surface.
static void RailFans(Kit& K,int Id,V Centre,double S,double Half,int Style)
{
    const Ink Turquoise(0x188277,.25f,.28f),Gold(0xf6ba58,.33f,.45f),Blue(0x0c486c,.32f,.24f),
        Copper(0x9d3d26,.45f,.38f),Amber(0xfcb656,.37f,.15f,.35f),Pearl(0xffe7ae,.31f,.23f);
    const Ink Enamel=Style==0?Velvet:(Style==1?Blue:Turquoise);
    const V Fwd=K.Heading.RotateVector(V(0.,S,0.)),Right=K.Heading.RotateVector(V(S,0.,0.));
    auto P=[&](double U,double Y,double Z){return K.At(Centre+V(S*U,S*Y,Z));};
    constexpr int Count=7;
    const double Pitch=Half*2./Count,W=Pitch*.5-7.;
    const double Start=Style==0?37.:(Style==1?61.:49.);
    const double Bend=Style==0?51.:(Style==1?58.:60.);
    const double End=Style==0?65.:(Style==1?38.:50.);
    for(int I=-Count/2;I<=Count/2;++I)
    {
        const double U=I*Pitch;
        const Ink Paint=I?Enamel:Copper;
        K.Box(Id,Centre+V(U*S,1510.5*S,50.),V(W,1.5,19.),Paint);
        K.Box(Id,Centre+V(U*S,1513.5*S,47.),V(6.,4.5,15.),Brass);
        K.Box(Id,Centre+V(U*S,1511.*S,77.5),V(3.5,2.,15.5),Brass);
        if(!I)K.Box(Id,Centre+V(0.,1514.*S,78.),V(1.8,1.,5.),GlassLit);
        K.Small(Id,[&](Reef::FReefMesh& Mesh)
        {
            for(double D:{-1.,1.})
            {
                // Three tapered segments, with a darker face at the fold.
                const double Width=Style==1?8.:7.;
                auto Edge=[&](double X,double H,double Tail,double Depth)
                {
                    return P(U+D*X,Depth,H+Tail);
                };
                auto Vane=[&](double Sign,Ink Dye)
                {
                    auto Row=[&](double X,double H,double T,double Weight)
                    {
                        return Edge(X,H,Sign*T*Weight,1515.5-T*3.);
                    };
                    auto Segment=[&](double A,double Z0,double W0,double B,double Z1,double W1)
                    {
                        const V L=Row(A,Z0,0.,W0),R=Row(B,Z1,0.,W1);
                        const V A1=Row(A,Z0,1.,W0),B1=Row(B,Z1,1.,W1);
                        if(D*Sign>0.)Mesh.Quad(L,A1,B1,R,Dye);
                        else Mesh.Quad(L,R,B1,A1,Dye);
                    };
                    Segment(5.,Start,4.,W*.41,(Start+Bend)*.5+2.,Width);
                    Segment(W*.41,(Start+Bend)*.5+2.,Width,W*.69,Bend,Width*.82);
                    Segment(W*.69,Bend,Width*.82,W-1.5,End,.6);
                };
                Vane(1.,I?Gold:Pearl);
                Vane(-1.,I?Saffron:Amber);
            }
            const FSignPaint Emblem{Mesh,P(U,1518.5,48.),Right,Fwd};
            Emblem.Disc(0.,0.,7.5,I?Blue:Velvet,0.,8);
            Emblem.Disc(0.,0.,4.6,I?Pearl:Amber,.56,8);
            Emblem.Bar(0.,-11.,3.2,4.,Copper);
            // A quieter echo on the room face.
            const FSignPaint Inner{Mesh,P(U,1493.3,52.),-Right,-Fwd};
            Inner.Disc(0.,0.,6.6,Blue,0.,8);
            Inner.Disc(0.,0.,3.7,Gold,.43,8);
            for(double D:{-1.,1.})Inner.Bar(D*18.,0.,16.,1.85,Blue);
        });
    }
}

static void BalconyCheeks(Kit& K,int Id,V Centre,double S,double Half)
{
    const Ink Blue(0x11384a,.39f,.27f),Teal(0x177375,.37f,.22f),
        Shell(0xf3daa2,.54f,.2f),Amber(0xee954a,.34f,.22f,.29f);
    for(double E:{-1.,1.})
    {
        auto Local=[&](double X,double Y,double Z){return Centre+V(E*X,S*Y,Z);};
        const V N=K.Heading.RotateVector(V(E,0,0)),Right=K.Heading.RotateVector(V(0,-E,0));
        K.Box(Id,Local(Half+.3,1396.,43.),V(.85,94.,26.),Brass);
        K.Box(Id,Local(Half+1.3,1396.,43.),V(.55,91.,23.),Teal);
        // A fan of fluted metal folds back around each end of the rail.
        K.Small(Id,[&](Reef::FReefMesh& Mesh)
        {
            FSignPaint Sun{Mesh,K.At(Local(Half+2.1,1396.,43.)),Right,N};
            for(double D:{-1.,1.})for(int I=-2;I<=2;++I)
            {
                const double Length=I==0?65.:(FMath::Abs(I)==1?56.:39.);
                const double U=D*(Length*.5+15.);
                Sun.Bar(U,I*8.,Length,4.2,Blue);
                Sun.Bar(U,I*8.,Length-5.,I==0?2.:1.2,Shell,.32);
            }
            Sun.Disc(0.,0.,30.,Brass,.7);
            Sun.Disc(0.,0.,26.,Blue,1.);
            Sun.Disc(0.,3.,15.,Amber,1.34);
            Sun.Bar(0.,-9.,39.,13.,Blue,1.61);
            for(int I=0;I<3;++I)Sun.Bar(0.,-4.-I*5.,39.-I*5.,2.,I?Teal:Shell,1.89);
        });
        // Turn the projecting cornice under the deck. These stepped
        // brackets are shallow enough to leave the windows below open.
        K.Box(Id,Local(Half-38.,1393.,-23.),V(12.,103.,3.),Brass);
        K.Box(Id,Local(Half-38.,1387.,-29.),V(9.,97.,3.),JadeDark);
        K.Box(Id,Local(Half-38.,1367.,-35.),V(6.,77.,3.),Brass);
    }
}

// A low bronze sun on the underside echoes the lily laid into the deck
// above. The entire coffer leaves with the balcony, including the light.
static void BalconyCoffer(Kit& K,int Id,V Centre,double S,double Half)
{
    const Ink JadeBlue(0x18384c,.41f,.29f),Ivory(0xffe9c1,.17f,.12f,1.04f);
    const V Local=Centre+V(0.,1390.*S,-34.);
    K.Box(Id,Local,V(Half-99.,96.,1.),JadeBlue);
    const V Axis=K.At(Local);
    K.Kindle(Id,Axis-V(0,0,36.),14.,0xffc375);
    auto& M=K.Art(Id);
    M.Lathe(Axis,-3.,-1.,43.,54.,Brass,12);
    M.Lathe(Axis,-3.,-3.,31.,43.,Brass,12);
    M.Lathe(Axis,-8.,-3.,27.,31.,JadeDark,12);
    M.Lathe(Axis,-8.,-8.,21.,27.,Brass,12);
    M.Lathe(Axis,-13.,-8.,13.,21.,Ivory,12);
    M.Lathe(Axis,-14.,-13.,0.,13.,Ivory,12);
    K.Small(Id,[&](Reef::FReefMesh& Mesh)
    {
        const double Span=Half-107.;
        auto P=[&](double U,double W,double Z){return K.At(Local+V(U,W,Z));};
        for(double E:{-1.,1.})
        {
            for(int J=-4;J<=4;++J)
            {
                const double A=J*.18,H=sin(A)*48.,X=E*cos(A)*48.;
                const double R=Span-FMath::Abs(J)*25.;
                Mesh.Quad(P(X,H-E*3.,-1.42),P(X,H+E*3.,-1.42),
                    P(R*E,J*19.+E*1.2,-1.42),P(R*E,J*19.-E*1.2,-1.42),J%2?Jade:Saffron);
            }
            const V Border(0.,E*86.-2.,-1.5);
            Mesh.Quad(P(-Span,0.,0.)+Border,P(-Span,4.,0.)+Border,
                P(Span,4.,0.)+Border,P(Span,0.,0.)+Border,Brass);
        }
    });
}
