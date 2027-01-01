// Both porticos have a full reception, mirrored about the stair hall.
// Use the same luggage, book and bell as the concierge's suite upstairs.
struct FWelcome : Furnishings
{
    void Lamp(int Id,V Base)const
    {
        const Ink Enamel(0x18605a,.25f,.12f),Light(0xffe9a5,.24f,.0f,1.3f);
        Turn(Id,Base,0.,3.,14.,12.,Teak);
        Turn(Id,Base,3.,5.,12.,8.,Brass);
        Turn(Id,Base,5.,5.,8.,0.,Brass);
        Rod(Id,Base+V(0,0,5),Base+V(0,0,43),2.3,Brass,8);
        Turn(Id,Base,4.,16.,7.,3.4,Enamel);
        Turn(Id,Base,15.,18.,4.,4.,Saffron);
        Turn(Id,Base,18.,18.,4.,0.,Saffron);
        for(double A:{-1.,1.})
        {
            const V Joint=Base+V(A*22.,0,43.);
            Rod(Id,Base+V(0,0,34),Joint,1.8,Brass);
            Rod(Id,Joint,Joint+V(0,-14,0),1.8,Brass);
            Ball(Id,Joint+V(0,-14,0),V(3.,3.,3.),Saffron,8);
        }
        // Glass barrel shade. The bright strip underneath faces the ledger.
        Rod(Id,Base+V(-20,-14,43),Base+V(20,-14,43),11.,Enamel,14);
        Box(Id,Base+V(0,-14,35),V(20.,11.,1.5),Brass);
        Box(Id,Base+V(0,-14,33),V(18.,10.,1.3),Light);
        Rod(Id,Base+V(-14,-20,33),Base+V(-14,-20,17),.52,Brass,4);
        Ball(Id,Base+V(-14,-20,17),V(1.7,1.7,2.7),Saffron,8);
    }

    // Mirror the cabinet but keep the lettering and the ten past ten
    // clock face readable on both wings.
    void Timepiece(int Id)const
    {
        const V C(1510,1235,242);
        auto Point=[&](double U,double D,double Z){return C+V(-M*U,-D,Z);};
        const Ink Ivory(0xffe9bf,.58f,.0f,.22f),Wine(0x642030,.62f);
        for(int I=0;I<24;++I)
        {
            const double A=I*UE_DOUBLE_PI/12.;
            auto Mark=[&](double L,double D){return Point(sin(A)*L,D,cos(A)*L);};
            const bool Major=I%2==0;
            const double Length=Major?69.:61.;
            Rod(Id,Mark(43.,1.),Mark(Length,1.),Major?3.8:2.4,Major?Brass:Saffron);
            if(Major)Ball(Id,Mark(Length-2.,4.),V(3.,3.,3.),GlassLit,6);
        }
        Rod(Id,Point(0,-6,0),Point(0,5,0),49.,JadeDark,32);
        Rod(Id,Point(0,5,0),Point(0,9,0),46.,Brass,32);
        Rod(Id,Point(0,9,0),Point(0,10,0),42.,Ivory,40);
        for(int I=0;I<12;++I)
        {
            const double A=I*UE_DOUBLE_PI/6.;
            const double L=I%3?32.:28.;
            Rod(Id,Point(L*sin(A),10.6,L*cos(A)),Point(38.*sin(A),10.6,38.*cos(A)),
                I%3?1.55:2.5,Wine,5);
        }
        Rod(Id,Point(0,12,0),Point(-19.,12.,15.),2.4,Dark);
        Rod(Id,Point(0,13,0),Point(26.,13.,16.),1.65,Dark);
        Rod(Id,Point(0,13,0),Point(0,16,0),4.,Coral,10);
    }

