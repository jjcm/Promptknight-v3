// West roof. The deck can balance on either slab. Everything on the
// inside of the tile rim breaks with the basin, towels stay on the deck.
struct FSkyPool
{
    Kit& K;
    const double Base;
    const int Deck,Pool;
    const Ink Aqua{0x23afbb,.3f,.04f},Deep{0x0c6780,.48f,.03f},Cobalt{0x295595,.5f},
        Red{0xe5482e,.57f},Ivory{0xfff3da,.65f},Bronze{0xb98a3c,.3f,.75f},Gilt{0xe0b354,.26f,.8f},
        Navy{0x1b3468,.5f,.05f},Coping{0xf4ead6,.55f};

    FSkyPool(Kit& In,int Left,int Right,double Roof)
        :K(In),Base(Roof),Deck(In.Panel(ENightPart::Floor)),Pool(In.Panel(ENightPart::Masonry))
    {
        K.RestOn(Deck,Left);
        K.RestOn(Deck,Right);
        K.RestOn(Pool,Deck);
    }
    V At(double X,double Y,double Z) const {return V(X,Y-960.,Base+Z);}

    void Boards()
    {
        K.Box(Deck,At(0,18.,3.5),V(560.,208.,3.5),Teak);
        K.Block(Deck,At(0,18.,5.),V(560.,208.,5.));
        // The joints drift between planks. A double border picks up the
        // blue and gold from the matching chaises.
        const Ink Oak[]={Ink(0xc98a53,.74f),Ink(0xc58348,.74f),Ink(0xdca56b,.75f),Ink(0xd99d60,.74f)};
        for(int I=0;I<16;++I)
        {
            double Lo=-540.;
            for(int J=0;J<=4;++J)
            {
                const double Hi=J==4?540.:280.*J-395.+43.*((I*3)%5-2);
                K.Box(Deck,At((Lo+Hi)*.5,-158.25+I*23.5,8.5),V((Hi-Lo)*.5-.45,11.4,1.5),Oak[(I+3*J+I/3)%4]);
                Lo=Hi;
            }
        }
        for(double D:{-1.,1.})
        {
            K.Box(Deck,At(550.*D,18.,8.5),V(10.,208.,1.5),Navy);
            K.Box(Deck,At(0.,18.+D*198.,8.5),V(540.,10.,1.5),Navy);
            K.Box(Deck,At(542.*D,18.,10.2),V(1.,191.,.25),Saffron);
            K.Box(Deck,At(0.,18.+D*190.,10.2),V(543.,1.,.25),Saffron);
            K.Box(Deck,At(558.5*D,18.,10.2),V(.8,207.,.25),Saffron);
            K.Box(Deck,At(0.,18.+D*206.5,10.2),V(557.7,0.8,.25),Saffron);
        }
        auto Skirt=[&](double D,int F)
        {
            return F?FSkyFace::Wall(K,Deck,At(D*560.,18.,0.),V(D,0,0))
                    :FSkyFace::Wall(K,Deck,At(0.,18.+D*208.,0.),V(0,D,0));
        };
        for(double D:{-1.,1.})for(int F=0;F<2;++F)
        {
            const double Half=F?208.:560.;
            Skirt(D,F).Rect(-Half,0.,Half,7.,.25,Navy);
        }
        K.Small(Deck,[&](Reef::FReefMesh&)
        {
            const FSkyFace Top=FSkyFace::Ground(K,Deck,At(0.,18.,10.));
            for(double D:{-1.,1.})
            {
                for(int I=-9;I<=9;++I)Top.Lozenge(I*58.,D*198.5,9.,5.5,.3,SkyGilt);
                for(int I=-3;I<=3;++I)Top.Lozenge(D*550.5,I*56.,5.5,9.,.3,SkyGilt);
                for(int F=0;F<2;++F)
                {
                    const double Half=F?208.:560.;
                    const FSkyFace Edge=Skirt(D,F);
                    Edge.Rect(-Half,1.,Half,2.,.5,SkyGilt);
                    Edge.Rect(-Half,8.4,Half,9.4,.5,SkyGilt);
                    const int Count=F?7:19;
                    for(int I=0;I<Count;++I)
                        Edge.Lozenge(-Half+Half*2.*(I+.5)/Count,5.2,7.,2.8,.5,SkyGilt);
                }
            }
        });
    }

