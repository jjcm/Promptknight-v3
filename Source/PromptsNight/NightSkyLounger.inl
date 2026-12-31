// One health group per lounger. Use the same hinge and half widths for
// the cushions, their brass rails, the wood slats and the player collision.
static void DeckChair(Kit& K,int Support,double X,double Side,double Base)
{
    const int Seat=K.Panel(ENightPart::Prop,91);
    K.RestOn(Seat,Support);
    const Ink Rouge(0xe73642,.68f),Marine(0x1e6686,.72f),Ivory(0xfff3d7,.8f),
              Towel(0xffb33b,.89f),Shell(0xc05d39,.74f);
    const Ink Stripe=Side<0.?Marine:Rouge;
    const double Out=X<0.?-1.:1.;
    const double Lift=Side>0.?1.:0.;
    auto P=[&](double U,double W,double H){return V(X+U,Side*W,Base+Lift+H);};
    auto& M=K.Art(Seat);
    const double A=X<0.?.77:.6;
    const FQuat R(V::ForwardVector,A*Side);
    auto Up=[&](double U,double Extent,double Thick)
    {
        return P(U,914.,42.)+R.RotateVector(V(0.,Side*Extent,Thick));
    };
    auto Pad=[&](V Centre,double LongHalf,FQuat Tilt)
    {
        // Round off the return where the cloth wraps over the frame.
        const double Widths[]{-39.,-38.,-36.,-34.,-27.,-20.,-13.,-6.,6.,13.,20.,27.,34.,36.,38.,39.};
        auto Roll=[&](int N,double H,double Curve)
        {
            const double U=Widths[N];
            const double Round=FMath::Max(0.,FMath::Abs(U)-34.);
            const double D=FMath::Min(1.,FMath::Max(0.,FMath::Abs(H)-(LongHalf-5.))*.2);
            const double Height=6.5-FMath::Square(U/40.)-Round*Round*.18-Curve;
            return K.At(Centre+Tilt.RotateVector(V(U-D*Round*U/80.,H,Height)));
        };
        const double Folds[]{-LongHalf,-LongHalf+2.,-LongHalf+5.,LongHalf-5.,LongHalf-2.,LongHalf};
        const double Curve[]{4.5,1.2,0.,0.,1.2,4.5};
        for(int N=0;N<15;++N)
        {
            const Ink Hue=N%2 || N<3 || N>11?Ivory:Stripe;
            for(int J=0;J<5;++J)
            {
                const V A0=Roll(N,Folds[J],Curve[J]),A1=Roll(N+1,Folds[J],Curve[J]);
                const V B0=Roll(N,Folds[J+1],Curve[J+1]),B1=Roll(N+1,Folds[J+1],Curve[J+1]);
                M.Quad(A0,A1,B1,B0,Hue);
            }
            for(int J:{0,5})
            {
                auto Bottom=[&](int I)
                {
                    return K.At(Centre+Tilt.RotateVector(V(Widths[I]*.93,Folds[J]*.98,-5.)));
                };
                const V L=Roll(N,Folds[J],4.5),H=Roll(N+1,Folds[J],4.5);
                if(!J)M.Quad(H,L,Bottom(N),Bottom(N+1),Hue);
                else M.Quad(L,H,Bottom(N+1),Bottom(N),Hue);
            }
        }
        for(double D:{-1.,1.})
        {
            auto Edge=[&](double H,double Rise){return Centre+Tilt.RotateVector(V(38.*D,H,Rise));};
            K.Rod(Seat,Edge(5.-LongHalf,0.),Edge(LongHalf-5.,0.),2.,Ivory,7);
        }
        K.Box(Seat,Centre+Tilt.RotateVector(V(0,0,-3.)),V(37.,LongHalf-1.,3.5),Ivory,Tilt);
    };

    Pad(P(0.,823.,43.),89.,FQuat::Identity);
    Pad(Up(0.,74.,0.),70.,R);
    K.Block(Seat,P(0.,823.,41.),V(38.,90.,8.));
    K.Block(Seat,Up(0.,74.,0.),V(38.,70.,7.),R);
    for(double E:{-1.,1.})
    {
        const double U=E*41.;
        K.Rod(Seat,P(U,730.,37.),P(U,988.,37.),3.,Brass,9);
        K.Rod(Seat,P(U,914.,37.),Up(U,143.,-4.),3.,Brass,9);
        K.Rod(Seat,P(U,983.,37.),Up(U,100.,-5.),2.6,Brass,9);
        K.Rod(Seat,P(U-4.,914.,37.),P(U+4.,914.,37.),6.,Shell,12);
        for(double W:{757.,957.})
        {
            K.Box(Seat,P(U,W,18.),V(3.,5.,18.),Teak);
            K.Box(Seat,P(U,W,4.),V(4.,6.,4.),Brass);
            K.Block(Seat,P(U,W,18.),V(4.,5.,18.));
        }
        for(double W:{810.,906.})K.Rod(Seat,P(U,W,37.),P(U,W,66.),2.4,Brass,8);
        K.Box(Seat,P(U,859.,66.),V(4.5,57.,2.6),Teak);
        K.Block(Seat,P(U,859.,66.),V(4.5,57.,2.6));
    }
    for(int J=0;J<8;++J)K.Box(Seat,P(0.,744.+22.5*J,34.),V(42.,8.,2.5),Teak);
    for(int J=0;J<6;++J)K.Box(Seat,Up(0.,15.+23.*J,-8.),V(42.,9.,2.5),Teak,R);
    // Tie a rolled pillow to the reclining pad.
    const V Neck=Up(0.,120.,15.);
    const auto Roll=K.Turn(FQuat(V::RightVector,UE_DOUBLE_PI*.5));
    auto Shape=[&](double U0,double U1,double R0,double R1,Ink Dye)
    {
        if(U1<U0 || (U0==U1 && U0<0.)){Swap(U0,U1);Swap(R0,R1);}
        M.Lathe(K.At(Neck),U0,U1,R0,R1,Dye,18,0.,UE_DOUBLE_PI*2.,Roll);
    };
    Shape(-24.,24.,11.,11.,Ivory);
    for(double E:{-1.,1.})
    {
        // Straps continue down onto the pad behind the roll.
        K.Box(Seat,Up(E*24.,124.,5.),V(3.,20.,2.),Stripe,R);
        Shape(E*21.,E*27.,11.3,11.3,Stripe);
        Shape(E*27.,E*30.,11.,10.,Ivory);
        Shape(E*30.,E*32.,10.,6.8,Ivory);
        Shape(E*32.,E*32.,6.8,0.,Ivory);
        M.Hoop(K.At(Neck+V(E*32.,0.,0.)),6.7,.65,Stripe,14,5,Roll);
    }
    // Fitted sun monogram on the exposed curve of the bolster.
    K.Small(Seat,[&](auto& Mesh)
    {
        for(int I=0;I<16;++I)
        {
            auto Stamp=[&](double T,double Size)
            {
                const double Angle=T*UE_DOUBLE_PI/8.;
                const double Offset=sin(Angle)*Size;
                return K.At(Up(cos(Angle)*Size,120.+Offset,15.+sqrt(11.2*11.2-Offset*Offset)));
            };
            const Ink Dye=Side<0.?Marine:Rouge;
            Mesh.Quad(Stamp(I,.03),Stamp(I,4.),Stamp(I+1.,4.),Stamp(I+1.,.03),Dye);
            if(!(I%2))Mesh.Quad(Stamp(I,4.9),Stamp(I,7.),Stamp(I+1.,7.),Stamp(I+1.,4.9),Dye);
        }
    });
    K.Block(Seat,Neck,V(27.,10.,9.),R);
    if(X*Side>0.)
    {
        // A striped towel lies over the near end and hangs over one rail.
        K.Box(Seat,P(Out*6.,764.,50.5),V(36.,21.,1.1),Towel);
        K.Box(Seat,P(Out*43.,764.,37.),V(1.1,21.,14.5),Towel);
        for(double U:{-22.,-18.,35.,39.})
            K.Box(Seat,P(U*Out,764.,52.),V(1.,21.,.42),Ivory);
        for(int J=-5;J<=5;++J)
            K.Rod(Seat,P(Out*43.,764.+J*3.8,24.),P(Out*43.,764.+J*3.8,17.+(J+5)%3),.8,Ivory,5);
        for(double H:{28.,32.})K.Box(Seat,P(Out*44.3,764.,H),V(.5,21.,1.),Ivory);
    }
}
