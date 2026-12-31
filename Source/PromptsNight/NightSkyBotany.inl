// The ground floor has two pools and a reflecting motif in the paving.
// The tiny lap joints here are flat, with no new lip for the player's feet.
static void HeronWalk(Kit& K,int Floor,V Base)
{
    K.Small(Floor,[&](Reef::FReefMesh& M)
    {
        const V C=K.At(Base);
        const Ink Green(0x16656c,.47f),Honey(0xdeac50,.39f,.29f),Rim(0x25394e,.46f),
                  Aqua(0x5cbab0,.42f),Pearl(0xffebbd,.53f);
        auto Tile=[&](double X,double Y,double W,double H,double Z,Ink Dye)
        {
            const V P=C+K.Heading.RotateVector(V(X,Y,Z));
            const V A=K.Heading.GetAxisX()*W,B=K.Heading.GetAxisY()*H;
            M.Quad(P-A-B,P+A-B,P+A+B,P-A+B,Dye);
        };
        // Set into the pool surround, with an uninterrupted passage in
        // front for anyone coming off the stairs.
        Tile(0,0,409.,212.,.25,Rim);
        Tile(0,0,404.,207.,.49,Honey);
        Tile(0,0,399.,202.,.72,Green);
        Tile(0,0,379.,182.,.98,Rim);
        for(int J=-2;J<2;++J)
        for(int I=-4;I<4;++I)
            Tile(94.*(I+.5),89.5*(J+.5),46.42,44.22,1.17,((I+J)%2)?Pearl:Cream);
        for(int D:{-1,1})
        {
            for(int J=-5;J<=5;++J)Tile(J*72.,D*192.,25.,1.75,.93,Honey);
            for(int J=-2;J<=2;++J)Tile(D*389.,J*72.,1.75,25.,.93,Honey);
        }
        for(double X:{-252.,0.,252.})
        {
            const V Hub=C+K.Heading.RotateVector(V(X,0,0));
            const double Scale=X==0.?1.:.64;
            auto Disc=[&](double Size,double Z,Ink Dye)
            {
                M.Lathe(Hub,Z,Z,Scale*Size,0.,Dye,48);
            };
            Disc(148.,1.36,Rim);
            Disc(143.,1.55,Honey);
            Disc(137.,1.74,Green);
            Disc(120.,1.92,Rim);
            // An unfurling fan of overlapping currents. The side rosettes
            // turn into the centre. Each wake thins to a brass point.
            for(int I=0;I<12;++I)
            {
                const double Turn=X<0.?-1.:1.;
                auto Wick=[&](double U,double Width)
                {
                    const double A=(I+Width+U*Turn*.91)*UE_DOUBLE_PI/6.;
                    const double R=Scale*(12.+104.*U);
                    return Hub+K.Heading.RotateVector(V(R*cos(A),R*sin(A),2.14));
                };
                auto Span=[](double U){return .012+.383*sin(U*UE_DOUBLE_PI);};
                for(int J=0;J<7;++J)
                {
                    const double A=J/7.,B=(J+1)/7.;
                    M.Quad(Wick(A,-Span(A)),Wick(B,-Span(B)),Wick(B,0),Wick(A,0),I%2?Green:Honey);
                    M.Quad(Wick(A,0),Wick(B,0),Wick(B,Span(B)),Wick(A,Span(A)),I%2?Aqua:Pearl);
                }
            }
            Disc(24.,2.35,Honey);
            Disc(18.,2.55,Rim);
            Disc(10.,2.73,Pearl);
        }
    });
}