    // Glazed skirt on the outside of the basin: ivory points hang
    // between folded turquoise facets, under a line of aqua light.
    void Frieze(const FSkyFace& Pen,double Half,int Count)const
    {
        using Pt=FVector2D;
        const Ink Lagoon(0x1fa3ad,.28f,.06f),Shoal(0x137f92,.3f,.06f),Abyss(0x0d4f73,.32f,.06f);
        const Ink Light(0x6ff5ee,.25f,.05f,.9f);
        const double Lo=12.5,Hi=31.5,Pitch=Half*2./Count;
        Pen.Rect(-Half,Lo,Half,Hi,.4,Shoal);
        Pen.Relief(-Half,10.,Half,Lo,-.3,1.3,SkyGilt,SkyGiltDeep);
        Pen.Relief(-Half,Hi,Half,Hi+2.,-.3,1.3,SkyGilt,SkyGiltDeep);
        Pen.Rect(-Half,Hi+2.,Half,40.,.4,Navy);
        Pen.Rect(-Half,35.6,Half,38.,.8,Light);
        K.Small(Pool,[&](Reef::FReefMesh&)
        {
            for(int I=0;I<Count;++I)
            {
                const double X0=-Half+Pitch*I,X1=X0+Pitch,C=X0+Pitch*.5;
                // Edge to edge, so the facets share one plane.
                Pen.Tri(Pt(X0,Hi),Pt(X1,Hi),Pt(C,Lo),.8,Ivory);
                Pen.Tri(Pt(X0,Hi),Pt(C,Lo),Pt(X0,Lo),.8,Lagoon);
                Pen.Tri(Pt(X1,Hi),Pt(X1,Lo),Pt(C,Lo),.8,Abyss);
                Pen.Lozenge(C,Hi-6.,3.2,4.,1.1,SkyGilt);
            }
        });
    }

    // A running wave in the band between the water and the coping.
    void Waterline(const FSkyFace& Pen,double Half,int Count)const
    {
        using Pt=FVector2D;
        const Ink Swell(0x1c9fae,.28f,.06f),Trough(0x0f6f8c,.3f,.06f);
        const double Lo=25.,Hi=40.,Pitch=Half*2./Count;
        Pen.Rect(-Half,Lo,Half,Hi,.5,Ivory);
        Pen.Rect(-Half,Lo,Half,28.5,.8,Trough);
        Pen.Rect(-Half,38.6,Half,Hi,.8,Swell);
        K.Small(Pool,[&](Reef::FReefMesh&)
        {
            // Each wave climbs slowly and breaks steeply.
            auto Crest=[](double T){return 30.5+6.5*(T<.7?sin(T/.7*UE_DOUBLE_PI*.5):cos((T-.7)/.3*UE_DOUBLE_PI*.5));};
            const double Cuts[7]={0.,.2,.4,.58,.7,.85,1.};
            for(int I=0;I<Count;++I)
            {
                const double X0=-Half+Pitch*I;
                for(int J=0;J<6;++J)
                {
                    const double A=Cuts[J],B=Cuts[J+1];
                    Pen.Quad(Pt(X0+Pitch*A,28.5),Pt(X0+Pitch*B,28.5),Pt(X0+Pitch*B,Crest(B)),Pt(X0+Pitch*A,Crest(A)),.8,Swell);
                }
                Pen.Arc(X0+Pitch*.66,32.6,1.3,2.7,0.,UE_DOUBLE_PI*1.4,7,1.1,Ivory,Ivory);
            }
        });
    }

    void Tile()
    {
        // Meet the side walls at the corners instead of covering the
        // joint twice. Smooth ivory coping oversails the glazed skirt.
        K.Solid(Pool,At(0.,0.,17.),V(290.,105.,7.),Deep);
        for(double D:{-1.,1.})
        {
            K.Solid(Pool,At(0.,D*125.,25.),V(330.,20.,15.),Deep);
            K.Solid(Pool,At(D*310.,0.,25.),V(20.,105.,15.),Deep);
            K.Box(Pool,At(0.,D*125.5,41.25),V(332.,21.5,1.25),Coping);
            K.Box(Pool,At(D*310.5,0.,41.25),V(21.5,104.,1.25),Coping);
            Frieze(FSkyFace::Wall(K,Pool,At(0.,D*145.,0.),V(0,D,0)),330.,22);
            Frieze(FSkyFace::Wall(K,Pool,At(D*330.,0.,0.),V(D,0,0)),145.,10);
            Waterline(FSkyFace::Wall(K,Pool,At(0.,D*105.,0.),V(0,-D,0)),290.,20);
            Waterline(FSkyFace::Wall(K,Pool,At(D*290.,0.,0.),V(-D,0,0)),105.,7);
        }
        K.PoolSurface(Pool,At(0.,0.,26.),FVector2D(290.,105.));
    }

