        // Kitchen, coffee service and tea room. Each method operates
        // in room coordinates, sharing the suite placement helpers.
        // Bronze cabinetry and copper pans in the long galley.
        void Kitchen(int Range)const
        {
            const Ink Copper(0xb87333,.4f,.8f),Iron(0x303135,.62f,.35f),Silver(0xb6c6ce,.32f,.7f),
                Cinder(0x672815,.65f,.12f,.47f),Honey(0xaf6033,.67f);
            Block(Range,V(-305.,800.,48.),V(97.,392.,48.));
            Box(Range,V(-305.,800.,45.),V(95.,390.,45.),Teak);
            Box(Range,V(-305.,800.,92.),V(100.,395.,4.),Marble);
            Box(Range,V(-305.,800.,84.),V(98.,395.,2.),Brass);
            Box(Range,V(-397.,800.,115.),V(4.,385.,19.),JadeDark);
            Box(Range,V(-397.,800.,134.),V(5.,386.,2.),Brass);
            // Use the face towards the aisle in both orientations.
            auto Door=[&](double W,double Half)
            {
                Box(Range,V(-207.,W,44.),V(3.,Half,36.),Honey);
                Box(Range,V(-204.,W,44.),V(1.,Half-4.,31.),Teak);
                for(double D:{-1.,1.})
                    Rod(Range,V(-204.,W+11.*D,60.),V(-199.,W+11.*D,60.),2.,Brass);
                Rod(Range,V(-199.,W-12.,60.),V(-199.,W+12.,60.),1.7,Brass);
            };
            for(int I=0;I<6;++I)Door(456.+I*87.,41.);
            Door(1124.,60.);
            Box(Range,V(-207.,1000.,43.),V(3.,58.,37.),Iron);
            Box(Range,V(-204.,1000.,36.),V(2.,50.,28.),Dark);
            Box(Range,V(-202.,1000.,35.),V(1.,36.,17.),Cinder);
            for(double H:{25.,33.,41.})Box(Range,V(-200.6,1000.,H),V(.5,36.,.8),Saffron);
            for(double W:{956.,1044.})Rod(Range,V(-203.,W,59.),V(-197.,W,59.),2.,Brass);
            Rod(Range,V(-197.,952.,59.),V(-197.,1048.,59.),2.5,Brass);
            for(int I=0;I<4;++I)
            {
                const double W=962.5+I*25.;
                Rod(Range,V(-204.,W,72.),V(-199.,W,72.),4.,Brass,9);
                Rod(Range,V(-198.5,W,72.),V(-198.5,W,74.8),.65,Dark,4);
            }
            // Separate enamel rim, waterline and mixer tap.
            Block(Range,V(-346.,560.,118.),V(4.,5.,21.));
            for(double E:{-1.,1.})
            {
                Box(Range,V(-305.,560.+E*31.,98.),V(42.,3.,2.),Silver);
                Box(Range,V(-305.+E*39.,560.,98.),V(3.,28.,2.),Silver);
                Rod(Range,V(-348.,560.+E*2.,106.),V(-348.,560.+E*14.,106.),2.5,Brass);
                Ball(Range,V(-348.,560.+E*13.,106.),V(3.,3.,4.),E<0?Coral:Water,7);
            }
            Box(Range,V(-305.,560.,96.5),V(36.,28.,.5),Water);
            Rod(Range,V(-348.,560.,96.),V(-348.,560.,101.),5.,Brass,8);
            Rod(Range,V(-348.,560.,101.),V(-348.,560.,132.),3.,Brass);
            Rod(Range,V(-348.,560.,132.),V(-345.,560.,143.),3.,Brass);
            Rod(Range,V(-345.,560.,143.),V(-333.,560.,146.),3.,Brass);
            Rod(Range,V(-333.,560.,146.),V(-326.,560.,136.),3.,Brass);
            Rod(Range,V(-326.,560.,136.),V(-326.,560.,130.),3.,Brass);
            for(int J=-4;J<=4;++J)
                Rod(Range,V(-339.,644.+J*9.,97.),V(-269.,644.+J*9.,97.),1.65,Silver,5);
            Box(Range,V(-363.,644.,106.),V(11.,39.,10.),Teak);
            for(int J=-3;J<=3;++J)
            {
                const double W=644.+J*10.;
                Rod(Range,V(-363.,W-2.,121.),V(-363.,W+2.,121.),17.,J%2?Cream:Jade,12);
            }
            // Three fresh herbs behind the preparation area.
            for(int I=0;I<3;++I)
            {
                const V Pot(-337.,746.+46.*I,96.);
                Turn(Range,Pot,0.,24.,10.,15.,I%2?Coral:JadeDark);
                Turn(Range,Pot,24.,24.,15.,0.,Soil);
                for(int J=-2;J<=2;++J)
                {
                    const V Bud=Pot+V(J*7.,(I-1)*J*3.,42.-J*J);
                    Rod(Range,Pot+V(0,0,23.),Bud,1.3,JadeDark,4);
                    Ball(Range,Bud,V(6.,4.,10.),J%2?Leaf:Jade,6,.71*J);
                }
            }
            Box(Range,V(-305.,1000.,98.),V(58.,62.,2.),Slate);
            for(double U:{-275.,-335.})for(double W:{975.,1025.})
            {
                Rod(Range,V(U,W,100.),V(U,W,102.),14.,Dark,10);
                Rod(Range,V(U,W,102.),V(U,W,104.),10.,Iron,10);
                for(int I:{-1,1})Box(Range,V(U+I*9.,W,103.),V(1.,13.,1.5),Silver);
            }
            const V Stew(-275.,975.,104.);
            Turn(Range,Stew,0.,15.,13.,17.,Copper,16);
            Turn(Range,Stew,15.,17.,18.,14.,Brass,16);
            Turn(Range,Stew,17.,20.,14.,0.,Copper,16);
            Rod(Range,Stew+V(0.,0.,19.),Stew+V(0.,0.,24.),3.,Brass);
            for(int E:{-1,1})
                Rod(Range,Stew+V(15.*E,0.,11.),Stew+V(24.*E,0.,11.),2.,Brass);
            const V Pan(-275.,1025.,104.);
            Turn(Range,Pan,0.,7.,13.,18.,Copper,16);
            Turn(Range,Pan,7.,7.,18.,0.,Iron,16);
            Rod(Range,Pan+V(16.,0.,5.),Pan+V(44.,0.,11.),2.,Brass);
            Rod(Range,Pan+V(32.,0.,8.),Pan+V(50.,0.,12.),2.7,Teak);
            Ball(Range,Pan+V(2.,0.,7.6),V(12.,9.,1.2),Linen,9);
            Ball(Range,Pan+V(5.,0.,9.),V(4.8,4.8,3.),Saffron,8);
            Block(Range,Stew+V(0.,0.,10.),V(15.,15.,11.));
            Block(Range,V(-304.,1000.,100.),V(57.,61.,4.));

            const int Hood=Ceiling.Hang(K,Place(V(-305.,1000.,WallH)));
            Block(Hood,V(-305.,1000.,251.),V(65.,75.,8.));
            Box(Hood,V(-305.,1000.,250.),V(65.,75.,6.),Brass);
            Box(Hood,V(-305.,1000.,258.),V(47.,53.,4.),Copper);
            Box(Hood,V(-305.,1000.,311.),V(30.,30.,49.),Iron);
            Block(Hood,V(-305.,1000.,311.),V(30.,30.,49.));
            Box(Hood,V(-305.,1000.,263.),V(32.,32.,2.),Brass);
            for(int J=-5;J<=5;++J)
                Box(Hood,V(-305.,1000.+J*11.,244.),V(48.,4.,1.),Iron);
            for(double W:{936.,1064.})Box(Hood,V(-305.,W,244.),V(44.,3.,1.5),GlassLit);

            const int Island=Group();
            constexpr double U0=277.;
            Block(Island,V(U0,850.,48.),V(88.,124.,46.));
            Box(Island,V(U0,850.,46.),V(85.,120.,44.),Teak);
            Box(Island,V(U0,850.,92.),V(90.,125.,4.),Marble);
            for(double W:{770.,850.,930.})
            {
                Box(Island,V(192.,W,43.),V(3.,36.,32.),JadeDark);
                Box(Island,V(189.,W,43.),V(1.,32.,28.),Jade);
                Rod(Island,V(187.,W-7.,60.),V(187.,W+7.,60.),2.,Brass);
            }
            Box(Island,V(249.,831.,99.),V(40.,28.,3.),Honey);
            Ball(Island,V(226.,836.,109.),V(7.,7.,7.),Coral,12);
            Ball(Island,V(243.,819.,108.),V(7.,9.,6.),Leaf,10);
            Ball(Island,V(226.,835.,116.),V(3.,2.,1.),Jade,7);
            Rod(Island,V(254.,832.,106.),V(270.,832.,106.),4.,Saffron,8);
            Rod(Island,V(276.,832.,106.),V(270.,832.,106.),2.,Leaf);
            Box(Island,V(250.,848.,102.8),V(13.,4.,.8),Silver);
            Box(Island,V(271.,848.,103.3),V(9.,2.5,1.3),Dark);
            for(int J=0;J<4;++J)
            {
                const V Plate(316.,862.,96.+J*3.8);
                Turn(Island,Plate,0.,4.,12.,21.,Cream,14);
                Turn(Island,Plate,4.,4.,21.,18.,Brass,14);
                Turn(Island,Plate,4.,2.,18.,11.,Linen,14);
                Turn(Island,Plate,2.,2.,11.,0.,Linen,14);
            }
            Turn(Island,V(237.,913.,96.),0.,17.,14.,11.,JadeDark);
            Turn(Island,V(237.,913.,96.),17.,17.,11.,0.,Teak);
            for(int J=-1;J<=1;++J)
            {
                const V End(237.+J*12.,913.+J*6.,144.-J*J*5.);
                Rod(Island,V(237.,913.,112.),End,1.68,Honey);
                Ball(Island,End,V(5.,3.,8.),Teak,7,.47*J);
            }
            for(int E:{-1,1})
            {
                const double U=U0+E*45.;
                Box(Island,V(U,690.,66.),V(20.,19.,4.),Velvet);
                Rod(Island,V(U,690.,0.),V(U,690.,62.),5.,Brass);
                Rod(Island,V(U,690.,2.),V(U,690.,5.),16.,Brass,10);
                Block(Island,V(U,690.,36.),V(19.,18.,34.));
                K.Art(Island).Hoop(K.At(Place(V(U,690.,24.))),15.,1.6,Brass,10,4);
                Rod(Island,V(U,675.,24.),V(U,705.,24.),1.5,Brass);
            }
            const int Rack=Ceiling.Hang(K,Place(V(U0,850.,WallH)));
            Rod(Rack,V(U0,740.,300.),V(U0,960.,300.),3.,Brass);
            for(double W:{740.,960.})Rod(Rack,V(U0,W,300.),V(U0,W,360.),2.,Brass);
            Block(Rack,V(U0,850.,300.),V(4.,111.,4.));
            for(int J=-1;J<=1;++J)
            {
                const double W=850.+57.*J,H=263.+J*7.;
                Rod(Rack,V(U0,W,H+12.),V(U0,W,300.),2.1,Brass);
                Rod(Rack,V(U0-4.,W,H),V(U0+4.,W,H),18.,J?Copper:Slate,14);
                Rod(Rack,V(U0-4.6,W,H),V(U0-4.,W,H),16.,Iron,14);
                Block(Rack,V(U0,W,H),V(5.,16.,16.));
            }
        }

        void Coffee(int Id,V Tray,bool Full)const
        {
            Turn(Id,Tray,0.,1.3,7.,9.,Cloth,12);
            Turn(Id,Tray,1.3,1.3,9.,0.,Linen,12);
            Turn(Id,Tray,1.3,8.,4.,6.,Cream);
            Turn(Id,Tray,8.,8.,6.,4.9,Linen);
            Turn(Id,Tray,8.,8.,4.9,0.,Full?Ink(0x6e361f):Teak);
            if(Full)
            {
                Ball(Id,Tray+V(0.,0.,8.),V(3.,3.,.25),Cream,8);
                Ball(Id,Tray+V(0.,0.,8.3),V(2.,.9,.21),Saffron,6);
            }
            auto& Mesh=K.Art(Id);
            Mesh.Hoop(K.At(Place(Tray+V(6.3,0.,5.))),2.6,1.,Linen,9,4,
                K.Turn(FQuat(V::ForwardVector,UE_HALF_PI)));
        }

        void Banquette(int Sofa)const
        {
            Block(Sofa,V(-373.,800.,26.),V(31.,300.,26.));
            Block(Sofa,V(-397.,800.,89.),V(6.,300.,42.));
            Box(Sofa,V(-373.,800.,22.),V(31.,300.,22.),Teak);
            Box(Sofa,V(-397.,800.,88.),V(6.,300.,43.),Velvet);
            Box(Sofa,V(-397.,800.,130.),V(7.,304.,3.),Brass);
            Box(Sofa,V(-342.,800.,34.),V(2.,300.,2.5),Brass);
            for(int J=0;J<4;++J)
            {
                const double W=575.+J*150.;
                Box(Sofa,V(-369.,W,47.),V(27.,73.,6.),Velvet);
                Box(Sofa,V(-342.,W,49.),V(1.,73.,1.),CoralLight);
                for(int I=-2;I<=2;++I)
                {
                    Box(Sofa,V(-390.,W+I*29.5,90.),V(5.,14.15,35.),Velvet);
                    for(double H:{72.,104.})
                        Rod(Sofa,V(-386.,W+I*29.5,H),V(-383.,W+I*29.5,H),2.65,Brass);
                }
            }
            for(double W:{650.,950.})
            {
                const int Id=Group();
                const V T(-288.,W,0.);
                Turn(Id,T,0.,5.,24.,20.,Slate);
                Turn(Id,T,5.,11.,20.,5.,Brass);
                Rod(Id,T+V(0.,0.,11.),T+V(0.,0.,75.),5.,Brass);
                Rod(Id,T+V(0.,0.,74.),T+V(0.,0.,78.),43.,Teak,16);
                Rod(Id,T+V(0.,0.,78.),T+V(0.,0.,79.),44.,Brass,16);
                Rod(Id,T+V(0.,0.,79.),T+V(0.,0.,82.),43.,Marble,16);
                Block(Id,T+V(0.,0.,40.),V(7.,7.,36.));
                Block(Id,T+V(0.,0.,78.),V(36.,36.,4.));
                Coffee(Id,T+V(21.,6.,82.),true);
                Coffee(Id,T+V(-19.,-4.,82.),false);
                Rod(Id,T+V(0.,-25.,82.),T+V(0.,-25.,85.),6.,Brass);
                Rod(Id,T+V(0.,-25.,85.),T+V(0.,-25.,94.),3.5,Cream);
                Ball(Id,T+V(0.,-25.,97.),V(1.6,1.6,3.),GlassLit,7);
                Box(Id,T+V(0.,16.,83.),V(12.,7.,1.),Velvet);
                Box(Id,T+V(0.,16.,84.),V(9.,5.,.2),Linen);
                for(int I=-1;I<2;++I)
                    Box(Id,T+V(0.,16.+2.*I,84.4),V(I?6.:8.,.45,.2),Teak);

                const V Chair(-208.,W,0.);
                Box(Id,Chair+V(0.,0.,45.),V(21.,22.,3.),Teak);
                Box(Id,Chair+V(-2.,0.,50.),V(18.,19.,2.),Cloth);
                Box(Id,Chair+V(17.,0.,85.),V(3.,22.,14.),Teak);
                Box(Id,Chair+V(20.,0.,85.),V(.8,17.,9.),Accent);
                Box(Id,Chair+V(21.,0.,85.),V(.9,10.,1.3),Brass);
                Block(Id,Chair+V(0.,0.,26.),V(19.,20.,26.));
                Block(Id,Chair+V(17.,0.,76.),V(3.,20.,24.));
                for(int E:{-1,1})
                {
                    const V A=Chair+V(-17.,E*18.,0.),B=Chair+V(17.,E*18.,0.);
                    Rod(Id,A,A+V(0.,0.,42.),3.,Brass);
                    Rod(Id,B,B+V(0.,0.,103.),3.,Brass);
                    Rod(Id,A+V(0.,0.,17.),B+V(0.,0.,17.),2.,Teak);
                }
            }
        }

        // Keep the gauge, steam wand and both portafilters on the
        // aisle side. The cups below the nozzles rest on the drip tray.
        void Espresso(int Id,V At)const
        {
            const Ink Machine(0xb52e3a,.35f,.24f),Steel(0xacc1b9,.3f,.71f);
            auto Flow=[&](double U,double W,double H){return At+V(U,W,H);};
            Box(Id,Flow(0.,6.,29.),V(36.,19.,29.),Machine);
            Box(Id,Flow(0.,-13.,19.),V(32.,1.,15.),Steel);
            Box(Id,Flow(0.,-15.,44.),V(36.,12.,13.),Machine);
            Box(Id,Flow(0.,-27.,45.),V(32.,1.,10.),Slate);
            Box(Id,Flow(0.,0.,58.),V(38.,28.,2.),Brass);
            Block(Id,Flow(0.,-1.,30.),V(36.,25.,30.));
            for(int D:{-1,1})
            {
                const double U=13.*D;
                Rod(Id,Flow(U,-21.,26.),Flow(U,-21.,31.),6.,Brass,10);
                Rod(Id,Flow(U,-21.,21.),Flow(U,-21.,26.),2.,Steel);
                Rod(Id,Flow(U,-25.,28.),Flow(U+D*3.,-34.,28.),2.,Steel);
                Rod(Id,Flow(U+D*3.,-34.,28.),Flow(U+D*4.,-47.,27.),2.4,Teak);
                Coffee(Id,Flow(U,-25.,5.),false);
                Rod(Id,Flow(28.*D,-27.,45.),Flow(28.*D,-31.,45.),4.,Brass,8);
                for(double H:{41.,49.})
                    Rod(Id,Flow(U,-28.,H),Flow(U,-30.,H),2.1,H<42.?Jade:GlassLit);
                Rod(Id,Flow(D*33.,-30.,0.),Flow(D*33.,-30.,4.),3.,Dark);
            }
            Box(Id,Flow(0.,-25.,3.),V(35.,14.,2.),Brass);
            for(int J=-7;J<=7;++J)
                Box(Id,Flow(4.*J,-25.,5.),V(.9,10.,.21),Slate);
            Rod(Id,Flow(0.,-27.,45.),Flow(0.,-31.,45.),9.,Brass,14);
            Rod(Id,Flow(0.,-31.,45.),Flow(0.,-31.7,45.),7.3,Cream,14);
            Rod(Id,Flow(0.,-32.,45.),Flow(3.8,-32.,48.8),.76,Dark,4);
            Rod(Id,Flow(-34.,-20.,33.),Flow(-43.,-22.,26.),1.7,Steel);
            Rod(Id,Flow(-43.,-22.,26.),Flow(-43.,-22.,13.),1.7,Steel);
            for(double U:{-23.,-7.,9.,25.})
            {
                Rod(Id,Flow(U,8.,60.),Flow(U,8.,68.),5.,Cream,9);
                Rod(Id,Flow(U,8.,68.),Flow(U,8.,70.),3.5,Linen,9);
            }
            for(double W:{-17.,18.})
            {
                for(double U:{-34.,34.})Rod(Id,Flow(U,W,60.),Flow(U,W,70.),1.2,Steel);
                Rod(Id,Flow(-34.,W,70.),Flow(34.,W,70.),1.2,Steel);
            }
        }

        void Cafe(int Booth)const
        {
            Banquette(Booth);
            constexpr double U0=277.;
            const int Id=Group();
            Block(Id,V(U0,1100.,53.),V(113.,42.,53.));
            Box(Id,V(U0,1100.,51.),V(110.,40.,49.),Teak);
            Box(Id,V(U0,1100.,102.),V(116.,44.,4.),Marble);
            Rod(Id,V(U0-110.,1048.,22.),V(U0+110.,1048.,22.),3.,Brass);
            for(double U:{182.,277.,372.})Rod(Id,V(U,1048.,22.),V(U,1062.,22.),2.5,Brass);
            for(int J=-1;J<2;++J)
            {
                const double U=U0+J*70.;
                Box(Id,V(U,1060.,57.),V(32.,2.,36.),Brass);
                Box(Id,V(U,1057.5,57.),V(29.,1.,33.),JadeDark);
                Box(Id,V(U,1056.,57.),V(20.,.8,22.),Jade);
                Box(Id,V(U,1054.8,57.),V(10.,.91,11.),JadeDark);
                Rod(Id,V(U,1053.,57.),V(U,1055.,57.),7.5,Saffron,10);
            }
            Espresso(Id,V(231.,1103.,106.));
            // Layer cake on a pedestal and a tray of jam tarts.
            const V Cake(305.,1093.,106.);
            Rod(Id,Cake,Cake+V(0.,0.,2.),17.,Brass,12);
            Rod(Id,Cake+V(0.,0.,2.),Cake+V(0.,0.,10.),6.,Marble,10);
            Rod(Id,Cake+V(0.,0.,10.),Cake+V(0.,0.,13.),23.,Cream,16);
            for(int J=0;J<5;++J)
                Rod(Id,Cake+V(0.,0.,13.+4.*J),Cake+V(0.,0.,17.+4.*J),19.,J%2?Saffron:Linen,16);
            for(int J=-1;J<=1;++J)
                Ball(Id,Cake+V(9.*J,0.,36.),V(4.,4.,4.4),J?Velvet:Coral,8);
            Block(Id,Cake+V(0.,0.,18.),V(18.,18.,18.));
            Box(Id,V(361.,1100.,108.),V(24.,33.,2.),Brass);
            for(int J=-1;J<=1;++J)for(double U:{350.,372.})
            {
                const V Jam(U,1100.+J*20.,110.);
                Turn(Id,Jam,0.,5.,6.,9.,Saffron,9);
                Turn(Id,Jam,5.,5.,9.,0.,Cream,9);
                Ball(Id,Jam+V(0.,0.,5.),V(6.,6.,3.),J?Velvet:CoralLight,10);
            }
            const int Shelf=Ceiling.Hang(K,Place(V(U0,1100.,WallH)));
            for(int J=-1;J<=1;++J)
                Box(Shelf,V(U0+J*65.,1100.,240.),V(31.,39.,4.),J?Teak:Accent);
            for(double W:{1065.,1135.})
            {
                Rod(Shelf,V(182.,W,235.),V(372.,W,235.),3.,Brass,8);
                for(double U:{195.,359.})Rod(Shelf,V(U,W,231.),V(U,W,360.),2.5,Brass);
            }
            Block(Shelf,V(U0,1100.,239.),V(95.,38.,5.));
            for(int J=-4;J<=4;++J)
            {
                const double U=U0+J*18.;
                const double Height=J%3==0?32.:(J%2?18.:27.);
                const V Base(U,1100.,244.);
                const Ink Jar=J%2==0?Glass:J<0?Coral:Leaf;
                Turn(Shelf,Base,0.,Height,6.,7.,Jar,8);
                Turn(Shelf,Base,Height,Height+4.,7.,3.,Jar,8);
                Rod(Shelf,Base+V(0.,0.,Height+4.),Base+V(0.,0.,Height+12.),3.,Brass,8);
                Turn(Shelf,Base,5.,14.,7.1,7.4,Cream,8);
                Box(Shelf,Base+V(0.,-7.4,10.),V(3.,.65,2.),Jar);
            }
            for(int J=-1;J<=1;++J)
                Box(Shelf,V(U0+J*65.,1100.,235.),V(22.,9.,2.),GlassLit);
        }