    void Clerk(int Id)const
    {
        const Ink Oak(0x984429,.56f),InkWell(0x112b34,.49f),Wood(0x612b24,.69f);
        Box(Id,V(1510,1250,160),V(180,6,160),Teak);
        Block(Id,V(1510,1249,161),V(180,7,161));
        for(double Z:{9.,103.,319.})Box(Id,V(1510,1240,Z),V(182,8,4),Brass);
        for(double A:{-1.,1.})
        {
            Box(Id,V(1510+A*178,1238,162),V(4,8,158),Brass);
            Box(Id,V(1510+A*88,1239,239),V(2,5,78),Saffron);
            // Two wall-mounted racks per lobby, twelve hooks apiece.
            const V Start(1510.+A*132.,1243.,150.);
            Box(Id,Start+V(0,0,82),V(40.,2.,82.),Wood);
            Block(Id,Start+V(0,-9,82),V(40.,11.,82.));
            for(int I=0;I<=4;++I)Box(Id,Start+V(0,-10,40*I),V(40.,12.,1.6),Oak);
            for(int J=0;J<=3;++J)Box(Id,Start+V(26.*J-39.,-10,80),V(1.25,12.,81.),Oak);
            for(int I=0;I<4;++I)
                for(int J=0;J<3;++J)
                {
                    const V Hook=Start+V(26.*J-26.,-13,40.*I+28.);
                    Rod(Id,Hook+V(0,11,2),Hook+V(0,-4,5),1.18,Brass);
                    if((I*3+J+int(A*M))%4==0)continue;
                    Rod(Id,Hook+V(0,0,5),Hook-V(0,0,7),.91,Brass,4);
                    Box(Id,Hook-V(0,0,11),V(6.5,1.,7.),I%2?Jade:Velvet);
                    Box(Id,Hook-V(0,1.,11),V(4.7,.38,2.3),Brass);
                    Rod(Id,Hook+V(0,-2.,4.),Hook+V(1.,-2.,-12.),.77,Saffron,4);
                }
            Box(Id,Start+V(0,-10,164),V(41.,13.,2.),Brass);
        }
        Timepiece(Id);
        Box(Id,V(1510,1236,145),V(91,9,23),Brass);
        Box(Id,V(1510,1227,145),V(88,1,20),InkWell);
        const FSignPaint Pen{K.Art(Id),K.At(Place(V(1510,1225.4,145))),
            K.Turn().RotateVector(V(-1,0,0)),K.Turn().RotateVector(V(0,-1,0))};
        Pen.Label("CHECK IN",-74.25,-11.,22.,GlassLit);
        for(double A:{-1.,1.})Pen.Disc(A*82.,0.,2.,Saffron);
    }

    void Desk()const
    {
        const int Counter=Group();
        const Ink Pine(0x24544c,.5f),Jewel(0xb43639,.42f);
        Box(Counter,V(1510,1065,55),V(165,35,55),Pine);
        Block(Counter,V(1510,1065,55),V(165,35,55));
        Block(Counter,V(1510,1065,114),V(172,40,4));
        for(double Side:{-1.,1.})
        {
            for(double Z:{10.,99.})Box(Counter,V(1510,1065+Side*36.,Z),V(165,2.5,2.5),Brass);
            // Brass grooves frame the front and reverse of the counter.
            for(int I=-4;I<=4;++I)
            {
                const V C(1510.+I*36.,1065.+Side*36.,54.);
                Box(Counter,C,V(15.,2.,37.),JadeDark);
                Box(Counter,C+V(0,Side*2.,0),V(1.5,1.5,32.),Saffron);
                for(double D:{-1.,1.})
                    Box(Counter,C+V(D*9.,Side*2.,0),V(1.,1.,16.),Brass);
            }
        }
        Box(Counter,V(1510,1065,4),V(167,37,4),Teak);
        Box(Counter,V(1510,1065,107),V(169,39,3),Brass);
        Box(Counter,V(1510,1065,114),V(172,40,4),Marble);
        Box(Counter,V(1510,1065,113),V(173,41,1.4),Brass);
        SignIn(Counter,V(1484,1064,118),V(1586,1050,118));
        for(double A:{-1.,1.})
        {
            Lamp(Counter,V(1510.+134.*A,1080,118));
            const V Post(1510.+A*150.,978.,0.);
            Block(Counter,Post+V(0,0,49),V(5.,5.,49.));
            Turn(Counter,Post,0.,4.,16.,16.,Dark);
            Turn(Counter,Post,4.,10.,15.,7.,Brass);
            Turn(Counter,Post,10.,10.,7.,0.,Brass);
            Turn(Counter,Post,10.,94.,5.,3.8,Brass);
            Turn(Counter,Post,82.,91.,6.8,6.8,Saffron);
            Turn(Counter,Post,91.,94.,8.,8.,Brass);
            Turn(Counter,Post,94.,94.,8.,0.,Brass);
            Ball(Counter,Post+V(0,0,100),V(8.,8.,8.),Brass,10);
        }
        // The rope sags in front of the fluting. It never adds an
        // invisible blocking wall in the space between the stanchions.
        auto Rope=[](double T){return V(1510.+150.*T,978.,58.+29.*T*T);};
        for(int I=-10;I<10;++I)
            Rod(Counter,Rope(I*.1),Rope((I+1)*.1),3.7,I==-10 || I==9?Brass:Jewel,8);
        // The clock, key cabinet and sign survive loss of the counter.
        Clerk(Group());
    }