    void Steps()
    {
        const FQuat Upright=K.Turn(FQuat(V::ForwardVector,UE_DOUBLE_HALF_PI));
        for(double Y:{-22.,22.})
        {
            auto Bend=[&](double Angle){return At(320.+40.*cos(Angle),Y,80.+40.*sin(Angle));};
            K.Small(Pool,[&](auto& M)
            {
                M.Drum(K.At(At(360.,Y,12.)),8.,4.,Bronze,12);
                M.Hoop(K.At(At(320.,Y,80.)),40.,3.5,Gilt,20,10,Upright,0.,UE_DOUBLE_PI);
                for(double X:{280.,360.})M.Rod(K.At(At(X,Y,X>320.?14.:22.)),K.At(At(X,Y,80.)),3.5,Gilt,10);
            });
            for(int I=0;I<6;++I)
            {
                const V A=Bend(I*UE_DOUBLE_PI/6.),B=Bend((I+1)*UE_DOUBLE_PI/6.);
                K.Block(Pool,(A+B)*.5,V((B-A).Size()*.5+.5,3.5,4.5),
                        FQuat::FindBetweenNormals(V::ForwardVector,(B-A).GetSafeNormal()));
            }
            K.Block(Pool,At(360.,Y,45.),V(3.5,3.5,35.));
            K.Block(Pool,At(280.,Y,52.),V(3.5,3.5,28.));
        }
        for(int I=0;I<3;++I)
        {
            const V P=At(280.,0.,34.+I*16.);
            K.Solid(Pool,P,V(7.,19.,1.5),Bronze);
            for(int J=-1;J<=1;++J)K.Box(Pool,P+V(J*3.,0,1.7),V(.78,17.,.22),Deep);
        }
    }

    void Ring()
    {
        const V C=K.At(At(-110.,0.,29.));
        // All eight gores meet at the same angles. A raised band
        // holds the white cord, scalloped a little between each tie.
        for(int I=0;I<8;++I)
        {
            const double Mid=I*UE_DOUBLE_PI*.25;
            K.Art(Pool).Hoop(C,30.,8.7,I%2?Red:Ivory,6,10,K.Turn(),Mid-UE_DOUBLE_PI*.125,Mid+UE_DOUBLE_PI*.125);
        }
        K.Small(Pool,[&](auto& M)
        {
            auto Tie=[&](double T,double D,double Height)
            {
                return C+K.Turn().RotateVector(V(cos(T)*D,sin(T)*D,Height));
            };
            for(int I=0;I<4;++I)
            {
                const double A=(I+.5)*UE_DOUBLE_HALF_PI;
                const FQuat Turn=K.Turn(FQuat(V::UpVector,A)*FQuat(V::ForwardVector,UE_DOUBLE_HALF_PI));
                M.Hoop(Tie(A,31.,0.),9.6,1.25,Ink(0xa53122,.75f),16,6,Turn);
                V Last=Tie(A,40.5,.6);
                for(int J=1;J<=12;++J)
                {
                    const double T=J/12.,Swing=sin(T*UE_DOUBLE_PI);
                    const V Next=Tie(A+T*UE_DOUBLE_HALF_PI,40.5+4.3*Swing,.6-2.4*Swing);
                    M.Rod(Last,Next,.88,Ivory,6);
                    Last=Next;
                }
            }
            // Slim foil crescents rest just above the moving water.
            auto Wake=[&](double X,double Y,double R,double Phase,double Arc,double Width)
            {
                for(int I=0;I<=16;++I)
                {
                    const double T=I/16.,A=Phase+T*Arc;
                    const double W=.035+Width*sin(T*UE_DOUBLE_PI);
                    const int F=M.P.Num();
                    const Ink Foam(0xb4f3f1,.26f,.07f,.24f);
                    for(double L:{R-W,R+W})
                        M.Vertex(K.At(At(X+L*cos(A),Y+L*sin(A),26.48)),V::UpVector,Foam);
                    if(I){M.Tri(F-2,F+1,F-1);M.Tri(F-2,F,F+1);}
                }
            };
            Wake(-110.,0.,47.,.9,3.1,.92);
            Wake(-107.,2.,55.,-2.1,2.35,.65);
            Wake(-110.,0.,50.,-.2,.95,.65);
            Wake(-106.,0.,58.,1.25,1.2,.58);
            for(double Y:{-22.,22.})
            {
                Wake(280.,Y,10.,1.45,3.55,.84);
                Wake(280.,Y,15.,2.6,1.87,.57);
            }
        });
    }