// A low light tray on the underside of the floor above each water garden.
// Its ribs sit parallel to the mosaic, even on the opposite stair.
static void PoolCeiling(Kit& K,int Floor,V C)
{
    const Ink Milk(0xffedbb,.34f,.01f,1.02f);
    K.Box(Floor,C-V(0,0,2.),V(452.,238.,2.),JadeDark);
    K.Box(Floor,C-V(0,0,4.8),V(438.,224.,1.),Brass);
    K.Box(Floor,C-V(0,0,6.7),V(434.,220.,1.),Teak);
    for(int S:{-1,1})
    {
        K.Box(Floor,C+V(0,S*197.,-8.),V(411.,3.,.6),Milk);
        K.Box(Floor,C+V(S*410.,0,-8.),V(3.,194.,.6),Milk);
    }
    for(int I=-1;I<=1;++I)
    {
        auto& M=K.Art(Floor);
        const V Hub=K.At(C+V(261.*I,0,0));
        const double R=I?61.:93.;
        M.Drum(Hub-V(0,0,10),R+14.,5.,Brass,20);
        M.Drum(Hub-V(0,0,14),R+9.,3.,JadeDark,20);
        M.Drum(Hub-V(0,0,17),R,4.,Milk,20);
        M.Drum(Hub-V(0,0,19),R*.29,6.,Brass,12);
        for(int J=0;J<10;++J)
        {
            const double A=.2*UE_DOUBLE_PI*J;
            const V Out(cos(A),sin(A),0);
            M.Rod(Hub+Out*(R*.28)-V(0,0,20.),Hub+Out*R-V(0,0,20.),1.22,Brass,5);
        }
    }
}

// Fan bracts and a long, turned keel in the profile of a bird of paradise.
// Each petal is a pair of folded leaves sharing a curved spine.
static void CraneFlower(Kit& K,int Bed,V Stem,double Angle,double Lift,Ink Bloom)
{
    const Ink StemGreen(0x45733d,.84f),Purple(0x653caa,.67f),Edge(0xffda65,.52f,.08f,.19f);
    const V Out(cos(Angle),sin(Angle),0),Across(-Out.Y,Out.X,0.);
    const V Elbow=Stem+V(0,0,Lift*.64)+Across*6.;
    const V Tip=Stem+V(0,0,Lift)+Out*10.;
    K.Rod(Bed,Stem,Elbow,2.1,StemGreen,6);
    K.Rod(Bed,Elbow,Tip,1.92,StemGreen,6);
    K.Small(Bed,[&](Reef::FReefMesh& M)
    {
        auto Blade=[&](V Start,V Travel,V Rise,V Rib,Ink Dye,Ink Reverse)
        {
            auto Pin=[&](double T,double Sign)
            {
                const double Bulge=4.*T*(1.-T);
                return K.At(Start+Travel*T+Rise*Bulge+Rib*(Sign*Bulge)+
                    V(0,0,(Sign==0.?2.7:0.)*Bulge));
            };
            for(int I=0;I<4;++I)
            {
                const double A=I*.25,B=(I+1)*.25;
                for(double D:{-1.,1.})
                {
                    // Split the tips into triangles so a pinched blade
                    // never presents a zero-area face to the renderer.
                    const V P=Pin(A,0.),Q=Pin(B,0.),R=Pin(B,D),S=Pin(A,D);
                    auto Two=[&](V U,V W,V T)
                    {
                        const V N=((W-U)^(T-U)).GetSafeNormal()*D;
                        const int L=M.P.Num();
                        for(V X:{U,W,T})M.Vertex(X,N,Dye);
                        for(V X:{U,W,T})M.Vertex(X,-N,Reverse);
                        const int J=D>0.?1:2;
                        M.Tri(L,L+3-J,L+J);
                        M.Tri(L+3,L+3+J,L+6-J);
                    };
                    if(I!=3)Two(P,Q,R);
                    if(I!=0)Two(P,R,S);
                }
            }
        };
        const FQuat Twist=K.Turn(FQuat(V::UpVector,Angle));
        M.Globe(K.At(Tip+Out*14.),V(22.,6.,5.6),Jade,8,Twist);
        for(double Side:{-1.,1.})
            Blade(Tip-Out*7.,Out*53.+V(0,0,16),Across*(Side*3.)-V(0,0,9.),
                Across*(Side*4.)+V(0,0,6.6),Jade,Coral);
        const Ink Fire(0xff4f25,.38f,0.f,.28f);
        for(int I=0;I<5;++I)
        {
            const double A=(I-1.65)*.46;
            const V D=Out*sin(A)+V(0,0,cos(A)),Wing=Out*cos(A)-V(0,0,sin(A));
            const Ink Bright=I<3?Bloom:(I==3?Fire:Purple);
            Blade(Tip+Out*(4.+I*4.25),D*(28.+3.6*I)+Across*(I%2?8.:-7.),
                Out*(2.+I),Across*(I%2?3.5:-4.5)+Wing*5.8,Bright,I==4?Purple:Edge);
        }
    });
}

