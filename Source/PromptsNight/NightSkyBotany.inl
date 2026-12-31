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