    void BellCart()const
    {
        const int Id=Group();
        const V Foot(1844,970,0);
        for(double XEnd:{-1.,1.})for(double YEnd:{-1.,1.})
        {
            const V Hub=Foot+V(43.*XEnd,26.*YEnd,10.);
            const V Axle(0,YEnd,0);
            Rod(Id,Hub-Axle*4.,Hub+Axle*4.,10.,Dark,12);
            Rod(Id,Hub+Axle*4.,Hub+Axle*5.,7.,Brass,12);
            Rod(Id,Hub+Axle*5.,Hub+Axle*6.,3.,Jade,8);
            Box(Id,Hub+V(0,-5.*YEnd,6),V(4.,1.5,8.),Saffron);
        }
        Box(Id,Foot+V(0,0,24),V(56.,33.,4.),Brass);
        Block(Id,Foot+V(0,0,25),V(56.,33.,5.));
        Box(Id,Foot+V(0,0,29),V(54.,31.,1.),Velvet);
        for(double A:{-1.,1.})
        {
            Block(Id,Foot+V(A*51.,0,83),V(3.,3.,53.));
            Rod(Id,Foot+V(A*51.,0,28),Foot+V(A*51.,0,136),3.,Brass,10);
            for(double B:{-1.,1.})
                Rod(Id,Foot+V(A*51.,0,77),Foot+V(A*51.,24.*B,28),2.3,Brass);
            Ball(Id,Foot+V(A*51.,0,80),V(5.,5.,5.),Saffron,8);
        }
        auto Hoop=[&](int J)
        {
            const double A=J*UE_DOUBLE_PI/16.;
            return Foot+V(cos(A)*51.,0.,136.+42.*sin(A));
        };
        for(int I=0;I<16;++I)Rod(Id,Hoop(I),Hoop(I+1),3.2,Brass,8);
        Turn(Id,Foot,178.,186.,7.,3.,Saffron);
        Ball(Id,Foot+V(0,0,191),V(7.,7.,7.),Brass);
        Suitcase(Id,Foot+V(-2.,0,46),V(43.,26.,16.),Slate,true);
        Suitcase(Id,Foot+V(6.,2.,78.8),V(35.,20.,16.),Coral,true);
        Suitcase(Id,Foot+V(1.,1.,107.6),V(23.,16.,12.),Cream,false);
    }

