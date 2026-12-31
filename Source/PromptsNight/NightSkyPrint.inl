// A three-panel woodcut over the bath. All ink is on the supporting
// wall, so nothing stays hanging over the tile when that wall breaks.
static void BathPrint(Kit& K,int Id,double X,double Y,double H,int Facing,bool Dusk)
{
    auto Board=[&](double Offset,double U,double W,double Hh,Ink Color,double Depth)
    {
        K.Box(Id,V(X+Facing*Offset,Y+Facing*U,H),V(Depth,W,Hh),Color);
    };
    Board(12.,0.,184.,96.,Teak,2.6);
    Board(14.8,0.,180.,92.,Brass,1.);
    Board(15.9,0.,178.,90.,Linen,.65);
    const V Normal=K.Turn().RotateVector(V(Facing,0.,0.));
    auto& Art=K.Art(Id);
    auto P=[&](double U,double Z,int Layer)
    {
        return K.At(V(X+Facing*(17.+Layer*.31),Y+Facing*U,H+Z));
    };
    auto Band=[&](double Left,double Right,double Lo,double Hi,int Layer,Ink Low,Ink High)
    {
        const int I=Art.P.Num();
        Art.Vertex(P(Left,Lo,Layer),Normal,Low);
        Art.Vertex(P(Right,Lo,Layer),Normal,Low);
        Art.Vertex(P(Right,Hi,Layer),Normal,High);
        Art.Vertex(P(Left,Hi,Layer),Normal,High);
        Art.Tri(I,I+2,I+1);
        Art.Tri(I,I+3,I+2);
    };
    using Pen=FVector2D;
    auto Patch=[&](Pen A,Pen B,Pen C,int Layer,Ink Dye)
    {
        const int I=Art.P.Num();
        Art.Vertex(P(A.X,A.Y,Layer),Normal,Dye);
        Art.Vertex(P(B.X,B.Y,Layer),Normal,Dye);
        Art.Vertex(P(C.X,C.Y,Layer),Normal,Dye);
        if(((B-A)^(C-A))>0.)Art.Tri(I,I+2,I+1);
        else Art.Tri(I,I+1,I+2);
    };
    const Ink Paper(0xffedad,.9f),Haze(Dusk?0xee8777:0xffc170,.93f),
        Deep(Dusk?0x272252:0x10535c,.91f),Shore(Dusk?0x141630:0x0d3036,.96f);
    Band(-172.,172.,-36.,84.,0,Haze,Dusk?Ink(0x8d3564):Ink(0xf26949));
    const FQuat Face=K.Turn(FQuat(V::RightVector,Facing*UE_DOUBLE_PI*.5));
    const double Centre=Dusk?102.:-94.;
    Art.Lathe(P(Centre,42.,1),0.,0.,28.,0.,Paper,28,0.,2.*UE_DOUBLE_PI,Face);
    for(double Z:{7.,24.,50.})
    {
        const double A=Z==7.?76.:-2.*Z;
        Band(A-38.,A+42.,Z,Z+1.88,2,Haze,Haze);
        Band(A-18.,A+14.,Z+4.,Z+4.65,2,Linen,Linen);
    }

    // Separate distant ridges and a snowy summit from the two banks.
    auto Mountains=[&](std::initializer_list<Pen> Crest,int Layer,Ink Dye)
    {
        for(const Pen* B=Crest.begin()+1;B!=Crest.end();++B)
        {
            const Pen* A=B-1;
            Art.Quad(P(A->X,-36.,Layer),P(B->X,-36.,Layer),P(B->X,B->Y,Layer),P(A->X,A->Y,Layer),Dye);
        }
    };
    Mountains({{-172.,-7.},{-146.,18.},{-127.,8.},{-117.,10.},{-96.,-10.},{-73.,9.},
        {-68.,6.},{-42.,24.},{-19.,7.},{42.,1.},{90.,15.},{116.,4.},{155.,28.},{172.,19.}},
        3,Dusk?Ink(0xbc5465,.98f):Ink(0xce6353,.98f));
    Mountains({{-172.,-25.},{-72.,-16.},{-46.,-7.},{-8.,40.},{12.,43.},{38.,15.},{52.,4.},
        {76.,-15.},{101.,-11.},{125.,1.},{172.,-24.}},4,Dusk?Ink(0x5c3872):Ink(0x58436a));
    Art.Quad(P(-26.,17.7,5),P(31.,22.,5),P(12.,43.,5),P(-8.,40.,5),Paper);
    Patch({-26.,18.},{-19.,5.},{-8.,21.},5,Paper);
    Patch({-14.,20.},{-7.,14.},{2.,23.},5,Paper);
    Patch({-.5,21.},{8.,7.},{15.,22.},5,Paper);
    Patch({15.,21.},{27.,14.},{28.,23.},5,Paper);
    Mountains({{-172.,18.},{-135.,-1.},{-97.,-5.},{-65.,-22.},{-32.,-26.},{-4.,-33.},
        {24.,-22.},{95.,-11.},{123.,-12.},{147.,3.},{172.,14.}},6,Deep);
    Band(-172.,172.,-84.,-36.,6,Dusk?Ink(0x292959):Ink(0x115165),Dusk?Ink(0xca7281):Ink(0x63c5c3));
    for(int J=0;J<11;++J)
    {
        const double U=Centre+(J%4-2)*4.,Width=8.+(29*J)%23,Z=-39.-4.*J;
        Band(U-Width,U+Width,Z,Z+1.95-.1*J,7,Paper,Saffron);
        Band(-.28*U-J*6.,-.28*U-J*6.+15.+J,Z,Z+.8,7,Linen,Linen);
    }
    Patch({-172.,-24.},{-49.,-84.},{-172.,-84.},8,Shore);
    Patch({172.,-6.},{78.,-84.},{172.,-84.},8,Shore);
    auto Pine=[&](double U,double Z,double Height)
    {
        Patch({U-2.,Z-2.},{U+2.,Z-2.},{U,Z+Height},9,Shore);
        for(int J=0;J<5;++J)
        {
            const double W=Height*(.19-J*.032),B=Z+Height*(.13+J*.15);
            Patch({U-W,B},{U+W,B+1.},{U,B+Height*.27},9,Shore);
        }
    };
    Pine(-148.,-39.,96.);
    Pine(-126.,-48.,64.);
    Pine(-112.,-55.,28.);
    Pine(150.,-33.,72.);
    Pine(126.,-51.,57.);
    for(double D:{-1.,1.})
    {
        for(auto Bird:{Pen(-47.,49.),Pen(-24.,63.),Pen(-12.,54.)})
            Patch(Bird,Bird+Pen(D*8.,7.),Bird+Pen(D*3.,1.),9,Deep);
        Board(19.,D*57.5,3.5,88.,Teak,2.55);
        Board(21.5,D*57.5,1.,88.,Brass,.58);
    }
}