static void CoverLeaves(Kit& K,int Bed,V Root,double Seed)
{
    const Ink LeafLight(0x89bb31,.58f,.05f,.09f),LeafShade(0x206744,.6f),Tip(0xf3ec78,.55f,.15f,.18f);
    K.Small(Bed,[&](Reef::FReefMesh& M)
    {
        // Underplanting. The two sides meet along a vein and catch
        // the light differently when looking down over the parapet.
        for(int I=0;I<11;++I)
        {
            const double A=Seed+2.399*I;
            const V Along(cos(A),sin(A),0.),Out(sin(A),-cos(A),0.);
            const double Width=12.+5.*sin(A*3.);
            const V U=Root+Along*(6.+2.*I),E=U+Along*(13.+10.*cos(A))+V(0,0,39.-I*2.5);
            const V C=(U+E)*.5+V(0,0,5.);
            for(int D:{-1,1})
            {
                const V B=C+Out*(D*Width)-V(0,0,7.);
                const V N=K.Heading.RotateVector(((E-U)^(B-U)).GetSafeNormal()*-D);
                const int T=M.P.Num();
                M.Vertex(K.At(U),N,LeafShade);
                M.Vertex(K.At(B),N,I%2?LeafLight:LeafShade);
                M.Vertex(K.At(E),N,I==0?Tip:LeafLight);
                M.Vertex(K.At(C),N,LeafLight);
                const int Front=D>0?1:3;
                M.Tri(T,T+4-Front,T+Front);
                M.Tri(T+Front,T+4-Front,T+2);
            }
        }
    });
}