    // Painted drums at the carpet corners. Gilt lozenges and studs
    // follow the facets of each drum to sit proud of the lacquer.
    void Drum(V Foot,Ink Enamel)const
    {
        const int Id=Group();
        Turn(Id,Foot,0.,6.,38.,38.,Teak,16);
        Turn(Id,Foot,6.,10.,39.,44.,Brass,16);
        Turn(Id,Foot,10.,10.,44.,41.,Brass,16);
        Turn(Id,Foot,10.,90.,41.,41.,Enamel,16);
        Turn(Id,Foot,89.,96.,43.,44.,Brass,16);
        Turn(Id,Foot,96.,96.,44.,42.,Brass,16);
        Turn(Id,Foot,96.,99.,42.,42.,Teak,16);
        Turn(Id,Foot,99.,99.,42.,38.,Teak,16);
        Turn(Id,Foot,99.,100.,38.,37.,Cream,16);
        Turn(Id,Foot,100.,100.,37.,0.,Cream,16);
        Block(Id,Foot+V(0,0,50),V(32,32,50));
        K.Small(Id,[&](auto& Mesh)
        {
            auto P=[&](int I,double R,double Z)
            {
                const double A=I*UE_DOUBLE_PI/8.;
                return K.At(Place(Foot+V(R*cos(A),R*sin(A),Z)));
            };
            const V Hub=K.At(Place(Foot));
            for(int I=0;I<16;I+=2)
            {
                // Each half of a lozenge lies on one facet of the drum.
                for(int Half:{-1,1})
                {
                    const V Top=P(I,42.2,80.),Bottom=P(I,42.2,20.),Tip=P(I+Half,42.2,50.);
                    V Facing=(P(I,41.,50.)+P(I+Half,41.,50.))*.5-Hub;
                    Facing.Z=0.;
                    SkyFacet(Mesh,Top,Tip,Bottom,Facing,SkyGilt);
                    const V Lift=Facing.GetSafeNormal()*.5,Waist=P(I,42.2,50.);
                    SkyFacet(Mesh,P(I,42.2,70.)+Lift,Waist+(Tip-Waist)*.64+Lift,P(I,42.2,30.)+Lift,Facing,I%4?SkyTeal:Cream);
                }
                Mesh.Rod(P(I+1,40.,50.),P(I+1,44.,50.),3.2,Brass,6);
            }
        });
    }

    // The two lengths meet edge to edge. Keep the L continuous when
    // crossing from the drive to the stair hall. Very rough wool avoids
    // the board and stone engravings of the underlying floor.
    void Carpet()const
    {
        const Ink Pile(0x8e173b,.98f),Red(0xab2942,.98f),Rose(0xe76545,.98f),Honey(0xe8a242,.98f),
            Shade(0x531432,.98f),Parchment(0xffda87,.98f),Aqua(0x008e88,.98f);
        Box(Floor,V(2000,780,1.35),V(680.,110.,1.35),Pile);
        Box(Floor,V(1500,485,1.35),V(110.,185.,1.35),Pile);
        auto& Mesh=K.Art(Floor);
        auto Patch=[&](V A,V B,V C,V D,Ink Dye)
        {
            if(M>0.)Mesh.Quad(K.At(A),K.At(B),K.At(C),K.At(D),Dye);
            else Mesh.Quad(K.At(A),K.At(D),K.At(C),K.At(B),Dye);
        };
        auto Strip=[&](double U,double W,double U1,double W1,Ink Dye,double H=3.)
        {
            Patch(Place(V(U,W,H)),Place(V(U,W1,H)),Place(V(U1,W1,H)),Place(V(U1,W,H)),Dye);
        };
        // Short mitres turn both bands down the inner corners. Nothing
        // runs through the centre of the finished runner to the gallery.
        auto Border=[&](double A,double B,Ink Dye)
        {
            Strip(1320.+A,890.-B,2680.-A,890.-A,Dye);
            Strip(1320.+A,670.+B,1320.+B,890.-B,Dye);
            Strip(2680.-B,670.+B,2680.-A,890.-B,Dye);
            Strip(1320.+A,670.+A,1390.+B,670.+B,Dye);
            Strip(1610.-B,670.+A,2680.-A,670.+B,Dye);
            Strip(1390.+A,300.,1390.+B,670.+A,Dye);
            Strip(1610.-B,300.,1610.-A,670.+A,Dye);
        };
        Border(2.,5.,Honey);
        Border(5.,12.,Shade);
        Border(12.,15.,Parchment);
        Border(17.,19.,Rose);
        auto Emblem=[&](double U,double W,double Size,bool Day)
        {
            const V C=Place(V(U,W,3.1));
            auto Point=[&](double I,double Radius,double H)
            {
                const double A=I*UE_DOUBLE_PI/8.;
                return C+V(Radius*Size*M*sin(A),Radius*Size*cos(A),H);
            };
            // Nested diamonds and alternating sun rays share vertices
            // on their borders. No coplanar stacked insignia.
            for(int I=0;I<16;++I)
            {
                const double R1=I%2?46.:I%4?59.:74.;
                const double R2=I%2==0?46.:(I+1)%4?59.:74.;
                Patch(Point(I,16.,0.),Point(I,R1,0.),Point(I+1,R2,0.),Point(I+1,16.,0.),I%2?Red:Shade);
                const double R3=I%2?35.:I%4?44.:59.;
                Patch(Point(I-.5,19.,.45),Point(I,R3,.45),Point(I+.5,19.,.45),Point(I,12.,.45),
                      I%2?Rose:Day?Honey:Aqua);
            }
            for(int I=0;I<4;++I)
            {
                const double R=I==0?15.:I==1?12.:I==2?8.:4.;
                const double H=.82+.35*I;
                const double Offset=I>=2?2.:0.;
                Patch(Point(Offset,R,H),Point(Offset+4.,R,H),Point(Offset+8.,R,H),Point(Offset+12.,R,H),
                      I==0?Parchment:I==1?JadeDark:I==2?Honey:Parchment);
            }
        };
        for(int I=0;I<6;++I)
        {
            Emblem(1500.+I*210.,780.,1.,true);
            if(I<5)Emblem(1605.+I*210.,780.,.36,false);
        }
        Emblem(1500.,410.,1.,true);
        Emblem(1500.,595.,1.,true);
        Emblem(1500.,502.5,.235,false);
        Emblem(1500.,687.5,.235,false);
        K.Small(Floor,[&](auto&)
        {
            for(int I=0;I<54;++I)
            {
                const double W=674.+I*3.91;
                Strip(2680.,W,2688.-(I%3),W+2.,I%2?Honey:Rose,2.92);
            }
            for(int I=0;I<48;++I)
            {
                const double U=1360.+I*26.;
                Strip(U,880.,U+8.,883.,Honey,3.45);
                if(U<1380. || U>1620.)Strip(U,677.,U+8.,680.,Honey,3.45);
            }
        });
    }

