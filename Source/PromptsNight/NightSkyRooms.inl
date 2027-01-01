    // Room partitions stay directly below a seam between slabs except
    // on floor eight. The next floor shifts by half a bay there. Build
    // each ceiling in two halves and grout each into its actual support.
    struct FSkyCeiling
    {
        double X,Side,Base;
        int Style;

        void Lay(Kit& K,int Panel,int Sign)const
        {
            const Ink Milk(0xffefcb,.4f,.09f,1.25f),Amber(0xffc164,.33f,.21f,.39f),
                Bronze(0xac6838,.32f,.46f,.15f),Ivory(0xffedc2,.55f,.04f,.39f),
                Shadow(0x36293a,.61f,.08f,.06f),Plaster(0xe3be9b,.83f,.03f,.135f);
            const Ink Glazes[]={Ink(0x842941,.39f,.2f,.32f),Ink(0x1e554f,.37f,.25f,.28f),
                Ink(0x244d67,.38f,.15f,.28f),Ink(0x275453,.41f,.12f,.29f),
                Ink(0xa34b25,.44f,.12f,.25f),Ink(0x502f55,.44f,.18f,.39f),
                Ink(0x237675,.43f,.14f,.33f),Ink(0x364277,.47f,.21f,.34f)};
            check(Style>=0 && Style<8);
            const Ink Enamel=Glazes[Style];
            const V Hub=K.At(V(X,Side*897.,Base+WallH));
            // Both sides use the same half-circle in the local frame.
            // Turning it half a revolution preserves clockwise winding.
            const FQuat Turn=K.Turn(FQuat(V::UpVector,Sign>0?0.:UE_DOUBLE_PI));
            const V U=Turn.GetAxisX(),W=Turn.GetAxisY();
            const double Back=Side*Sign;
            K.Small(Panel,[&](Reef::FReefMesh& M)
            {
                auto Strip=[&](double A,double B,double Near,double Far,double Depth,Ink Paint)
                {
                    const V P=Hub-V(0,0,Depth),Y0=W*(Near*Back),Y1=W*(Far*Back);
                    const V L=P+U*A+(Back>0.?Y0:Y1);
                    const V H=P+U*B+(Back>0.?Y1:Y0);
                    M.Quad(L,L+W*(Far-Near),H,L+U*(B-A),Paint);
                };
                Strip(0.,421.,-585.,365.,.56,Shadow);
                Strip(0.,405.,-569.,349.,.86,Enamel);
                Strip(0.,389.,-553.,333.,1.16,Bronze);
                Strip(0.,386.,-550.,330.,1.46,Style==2?Ink(0xf6e6c8,.95f,.0f,.3f):Plaster);
                for(double D:{-1.,1.})
                {
                    const double Y=D<0.?-524.:304.;
                    Strip(0.,357.,Y-2.,Y+2.,1.86,Amber);
                    Strip(332.,365.,Y-9.,Y+9.,2.22,Ink(0x653d2a,.55f));
                    Strip(335.,362.,Y-6.,Y+6.,2.54,Milk);
                }
                Strip(355.,359.,-515.,295.,1.92,Amber);
                Strip(367.,372.,-496.,276.,1.82,Bronze);
                // Polished rails carry a shallow ceiling light. Keep
                // their inner edges out of the hanging kitchen fittings.
                for(int J=0;J<3;++J)
                {
                    const double R=216.+J*13.;
                    Strip(R-3.,R+3.,-330.+J*22.,234.-J*22.,2.03,J==1?Amber:Enamel);
                }
                auto Brick=[&](double A,double B,double D,double Half,double Height,double Deep,Ink Paint)
                {
                    M.Box(Hub+U*((A+B)*.5)+W*(D*Back)-V(0,0,Height),
                        V((B-A)*.5,Half,Deep),Paint,Turn);
                };
                if(Style==3)
                {
                    // A galley needs task lighting over the worktops.
                    // Each trough has two frosted panes and black guards.
                    for(double Row:{-144.,87.})
                    {
                        Brick(0,184,Row,44,5,4,Shadow);
                        Brick(0,177,Row,39,10,1,Bronze);
                        Brick(0,170,Row,36,12,1,Enamel);
                        for(double Edge:{-15.,15.})Brick(0,159,Row+Edge,11,15,2,Milk);
                        for(double R:{42.,91.,140.})Brick(R-1.2,R+1.2,Row,31,18,1.1,Shadow);
                    }
                    return;
                }
                if(Style==1 || Style==7)
                {
                    // Brass lattice on opal glass. A second border runs
                    // past all four corners like a tooled book cover.
                    const double Stretch=Style==1?1.:.71;
                    const double L=181.*Stretch,Wing=108.*Stretch;
                    Brick(0,Wing,0,L,4,3,Enamel);
                    Brick(0,Wing-8.,0,L-8.,9,2,Bronze);
                    Brick(0,Wing-17.,0,L-17.,14,3,Style==1?Ivory:Milk);
                    for(double E:{-1.,1.})
                    {
                        Brick(0,Wing+18.,E*(L-39.),3,18,1.6,Shadow);
                        Brick(0,Wing+18.,E*(L-34.),1,18,1.6,Amber);
                        Brick(Wing-45.,Wing-25.,E*(L-30.),10,21,1.6,Enamel);
                    }
                    Brick(Wing-37.,Wing-32.,0,L+18.,18,1.6,Shadow);
                    Brick(Wing-31.,Wing-29.,0,L+18.,18,1.6,Amber);
                    for(int J=-2;J<=2;++J)
                    {
                        const double R=43.*Stretch*J;
                        Brick(0,Wing-36.,R,1.6,18,1.,Bronze);
                        Brick(Wing-45.,Wing-37.,R,6.,18,1.,Enamel);
                    }
                    Brick(0,2.,0,L-40.,18,1.3,Shadow);
                    return;
                }
                if(Style==2)
                {
                    // The concierge lamps pick out the steps at each end.
                    for(int J=0;J<4;++J)
                    {
                        const double U0=J*42.,U1=U0+42.,Length=182.-37.*J;
                        Brick(U0,U1,0,Length,5,4,Shadow);
                        Brick(U0,U1-3.,0,Length-6.,10,1,Amber);
                        Brick(U0+4.,U1-7.,0,Length-12.,13,2,Enamel);
                        Brick(U0+8.,U1-11.,0,Length-24.,17,2,J%2?Ivory:Milk);
                        for(double D:{-1.,1.})
                            Brick(U0+6.,U1-7.,D*(Length-47.),2.,19.7,1,Bronze);
                    }
                    return;
                }
                const int Flutes=Style==6?4:Style==5?9:Style==4?6:5;
                const double Radius=Style==5?149.:Style==6?112.:Style==4?76.:117.;
                auto Shade=[&](const V& Light)
                {
                    auto Band=[&](double Top,double Bottom,double R0,double R1,Ink Paint)
                    {
                        M.Lathe(Light,-Bottom,-Top,R1*Radius,R0*Radius,Paint,3*Flutes,
                            -.5*UE_DOUBLE_PI,.5*UE_DOUBLE_PI,Turn);
                    };
                    Band(1.7,4.,1.37,1.27,Shadow);
                    Band(4.,5.,1.27,1.21,Amber);
                    Band(5.,7.,1.21,.90,Enamel);
                    Band(7.,12.,.90,.86,Bronze);
                    Band(12.,13.,.86,.78,Amber);
                    Band(13.,19.,.78,.41,Milk);
                    Band(19.,21.,.41,.37,Bronze);
                    Band(21.,23.,.37,.23,Ivory);
                    Band(23.,24.,.23,.0,Enamel);
                    const double Arc=UE_DOUBLE_PI/Flutes;
                    auto Spoke=[&](double I,double R,double Depth)
                    {
                        const double A=I*Arc-.5*UE_DOUBLE_PI;
                        return Light+(U*cos(A)+W*sin(A))*(Radius*R)-V(0,0,Depth);
                    };
                    for(int J=0;J<Flutes;++J)
                    {
                        M.Quad(Spoke(J+.5,.94,7.5),Spoke(J+.81,1.04,7.5),
                            Spoke(J+.5,1.17,7.5),Spoke(J+.19,1.04,7.5),J%2?Ivory:Amber);
                        M.Quad(Spoke(J+.5,.4,19.66),Spoke(J+.53,.71,15.3),
                            Spoke(J+.5,.8,13.82),Spoke(J+.47,.71,15.3),Bronze);
                    }
                };
                if(Style==4)
                {
                    Shade(Hub-W*148.);
                    Shade(Hub+W*148.);
                }
                else Shade(Hub);
            });
        }
    };

    // Bedrooms are assembled before the next storey's structural slabs.
    // Resolve each pendant to the slab vertically above it once both are
    // known. At the setback there are two narrow roof strips as well.
    struct FCeilingPlan
    {
        struct FDrop { V Foot; int Id; };
        struct FPanel { V Centre; V Half; int Id; };
        TArray<FDrop> Drops;
        TArray<FSkyCeiling> Finishes;
        TArray<FPanel> Ceiling;

        void Add(int Id,V Centre,V Half)
        {
            Ceiling.Add({Centre,Half,Id});
        }

        int Hang(Kit& K,V Foot)
        {
            const int Id=K.Panel(ENightPart::Prop);
            Drops.Add({Foot,Id});
            return Id;
        }

        void Attach(Kit& K)const
        {
            auto SlabAt=[&](V Foot)
            {
                const FPanel* Above=Ceiling.FindByPredicate([&](const FPanel& Part)
                {
                    const V D=(Part.Centre-Foot).GetAbs();
                    return D.X<Part.Half.X && D.Y<Part.Half.Y && D.Z<=Part.Half.Z;
                });
                checkf(Above,TEXT("Unattached Sunspire fixture at %s"),*Foot.ToString());
                return Above;
            };
            for(const FSkyCeiling& Finish:Finishes)
            for(int Sign:{-1,1})
            {
                const V Foot(Finish.X+Sign*215.,Finish.Side*897.,Finish.Base+WallH);
                if(const auto* Above=SlabAt(Foot))Finish.Lay(K,Above->Id,Sign);
            }
            for(const FDrop& Drop:Drops)
            {
                const FPanel* SlabAbove=SlabAt(Drop.Foot);
                if(SlabAbove)K.RestOn(Drop.Id,SlabAbove->Id);
            }
        }
    };

    // Furniture layouts are drawn in the room on the right, as
    // viewed from its door. Reflect the complete object into each
    // bay so cabinet fronts, handles and seats always face the aisle.
    struct Furnishings
    {
        Kit& K;
        FCeilingPlan& Ceiling;
        int Floor;
        double X,F,S,M;
        Ink Accent,Cloth;
        V Place(V U)const{return V(X+M*U.X,S*U.Y,F+U.Z);}
        int Group()const
        {
            const int Id=K.Panel(ENightPart::Prop);
            K.RestOn(Id,Floor);
            return Id;
        }
        void Box(int Id,V C,V Half,Ink Dye)const{K.Box(Id,Place(C),Half,Dye);}
        void Block(int Id,V C,V Half)const{K.Block(Id,Place(C),Half);}
        void Rod(int Id,V Start,V End,double R,Ink Dye,int N=6)const
        {
            K.Rod(Id,Place(Start),Place(End),R,Dye,N);
        }
        void Ball(int Id,V C,V Half,Ink Dye,int N=10,double Tilt=0.)const
        {
            auto Draw=[&](auto& Mesh)
            {
                Mesh.Globe(K.At(Place(C)),Half,Dye,N,K.Turn(FQuat(V::RightVector,Tilt*M)));
            };
            if(Half.GetMax()<=14. && Dye.Color.A==0.f)K.Small(Id,Draw);
            else Draw(K.Art(Id));
        }
        void Turn(int Id,V Base,double Lo,double Hi,double R0,double R1,Ink Dye,int N=12)const
        {
            K.Art(Id).Lathe(K.At(Place(Base)),Lo,Hi,R0,R1,Dye,N);
        }

        // The mosaic, runner and fringe are stitched to the floor.
        // Removing a piece of furniture reveals the pattern underneath.
        void Inlay(int Layout)const
        {
            const bool Porter=Layout==2;
            const Ink Grout(Porter?0xb08a62:0xada297,.78f),Sun(0xebba71,.9f),Wool(0xf8dab0,.84f),
                Stitch(0x271e37,.9f),Braid(0xdf744f,.88f);
            const double Centre=277.,Y=820.;
            Box(Floor,V(Centre,Y,1.),V(120.,300.,1.),Accent);
            K.Small(Floor,[&](auto& Mesh)
            {
                auto Tile=[&](double U,double W,double Z,double A,double B,Ink Dye,bool Bias=false)
                {
                    auto Point=[&](double a,double b)
                    {
                        return K.At(Place(V(U+a*M,W+b*S,Z)));
                    };
                    if(Bias)Mesh.Quad(Point(-A,0.),Point(0.,-B),Point(A,0.),Point(0.,B),Dye);
                    else Mesh.Quad(Point(-A,-B),Point(A,-B),Point(A,B),Point(-A,B),Dye);
                };
                // Astragal joints. Diamond inlays pick out the centre
                // aisle even after a battle clears the furniture.
                const double Lift=Porter?.2:0.;
                if(Porter)Tile(0.,785.,.22,420.,475.,Ink(0xdcb88c,.42f));
                for(double U:{-258.,-86.,86.,258.})
                {
                    Tile(U,785.,.31+Lift,.74,473.,Grout);
                    for(int J=1;J<=5;++J)Tile(U,305.+160.*J,.54+Lift,5.7,5.7,Slate,true);
                }
                for(int J=1;J<=5;++J)
                    Tile(0.,305.+160.*J,.39+Lift,420.,.73,Grout);
                for(double D:{-1.,1.})
                {
                    Tile(Centre+D*110.,Y,2.42,3.,293.,Stitch);
                    Tile(Centre+D*102.,Y,2.42,1.35,281.,Sun);
                    Tile(Centre,Y+D*290.,2.43,107.,3.,Stitch);
                    Tile(Centre,Y+D*282.,2.52,103.,1.3,Sun);
                    for(int J=-4;J<=4;++J)
                    {
                        const double Row=Y+J*60.;
                        Tile(Centre+D*110.,Row,2.74,6.5,10.,Sun,true);
                        Tile(Centre+D*110.,Row,2.92,2.,4.,Stitch,true);
                    }
                    for(int J=-9;J<=9;++J)
                        Tile(Centre+J*11.5,Y+D*304.,.86,3.6,5.,J%3?Wool:Braid);
                }
                for(int J=-2;J<=2;++J)
                {
                    const double Row=Y+J*107.;
                    const bool Light=(J+Layout)%2==0;
                    Tile(Centre,Row,2.34,83.,51.,Stitch,true);
                    Tile(Centre,Row,2.59,72.,45.,Light?Sun:Braid,true);
                    Tile(Centre,Row,2.86,61.,39.,Accent,true);
                    for(double D:{-1.,1.})
                    {
                        Tile(Centre+D*73.,Row+31.,2.49,11.,9.,Wool,true);
                        Tile(Centre+D*73.,Row-31.,2.49,11.,9.,Wool,true);
                    }
                    Tile(Centre,Row,3.04,14.,22.,Light?Braid:Sun,true);
                    Tile(Centre,Row,3.21,23.,9.,Light?Braid:Sun,true);
                    Tile(Centre,Row,3.43,6.,7.,Stitch,true);
                }
            });
        }

#include "NightSkyDining.inl"

        void Bedroom(int Bed)const
        {
            // Shell, bed and lamps are one prop. The dresser and the
            // writing desk can each be shot out without taking the bed.
            constexpr double bx=277.;
            Block(Bed,V(bx,1000.,33.),V(85.,165.,33.));
            Block(Bed,V(bx,1174.,103.),V(98.,6.,103.));
            Box(Bed,V(bx,1000.,28.),V(85.,165.,28.),Teak);
            Box(Bed,V(bx,1000.,60.),V(80.,160.,6.),Linen);
            Box(Bed,V(bx,955.,71.),V(82.,120.,7.),Cloth);
            Box(Bed,V(bx,1062.,78.),V(83.,12.,3.),Linen);
            Box(Bed,V(bx,887.,79.),V(83.,28.,2.),Accent);
            for(double Y:{862.,912.})Box(Bed,V(bx,Y,79.5),V(83.,2.,2.5),Brass);
            Box(Bed,V(bx-40.,847.,79.),V(43.,10.,3.),Velvet);
            Box(Bed,V(bx,1175.,99.),V(88.,5.,99.),Velvet);
            Box(Bed,V(bx,1173.5,202.),V(98.,6.5,4.),Teak);
            for(int Row=0;Row<4;++Row)
            {
                const int Count=(Row&1)?2:3;
                for(int J=0;J<Count;++J)
                    Ball(Bed,V(bx+(J-(Count-1)*.5)*60.,1169.,75.+Row*35.),V(3.,2.,3.),Brass,6);
            }
            for(double D:{-1.,1.})
            {
                Ball(Bed,V(bx+D*42.,1143.,80.),V(36.,24.,16.),Cream);
                Ball(Bed,V(bx+D*40.,1110.,82.),V(22.,11.,17.),Accent);
                Box(Bed,V(bx+D*93.,1175.,99.),V(5.,5.,99.),Teak);
                const V Nightstand(bx+D*108.,1150.,0.);
                Block(Bed,Nightstand+V(0,0,29.),V(14.,20.,29.));
                Box(Bed,Nightstand+V(0,0,28.),V(14.,20.,28.),Teak);
                Box(Bed,Nightstand+V(0,0,57.),V(15.,20.,2.),Marble);
                for(double H:{24.,44.})
                {
                    Box(Bed,Nightstand+V(0,-20.,H),V(12.,1.5,7.),Teak);
                    Box(Bed,Nightstand+V(0,-22.,H),V(3.,2.,3.),Brass);
                }
                Turn(Bed,Nightstand,59.,63.,10.,8.,Brass);
                Turn(Bed,Nightstand,63.,63.,8.,0.,Brass);
                Rod(Bed,Nightstand+V(0,0,62.),Nightstand+V(0,0,91.),2.75,Brass);
                Turn(Bed,Nightstand,85.,87.,14.,14.,Brass);
                Turn(Bed,Nightstand,85.,85.,0.,14.,GlassLit);
                Turn(Bed,Nightstand,87.,107.,14.,9.,GlassLit);
                Turn(Bed,Nightstand,107.,109.,9.,9.,Brass);
                Turn(Bed,Nightstand,109.,109.,9.,0.,Cream);
            }
            constexpr double lx=-277.;
            const int Cabinet=Group();
            Block(Cabinet,V(lx,1140.,103.),V(95.,35.,103.));
            Box(Cabinet,V(lx,1140.,100.),V(95.,35.,100.),Teak);
            Box(Cabinet,V(lx,1140.,202.),V(99.,37.,4.),Teak);
            Box(Cabinet,V(lx,1140.,4.),V(97.,37.,4.),Slate);
            Box(Cabinet,V(lx,1104.,197.),V(93.,2.,2.),Brass);
            Box(Cabinet,V(lx,1104.,102.),V(5.,2.5,92.),Brass);
            for(double D:{-1.,1.})
            {
                Box(Cabinet,V(lx+D*46.,1104.,102.),V(42.,2.,92.),Teak);
                Box(Cabinet,V(lx+D*46.,1102.,102.),V(34.,1.,84.),Cream);
                Box(Cabinet,V(lx+D*10.,1100.,100.),V(2.,3.,10.),Brass);
            }
            const int Desk=Group();
            Box(Desk,V(lx,640.,74.),V(95.,30.,4.),Teak);
            Block(Desk,V(lx,640.,39.),V(95.,30.,39.));
            for(double D:{-1.,1.})for(double Y:{620.,665.})
                Rod(Desk,V(lx+D*85.,Y,0.),V(lx+D*85.,Y,70.),4.,Brass);
            Turn(Desk,V(lx,580.,0.),0.,4.,18.,15.,Slate);
            Turn(Desk,V(lx,580.,0.),4.,4.,15.,0.,Slate);
            Rod(Desk,V(lx,580.,3.),V(lx,580.,44.),5.,Brass);
            Turn(Desk,V(lx,580.,0.),42.,49.,21.,19.,Accent);
            Turn(Desk,V(lx,580.,0.),42.,42.,0.,21.,Teak);
            Turn(Desk,V(lx,580.,0.),49.,49.,19.,0.,Accent);
            Box(Desk,V(lx,640.,79.),V(42.,21.,1.5),JadeDark);
            // Stationery, folded letter, stamp and fountain pen.
            for(double D:{-1.,1.})
            {
                const V Page(lx+D*12.,640.,81.);
                Box(Desk,Page,V(11.8,15.,.57),Linen);
                for(int J=0;J<3;++J)
                    Box(Desk,Page+V(0.,7.-4.*J,.63),V(J==2?5.:8.,.45,.17),Teak);
            }
            Box(Desk,V(lx+18.,632.,82.),V(3.,3.,.5),Coral);
            Rod(Desk,V(lx-35.,633.,82.),V(lx-28.,649.,82.),1.3,Dark);
            Rod(Desk,V(lx-30.,645.,82.),V(lx-28.,649.,82.),1.5,Brass);
            Turn(Desk,V(lx+63.,640.,0.),78.,92.,8.,6.,Glass);
            Turn(Desk,V(lx+63.,640.,0.),92.,92.,6.,0.,Dark);
            for(int J=-1;J<=1;++J)
            {
                const V Flower(lx+63.+J*8.,640.+J*4.,105.+(J==0?5.:0.));
                Rod(Desk,V(lx+63.,640.,87.),Flower,1.,Jade,5);
                Ball(Desk,Flower,V(6.,6.,5.),J==0?Saffron:CoralLight,7);
            }
        }

        void Library(int Chair,int Colorway)const
        {
            // Recesses are real. Keep the case one continuous piece
            // of cover while letting the spines cast their own shadows.
            const int Bookcase=Group();
            Block(Bookcase,V(-305.,800.,120.),V(95.,380.,120.));
            Box(Bookcase,V(-325.,800.,120.),V(75.,380.,120.),Teak);
            Box(Bookcase,V(-247.,800.,120.),V(3.,380.,120.),Slate);
            for(double Y:{423.,1177.})Box(Bookcase,V(-227.,Y,120.),V(17.,3.,120.),Teak);
            Box(Bookcase,V(-227.,800.,231.),V(17.,380.,9.),Teak);
            Box(Bookcase,V(-229.,800.,21.),V(15.,374.,21.),Slate);
            for(double Y:{672.,928.})Box(Bookcase,V(-227.,Y,135.),V(17.,3.,87.),Teak);
            const Ink Binding[]={Velvet,Jade,JadeDark,Slate,Saffron,Coral,Ink(0x22375f),Cream};
            for(int Row=0;Row<3;++Row)
            {
                Box(Bookcase,V(-226.,800.,45.+Row*60.),V(18.,377.,3.),Teak);
                for(int Bay=0;Bay<3;++Bay)
                {
                    const double Bottom=48.+Row*60.;
                    const int Phase=Colorway+Bay*7+Row*3;
                    const int Count=6+Phase%4;
                    for(int I=0;I<Count;++I)
                    {
                        const double H=15.+((I*5+Phase)%7)*1.5;
                        const double Y=436.+Bay*256.+(Phase%2?I:13-I)*16.;
                        const double Depth=13.+(I+Row)%3;
                        Box(Bookcase,V(-242.+Depth,Y,Bottom+H),V(Depth,7.,H),Binding[(Phase+I*3)%8]);
                        if((I+Bay)%2)
                            Box(Bookcase,V(-242.+2.*Depth,Y,Bottom+2.*H-8.),V(1.,4.,2.),Brass);
                    }
                    if((Phase%3)==1)
                    {
                        const double Y=(Phase%2?616.:477.)+Bay*256.;
                        for(int J=0;J<3;++J)
                            Box(Bookcase,V(-226.,Y,Bottom+J*6.+3.),V(13.-J,21.-J,3.),Binding[(Phase+J*2)%8]);
                    }
                }
            }
            // A deep club chair, reading lamp and low table.
            constexpr double bx=277.;
            Block(Chair,V(bx,929.,38.),V(55.,51.,36.));
            Block(Chair,V(bx,966.,103.),V(50.,11.,31.));
            // Winged sides and a buttoned fan back above a framed
            // seat. Buttons follow the cushion's front surface.
            Box(Chair,V(bx,920.,29.),V(51.,49.,17.),Velvet);
            Box(Chair,V(bx,965.,74.),V(49.,11.,42.),Velvet);
            Ball(Chair,V(bx,960.,111.),V(53.,14.,31.),Velvet,16);
            Ball(Chair,V(bx,945.,96.),V(44.,15.,40.),Velvet,16);
            for(int J=-1;J<=1;++J)for(int Row=0;Row<3;++Row)
            {
                const double U=22.*J,H=24.*(Row-1);
                const double Pull=15.*FMath::Sqrt(1.-FMath::Square(U/44.)-FMath::Square(H/40.));
                Ball(Chair,V(bx+U,945.-Pull,96.+H),V(2.4,1.45,2.4),Saffron,7);
            }
            Box(Chair,V(bx,904.,47.),V(43.,37.,5.),Coral);
            Ball(Chair,V(bx,902.,52.),V(50.,51.,12.),Coral,16);
            Rod(Chair,V(bx-49.,870.,24.),V(bx+49.,870.,24.),1.45,Brass);
            for(double D:{-1.,1.})
            {
                for(double Y:{880.,961.})
                    Rod(Chair,V(bx+D*42.,Y,1.),V(bx+D*42.,Y,16.),5.,Teak,6);
                Box(Chair,V(bx+D*50.,920.,57.),V(8.,45.,16.),Velvet);
                Ball(Chair,V(bx+D*46.,949.,100.),V(11.,20.,36.),Velvet,10);
                Rod(Chair,V(bx+D*50.,873.,72.),V(bx+D*50.,965.,72.),11.,Velvet,12);
                Rod(Chair,V(bx+D*50.,870.,72.),V(bx+D*50.,874.,72.),7.,Teak,10);
                Rod(Chair,V(bx+D*50.,869.,72.),V(bx+D*50.,871.,72.),3.7,Brass,10);
            }
            const V Lamp(bx+90.,1000.,2.);
            Turn(Chair,Lamp,0.,6.,24.,18.,Slate);
            Turn(Chair,Lamp,6.,6.,18.,0.,Slate);
            Rod(Chair,Lamp+V(0.,0.,5.),Lamp+V(0.,0.,171.),3.,Brass);
            Turn(Chair,Lamp,139.,142.,24.,24.,Brass);
            Turn(Chair,Lamp,139.,139.,0.,24.,GlassLit);
            Turn(Chair,Lamp,142.,175.,24.,15.,GlassLit);
            Turn(Chair,Lamp,175.,178.,15.,15.,Brass);
            Turn(Chair,Lamp,178.,178.,15.,0.,Cream);
            const V End(bx-80.,800.,0.);
            // Lacquered table with an open book and a ribbon marker.
            Turn(Chair,End,2.,6.,19.,17.,Teak);
            Turn(Chair,End,6.,6.,17.,0.,Teak);
            Turn(Chair,End,6.,46.,5.,4.,Brass);
            Rod(Chair,End+V(0,0,46.),End+V(0,0,53.),32.,Teak,16);
            Turn(Chair,End,51.,54.,32.4,32.4,Brass,16);
            Turn(Chair,End,51.,51.,32.,32.4,Brass,16);
            Turn(Chair,End,54.,54.,32.4,0.,Teak,16);
            Box(Chair,End+V(0,0,57.),V(17.,13.,3.),Saffron);
            for(double D:{-1.,1.})
            {
                const V Spine=End+V(10.*D,0.,60.);
                const FQuat Pitch(V::RightVector,-.19*M*D);
                auto Page=[&](V Offset,V Half,Ink Dye)
                {
                    K.Box(Chair,Place(Spine)+Pitch.RotateVector(Offset),Half,Dye,Pitch);
                };
                Page(V(0.,0.,1.),V(10.3,15.5,1.),Jade);
                Page(V(0.,0.,3.7),V(9.9,14.9,1.9),Linen);
                for(int J=0;J<6;++J)
                    Page(V(0.,9.-3.*J,5.68),V(J==5?4.:7.,.49,.18),Teak);
            }
            Box(Chair,End+V(0.,-8.,64.),V(1.,13.,.33),Velvet);
            // An armillary on its own stand. The axis goes all the way through
            // the slanted brass ring. A small sun orbits the jade globe.
            const V Plinth(-171.,1120.,0.);
            Block(Bookcase,Plinth+V(0,0,49.),V(24.,24.,49.));
            Turn(Bookcase,Plinth,0.,9.,34.,31.,Teak);
            Turn(Bookcase,Plinth,9.,9.,31.,0.,Teak);
            Turn(Bookcase,Plinth,9.,55.,22.,9.,JadeDark);
            Turn(Bookcase,Plinth,55.,65.,9.,25.,Brass);
            Turn(Bookcase,Plinth,65.,70.,26.,26.,Teak);
            Turn(Bookcase,Plinth,70.,70.,26.,0.,Teak);
            const V Center=Plinth+V(0.,0.,109.);
            Ball(Bookcase,Center,V(24.,24.,24.),Jade,12);
            const V Axis(0.,.32,.948);
            Rod(Bookcase,Center-Axis*46.,Center+Axis*46.,2.,Brass);
            for(int Band=0;Band<2;++Band)
            {
                const V Up=Band?Axis:V(0.,.948,-.32);
                const V Right=Band?V(0.,.948,-.32):V(1.,0.,0.);
                const auto Point=[&](int J)
                {
                    const double Angle=J*UE_DOUBLE_PI/8.;
                    return Center+(Up*FMath::Cos(Angle)+Right*FMath::Sin(Angle))*(Band?40.:34.);
                };
                for(int J=0;J<16;++J)Rod(Bookcase,Point(J),Point(J+1),Band?2.1:1.35,Brass,5);
                if(!Band)Ball(Bookcase,Point(6),V(5.,5.,5.),GlassLit,7);
            }
        }

        // One case profile for the shell, the soundboard, and both
        // faces of the raised lid. The hinge is on the long side.
        void Piano(int Id)const
        {
            const Ink Ebony(0x171222,.20f,.18f),Gold(0xf0bd4d,.26f,.65f),Spruce(0xb9692d,.48f),
                Rose(0xc43245,.70f),Ivory(0xfff4d4,.41f),Leather(0x63172c,.60f);
            const V Origin(275.,875.,0.);
            constexpr double Tilt=.48;
            const double Cos=FMath::Cos(Tilt),Sin=FMath::Sin(Tilt);
            auto Angle=[&](V Point)
            {
                const double Hinge=78.-Point.X;
                return Origin+V(78.-Cos*Hinge+Point.Z*Sin,Point.Y,110.+Hinge*Sin+Point.Z*Cos);
            };
            auto At=[&](double U,double Y,double Z,bool Lid)
            {
                const V Point(U,Y,Z);
                return K.At(Place(Lid?Angle(Point):Origin+Point));
            };
            auto Face=[&](V A,V B,V C,V D,Ink Tone)
            {
                if(M*S>0.)K.Art(Id).Quad(A,B,C,D,Tone);
                else K.Art(Id).Quad(A,D,C,B,Tone);
            };
            // Transverse sections. Short bass-side return, sweep,
            // narrow waist, then a rounded tail.
            struct Slice{double Y,Left,Right;};
            static constexpr Slice Edge[]={
                {28.,-78.,78.},{63.,-78.,78.},{77.,-76.,78.},{90.,-69.,78.},
                {102.,-58.,78.},{113.,-43.,78.},{123.,-32.,78.},{135.,-26.,78.},
                {153.,-22.,78.},{198.,-21.,78.},{214.,-19.,74.},{227.,-10.,64.},
                {237.,4.,50.},{241.,19.,34.}};
            auto Case=[&](bool Lid)
            {
                const double Base=Lid?0.:59.,Plate=Lid?4.:89.;
                for(int I=1;I<int(UE_ARRAY_COUNT(Edge));++I)
                {
                    const Slice A=Edge[I-1],B=Edge[I];
                    auto Corner=[&](const Slice& Row,bool Right,double H)
                    {
                        return At(Right?Row.Right:Row.Left,Row.Y,H,Lid);
                    };
                    auto Deck=[&](double H,bool Top,Ink Tone)
                    {
                        const V L=Corner(A,false,H),R=Corner(A,true,H),U=Corner(B,true,H),W=Corner(B,false,H);
                        if(Top)Face(L,R,U,W,Tone);
                        else Face(L,W,U,R,Tone);
                    };
                    Deck(Base,false,Ebony);
                    Deck(Plate,true,Lid?Ebony:Spruce);
                    for(bool Right:{false,true})
                    {
                        auto Side=[&](double Lo,double Hi,Ink Tone)
                        {
                            V L=Corner(A,Right,Lo),R=Corner(B,Right,Lo),U=Corner(B,Right,Hi),W=Corner(A,Right,Hi);
                            if(Right)Face(L,R,U,W,Tone);
                            else Face(L,W,U,R,Tone);
                        };
                        Side(Base,Plate-2.,Ebony);
                        Side(Plate-2.,Plate,Gold);
                        if(!Lid)
                        {
                            // Cast rim on both sides of the soundboard.
                            const V P=Corner(A,Right,99.),Q=Corner(B,Right,99.);
                            const V Elevation(0.,0.,10.);
                            auto Wall=[&](V A0,V A1)
                            {
                                if(Right)Face(A0-Elevation,A1-Elevation,A1+Elevation,A0+Elevation,Ebony);
                                else Face(A0-Elevation,A0+Elevation,A1+Elevation,A1-Elevation,Ebony);
                            };
                            Wall(P,Q);
                            const V Inset=K.Turn().RotateVector(V(Right?-M*2.45:M*2.45,0.,0.));
                            Wall(Q+Inset,P+Inset);
                            K.Art(Id).Rod(P+Elevation+Inset*.5,Q+Elevation+Inset*.5,1.7,Gold,6);
                        }
                    }
                }
                for(bool Tail:{false,true})
                {
                    const Slice T=Edge[Tail?UE_ARRAY_COUNT(Edge)-1:0];
                    const double Top=Lid?Plate:109.;
                    const V L=At(T.Left,T.Y,Base,Lid),R=At(T.Right,T.Y,Base,Lid);
                    const V U=At(T.Right,T.Y,Top,Lid),W=At(T.Left,T.Y,Top,Lid);
                    if(Tail)Face(L,W,U,R,Ebony);
                    else Face(L,R,U,W,Ebony);
                }
            };
            Case(false);
            Case(true);
            // Follow the two widths of the piano with separate sloped
            // boxes, so a shot through the open lid remains possible.
            const FQuat LidTilt(V::RightVector,Tilt*M);
            auto Hull=[&](double Front,double Back,double Left)
            {
                const double Y=.5*(Back+Front),Half=.5*(Back-Front);
                const double U=.5*(78.+Left),Width=.5*(78.-Left);
                Block(Id,Origin+V(U,Y,74.),V(Width,Half,15.));
                K.Block(Id,Place(Angle(V(U,Y,2.))),V(Width,Half,2.5),LidTilt);
            };
            Hull(28.,90.,-78.);
            Hull(90.,123.,-51.);
            Hull(123.,229.,-21.);
            Block(Id,Origin+V(0.,29.,99.),V(77.,1.5,10.));
            Rod(Id,Origin+V(-52.,83.,91.),Angle(V(-59.,74.,1.)),2.55,Gold,8);
            for(int I=0;I<17;++I)
            {
                const double U=-64.+I*8.;
                const double End=U>=-24.?213.:81.+(64.+U)*.9;
                Rod(Id,Origin+V(U,40.,93.),Origin+V(U+6.,End,93.),I%5==0?1.95:.7,Gold,4);
            }
            for(V Leg:{V(-69.,25.,0.),V(69.,25.,0.),V(31.,208.,0.)})
            {
                const V C=Origin+Leg;
                Turn(Id,C,2.,10.,7.,8.,Gold,8);
                Turn(Id,C,10.,10.,8.,0.,Gold,8);
                Turn(Id,C,10.,53.,5.,9.,Ebony,8);
                Turn(Id,C,53.,62.,10.,10.,Gold,8);
                Block(Id,C+V(0.,0.,30.),V(7.,7.,29.));
            }
            const V Keyboard=Origin+V(0,11.,66.);
            Block(Id,Keyboard,V(78.,17.,9.));
            Box(Id,Keyboard,V(78.,17.,7.),Ebony);
            Box(Id,Origin+V(0.,-6.4,70.),V(77.,.7,1.),Gold);
            Box(Id,Origin+V(0.,27.5,80.),V(70.,1.2,1.7),Rose);
            for(double D:{-1.,1.})
            {
                Box(Id,Origin+V(D*73.5,11.,79.),V(4.5,16.,8.),Ebony);
                Box(Id,Origin+V(D*8.,35.,36.),V(2.,3.,25.),Ebony);
            }
            Box(Id,Origin+V(0,35.,12.),V(14.,6.,4.),Ebony);
            for(int J=-1;J<=1;++J)Rod(Id,Origin+V(J*7.,37.,10.),Origin+V(J*7.,17.,7.),2.2,Gold,6);
            // A0 to C8. Only the gaps after A C D F G get sharps.
            K.Small(Id,[&](auto& Mesh)
            {
                for(int J=0;J<52;++J)
                {
                    const double U=(J-25.5)*2.625;
                    Mesh.Box(At(U,12.,75.,false),V(1.235,15.,2.5),Ivory,K.Turn());
                    if(J<51 && J%7!=1 && J%7!=4)
                        Mesh.Box(At(U+1.3125,17.,79.,false),V(.79,9.75,2.4),Dark,K.Turn());
                }
                for(double D:{-1.,1.})
                {
                    const V Sheet=Origin+V(D*13.,30.,119.);
                    Mesh.Box(K.At(Place(Sheet)),V(12.9,1.05,17.),Ivory,K.Turn());
                    for(int Row=0;Row<3;++Row)
                    {
                        const double Top=11.-9.*Row;
                        for(int Line=0;Line<5;++Line)
                            Mesh.Box(K.At(Place(Sheet+V(0,-1.16,Top-Line))),V(10.,.14,.12),Teak,K.Turn());
                        for(int Note=-2;Note<=2;++Note)
                        {
                            const int NoteIndex=Note+2;
                            constexpr int Scale[2][3][5]={
                                {{8,5,2,4,1},{0,1,2,5,4},{6,5,3,5,4}},
                                {{4,1,0,2,4},{5,6,4,2,5},{2,3,5,6,8}}};
                            const V Dot=Sheet+V(Note*4.,-1.37,Top-.5*Scale[D<0.?0:1][Row][NoteIndex]);
                            Mesh.Box(K.At(Place(Dot)),V(.89,.22,.66),Slate,K.Turn());
                            Mesh.Box(K.At(Place(Dot+V(.72,0.,1.6))),V(.20,.17,1.76),Slate,K.Turn());
                        }
                    }
                }
            });
            Box(Id,Origin+V(0,34.,117.),V(29.,3.,20.),Ebony);
            Box(Id,Origin+V(0,29.,101.),V(31.,3.,1.2),Gold);
            // An upholstered bench with buttoned top and caster feet.
            const V Stool(275.,794.,0.);
            Block(Id,Stool+V(0,0,25.),V(51.,21.,24.));
            Box(Id,Stool+V(0,0,41.),V(53.,22.,5.),Ebony);
            Box(Id,Stool+V(0,0,49.),V(52.,21.,5.),Leather);
            for(double A:{-1.,1.})for(double B:{-1.,1.})
            {
                const V Foot=Stool+V(45.*A,15.*B,0.);
                Turn(Id,Foot,2.,9.,4.,4.,Gold,6);
                Turn(Id,Foot,9.,37.,3.,5.,Ebony,6);
                Ball(Id,Stool+V(23.*A,9.*B,54.),V(2.,2.,.8),Gold,6);
            }
        }

        void Recital(int Instrument)const
        {
            Piano(Instrument);
            const Ink Apricot(0xe6973b,.36f),Amber(0x9b3818,.26f),Auburn(0x6b1e15,.32f),
                Turquoise(0x158483,.27f,.31f),Shadow(0x311115,.44f),Shell(0xf7d58b,.48f);
            // A cello on its endpin with a narrow waist and a bow
            // propped against the stand. Keep the bridge off the body.
            const int Strings=Group();
            const V Base(-274.,1094.,0.);
            Block(Strings,Base+V(0.,0.,62.),V(30.,16.,47.));
            Turn(Strings,Base,0.,5.,29.,26.,Teak,9);
            Turn(Strings,Base,5.,5.,26.,0.,Teak,9);
            Turn(Strings,Base,5.,8.,21.,21.,Brass,9);
            Turn(Strings,Base,8.,8.,21.,0.,Brass,9);
            Rod(Strings,Base,Base+V(0.,0.,38.),1.8,Brass);
            Rod(Strings,Base+V(0.,16.,4.),Base+V(0.,16.,103.),3.2,Teak);
            Rod(Strings,Base+V(0.,16.,103.),Base+V(0.,0.,103.),3.2,Teak);
            for(double D:{-1.,1.})
            {
                Rod(Strings,Base+V(0.,0.,8.),Base+V(19.*D,0.,32.),2.75,Slate);
                Rod(Strings,Base+V(19.*D,0.,32.),Base+V(19.*D,-9.,32.),2.75,Slate);
            }
            Ball(Strings,Base+V(0.,0.,44.),V(32.,13.,27.),Amber,12);
            Ball(Strings,Base+V(0.,0.,67.),V(17.,11.,26.),Amber,12);
            Ball(Strings,Base+V(0.,0.,85.),V(24.,12.,19.),Amber,12);
            Ball(Strings,Base+V(0.,-3.,44.),V(29.,11.,24.),Apricot,12);
            Ball(Strings,Base+V(0.,-3.,85.),V(21.,10.,16.),Apricot,12);
            Box(Strings,Base+V(0.,0.,122.),V(4.,4.,33.),Auburn);
            Box(Strings,Base+V(0.,-11.,105.),V(5.,3.,32.),Dark);
            Box(Strings,Base+V(0.,-1.,129.),V(4.,5.,12.),Teak);
            Box(Strings,Base+V(0.,-8.,129.),V(4.,3.,12.),Teak);
            Ball(Strings,Base+V(0.,-3.,157.),V(6.,6.,8.),Amber,9);
            Box(Strings,Base+V(0.,-14.,60.),V(9.,3.5,1.75),Shell);
            Box(Strings,Base+V(0.,-13.,35.),V(4.5,3.,12.),Dark);
            K.Small(Strings,[&](auto& Mesh)
            {
                for(int J=0;J<4;++J)
                {
                    const double D=(J&1)?1.:-1.;
                    const V Peg=Base+V(7.*D,0.,137.+J*5.);
                    Mesh.Rod(K.At(Place(Peg)),K.At(Place(Peg-V(5.*D,0.,0.))),1.,Brass,5);
                    Mesh.Globe(K.At(Place(Peg)),V(2.,3.,2.),Dark,6);
                    const double U=J-1.5;
                    const V Bridge=K.At(Place(Base+V(U*2.3,-17.9,60.)));
                    Mesh.Rod(Bridge,K.At(Place(Base+V(U*1.85,-16.,42.))),.32,Cream,3);
                    Mesh.Rod(Bridge,K.At(Place(Base+V(U*1.63,-14.7,137.))),.32,Cream,3);
                }
                for(double D:{-1.,1.})
                {
                    const V Scratch=Base+V(D*12.,-12.,57.);
                    const V Foot=K.At(Place(Scratch+V(-3.*D,-1.,-8.)));
                    const V Top=K.At(Place(Scratch+V(2.*D,1.3,7.)));
                    for(V P:{Foot,Top})Mesh.Globe(P,V(2.,1.5,2.),Shadow,6);
                    Mesh.Rod(Foot,Top,1.1,Shadow,5);
                }
            });
            Rod(Strings,Base+V(51.,-6.,0.),Base+V(18.,-13.,88.),1.8,Teak,6);
            Rod(Strings,Base+V(46.,-6.,5.),Base+V(15.,-13.,88.),.9,Linen,5);
            Rod(Strings,Base+V(16.,-13.,88.),Base+V(20.,-13.,88.),1.75,Dark,6);
            // Brass gramophone. Its bell is open down to the throat,
            // with an enamel back and a rolled lip.
            const int Stereo=Group();
            const V Plinth(-281.,646.,0.);
            Block(Stereo,Plinth+V(0,0,46.),V(62.,43.,46.));
            Box(Stereo,Plinth+V(0.,0.,10.),V(64.,45.,8.),Teak);
            Box(Stereo,Plinth+V(0.,0.,52.),V(60.,42.,37.),Turquoise);
            Box(Stereo,Plinth+V(0.,0.,90.),V(66.,46.,4.),Teak);
            for(double D:{-1.,1.})
            {
                Box(Stereo,Plinth+V(27.*D,0.,54.),V(26.,44.,30.),Teak);
                Box(Stereo,Plinth+V(27.*D,0.,54.),V(22.,45.,25.),JadeDark);
                Box(Stereo,Plinth+V(7.*D,0.,53.),V(1.75,48.,8.),Brass);
            }
            for(int J=0;J<4;++J)
                Box(Stereo,Plinth+V(60.,0.,30.+J*14.),V(2.,32.,2.),Brass);
            const V Player=Plinth+V(5.,0.,94.);
            Turn(Stereo,Player,0.,5.,33.,33.,Brass,18);
            Turn(Stereo,Player,5.,5.,33.,0.,Brass,18);
            Turn(Stereo,Player,5.,7.,31.,31.,Dark,22);
            Turn(Stereo,Player,7.,7.5,31.,0.,Dark,22);
            Rod(Stereo,Player+V(0,0,7.),Player+V(0,0,9.),9.,Coral,12);
            Rod(Stereo,Player,Player+V(0,0,13.),1.3,Brass,6);
            const V Stem=Player+V(-42.,24.,0.);
            Rod(Stereo,Stem,Stem+V(0.,0.,56.),5.5,Brass,12);
            Rod(Stereo,Stem+V(0.,0.,25.),Player+V(-12.,19.,14.),2.,Brass,7);
            Ball(Stereo,Player+V(-12.,19.,12.),V(4.,5.,4.),Teak,8);
            const V Mouth=Stem+V(0.,0.,54.);
            Ball(Stereo,Mouth,V(7.,7.,7.),Brass,10);
            const V World=K.At(Place(Mouth));
            const FQuat Axis=K.Turn(FQuat::FindBetweenNormals(V::UpVector,V(.91*M,-.43*S,.4).GetSafeNormal()));
            auto& Brasswork=K.Art(Stereo);
            auto Petal=[&](double Y0,double R0,double Y1,double R1,int Index)
            {
                const double Lo=Index*UE_DOUBLE_PI/6.,Hi=(Index+1)*UE_DOUBLE_PI/6.;
                Brasswork.Lathe(World,Y0,Y1,R0,R1,Index&1?Turquoise:JadeDark,2,Lo,Hi,Axis);
                Brasswork.Lathe(World,Y1,Y0,R1-1.,R0-1.,Index&1?Brass:Apricot,2,Lo,Hi,Axis);
            };
            for(int J=0;J<12;++J)
            {
                Petal(0.,5.,28.,9.,J);
                Petal(28.,9.,54.,22.,J);
                Petal(54.,22.,68.,41.,J);
            }
            Brasswork.Hoop(World+68.*Axis.GetAxisZ(),40.5,2.,Brass,24,5,Axis);
            Block(Stereo,Mouth+V(48.,-22.,19.),V(21.,31.,30.));
        }

        // A travelling palm for the entry. The planter is low cover.
        // Shots pass through its leaves. Their two halves fold about
        // the midrib and droop towards a split tip.
        void Palm()const
        {
            const int Vase=Group();
            const V Foot(305.,406.,0.);
            Block(Vase,Foot+V(0.,0.,32.),V(26.,26.,32.));
            Turn(Vase,Foot,0.,0.,0.,21.,JadeDark);
            Turn(Vase,Foot,0.,7.,21.,23.,Brass);
            Turn(Vase,Foot,7.,18.,21.,26.,Glass);
            Turn(Vase,Foot,18.,50.,26.,30.,JadeDark);
            Turn(Vase,Foot,50.,55.,30.,27.,Glass);
            Turn(Vase,Foot,55.,63.,28.,32.,Brass);
            Turn(Vase,Foot,63.,63.,32.,0.,Soil);
            K.Art(Vase).Hoop(K.At(Place(Foot+V(0,0,47.))),29.6,1.6,Saffron,12,4);
            auto& Tree=K.Art(Vase);
            const V Pot=K.At(Place(Foot));
            const V Z=V::UpVector;
            for(int I=0;I<13;++I)
            {
                const double Angle=I*2.39996+S*.34;
                const V Along=K.Turn().RotateVector(V(FMath::Cos(Angle),FMath::Sin(Angle),0.));
                const V Across=Z^Along;
                const double Rise=20.+6.5*I,Span=74.-I*2.8;
                const V Root=Pot+Along*(I%3*5.)+Z*61.;
                const V Knot=Pot+Along*13.+Z*(63.+Rise*.65);
                Tree.Rod(Root,Knot,1.46,Leaf,5);
                auto Rib=[&](double T)
                {
                    return Knot+Along*(T*Span)+Z*(T*Rise*.44+(96.-I*4.)*T*(1.-T));
                };
                for(int J=0;J<5;++J)
                {
                    const double T0=.2*J,T1=.2*(J+1);
                    const V A=Rib(T0),B=Rib(T1);
                    for(int E:{-1,1})
                    {
                        auto Edge=[&](double T)
                        {
                            const double Spread=4.*T*(1.-T);
                            return Rib(T)+Across*(E*(1.+Spread*11.))+Z*(Spread*(4.+E*2.));
                        };
                        const Ink Dye=E<0?(I%2?Jade:Leaf):(I%2?Ink(0x85b144):Ink(0x27623f));
                        const double Tip=T1-(I+J+E>6 && J!=4?.018:0.);
                        V OuterA=Edge(T0),OuterB=Edge(Tip);
                        if(E<0)Tree.Quad(A,OuterA,OuterB,B,Dye);
                        else Tree.Quad(A,B,OuterB,OuterA,Dye);
                    }
                }
            }
            for(int I=-1;I<2;++I)
            {
                const V Lip=Foot+V(I*21.,I*18.,172.-14.*FMath::Abs(I));
                Rod(Vase,Foot+V(I*8.,I*7.,62.),Lip,1.55,Jade);
                Ball(Vase,Lip+V(0.,0.,7.),V(3.,4.,14.),I?Saffron:CoralLight,7,.5-I);
                Ball(Vase,Lip+V(-5.,0.,2.),V(9.,4.,4.),Coral,7,.35);
            }
        }

        void Bath(int Id)const
        {
            const Ink Glaze(0x116779,.27f,.11f),Lagoon(0x28abaa,.26f),Porcelain(0xffefde,.32f),
                Foam(0x87e9da,.32f,.19f),Petal(0xef6282,.65f),Reed(0x455a31,.81f);
            const V Tub(277.,1055.,0.);
            Block(Id,Tub+V(0.,0.,39.),V(90.,111.,37.));
            Box(Id,Tub+V(0.,0.,36.),V(85.,106.,33.),Glaze);
            Box(Id,Tub+V(0.,0.,8.),V(88.,108.,5.),Teak);
            Box(Id,Tub+V(0.,0.,16.),V(86.,107.,3.),Brass);
            // A staggered glazed skirt, with a darker colour under
            // the overhanging stone coping. Faces point into the room.
            K.Small(Id,[&](auto& Mesh)
            {
                for(int R=0;R<3;++R)
                {
                    const double H=26.5+R*15.5;
                    auto Tone=[&](int J)
                    {
                        const int I=(J+3*R)%7;
                        return I==1?Porcelain:I==5?Saffron:I==4?Jade:Lagoon;
                    };
                    for(int J=0;J<11;++J)
                        Mesh.Box(K.At(Place(Tub+V(-85.,(J-5)*19.,H))),V(1.4,8.7,7.),Tone(J),K.Turn());
                    for(int J=0;J<9;++J)
                        Mesh.Box(K.At(Place(Tub+V((J-4)*18.6,-106.,H))),V(8.6,1.5,7.),Tone(J+1),K.Turn());
                }
            });
            Box(Id,Tub+V(0,0,65.),V(89.,110.,2.),Brass);
            for(double D:{-1.,1.})
            {
                Box(Id,Tub+V(D*79.,0.,73.),V(11.,112.,6.),Marble);
                Box(Id,Tub+V(0.,D*101.,73.),V(68.,11.,6.),Marble);
                Box(Id,Tub+V(67.*D,0.,71.),V(1.,90.,4.),Glaze);
                Box(Id,Tub+V(0.,89.*D,71.),V(66.,1.,4.),Glaze);
            }
            Box(Id,Tub+V(0.,0.,70.),V(67.5,89.,1.5),Water);
            const V StepPad=Tub-V(0.,133.,0.);
            Box(Id,StepPad+V(0.,0.,11.),V(58.,21.,9.),Glaze);
            Box(Id,StepPad+V(0.,0.,23.),V(60.,22.,3.),Marble);
            Block(Id,StepPad+V(0.,0.,14.),V(60.,22.,12.));
            for(int J=-3;J<=3;++J)Box(Id,StepPad+V(J*16.,-21.,11.),V(3.,1.,4.),Brass);
            for(int J=0;J<2;++J)
            {
                const V Knob=Tub+V(79.,40.+J*37.,79.);
                Rod(Id,Knob,Knob+V(0.,0.,12.),3.,Brass);
                Rod(Id,Knob+V(0.,0.,10.),Knob+V(0.,0.,14.),7.,J==0?Coral:Glaze,10);
            }
            // A curved spout folds back over the stone rim.
            const V Foot=Tub+V(79.,58.,79.);
            Rod(Id,Foot,Foot+V(0,0,22.),4.,Brass,10);
            for(int J=0;J<10;++J)
            {
                auto Arc=[&](int Segment)
                {
                    const double A=UE_DOUBLE_PI*.1*Segment;
                    return Foot+V(16.*(FMath::Cos(A)-1.),0.,22.+16.*FMath::Sin(A));
                };
                Rod(Id,Arc(J),Arc(J+1),4.,Brass,8);
            }
            const V Tip=Foot+V(-32.,0.,22.);
            Rod(Id,Tip,Tip-V(0.,0.,6.),5.,Brass);
            auto& Pool=K.Art(Id);
            const V Ripple=Tub+V(47.,58.,72.);
            Rod(Id,Tip-V(0.,0.,6.),Ripple-V(0,0,1.),1.8,Foam);
            for(double Radius:{6.,11.,16.})
                Pool.Hoop(K.At(Place(Ripple)),Radius,.65,Foam,16,4);

            // Broad lily pads around a cupped, two-tone blossom.
            const V Flower=Tub+V(-23.,-18.,72.45);
            K.Small(Id,[&](auto& Mesh)
            {
                const V P=K.At(Place(Flower));
                const FQuat Q=K.Turn();
                for(int J=0;J<3;++J)
                {
                    const double Rad=2.094395*J+.38;
                    const FQuat Tilt=Q*FQuat(V::UpVector,Rad);
                    const V Pad=P+Tilt.RotateVector(V(14.,0.,0.));
                    Mesh.Lathe(Pad,0.,0.,12.5,0.,J?Jade:Reed,13,.28,6.,Tilt);
                    Mesh.Rod(Pad,Pad+Tilt.RotateVector(V(-11.,0.,0.)),.42,Leaf,4);
                }
                for(int J=0;J<11;++J)
                {
                    const double Rad=(J<6?1.04719755:1.256637)*J;
                    const FQuat Tilt=Q*FQuat(V::UpVector,Rad)*FQuat(V::RightVector,J<6?-.34:-.96);
                    Mesh.Globe(P+Tilt.RotateVector(V(7.,0.,.6)),V(7.2,3.55,1.78),J<6?Petal:Porcelain,6,Tilt);
                }
                Mesh.Globe(P+V(0.,0.,5.),V(4.,4.,3.),Saffron,6);
            });

            // This slatted cedar rack faces the aisle, so the towel
            // rolls show their spirals even in the reflected room.
            const int Towels=Group();
            const V Shelf(355.,628.,0.);
            Block(Towels,Shelf+V(0.,0.,79.),V(38.,88.,77.));
            for(double U:{-32.,32.})for(double W:{-82.,82.})
            {
                const V Post=Shelf+V(U,W,0.);
                Rod(Towels,Post,Post+V(0,0,160.),4.,Teak,8);
                Rod(Towels,Post+V(0,0,145.),Post+V(0,0,162.),4.5,Brass,8);
            }
            for(int J=-5;J<=5;++J)
                Box(Towels,Shelf+V(33.,J*14.,81.),V(2.,5.5,73.),Reed);
            for(double H:{11.,60.,107.,153.})
            {
                Box(Towels,Shelf+V(0.,0.,H),V(39.,89.,3.),Teak);
                Box(Towels,Shelf+V(-39.,0.,H),V(.8,87.,1.2),Brass);
            }
            for(int J=-3;J<=3;++J)
            {
                const V Roll=Shelf+V(-26.,J*21.,73.);
                Rod(Towels,Roll,Roll+V(50.,0,0),10.1,Cloth,12);
                Rod(Towels,Roll-V(.9,0,0),Roll,7.,Lagoon,10);
                Rod(Towels,Roll-V(1.4,0,0),Roll-V(.8,0,0),5.,Linen,8);
            }
            for(double W:{-38.,38.})for(int J=0;J<4;++J)
            {
                const V Fold=Shelf+V(-2.,W,18.+7.9*J);
                Box(Towels,Fold,V(28.,29.,3.85),J%2?Cloth:Lagoon);
                Box(Towels,Fold-V(28.,0,0),V(1.,6.,3.7),J%2?Brass:Glaze);
            }
            for(int J=-2;J<=2;++J)
            {
                const V Base=Shelf+V(0.,J*27.,110.);
                const double H=J%2?14.:19.;
                const Ink Dye=J%2?Glaze:Porcelain;
                Turn(Towels,Base,0.,H,7.,10.,Dye,8);
                Turn(Towels,Base,H,H+4.,10.,4.,Dye,8);
                Rod(Towels,Base+V(0.,0.,H+4.),Base+V(0.,0.,H+9.),4.,Brass,8);
                Turn(Towels,Base,H*.38,H*.73,8.38,9.46,J%2?Porcelain:Petal,8);
                Box(Towels,Base+V(-8.9,0.,H*.56),V(.59,1.7,1.7),Brass);
            }
            V Sprig=Shelf+V(0.,53.,156.);
            Turn(Towels,Sprig,0.,19.,9.,14.,Glaze);
            Turn(Towels,Sprig,19.,19.,14.,0.,Soil);
            for(int J=-2;J<=2;++J)
            {
                const V Bud=Sprig+V(-8.+J*4.,J*13.,62.-J*J*5.);
                Rod(Towels,Sprig+V(0,0,18.),Bud,1.3,Reed);
                Ball(Towels,Bud,V(6.,5.,10.),J%2?Petal:CoralLight,7,.3*J);
                Ball(Towels,(Sprig+Bud)*.5+V(-5.,0.,6.),V(5.,4.,14.),J%2?Jade:Leaf,7,-.61);
            }
            for(int J=-2;J<=2;++J)
            {
                const V Stack=Shelf+V(-4.,-47.,162.+10.*(J+2));
                Ball(Towels,Stack,V(20.-3.*J,17.-2.*J,6.),J%2?Slate:Glass,9,.04*J);
            }

            // The centre panel has two wings. Both are real folds,
            // with hinges at the uprights and feet under the outer posts.
            const int Screen=Group();
            const V Endpoints[4]={{-337.,575.,0.},{-383.,732.,0.},{-383.,896.,0.},{-337.,1053.,0.}};
            for(int J=0;J<4;++J)
            {
                const V A=Endpoints[J];
                Rod(Screen,A,A+V(0.,0.,237.),5.,Teak,8);
                Rod(Screen,A,A+V(0.,0.,10.),8.,Brass,8);
                for(double H:{35.,176.,224.})
                    Rod(Screen,A+V(0,0,H),A+V(0,0,H+10.),5.75,Brass);
                Ball(Screen,A+V(0.,0.,238.),V(6.,6.,7.),Saffron,8);
                if(J==3)break;
                const V B=Endpoints[J+1],Mid=(A+B)*.5;
                const V Axis=B-A;
                const double Width=Axis.Size()*.5;
                const FQuat Fold(V::UpVector,FMath::Atan2(-Axis.X*M,Axis.Y*S));
                // FNightBuild works in site space, including yaw.
                auto Slat=[&](double H,double T,double W,Ink Dye)
                {
                    K.Box(Screen,Place(Mid+V(0,0,H)),V(T,Width,W),Dye,Fold);
                };
                K.Block(Screen,Place(Mid+V(0,0,119.)),V(5.,Width,113.),Fold);
                Slat(119.,2.,102.,J==1?Porcelain:Cloth);
                Slat(49.,2.5,34.,Glaze);
                for(double H:{15.,82.,205.,223.})Slat(H,4.,4.,Teak);
                for(double H:{24.,74.,197.,215.})Slat(H,4.3,1.,Brass);
                for(int I=1;I<8;++I)
                {
                    const V Cane=A+(I*.125)*Axis;
                    Rod(Screen,Cane+V(0,0,19.),Cane+V(0,0,221.),2.8,Reed);
                }
                // Brass sun in a small, circular cedar surround.
                auto& Mesh=K.Art(Screen);
                const FQuat Ring=K.Turn(Fold*FQuat(V::RightVector,UE_HALF_PI));
                const V Disc=K.At(Place(Mid+V(0.,0.,141.)));
                Mesh.Drum(Disc,35.,7.,Glaze,18,Ring);
                Mesh.Hoop(Disc,34.,4.4,Brass,20,5,Ring);
                Mesh.Drum(Disc,17.,8.,Saffron,14,Ring);
                Mesh.Hoop(Disc,23.,4.2,Teak,18,5,Ring);
            }

            const V Origin(-258.,780.,0.);
            const int Table=Group();
            Block(Table,Origin+V(0.,0.,42.),V(52.,119.,37.));
            for(double U:{-40.,40.})
            {
                for(double W:{-98.,98.})
                {
                    const V Footpad=Origin+V(U,W,0.);
                    Rod(Table,Footpad,Footpad+V(0.,0.,59.),5.,Teak);
                    Rod(Table,Footpad,Footpad+V(0.,0.,12.),6.,Brass);
                    Rod(Table,Footpad+V(0.,0.,6.),Origin+V(-U,W,50.),3.,Reed);
                }
                Box(Table,Origin+V(U,0.,20.),V(4.,99.,3.),Teak);
            }
            for(int J=-9;J<=9;++J)
                Box(Table,Origin+V(0.,J*10.,24.),V(42.,4.,1.75),Teak);
            Box(Table,Origin+V(0.,0.,54.),V(52.,116.,5.),Teak);
            Box(Table,Origin+V(0.,0.,58.),V(52.4,116.4,1.3),Brass);
            Box(Table,Origin+V(0.,0.,67.),V(51.,114.,8.),Cloth);
            Box(Table,Origin+V(0.,38.,76.),V(52.,32.,1.7),Lagoon);
            for(double D:{-1.,1.})
            {
                Box(Table,Origin+V(0.,38.+D*25.,77.9),V(52.,1.8,.5),Brass);
                Box(Table,Origin+V(D*52.,38.,62.),V(1.45,32.,16.),Lagoon);
            }
            const V Pillow=Origin+V(0.,-79.,84.);
            Rod(Table,Pillow-V(42.,0.,0.),Pillow+V(42.,0.,0.),11.,Porcelain,12);
            for(double D:{-1.,1.})
                Rod(Table,Pillow+V(D*33.,0.,0.),Pillow+V(D*36.,0.,0.),11.6,Glaze,12);
            for(int J=-2;J<=2;++J)
                Ball(Table,Origin+V(0.,10.+J*19.,J<0?79.:81.),V(10.-J,7.,4.5),Slate,8);

            // A hanging paper lamp with a bamboo cage and a tassel.
            // Independent furniture can disappear below it.
            const V Light(-256.,972.,0.);
            const int Lamp=Ceiling.Hang(K,Place(Light+V(0.,0.,WallH)));
            Block(Lamp,Light+V(0.,0.,252.),V(29.,29.,32.));
            Rod(Lamp,Light+V(0.,0.,282.),Light+V(0.,0.,360.),2.,Teak);
            Ball(Lamp,Light+V(0,0,252.),V(36.,36.,38.),GlassLit,12);
            for(int J=-2;J<=2;++J)
                K.Art(Lamp).Hoop(K.At(Place(Light+V(0.,0.,252.+J*14.))),36.*FMath::Sqrt(1.-FMath::Square(J*14./38.)),1.7,Teak,16,4);
            Rod(Lamp,Light+V(0.,0.,209.),Light+V(0.,0.,218.),9.,Brass);
            Rod(Lamp,Light+V(0.,0.,186.),Light+V(0.,0.,209.),2.7,Petal);
        }

        // Leather straps and brass catches wrap around the suitcase,
        // with a luggage label hanging from its little box handle.
        void Suitcase(int Id,V C,V Half,Ink Dye,bool Label,bool Solid=true)const
        {
            Box(Id,C,Half,Dye);
            if(Solid)Block(Id,C,Half);
            const Ink Leather(0x803321,.61f);
            for(double D:{-1.,1.})
            {
                Box(Id,C+V(Half.X*.6*D,0,0),V(3.,Half.Y+1.,Half.Z+.4),Leather);
                Box(Id,C+V(Half.X*.6*D,-Half.Y-1.,1.),V(4.,.9,3.),Brass);
            }
            Box(Id,C+V(0,-Half.Y,Half.Z*.25),V(Half.X,.56,.63),Saffron);
            const V Grip=C+V(0,-Half.Y,0.);
            Rod(Id,Grip+V(-9,-5,0),Grip+V(9,-5,0),1.6,Teak);
            for(double D:{-1.,1.})Box(Id,Grip+V(9.*D,-2.5,0),V(1.5,3.,2.),Brass);
            if(Label)
            {
                Rod(Id,Grip,Grip+V(-3,-5,-6),.7,Linen,4);
                Box(Id,Grip+V(-3,-5,-11),V(4.,.6,5.),Cream);
                Box(Id,Grip+V(-3,-5.8,-11),V(3.,.4,1.),Jade);
            }
        }

        // Counter bell, blotter, guest book and fountain pen.
        void SignIn(int Desk,V Table,V Bell)const
        {
            const Ink Hide(0xad492c,.44f),Paper(0xfff3cb,.88f),Indigo(0x32214b,.84f);
            Turn(Desk,Bell,0.,4.,16.,15.,Dark,16);
            Turn(Desk,Bell,4.,6.,15.,0.,Brass,16);
            Ball(Desk,Bell+V(0,0,6.),V(13.,13.,10.),Brass,16);
            Turn(Desk,Bell,6.,7.,13.8,13.5,Saffron,16);
            Rod(Desk,Bell+V(0,0,14.),Bell+V(0,0,20.),1.7,Slate);
            Ball(Desk,Bell+V(0,0,20.),V(4.5,4.5,2.),Saffron,8);
            Box(Desk,Table+V(18,0,1),V(43.,27.,1.),Hide);
            Box(Desk,Table+V(12,0,3),V(30.,17.,1.),JadeDark);
            for(double End:{-1.,1.})
            {
                const V LeafTop=Table+V(12.+14.*End,0,6.);
                Box(Desk,LeafTop-V(0,0,1.),V(13.5,16.,1.),Paper);
                for(int I=0;I<5;++I)
                {
                    const V A=LeafTop+V(0,10.-4.8*I,0.);
                    Box(Desk,A,V(10.,.16,.12),Teak);
                    if(End>0. && I>=3)continue;
                    const double W=3.+2.*(I%3);
                    Box(Desk,A+V(W-9.,1.5,0),V(W,.32,.15),Indigo);
                    Rod(Desk,A+V(2.*W-9.,1.4,.18),A+V(2.*W-7.,3.,.18),.34,Indigo,4);
                }
            }
            Box(Desk,Table+V(12.,-11.,4.6),V(1.,11.,.25),Velvet);
            Rod(Desk,Table+V(49.,-13.,3.),Table+V(54.,5.,3.),1.1,Dark);
            Rod(Desk,Table+V(54.,5.,3.),Table+V(55.,9.,3.),1.1,Brass);
        }

        void Concierge(int Desk)const
        {
            const Ink Hide(0xad492c,.44f),Pine(0x12433c,.5f),Oak(0x9f502c,.63f);
            const V D(277,700,0);
            Block(Desk,D+V(0,0,57.),V(110.,35.,55.));
            Box(Desk,D+V(0,0,57.),V(108.,34.,55.),JadeDark);
            // Fluted end facing the aisle.
            for(int J=-2;J<=2;++J)Box(Desk,D+V(-108.5,J*12.,60.),V(1.,1.6,40.),J%2?Brass:Pine);
            for(double SideY:{-1.,1.})
            {
                Box(Desk,D+V(0,34.*SideY,60.),V(99.,1.5,37.),Brass);
                Box(Desk,D+V(0,36.*SideY,60.),V(96.,1.25,34.),Pine);
                for(int J=-3;J<=3;++J)
                {
                    const double Z=J==0?18.:J%2?7.:11.;
                    Box(Desk,D+V(13.*J,37.*SideY,60.),V(3.,1.1,Z),Saffron);
                }
            }
            Box(Desk,D+V(0,0,12.),V(110.,35.,3.),Saffron);
            Box(Desk,D+V(0,0,110.),V(113.,38.,3.),Brass);
            Box(Desk,D+V(0,0,116.),V(116.,42.,3.),Marble);
            SignIn(Desk,D+V(0,0,119.),D+V(-71,-12,119.));

            // A wall of cubbyholes stands on the desk. Each key
            // hangs from a peg, with a tag visible on the aisle side.
            const V Base=D+V(86,0,119);
            Block(Desk,Base+V(0,0,56.),V(13.,38.,56.));
            Box(Desk,Base+V(11,0,56.),V(2.,38.,56.),Teak);
            for(int I=0;I<=4;++I)
                Box(Desk,Base+V(0,0,I*28.),V(13.,38.,1.6),Oak);
            for(int J=-1;J<=1;++J)
                Box(Desk,Base+V(0,J*36.,56.),V(13.,1.75,56.),Oak);
            Box(Desk,Base+V(0,0,115),V(16.,40.,2.),Brass);
            for(int I=0;I<4;++I)
                for(double End:{-1.,1.})
                {
                    if((I==1 && End<0.) || (I==3 && End>0.))continue;
                    V Hook=Base+V(-6.,End*18.,22.+28.*I);
                    Rod(Desk,Hook+V(16.,0.,0.),Hook,1.15,Brass,5);
                    Rod(Desk,Hook,Hook-V(0.,0.,10.),.9,Brass,5);
                    Box(Desk,Hook-V(0.,0.,13.),V(1.,5.,5.5),I%2?Cream:Saffron);
                }
            // A coat tree stands on the other side
            // of the room, independent of both baggage and counter.
            int Stand=Group();
            const V Feet(319.,1065.,0.);
            Block(Stand,Feet+V(0.,0.,97.),V(10.,10.,96.));
            Block(Stand,Feet+V(0.,41.,196.),V(16.,16.,11.));
            Turn(Stand,Feet,2.,9.,34.,31.,Teak);
            Turn(Stand,Feet,9.,19.,31.,6.,Brass);
            Turn(Stand,Feet,19.,19.,6.,0.,Teak);
            Rod(Stand,Feet+V(0,0,16.),Feet+V(0,0,203.),5.2,Teak,9);
            Ball(Stand,Feet+V(0.,0.,209.),V(10.),Brass,10);
            for(double End:{-1.,1.})
            {
                Rod(Stand,Feet+V(0,0,148.),Feet+V(0.,End*41.,186.),3.,Brass);
                Ball(Stand,Feet+V(0.,End*41.,186.),V(5.),Brass,8);
            }
            const V Hat=Feet+V(0,41,186);
            Rod(Stand,Hat,Hat+V(0,0,4.),26.,Cream,14);
            Turn(Stand,Hat,4.,20.,17.,13.,Cream);
            Turn(Stand,Hat,19.,21.,13.,0.,Cream);
            Turn(Stand,Hat,7.,13.,17.,16.,Velvet);
            // A draped scarf curls over the second hook.
            for(int I=0;I<2;++I)
            {
                const V C=Feet+V(I?4.:-4.,-41.,189.);
                const double Span=I?43.:61.;
                Box(Stand,C-V(0,0,Span),V(3.8,9.,Span),I?Coral:Velvet);
                Box(Stand,C-V(0,0,Span*2.-5.),V(4.,9.3,1.5),Saffron);
            }

            const int Cases=Group();
            Suitcase(Cases,V(-277,1100,24),V(60.,39.,24.),Slate,true);
            Suitcase(Cases,V(-271,1100,66),V(50.,35.,17.5),Hide,false);
            Suitcase(Cases,V(-273,981,18),V(48.,30.,18.),Accent,true);
            // Independent trolley with rubber wheels, bag and hatbox.
            const int Dolly=Group();
            Block(Dolly,V(-238.,690.,60.),V(51.,71.,59.));
            Box(Dolly,V(-238.,690.,20.),V(51.,73.,3.),Oak);
            Box(Dolly,V(-238.,690.,23.),V(52.,74.,1.),Saffron);
            for(double End:{-1.,1.})
            {
                for(double Side:{-1.,1.})
                {
                    const V Bottom(-238.+46.*Side,690.+68.*End,10.);
                    Ball(Dolly,Bottom,V(5.,10.,10.),Dark,8);
                    Rod(Dolly,Bottom,Bottom+V(0,0,104.),3.2,Brass);
                }
                Rod(Dolly,V(-284.,690.+68.*End,114.),V(-192.,690.+68.*End,114.),3.2,Brass);
                Rod(Dolly,V(-238.+46.*End,622.,114.),V(-238.+46.*End,758.,114.),3.2,Brass);
            }
            Suitcase(Dolly,V(-238.,716.,45.),V(37.,28.,21.),Velvet,false,false);
            const V Lid(-238.,658.,24.);
            Rod(Dolly,Lid,Lid+V(0.,0.,40.),26.,Jade,12);
            Rod(Dolly,Lid+V(0.,0.,38.),Lid+V(0,0,43.),28.,Saffron,12);
        }

        void Study(int Couch)const
        {
            const Ink Timber(0x96432b,.58f),Plum(0x4e2239,.76f),Split(0x2a1726,.71f),
                Sage(0x286153,.61f),Firelight(0xffd36e,.5f,.04f,.5f),
                Rose(0xf58d63,.61f),Petrol(0x134869,.75f);
            const Ink Cover=S>0.?Plum:Petrol;
            // Curved chaise with an upholstered back facing the aisle.
            Block(Couch,V(277,1000,31),V(55.,110.,29.));
            Block(Couch,V(321,1000,88),V(12.,104.,29.));
            Box(Couch,V(277.,1000.,19.),V(54.,109.,7.),Timber);
            Box(Couch,V(277.,1000.,26.),V(55.,110.,2.),Brass);
            Box(Couch,V(276.,1000.,34.),V(54.,109.,7.),Cover);
            for(double End:{-1.,1.})
            {
                for(double Leg:{-1.,1.})
                {
                    const V Shoe(277.+Leg*48.,1000.+101.*End,2.);
                    Turn(Couch,Shoe,0.,4.,4.,4.5,Brass,8);
                    Turn(Couch,Shoe,4.,11.,4.5,6.,Teak,8);
                }
                const double Y=1000.+End*48.;
                Box(Couch,V(267.,Y,47.),V(44.,47.,9.),Cover);
                Ball(Couch,V(266.,Y,54.),V(47.,52.,9.),Cover,14);
                Box(Couch,V(317.,Y,86.),V(11.,47.,26.),Cover);
                Ball(Couch,V(312.,Y,91.),V(14.,53.,33.),Cover,14,.15);
                for(double Button:{-1.,1.})
                    Ball(Couch,V(298.5,Y+Button*18.,92.),V(1.7,3.,3.),Brass,6);
                const double Yoke=1000.+End*102.;
                Box(Couch,V(273.,Yoke,56.),V(43.,7.,19.),Cover);
                Rod(Couch,V(229.,Yoke,75.),V(312.,Yoke,75.),11.,Cover,10);
                Ball(Couch,V(229.,Yoke,75.),V(7.,11.,11.),Cover);
                Ball(Couch,V(226.,Yoke,75.),V(4.,5.,5.),Saffron,8);
                Ball(Couch,V(273.,1000.+End*73.,81.),V(14.,25.,21.),End>0.?Rose:Cloth,12,.57);
            }
            // A standard lamp standing off the arm of the chaise.
            const V Pad(314.,793.,2.);
            const int Light=Group();
            Block(Light,Pad+V(0,0,95.),V(10.,10.,95.));
            Turn(Light,Pad,0.,8.,31.,28.,Slate);
            Turn(Light,Pad,8.,14.,28.,6.,Brass);
            Rod(Light,Pad+V(0.,0.,14.),Pad+V(0,0,179.),3.,Brass);
            Ball(Light,Pad+V(0,0,162.),V(13.,13.,21.),GlassLit);
            Turn(Light,Pad,145.,148.,39.,39.,Brass,16);
            Turn(Light,Pad,145.,145.,0.,39.,Firelight,16);
            Turn(Light,Pad,148.,188.,39.,22.,Firelight,16);
            Turn(Light,Pad,188.,191.,22.,22.,Brass,16);
            Turn(Light,Pad,191.,191.,22.,0.,Cream,16);
            Ball(Light,Pad+V(0,0,193),V(5.),Brass,8);
            K.Kindle(Light,K.At(Place(Pad+V(0.,0.,140.))),255.,0xffbd72);

            // A writing desk. Open paper, ribbon spools
            // and staggered rows of keys belong to the typewriter.
            const int Desk=Group();
            const V Top(-278.,607.,77.);
            Block(Desk,Top-V(0,0,32.),V(97.,38.,44.));
            Box(Desk,Top-V(0,0,4.),V(96.,38.,4.),Timber);
            Box(Desk,Top-V(0,0,12.),V(92.,34.,5.),Teak);
            Box(Desk,Top-V(0,0,1.),V(97.,39.,1.2),Brass);
            Box(Desk,Top+V(0,0,.8),V(92.,35.,.7),Sage);
            for(double End:{-1.,1.})
            {
                Box(Desk,Top+V(End*67.,0.,-44.),V(22.,32.,28.),Teak);
                for(double Side:{-1.,1.})
                {
                    Box(Desk,Top+V(End*67.,Side*23.,-73.),V(14.,7.,4.),Brass);
                    for(int J=0;J<3;++J)
                    {
                        const V Draw=Top+V(End*67.,Side*33.,-26.-J*17.);
                        Box(Desk,Draw,V(20.,1.,7.5),Timber);
                        Box(Desk,Draw+V(0,Side*1.4,0),V(6.,1.3,1.3),Brass);
                    }
                }
            }
            const V Type=Top+V(0,0,2.);
            Box(Desk,Type+V(0,0,3.),V(25.,19.,3.),Dark);
            Box(Desk,Type+V(0,-10.,9.),V(24.,10.,5.),Split);
            for(int I=0;I<3;++I)
                for(int J=-4;J<=4;++J)
                    Box(Desk,Type+V(J*4.8+I*.7,14.-I*4.5,6.5+I*.43),V(1.8,1.4,1.2),I==0?Saffron:Cream);
            Rod(Desk,Type+V(-28.,-12.,15.),Type+V(28.,-12.,15.),3.7,Slate,8);
            Box(Desk,Type+V(0,-12.,29.),V(14.,.75,12.),Linen);
            for(int I=0;I<4;++I)
                Box(Desk,Type+V(0,-11.,30.+2.*I),V(I%2?9.:11.,.35,.27),Dark);
            for(double D:{-1.,1.})Ball(Desk,Type+V(D*19.,-6.,14.),V(5.,5.,2.),Brass,8);
            for(int I=0;I<3;++I)
                Box(Desk,Top+V(-63.,0.,4.+I*5.),V(14.+I*1.5,21.-I*2.,2.5),I==0?Velvet:I==1?Jade:Saffron);
            const V LampBase=Top+V(57.,0.,2.);
            Turn(Desk,LampBase,0.,3.,11.,7.,Brass);
            Turn(Desk,LampBase,3.,3.,7.,0.,Brass);
            Rod(Desk,LampBase,LampBase+V(0,0,36.),2.,Brass);
            Ball(Desk,LampBase+V(0,0,37.),V(19.,10.,8.),Jade,12);
            Ball(Desk,LampBase+V(0,0,34.),V(17.,9.,5.),GlassLit,10);

            const int Tray=Group();
            for(double D:{-1.,1.})for(double Edge:{-1.,1.})
            {
                const V Foot(-277.+51.*D,1100.+28.*Edge,9.);
                Ball(Tray,Foot,V(5.,8.,8.),Dark,8);
                Rod(Tray,Foot,Foot+V(0.,0.,101.),2.8,Brass);
            }
            Block(Tray,V(-277.,1100.,53.),V(55.,32.,52.));
            for(double Z:{20.,57.,103.})
            {
                Box(Tray,V(-277.,1100.,Z),V(56.,32.,2.),Brass);
                Box(Tray,V(-277.,1100.,Z+.9),V(53.,29.,1.7),Glass);
            }
            for(int J=0;J<4;++J)
            {
                const V Base(-307.+J*19.,1099.,105.);
                const Ink Liquid=J==0?Petrol:J==1?Rose:J==2?Sage:Accent;
                const double Stop=21.+(J%3)*4.;
                Turn(Tray,Base,0.,Stop,7.,7.,Liquid,9);
                Turn(Tray,Base,Stop,Stop+4.,7.,3.,Liquid,9);
                Rod(Tray,Base+V(0,0,Stop+4.),Base+V(0,0,Stop+13.),3.,Brass);
                Box(Tray,Base+V(0,-6.7,13.),V(4.,.7,4.5),Cream);
            }
            for(int J=0;J<3;++J)
            {
                const V Base(-286.+J*23.,1100.,60.);
                Turn(Tray,Base,0.,21.,9.,7.,Cream,9);
                Turn(Tray,Base,21.,23.,7.,0.,Brass,9);
            }
        }
    };