// The forecourt standards are grafted camellias. White petals mark the
// taxi entrance. Pink marks the sculpture side. The scalloped profiles
// and the trunk remain visible after the individual leaves disappear.
static void Camellia(Kit& K,int Bed,V Root,double Seed,bool White)
{
    const Ink Pine(0x10483a,.74f),Moss(0x338149,.61f),NewLeaf(0x94c547,.50f),
              Bud(White?0xffb86e:0xcd2944,.59f,0.f,.13f),
              Lip(White?0xfff7cc:0xff9b99,.47f,0.f,.28f),Gold(0xffc441,.46f,0.f,.22f);
    K.Rod(Bed,Root+V(0,0,78.),Root+V(0,0,167.),6.,Teak,8);
    const V Centre=K.At(Root);
    auto Base=[&](bool High){return Centre+(High?V(1.8*cos(Seed),2.*sin(Seed),232.):V(0,0,178.));};
    auto Point=[&](bool High,double A,double Z)
    {
        const V Radial(cos(A),sin(A),0.);
        const double C=sqrt(FMath::Max(0.,1.-Z*Z));
        const double Crest=.072*cos(A*7.+Seed+Z*1.3)+.042*sin(A*5.-Seed-Z*5.);
        const double Scale=C*(1.+Crest*C)*(1.-Z*.068);
        return Base(High)+Radial*(Scale*(High?28.:42.))+V(0,0,(High?27.:33.)*(Z+.038*C*sin(6.*A+Z+Seed)));
    };
    auto& Shell=K.Art(Bed);
    for(int Layer=0;Layer<2;++Layer)
    {
        const bool High=Layer!=0;
        const int Around=High?14:18,Stacks=8;
        const int Start=Shell.P.Num();
        for(int Row=0;Row<=Stacks;++Row)
        {
            const double Z=sin((double(Row)/Stacks-.5)*UE_DOUBLE_PI);
            for(int J=0;J<Around;++J)
            {
                const double A=J*(2.*UE_DOUBLE_PI/Around);
                const V P=Point(High,A,Z);
                const V N=((P-Base(High))*V(1.,1.,High?1.03:1.49)).GetSafeNormal();
                const double Value=.18*(High?1.:0.)+.09*cos(3.*A+Seed)*sqrt(FMath::Max(0.,1.-Z*Z));
                Ink Dye=Moss;
                Dye.Color=FMath::Lerp(Pine.Color,Moss.Color,float(FMath::Clamp(.67+.78*Z+Value,0.,1.)));
                Dye.Color=FMath::Lerp(Dye.Color,NewLeaf.Color,float(FMath::Clamp(.52*Z+.8*Value,0.,1.)));
                Shell.Vertex(P,N,Dye);
                if(!Row)continue;
                const int L=Start+(Row-1)*Around+J,R=Start+(Row-1)*Around+(J+1)%Around;
                if(Row>1)Shell.Tri(L,R+Around,R);
                if(Row<Stacks)Shell.Tri(L,L+Around,R+Around);
            }
        }
    }

    // Place the sprays on the actual scalloped surface so a blossom
    // follows the cut of its own crown even on the far side of the tree.
    K.Small(Bed,[&](Reef::FReefMesh& M)
    {
        for(int I=0;I<65;++I)
        {
            const bool High=I>=42;
            const double Z=High?-.75+1.66*(I-42)/22.:-.83+1.68*I/41.;
            const double A=Seed+2.3999632*I;
            const V P=Point(High,A,Z);
            const V N=(P-Base(High)).GetSafeNormal();
            const V Right=V(-sin(A),cos(A),0.),Up=N^Right;
            const V Axis=(Up*cos(A*4.)+Right*sin(A*4.)),Across=N^Axis;
            const double W=High?3.75:4.5;
            const double Sign=I%2?-1.:1.;
            const V Stalk=P-N*3.,Vein=P+N*3.6+Axis*W;
            const V End=P+N*3.5+Axis*(2.83*W)+Across*(Sign*1.4);
            for(int D:{-1,1})
            {
                const V Edge=Vein+Across*(D*W)-N*1.4;
                const V Shoulder=Edge+Axis*(.95*W)+N*.63-Across*(D*W*.23);
                const V Normal=(N+.35*D*Across).GetSafeNormal();
                const int T=M.P.Num();
                M.Vertex(Stalk,Normal,Pine);
                M.Vertex(Vein,Normal,I%3?Moss:NewLeaf);
                M.Vertex(Edge,Normal,Moss);
                M.Vertex(End,Normal,NewLeaf);
                M.Vertex(Shoulder,Normal,I%2?Moss:NewLeaf);
                if(D>0){M.Tri(T,T+2,T+1);M.Tri(T+1,T+2,T+4);M.Tri(T+1,T+4,T+3);}
                else {M.Tri(T,T+1,T+2);M.Tri(T+1,T+4,T+2);M.Tri(T+1,T+3,T+4);}
            }
            if(I%3!=1 || Z<-.59 || (!High && Z>.68))continue;
            const V CentreBud=P+N*3.3-Axis*1.8;
            const double Size=(High?5.5:6.9)+.68*cos(I*1.2);
            for(int J=0;J<5;++J)
            {
                const double Angle=A+J*(2.*UE_DOUBLE_PI/5.);
                const V Along=Right*cos(Angle)+Up*sin(Angle),Side=N^Along;
                const V Mid=CentreBud+(Along*.6+N*.19)*Size;
                const V L=Mid-Side*(Size*.38),R=Mid+Side*(Size*.38);
                const int T=M.P.Num();
                M.Vertex(CentreBud,N,Bud);
                M.Vertex(L,N,Lip);
                M.Vertex(Mid+(Along*.36-Side*.23+N*.16)*Size,N,Lip);
                M.Vertex(Mid+(Along*.36+Side*.23+N*.16)*Size,N,Lip);
                M.Vertex(R,N,Lip);
                M.Tri(T,T+2,T+1);M.Tri(T,T+3,T+2);M.Tri(T,T+4,T+3);
                M.Vertex(CentreBud+N*2.2,N,Gold);
                M.Vertex(CentreBud+(Along-.74*Side)*1.7+N*.45,N,Gold);
                M.Vertex(CentreBud+(Along+.74*Side)*1.7+N*.45,N,Gold);
                M.Tri(T+5,T+7,T+6);
                M.Vertex(P-N*4.,Along,Pine);
                M.Vertex(L,Along,Bud);
                M.Vertex(R,Along,Bud);
                M.Tri(T+8,T+10,T+9);
            }
        }
    });
}