    // The cornice is carried by the fluted arch. The shaded underside,
    // letters and lamps all fall when the canopy loses that support.
    void Pendant(int Id,V Base)const
    {
        const Ink Amber(0xe99c22,.39f,.31f,.34f);
        Turn(Id,Base,26.,30.,7.,10.,Brass);
        Turn(Id,Base,26.,26.,0.,7.,Brass);
        Rod(Id,Base+V(0,0,21),Base+V(0,0,29),2.2,JadeDark);
        Rod(Id,Base+V(0,0,18),Base+V(0,0,23),9.,Brass,10);
        Turn(Id,Base,16.,20.,12.,8.,JadeDark,10);
        Turn(Id,Base,-3.,16.,10.,12.,GlassLit,10);
        Turn(Id,Base,-6.,-3.,8.,11.,Brass,10);
        Ball(Id,Base+V(0,0,-6),V(8.,8.,5.),Amber,10);
        for(double D:{-1.,1.})
        {
            Rod(Id,Base+V(0,10.*D,-3),Base+V(0,12.*D,17),.92,Brass,4);
            Rod(Id,Base+V(10.*D,0,-3),Base+V(12.*D,0,17),.92,Brass,4);
        }
    }

    void Marquee(int Id)const
    {
        const Ink Celadon(0x226968,.56f),Pine(0x153341,.52f),Lacquer(0x993426,.52f);
        // The fascia hangs clear of the traffic lane, with raised
        // lettering facing out to the road on *both* sides of the hotel.
        Box(Id,V(2643,780,302),V(12,153,27),Saffron);
        Block(Id,V(2643,780,302),V(12,153,27));
        Box(Id,V(2654,780,302),V(4,149,24),Celadon);
        Box(Id,V(2659,780,302),V(2,125,21),Pine);
        for(double Side:{-1.,1.})
        {
            Box(Id,V(2660,780,302.+Side*23.),V(3.,133.,1.5),Brass);
            Box(Id,V(2659,780.+Side*140.,302.),V(2,5,18),Brass);
            Box(Id,V(2646,780.+Side*175.,319.),V(6,24,10),JadeDark);
        }
        const FSignPaint Pen{K.Art(Id),K.At(Place(V(2661.4,780,302))),
            K.Turn().RotateVector(V(0,-M,0)),K.Turn().RotateVector(V(M,0,0))};
        Pen.Label("SUNSPIRE",-91.125,-13.5,27.,GlassLit);
        for(double A:{-1.,1.})
        {
            Pen.Disc(A*109.,0.,9.,Saffron);
            Pen.Disc(A*109.,0.,5.,GlassLit,.35);
        }

        Box(Id,V(2630,780,292),V(2,148,14),Pine);
        const FSignPaint Back{K.Art(Id),K.At(Place(V(2627.5,780,292))),
            K.Turn().RotateVector(V(0,M,0)),K.Turn().RotateVector(V(-M,0,0))};
        Back.Label("EXIT",-29.25,-9.,18.,GlassLit);
        for(double A:{-1.,1.})
        {
            Back.Disc(A*45.,0.,3.5,Saffron);
            for(int J=-1;J<=1;++J)
                Back.Bar(A*(98.-6.*FMath::Abs(J)),6.*J,84.-12.*FMath::Abs(J),1.5,J?Brass:GlassLit);
        }

        // Three inset ceiling panels. Work from below so that the
        // diagonal beads and stars sit on the wooden face.
        Box(Id,V(2313,780,313),V(316,206,2),Pine);
        for(double A:{-1.,1.})
        {
            Box(Id,V(2313,780.+A*201.,308.),V(318,11,4),Teak);
            Box(Id,V(2313,780.+A*188.,308.),V(318,2,3),Brass);
            Box(Id,V(2313,780.+A*174.,310.),V(316,3,2),Saffron);
        }
        for(int I=0;I<3;++I)
        {
            const V C(2106.+I*207.,780,309);
            Box(Id,C,V(99.,159.,3.),Teak);
            Box(Id,C-V(0,0,3.),V(94.,153.,2.),Brass);
            Box(Id,C-V(0,0,5.),V(92.,151.,1.5),Celadon);
            Box(Id,C-V(0,0,6.5),V(86.,145.,1.),Pine);
            const Ink Hues[]={Lacquer,JadeDark};
            for(double A:{-1.,1.})
            {
                Box(Id,C+V(A*85.,0,-8.),V(1.5,149.,1.),Saffron);
                for(double B:{-1.,1.})
                {
                    Rod(Id,C+V(A*85.,B*86.,-8.),C+V(A*31.,B*140.,-8.),1.7,Brass,5);
                    Rod(Id,C+V(A*85.,B*61.,-8.),C+V(A*6.,B*140.,-8.),1.4,Saffron,5);
                }
            }
            for(int J=0;J<12;++J)
            {
                const double A=UE_DOUBLE_PI*J/6.;
                const V D(cos(A),sin(A),0.);
                const double Reach=J%3?68.:J%2?111.:80.;
                Rod(Id,C+D*26.-V(0,0,9),C+D*Reach-V(0,0,9),J%3?2.:3.8,J%3?Saffron:Brass,6);
            }
            Rod(Id,C-V(0,0,14),C-V(0,0,7),31.,Brass,20);
            Rod(Id,C-V(0,0,17),C-V(0,0,14),26.,Hues[I%2],20);
            Rod(Id,C-V(0,0,20),C-V(0,0,17),18.,GlassLit,16);
            Rod(Id,C-V(0,0,22),C-V(0,0,20),8.,Brass,12);
        }
        for(double A:{-1.,1.})
            for(int I=0;I<6;++I)Pendant(Id,V(2066.+I*99.,780.+200.*A,279.));
    }

    void Assemble()const
    {
        Carpet();
        Desk();
        BellCart();
        for(double A:{-1.,1.})
        {
            // Turn the label and handle towards the red carpet.
            Furnishings Stack=*this;
            Stack.S=A;
            const V Base(A>0?1826.:1746.,A>0?1167.:-466.,0.);
            const int Id=Group();
            Stack.Suitcase(Id,Base+V(0,0,22),V(40,26,22),Teak,true);
            Stack.Suitcase(Id,Base+V(4,0,62.8),V(34,23,18),M*A>0?JadeDark:Velvet,true);
            Stack.Suitcase(Id,Base+V(1,1,97.6),V(26,19,16),Cream,true);
        }
        Drum(V(1832,511,0),JadeDark);
        Drum(V(1885,1079,0),Glass);
        Drum(V(2260,510,0),JadeDark);
        Drum(V(2260,1050,0),JadeDark);
    }
};