    void Towels()
    {
        // The stripes follow each fold around the ends of the towels.
        auto Fold=[&](V C,double U,double W,double Spin,Ink Cloth,Ink Stripe)
        {
            const FQuat Q(V::UpVector,Spin);
            auto Pt=[&](double X,double Y,double Z){return C+Q.RotateVector(V(X,Y,Z));};
            K.Small(Deck,[&](auto& M)
            {
                const FQuat Turn=K.Turn(Q*FQuat(V::RightVector,UE_DOUBLE_HALF_PI));
                auto Band=[&](double L,double R,Ink Dye)
                {
                    M.Box(K.At(Pt((L+R)*.5,0.,0.)),V((R-L)*.5,W,3.),Dye,K.Turn(Q));
                    for(double D:{-1.,1.})
                    {
                        const V End=K.At(Pt(0.,W*D,0.));
                        const double A=D>0.?0.:UE_DOUBLE_PI,B=A+UE_DOUBLE_PI;
                        M.Lathe(End,L,R,3.,3.,Dye,8,A,B,Turn);
                        if(L==-U)M.Lathe(End,L,L,0.,3.,Dye,8,A,B,Turn);
                        if(R==U)M.Lathe(End,R,R,3.,0.,Dye,8,A,B,Turn);
                    }
                };
                Band(-U,-U+4.,Cloth);
                Band(-U+4.,-U+6.6,Stripe);
                Band(-U+6.6,-U+8.,Cloth);
                Band(-U+8.,-U+9.,Stripe);
                Band(-U+9.,U,Cloth);
                for(int I=-5;I<=5;++I)
                    M.Rod(K.At(Pt(-U,I*W*.17,-.4)),K.At(Pt(-U-1.95,I*W*.17+.5,-1.8)),.44,Cloth,4);
            });
        };
        Fold(At(-400.,-60.,13.),28.,17.,.06,Ivory,Aqua);
        Fold(At(-399.,-59.,19.),27.,16.,.09,Aqua,Ivory);
        Fold(At(-397.,-59.,25.),25.,15.,.03,Ivory,Cobalt);
        Fold(At(-400.,-6.,13.),27.,13.,-.14,Aqua,Ivory);
        Fold(At(-399.,-7.,19.),25.,12.,-.2,Linen,Red);
        K.Block(Deck,At(-400.,-60.,19.),V(27.,18.,9.));
        K.Block(Deck,At(-400.,-6.,16.),V(25.,14.,6.));

        // A rolled beach mat with two canvas ties.
        K.Small(Deck,[&](auto& M)
        {
            const V O=K.At(At(-461.,-39.,19.));
            const auto Q=K.Turn(FQuat(V::UpVector,-.13)*FQuat(V::ForwardVector,UE_DOUBLE_HALF_PI));
            M.Drum(O,9.,73.,Ink(0xdfa860,.85f),16,Q);
            for(double D:{-1.,1.})
            {
                M.Drum(O+Q.GetAxisZ()*(22.*D),9.3,5.,Red,16,Q);
                const V End=O+Q.GetAxisZ()*(36.5*D);
                for(double R:{2.,4.,6.,8.})M.Hoop(End,R,.47,Teak,16,4,Q);
            }
        });
    }

    void Assemble()
    {
        Boards();
        Tile();
        Steps();
        Ring();
        Towels();
    }
};
