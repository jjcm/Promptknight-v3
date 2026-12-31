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
