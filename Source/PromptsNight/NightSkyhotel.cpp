#include "NightStructure.h"
#include "NightLandscape.h"

// Grand Sunspire, Goldwind. The east approach faces local +X.
namespace ShoalArt
{
namespace SkyhotelArt
{
    using V=FVector;
    using Ink=Reef::FPaint;
    // Opt in only small, unlit fittings. Solid calls the base Box and
    // always draws at every distance. Keep broad faces, lamps, the main
    // signage, and the custom inlays even in the skyline view.
    struct Kit : FNightBuild
    {
        using FNightBuild::FNightBuild;
        bool Landmark=false;

        void Box(int Id,V Center,V Half,Ink Paint,FQuat R=FQuat::Identity)
        {
            const int Start=Art(Id).P.Num();
            FNightBuild::Box(Id,Center,Half,Paint,R);
            const double Width=Half.X+Half.Y+Half.Z-Half.GetMax()-Half.GetMin();
            if(Width<=8. && Half.GetMax()<=156. && Paint.Color.A<=0.f)Fine(Id,Start);
        }
        void Rod(int Id,V Start,V End,double Radius,Ink Paint,int Sides=8)
        {
            const int First=Art(Id).P.Num();
            FNightBuild::Rod(Id,Start,End,Radius,Paint,Sides);
            if(Radius<=8. && V::DistSquared(Start,End)<=FMath::Square(312.) && Paint.Color.A<=0.f)Fine(Id,First);
        }

        // Use for sub-pixel garnish made directly from the mesh API.
        // Only raw mesh calls belong inside so the ranges stay disjoint.
        template<class Draw>
        void Small(int Id,Draw Emit)
        {
            auto& M=Art(Id);
            const int Start=M.P.Num();
            Emit(M);
            Fine(Id,Start);
        }

    private:
        void Fine(int Id,int Start)
        {
            const int End=Art(Id).P.Num();
            if(Landmark || End<=Start)return;
#if !UE_BUILD_SHIPPING
            static const bool Original=FParse::Param(FCommandLine::Get(),TEXT("NightOriginalTrim"));
            if(Original)return;
#endif
            auto& Parts=Site.Architecture.FineDetail.FindOrAdd(Id);
            if(!Parts.IsEmpty() && Parts.Last().Y==Start)Parts.Last().Y=End;
            else Parts.Emplace(Start,End);
        }
    };

    // Palette: coral stone, saffron trim, jade ribs, brass.
    const Ink Coral(0xc4553f,.72f), CoralLight(0xe08060,.7f), Saffron(0xe3a438,.5f,.55f),
        Jade(0x2f8f6e,.45f,.1f), JadeDark(0x1d5c4b,.55f), Brass(0xd8b24a,.35f,.85f),
        Cream(0xf1e2c4,.75f), Teak(0x6b3a22,.7f), Glass(0x2a4d55,.2f,.3f),
        GlassLit(0xffd98a,.3f,.0f,.8f), Marble(0xd9d2c3,.5f), Velvet(0x8c1f3f,.85f),
        Slate(0x3b3a46,.8f), Linen(0xefe9dc,.9f), Water(0x3fb6c9,.15f,.05f),
        Leaf(0x3e8a3a,.85f), Soil(0x4a3324,.95f), Dark(0x241c26,.9f);

    constexpr double Step=380.;        // storey height
    constexpr double WallH=360.;       // wall height under slab
    constexpr double Slab=20.;         // slab thickness
    constexpr int Storeys=11;
    constexpr double DoorH=260., DoorW=220.;

#include "NightSkyPrint.inl"

    struct FHotel
    {
        Kit& K;
        explicit FHotel(Kit& In):K(In){}

        int GuestWall(double X,double Y,double Base,double Half,int Support,double N,bool Balcony)
        {
            const int Id=K.Panel(ENightPart::Masonry);
            K.RestOn(Id,Support);
            const double T=20.,H=WallH,Sill=91.,Top=318.,HW=175.;
            const double X0=X-Half,X1=X+Half,Z1=Base+H;
            const double PierW=Half-HW;
            // side piers (blocking)
            K.Solid(Id,V(X0+PierW*.5,Y,Base+H*.5),V(PierW*.5,T*.5,H*.5),Coral);
            K.Solid(Id,V(X1-PierW*.5,Y,Base+H*.5),V(PierW*.5,T*.5,H*.5),Coral);
            // under sill and above window (blocking)
            if(!Balcony)K.Solid(Id,V(X,Y,Base+Sill*.5),V(HW,T*.5,Sill*.5),Coral);
            K.Solid(Id,V(X,Y,(Base+Top+Z1)*.5),V(HW,T*.5,(Z1-Base-Top)*.5),Coral);
            // coral light face blocks, stepped in three bands
            const double Bands[4]={Base,Base+120.,Base+240.,Z1};
            for(int i=0;i<3;++i)
            {
                const double D=T+4.+i*4.,zc=(Bands[i]+Bands[i+1])*.5,hz=(Bands[i+1]-Bands[i])*.5;
                K.Box(Id,V(X0+PierW*.5,Y+N*D*.5,zc),V(PierW*.5-T*.25,D*.5,hz-6.),i%2?CoralLight:Coral);
                K.Box(Id,V(X1-PierW*.5,Y+N*D*.5,zc),V(PierW*.5-T*.25,D*.5,hz-6.),i%2?CoralLight:Coral);
            }
            // brass frame around window
            const double F=6.,Bottom=Balcony?0.:Sill;
            K.Box(Id,V(X-HW,Y,Base+(Bottom+Top)*.5),V(F,T+F,(Top-Bottom)*.5+F),Brass);
            K.Box(Id,V(X+HW,Y,Base+(Bottom+Top)*.5),V(F,T+F,(Top-Bottom)*.5+F),Brass);
            K.Box(Id,V(X,Y,Base+Top),V(HW+F,T+F,F),Brass);
            // stepped saffron sill + jade sill cap
            if(!Balcony)K.Box(Id,V(X,Y+N*(T*.5+6.),Base+Sill),V(HW+F,10.,6.),JadeDark);
            if(!Balcony)K.Box(Id,V(X,Y+N*(T*.5+3.),Base+Sill-8.),V(HW+14.,8.,6.),Saffron);
            if(!Balcony)K.Box(Id,V(X,Y+N*(T*.5+1.),Base+Sill-18.),V(HW+26.,6.,5.),Saffron);
            // stepped brass trim over window and at wall top
            K.Box(Id,V(X,Y+N*(T*.5+2.),Base+Top+12.),V(HW+10.,6.,5.),Brass);
            K.Box(Id,V(X,Y+N*(T*.5+4.),Base+Top+24.),V(HW+22.,8.,5.),Saffron);
            K.Box(Id,V(X,Y+N*(T*.5+2.),Z1-6.),V(Half,6.,5.),Saffron);
            K.Box(Id,V(X,Y+N*(T*.5+4.),Z1-16.),V(Half-12.,8.,5.),Brass);
            // art deco sunburst relief above window
            const V C(X,Y+N*(T+3.),Base+Top+28.);
            K.Rod(Id,C,C+V(0,N*4.,0),5.,Brass,6);
            for(int i=0;i<7;++i)
            {
                const double A=(-.5+i/6.)*2.6,r=34.+12.*(i%2);
                const double dx=FMath::Sin(A)*r,dz=FMath::Cos(A)*r;
                K.Rod(Id,C+V(0,N*2.,0),C+V(dx,N*2.,dz),2.5,i%2?Saffron:Brass,4);
            }
            // vertical jade ribs on piers
            K.Box(Id,V(X0+PierW*.5,Y+N*(T+2.),Base+H*.5),V(4.,3.,(H-40.)*.5),Jade);
            K.Box(Id,V(X1-PierW*.5,Y+N*(T+2.),Base+H*.5),V(4.,3.,(H-40.)*.5),Jade);
            return Id;
        }

        // One landing per level on each side. Keep the return flight over
        // the stair footprint, clear of the doors into the entrance halls.
        int StairWing(int Side,int Level,int Below,TArray<V>& Route)
        {
            const double Base=Level*Step,S=Side,Rise=Step*.5,Mid=Base+Rise;
            const double Out=S>0?0.:UE_DOUBLE_PI;
            const int Lift=K.Stairs(V(S*1710.,-185.,Base),Out,480.,Rise,290.,Cream,JadeDark);
            K.RestOn(Lift,Below);
            const int Turn=K.Panel(ENightPart::Floor);
            K.RestOn(Turn,Lift);
            K.Solid(Turn,V(S*2365.,0,Mid-10.),V(175,360,10),Marble);
            K.Box(Turn,V(S*2365.,0,Mid-24.),V(171,356,4),Saffron);
            const int Return=K.Stairs(V(S*2190.,185.,Mid),Out+UE_DOUBLE_PI,480.,Rise,290.,Cream,JadeDark);
            K.RestOn(Return,Turn);
            // The open balusters belong to the steps, so they come down
            // with the flight. A single tilted box catches the player.
            auto Rails=[&](int Id,V Foot,V End)
            {
                const V Rail=End-Foot;
                const FQuat Frame=Rail.Rotation().Quaternion();
                for(int Edge:{-1,1})
                {
                    const V A=Foot+V(0,Edge*141,0),B=End+V(0,Edge*141,0);
                    K.Block(Id,(A+B)*.5+V(0,0,42),V(Rail.Size()*.5-13.,4.,37.),Frame);
                    K.Rod(Id,A+V(0,0,88),B+V(0,0,88),5.,Brass,6);
                    K.Rod(Id,A+V(0,0,30),B+V(0,0,30),3.,Jade,4);
                    for(int I=0;I<=6;++I)
                    {
                        const V P=A+Rail*(I/6.);
                        K.Rod(Id,P,P+V(0,0,90),I==0||I==6?6.:3.,JadeDark,5);
                    }
                }
            };
            Rails(Lift,V(S*1710.,-185.,Base),V(S*2190.,-185.,Mid));
            Rails(Return,V(S*2190.,185.,Mid),V(S*1710.,185.,Base+Step));
            // Walk on the inside of the turns, keeping over two capsule
            // radii between a turning point and the end of each railing.
            for(const V& P:TArray<V>{{1605.,-151.,Base},{1710.,-151.,Base},{2190.,-151.,Mid},
                {2295.,-151.,Mid},{2295.,151.,Mid},{2190.,151.,Mid},{1710.,151.,Base+Step},
                {1605.,151.,Base+Step},{1605.,0.,Base+Step}})
                Route.Add(V(S*P.X,P.Y,P.Z));
            return Return;
        }

        // A pair of open-sided lantern towers carry the landings, with an
        // overlook at every turn. Supports can be shot out independently.
        int Lantern(int Side,int Level,int LandingSupport)
        {
            const double S=Side,H=Level*Step;
            const int Frame=K.Panel(ENightPart::Masonry);
            if(Level)K.RestOn(Frame,LandingSupport);
            for(int E:{-1,1})
            {
                K.Solid(Frame,V(S*2516,E*350,H+190),V(31,30,190),Coral);
                K.Box(Frame,V(S*2548,E*350,H+190),V(5,21,175),JadeDark);
                for(int Flute:{-1,0,1})
                    K.Box(Frame,V(S*2554,E*350+Flute*12,H+190),V(2,2,161),Brass);
                K.Box(Frame,V(S*2516,E*350,H+17),V(39,39,17),Jade);
                K.Box(Frame,V(S*2516,E*350,H+33),V(44,44,4),Saffron);
                K.Box(Frame,V(S*2516,E*350,H+365),V(40,40,15),Cream);
                K.Solid(Frame,V(S*2340,E*355,H+226),V(150,8,46),JadeDark);
                K.Box(Frame,V(S*2340,E*355,H+276),V(151,11,5),Brass);
            }
            K.Solid(Frame,V(S*2533,0,H+224),V(9,322,54),Jade);
            K.Box(Frame,V(S*2533,0,H+281),V(16,322,5),Brass);
            K.Box(Frame,V(S*2539,0,H+171),V(16,322,5),Saffron);
            for(int I=-3;I<=3;++I)
            {
                K.Box(Frame,V(S*2544,90*I,H+224),V(5,21,21),JadeDark,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
                K.Box(Frame,V(S*2549,90*I,H+224),V(3,13,13),I?Brass:GlassLit,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
            }
            return Frame;
        }

        // Furniture layouts are drawn in the room on the right, as
        // viewed from its door. Reflect the complete object into each
        // bay so cabinet fronts, handles and seats always face the aisle.
        struct Furnishings
        {
            Kit& K;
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
                const Ink Grout(0xada297,.78f),Sun(0xebba71,.9f),Wool(0xf8dab0,.84f),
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
                    for(double U:{-258.,-86.,86.,258.})
                    {
                        Tile(U,785.,.31,.74,473.,Grout);
                        for(int J=1;J<=5;++J)Tile(U,305.+160.*J,.54,5.7,5.7,Slate,true);
                    }
                    for(int J=1;J<=5;++J)
                        Tile(0.,305.+160.*J,.39,420.,.73,Grout);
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
                Rod(Floor,Light+V(0.,0.,282.),Light+V(0.,0.,360.),2.,Teak);
                Ball(Floor,Light+V(0,0,252.),V(36.,36.,38.),GlassLit,12);
                for(int J=-2;J<=2;++J)
                    K.Art(Floor).Hoop(K.At(Place(Light+V(0.,0.,252.+J*14.))),36.*FMath::Sqrt(1.-FMath::Square(J*14./38.)),1.7,Teak,16,4);
                Rod(Floor,Light+V(0.,0.,209.),Light+V(0.,0.,218.),9.,Brass);
                Rod(Floor,Light+V(0.,0.,186.),Light+V(0.,0.,209.),2.7,Petal);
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

            void Concierge(int Desk)const
            {
                const Ink Hide(0xad492c,.44f),Pine(0x12433c,.5f),Oak(0x9f502c,.63f);
                const V D(277,700,0);
                Block(Desk,D+V(0,0,57.),V(110.,35.,55.));
                Box(Desk,D+V(0,0,57.),V(108.,34.,55.),Teak);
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
                // Counter bell, blotter, reservations book and a fountain pen.
                const V Bell=D+V(-71,-12,119);
                Turn(Desk,Bell,0.,4.,16.,15.,Dark);
                Turn(Desk,Bell,4.,6.,15.,0.,Brass);
                Ball(Desk,Bell+V(0,0,6.),V(13.,13.,10.),Brass,14);
                Rod(Desk,Bell+V(0,0,14.),Bell+V(0,0,20.),1.7,Slate);
                Ball(Desk,Bell+V(0,0,20.),V(4.5,4.5,2.),Saffron,8);
                Box(Desk,D+V(18,0,120),V(43.,27.,1.),Hide);
                Box(Desk,D+V(12,0,122),V(30.,17.,1.),JadeDark);
                for(double End:{-1.,1.})
                {
                    Box(Desk,D+V(12.+14.*End,0,124.),V(13.5,16.,1.),Cream);
                    for(int I=0;I<5;++I)Box(Desk,D+V(12.+14.*End,10.-4.8*I,125.),V(10.-(I%2)*3.,.39,.22),Teak);
                }
                Rod(Desk,D+V(49.,-13.,122.),D+V(54.,5.,122.),1.1,Dark);
                Rod(Desk,D+V(54.,5.,122.),D+V(55.,9.,122.),1.1,Brass);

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

        void Furnish(int Level,int Side,int Index,int Floor,double X,double Base)
        {
            const int P=K.Panel(ENightPart::Prop);
            K.RestOn(P,Floor);
            const double S=Side,F=Base,M=Index%2?1.:-1.;      // M mirrors the layout per room
            auto B=[&](double x,double y,double z,double hx,double hy,double hz,Ink c){K.Box(P,V(X+x,S*y,F+z),V(hx,hy,hz),c);};
            auto D=[&](double x,double y,double z,double hx,double hy,double hz,Ink c){K.Solid(P,V(X+x,S*y,F+z),V(hx,hy,hz),c);};
            auto R=[&](double ax,double ay,double az,double bx,double by,double bz,double r,Ink c,int n=8){K.Rod(P,V(X+ax,S*ay,F+az),V(X+bx,S*by,F+bz),r,c,n);};
            const Ink Accent[6]={Velvet,Jade,JadeDark,Slate,Saffron,Coral};
            const Ink Cloth[6]={Linen,Cream,Linen,Marble,Linen,Cream};
            const int Ci=(Level+Index*2+(Side>0?1:0))%6;
            const Ink A=Accent[Ci],C=Cloth[Ci];
            const double bx=277.*M;
            const int Type=RoomType(Level,Side,Index);
            Furnishings{K,Floor,X,F,S,M,A,C}.Inlay(Type);
            switch(Type)
            {
            case 0:  // luxury bedroom suite
                Furnishings{K,Floor,X,F,S,M,A,C}.Bedroom(P);
                break;
            case 1:  // library
                Furnishings{K,Floor,X,F,S,M,A,C}.Library(P,Ci);
                break;
            case 2:  // luggage and concierge
                Furnishings{K,Floor,X,F,S,M,A,C}.Concierge(P);
                break;
            case 3:  // chef kitchen
                D(-305.*M,800.,45.,95.,390.,45.,Cream); B(-305.*M,800.,92.,100.,395.,4.,Marble); B(-305.*M,800.,84.,98.,395.,2.,Brass);
                B(-305.*M,560.,96.,35.,25.,1.,Glass); R(-335.*M,560.,96.,-335.*M,560.,130.,3.,Brass); R(-335.*M,560.,130.,-315.*M,560.,130.,3.,Brass);
                B(-305.*M,1000.,96.,45.,35.,2.,Slate); R(-330.*M,985.,98.,-330.*M,985.,102.,10.,Dark,8); R(-280.*M,1015.,98.,-280.*M,1015.,102.,10.,Dark,8);
                B(-305.*M,1000.,250.,60.,45.,6.,Brass); B(-305.*M,1000.,310.,30.,30.,50.,Slate);
                for(int i=0;i<3;++i) {R((-345.+i*40.)*M,1000.,244.,(-345.+i*40.)*M,1000.,230.,2.,Brass,4); R((-345.+i*40.)*M,1000.,230.,(-345.+i*40.)*M,1000.,216.,9.,Saffron,8);}
                D(bx,850.,45.,85.,120.,45.,Teak); B(bx,850.,92.,90.,125.,4.,Marble);
                B(bx-30.,830.,99.,30.,20.,3.,Teak); R(bx+40.,880.,97.,bx+40.,880.,112.,14.,Cream,10); R(bx+40.,880.,112.,bx+36.,884.,124.,6.,Leaf,6);
                R(bx,740.,300.,bx,960.,300.,3.,Brass); R(bx,740.,300.,bx,740.,360.,2.,Brass); R(bx,960.,300.,bx,960.,360.,2.,Brass);
                R(bx-30.,800.,270.,bx-30.,800.,296.,12.,Slate,10); R(bx+30.,900.,275.,bx+30.,900.,296.,10.,Slate,10);
                B(bx-45.,690.,66.,16.,16.,4.,Velvet); R(bx-45.,690.,0.,bx-45.,690.,62.,5.,Brass);
                B(bx+45.,690.,66.,16.,16.,4.,Velvet); R(bx+45.,690.,0.,bx+45.,690.,62.,5.,Brass);
                break;
            case 4:  // cafe corner
                D(-385.*M,800.,25.,15.,300.,25.,Teak); B(-395.*M,800.,72.,5.,300.,45.,Velvet);
                for(int t=0;t<2;++t)
                {
                    const double y=t?950.:650.;
                    R(-300.*M,y,100.,-300.*M,y,106.,35.,Marble,12); R(-300.*M,y,0.,-300.*M,y,100.,4.,Brass); R(-300.*M,y,0.,-300.*M,y,4.,20.,Slate,10);
                    R(-290.*M,y,106.,-290.*M,y,116.,5.,Cream,6); R(-290.*M,y,106.,-290.*M,y,108.,9.,Cream,8);
                    R(-310.*M,y,106.,-310.*M,y,120.,3.,GlassLit,6);
                    B(-215.*M,y,45.,18.,18.,3.,Teak); B(-200.*M,y,75.,3.,18.,28.,Teak); R(-215.*M,y-12.,0.,-215.*M,y-12.,42.,4.,Brass); R(-215.*M,y+12.,0.,-215.*M,y+12.,42.,4.,Brass);
                }
                D(bx,1100.,50.,110.,40.,50.,Teak); B(bx,1100.,102.,116.,44.,4.,Marble); R(bx-110.,1050.,22.,bx+110.,1050.,22.,4.,Brass);
                R(bx+60.,1100.,106.,bx+60.,1100.,112.,18.,Brass,12); R(bx+60.,1100.,112.,bx+60.,1100.,124.,8.,Cream,8);
                for(int i=0;i<3;++i) B(bx-70.+i*45.,1100.,240.,21.,42.,4.,i%2?C:A);
                R(bx-70.,1100.,244.,bx-70.,1100.,360.,2.,Brass); R(bx+20.,1100.,244.,bx+20.,1100.,360.,2.,Brass);
                break;
            case 5:  // music salon
                Furnishings{K,Floor,X,F,S,M,A,C}.Recital(P);
                break;
            case 6:  // tropical spa
                Furnishings{K,Floor,X,F,S,M,A,C}.Bath(P);
                break;
            default:  // art deco lounge and study
                Furnishings{K,Floor,X,F,S,M,A,C}.Study(P);
                break;
            }
            if(Type==6 || (Level%3==1 && Type!=3 && Type!=4))Furnishings{K,Floor,X,F,S,M,A,C}.Palm();
        }

        // The lift carpet and jambs share the house paint, but each
        // level has its own colour and every suite has a readable number.
        Ink Livery(int Level) const
        {
            static const Ink Hues[]={{0x8d183e},{0x115369},{0x674080},{0x0d735d},{0x9b3e23},{0x0d456c}};
            return Hues[Level%6];
        }

        void Runner(int Level,int Deck)
        {
            const double H=Level*Step;
            const Ink Weave=Livery(Level);
            K.Box(Deck,V(0,0,H+1.),V(1475,143,1.),Weave);
            for(int Dir:{-1,1})
            {
                K.Box(Deck,V(0,Dir*129,H+2.3),V(1475,2,.3),Saffron);
                K.Box(Deck,V(0,Dir*136,H+2.3),V(1475,1,.3),Cream);
            }
            for(int I=-3;I<=3;++I)
            {
                const V P(430*I,0,H);
                const FQuat Q(V::UpVector,UE_DOUBLE_PI*.25);
                K.Box(Deck,P+V(0,0,2.4),V(31,31,.35),Saffron,Q);
                K.Box(Deck,P+V(0,0,3.1),V(27,27,.35),Weave,Q);
                K.Box(Deck,P+V(0,0,3.7),V(9,9,.3),Cream,Q);
                if(Level && I%2==0)
                {
                    // Low-profile radial light, attached to the ceiling.
                    K.Rod(Deck,P-V(0,0,20),P-V(0,0,31),48,JadeDark,8);
                    K.Rod(Deck,P-V(0,0,31),P-V(0,0,35),40,Brass,8);
                    K.Rod(Deck,P-V(0,0,35),P-V(0,0,48),30,GlassLit,10);
                }
            }
        }

        void SuiteDoor(int Front,int Level,int Side,int Index,double X)
        {
            const double Base=Level*Step;
            const Ink Enamel=Livery(Level);
            auto B=[&](double U,double Y,double H,double W,double D,double R,Ink C)
            {
                K.Box(Front,V(X-U*Side,Y*Side,Base+H),V(W,D,R),C);
            };
            for(int E:{-1,1})
            {
                B(270*E,287,41,159,4,41,Enamel);
                B(270*E,283,83,159,4,3,Brass);
                B(270*E,282,10,159,3,10,Teak);
                B(119*E,285,130,11,8,130,Teak);
                B(115*E,276,130,2,2,127,Brass);
                B(392*E,284,180,12,7,180,Teak);
                B(392*E,275,180,4,3,156,Brass);
                B(166*E,281,192,12,8,36,JadeDark);
                B(166*E,271,195,8,4,23,GlassLit);
                B(166*E,268,195,1,2,24,Brass);
                // Follow the jamb through to the room side.
                B(270*E,311,37,159,3,37,Enamel);
                B(270*E,312,74,159,4,2.5,Brass);
                B(270*E,312,10,159,4,10,Teak);
                B(119*E,310,130,10,7,130,Teak);
                B(115*E,317,130,2,1.5,127,Brass);
            }
            B(0,311,263,139,7,8,Teak);
            B(0,311,351,430,6,8,Teak);
            B(0,284,337,430,8,18,Enamel);
            B(0,275,320,430,3,3,Saffron);
            B(0,282,263,139,7,8,Teak);
            B(0,278,298,83,6,29,Brass);
            B(0,270,298,79,4,25,JadeDark);
            // Seven short raised strokes survive the distance at which
            // the player has to choose a room. Local U faces the viewer.
            const int Number=(Level+1)*100+1+2*Index+int(Side>0);
            constexpr uint8 Strokes[]={63,6,91,79,102,109,125,7,127,111};
            int Scale=Number>=1000?1000:100;
            for(int D=0;Scale;++D,Scale/=10)
            {
                const int Mask=Strokes[(Number/Scale)%10];
                const double U=36.*(D-(Number>=1000?1.5:1.));
                if(Mask&1)B(U,265,314,9,1.8,2,GlassLit);
                if(Mask&2)B(U+10,265,306,2,1.8,7,GlassLit);
                if(Mask&4)B(U+10,265,290,2,1.8,7,GlassLit);
                if(Mask&8)B(U,265,282,9,1.8,2,GlassLit);
                if(Mask&16)B(U-10,265,290,2,1.8,7,GlassLit);
                if(Mask&32)B(U-10,265,306,2,1.8,7,GlassLit);
                if(Mask&64)B(U,265,298,9,1.8,2,GlassLit);
            }
        }

        // End panels carry a sunset mural. Its horizontal bands line up
        // with the porch, making both entrances easy to find on foot.
        void Sunset(int Part,int Level,int Direction,int Side,double X)
        {
            const double H=Level*Step;
            const Ink C=Livery(Level);
            const int U=Direction;
            const V Mid(X+U*14.,Side*814.,H+187.);
            auto B=[&](double D,double Y,double Z,double HX,double HY,double HZ,Ink Paint)
            {
                K.Box(Part,Mid+V(U*D,Y,Z),V(HX,HY,HZ),Paint);
            };
            for(int Sign:{-1,1})
            {
                B(1,405*Sign,-7,7,16,179,JadeDark);
                B(8,405*Sign,-6,3,6,161,Saffron);
                B(4,316*Sign,-3,6,39,126,C);
                B(12,316*Sign,-7,4,5,96,Brass);
                B(13,316*Sign,15,4,12,36,GlassLit);
            }
            B(0,0,0,7,226,130,Teak);
            B(8,0,0,4,218,122,Brass);
            B(13,0,0,3,211,115,JadeDark);
            const V Ctr=Mid+V(U*17.,0.,-27.);
            K.Rod(Part,Ctr,Ctr+V(U*5.,0.,0.),92,Level%2?Saffron:CoralLight,20);
            for(int I=-6;I<=6;++I)
            {
                const double A=.225*I;
                const V Ray(0,sin(A),cos(A));
                K.Rod(Part,Ctr+Ray*98.,Ctr+Ray*(I%2?117.:133.),3.,Brass,4);
            }
            B(21,0,-69,6,211,46,C);
            for(int I=0;I<4;++I)B(28,0,-39-I*18,2,117-I*24,3,Level?Saffron:GlassLit);
        }

        // One repeatable guest storey: slab, corridor walls with doors, partitions, exterior walls.
        static int RoomType(int Level,int Side,int Index)
        {
            return (Level*5+Index*2+(Side>0?1:0))%8;
        }

        // Finish each face of the partition for the room that sees it.
        // Even on a shared wall the picture, trim and wall have one owner.
        void SuiteWall(int Id,int Level,int Side,int Index,double X,int Facing)
        {
            const int Type=RoomType(Level,Side,Index);
            const double Base=Level*Step;
            const Ink Glaze=(Type==2 || Type==3 || Type==6)?JadeDark:(Type==5?Velvet:Teak);
            auto Band=[&](double Width,double Z,double Half,Ink Color)
            {
                K.Box(Id,V(X+Facing*(10.+Width*.45),Side*785.,Base+Z),V(Width*.55,474.,Half),Color);
            };
            Band(2.,37.,37.,Glaze);
            Band(5.,74.,2.5,Brass);
            Band(6.,351.,8.,Teak);
            auto& M=K.Art(Id);
            K.Small(Id,[&](auto& Mesh)
            {
                // Flat beading stops at the skirting. Keep these details
                // out of the room's collision and long distance silhouette.
                auto Seat=[&](double U,double H)
                {
                    return K.At(V(X+Facing*12.7,Side*785.+Facing*U,Base+H));
                };
                for(int I=-3;I<=3;++I)
                {
                    const double U=119.*I;
                    Mesh.Quad(Seat(U-1.25,6.),Seat(U+1.25,6.),Seat(U+1.25,70.),Seat(U-1.25,70.),Saffron);
                }
                Mesh.Quad(Seat(-474.,6.),Seat(474.,6.),Seat(474.,8.),Seat(-474.,8.),Brass);
            });

            const int Mirror=Index%2?1:-1;
            const int ArtWall=(Type==1 || Type==3 || Type==4 || Type==6)?Mirror:-Mirror;
            if(Facing!=-ArtWall)
            {
                // Ribbed opal wall lights over the furniture, clear of
                // the bookcase, the hanging pans and the spa screen.
                if(Type==6)return;
                const double Height=Base+(Type==1?289.:227.);
                for(double Station:{553.,997.})
                {
                    if(Type==3 && Station>700.)continue;
                    const V Post(X+Facing*12.,Side*Station,Height);
                    K.Box(Id,Post,V(3.,19.,37.),Teak);
                    K.Box(Id,Post+V(Facing*3.,0,0),V(1.5,16.,34.),Brass);
                    K.Box(Id,Post+V(Facing*4.,0,0),V(1.,13.,32.),Glaze);
                    for(int J=-1;J<=1;++J)
                    {
                        const double H=J==0?28.:19.;
                        const V Light=Post+V(Facing*6.,J*9.,0);
                        K.Rod(Id,Light-V(0,0,H),Light+V(0,0,H),4.2,GlassLit,6);
                        for(double End:{-1.,1.})
                            K.Box(Id,Light+V(0,0,H*End),V(5.,4.5,2.),Brass);
                    }
                }
                return;
            }
            if(Type==6)
            {
                BathPrint(K,Id,X,Side*996.,Base+205.,Facing,Level>=4);
                return;
            }
            static constexpr double Hangs[]={800.,560.,480.,525.,540.,900.,605.,850.};
            const double Y=Side*Hangs[Type],H=Base+(Type==1?236.:213.);
            const double HW=(Type==0 || Type==7)?81.:65.,HH=Type==0?51.:64.;
            const Ink Paper(0xffebba,.97f);
            auto Frame=[&](double Offset,double Half,double W,double Height,Ink Color)
            {
                K.Box(Id,V(X+Facing*(10.+Offset),Y,H),V(Half,W,Height),Color);
            };
            Frame(2.,2.6,HW+9.,HH+9.,Teak);
            Frame(4.5,1.2,HW+7.,HH+7.,Brass);
            Frame(5.65,.5,HW+4.,HH+4.,Paper);

            // Small travel prints. Vary the mountain silhouette, the
            // palette and the sun's position together for each suite.
            auto Inlay=[&](double U,double Z,double Layer)
            {
                return K.At(V(X+Facing*(17.+Layer*.43),Y+Facing*U*HW,H+Z*HH));
            };
            const Ink Sky[]={Ink(0xe95d47,.98f),Ink(0x4586a0,.98f),Ink(0x463264,.98f),Ink(0xea9c41,.98f)};
            const Ink Dusk[]={Ink(0x7e3445,.98f),Ink(0x20596b,.98f),Ink(0x763e70,.98f),Ink(0xaa5834,.98f)};
            const int Tune=(Level+Index+(Side>0?1:2))%4;
            M.Quad(Inlay(-1.,-1.,0.),Inlay(1.,-1.,0.),Inlay(1.,1.,0.),Inlay(-1.,1.,0.),Sky[Tune]);
            const FQuat Disc=K.Turn(FQuat(V::RightVector,Facing*UE_DOUBLE_PI*.5));
            M.Lathe(Inlay(Type%2?.37:-.33,.34,1.),0.,0.,HH*.39,0.,Paper,16,0.,2.*UE_DOUBLE_PI,Disc);
            for(int J=0;J<2;++J)
            {
                auto Ridge=[&](int I)
                {
                    return -.05-.35*J+.27*sin(I*1.84+Tune*1.66+J*2.)+.13*cos(I*3.1);
                };
                for(int I=0;I<8;++I)
                {
                    const double U=-1.+.25*I;
                    M.Quad(Inlay(U,-1.,2.+J),Inlay(U+.25,-1.,2.+J),
                        Inlay(U+.25,Ridge(I+1),2.+J),Inlay(U,Ridge(I),2.+J),J==0?Dusk[Tune]:JadeDark);
                }
            }
            for(int I=0;I<3;++I)
            {
                const double U=.68-.16*I,Z=-.71-.1*I;
                M.Quad(Inlay(-U,Z,4.),Inlay(U,Z,4.),Inlay(U,Z+.035,4.),Inlay(-U,Z+.035,4.),Saffron);
            }
        }

        // Gathered curtains mount to the window bay. The innermost
        // fold stops at 191 cm, outside the 175 cm opening and its trim.
        void HangDrapes(int Window,int Level,int Side,int Index,double X)
        {
            const double S=Side,Z=Level*Step;
            const Ink Brocade[]={Ink(0xa22d48,.96f),Ink(0x227064,.96f),Ink(0x26466c,.96f),
                Ink(0xbc4835,.96f),Ink(0x177276,.96f),Ink(0x742755,.96f)};
            const Ink Cloth=Brocade[(Level+Index*2+(Side>0?1:0))%6];
            // The backing covers a small air gap behind the rail.
            K.Box(Window,V(X,S*1246.,Z+339.),V(307.,17.,10.),Teak);
            K.Box(Window,V(X,S*1226.,Z+334.),V(312.,6.,6.),Brass);
            K.Box(Window,V(X,S*1225.,Z+344.),V(287.,7.,5.),Cloth);
            K.Box(Window,V(X,S*1217.,Z+339.),V(35.,3.,5.),JadeDark);
            K.Box(Window,V(X,S*1213.,Z+339.),V(8.,2.,8.),Brass,FQuat(V::RightVector,UE_DOUBLE_PI*.25));
            auto& M=K.Art(Window);
            for(int E:{-1,1})
            {
                constexpr int N=12;
                constexpr double Rise[]={13.,131.,205.,332.};
                constexpr double Width[]={104.,41.,82.,114.};
                constexpr double Start[]={204.,238.,216.,191.};
                for(int Face:{-1,1})for(int J=0;J<4;++J)
                {
                    for(int I=0;I<=N;++I)
                    {
                        const double T=I/double(N),Phase=T*6.*UE_DOUBLE_PI;
                        const double Fold=cos(Phase),D=J==1?4.:11.;
                        const V P=V(X+E*(Start[J]+T*Width[J]),S*(1233.-D*Fold),Z+Rise[J]+(J==0?3.*Fold:0.));
                        const V Normal=V(E*D*6.*UE_DOUBLE_PI*sin(Phase),-S*Width[J],0.).GetSafeNormal()*Face;
                        Ink Swatch=Cloth;
                        Swatch.Color*=float((.9+.21*Fold)*(J==1?.82:1.));
                        if(!I)Swatch.Color=FMath::Lerp(Swatch.Color,Cream.Color,.36f);
                        const int Here=M.P.Num();
                        M.Vertex(K.At(P),K.Heading.RotateVector(Normal),Swatch);
                        if(!I || !J)continue;
                        const int A=Here-N-2;
                        if(Face*S*E>0)
                        {
                            M.Tri(A,Here,A+1);
                            M.Tri(A,Here-1,Here);
                        }
                        else
                        {
                            M.Tri(A,A+1,Here);
                            M.Tri(A,Here,Here-1);
                        }
                    }
                }
                K.Box(Window,V(X+E*258.,S*1233.,Z+131.),V(24.,10.,5.),Brass);
                K.Rod(Window,V(X+E*244.,S*1221.,Z+133.),V(X+E*236.,S*1221.,Z+112.),2.,Saffron,5);
                K.Rod(Window,V(X+E*236.,S*1221.,Z+112.),V(X+E*236.,S*1221.,Z+99.),4.,Brass,6);
            }
        }

        void GuestFloor(int Level,int Deck,const TArray<V>& East,const TArray<V>& West,TArray<int>& Lintels)
        {
            const double Base=Level*Step,T=20.,W=860.;
            const int PerSide=Level<=7?3:2;
            // one floor slab per room on the deck (ground level is root)
            const double Yc=(300.+1280.)*.5,Yh=(1280.-300.)*.5;
            double Cs[3]{};
            TArray<int> Fl[2];
            for(int Side=-1;Side<=1;Side+=2)
            {
                const int Si=Side>0?0:1;
                for(int i=0;i<PerSide;++i)
                {
                    Cs[i]=(i-(PerSide-1)*.5)*W;
                    const int Rf=K.Panel(ENightPart::Floor);
                    if(Level>0) K.RestOn(Rf,Deck);
                    K.Solid(Rf,V(Cs[i],Side*Yc,Base-Slab*.5),V(W*.5,Yh,Slab*.5),Marble);
                    Fl[Si].Add(Rf);
                }
            }
            // At the first setback the untouched 4.3 m strips become
            // terraces. The upper facade steps in by half a guest bay.
            for(int Side:{-1,1})
                if(Level==7 || Level==Storeys-1)
                {
                    int Left=INDEX_NONE;
                    for(int e:{-1,1})
                    {
                        const int Si=Side>0?0:1;
                        const int Top=K.Panel(ENightPart::Roof);
                        if(e<0)Left=Top;
                        K.RestOn(Top,Fl[Si][e>0?PerSide-1:0]);
                        const double Radius=Level==7?215.:430.,X=Level==7?1075.:430.;
                        K.Solid(Top,V(e*X,Side*Yc,Base+Step-10.),V(Radius,Yh,10.),Marble);
                        K.Solid(Top,V(e*X,Side*1268,Base+Step+39.),V(Radius,12,39),JadeDark);
                        K.Box(Top,V(e*X,Side*1268,Base+Step+80.),V(Radius,15,4),Brass);
                        if(Level==Storeys-1)
                        {
                            K.Solid(Top,V(e*850,Side*Yc,Base+Step+39.),V(10,Yh-21,39),JadeDark);
                            K.Box(Top,V(e*850,Side*Yc,Base+Step+80.),V(14,Yh-22,4),Brass);
                            if(e>0)SkyClub(Left,Top,Base+Step,Side);
                        }
                    }
                }
            for(int Side=-1;Side<=1;Side+=2)
            {
                const int Si=Side>0?0:1;
                const double N=Side,YIn=Side*300.,YOut=Side*1270.;
                for(int i=0;i<PerSide;++i)
                {
                    const double X=Cs[i];
                    // corridor wall, one panel per door
                    const int Front=K.Panel(ENightPart::Masonry);
                    K.RestOn(Front,Fl[Si][i]);
                    Lintels.Add(Front);
                    SuiteDoor(Front,Level,Side,i,X);
                    {
                    const double J=(W*.5-DoorW*.5)*.5,Jx=DoorW*.5+J;
                    K.Solid(Front,V(X-Jx,YIn,Base+WallH*.5),V(J,T*.5,WallH*.5),Cream);
                    K.Solid(Front,V(X+Jx,YIn,Base+WallH*.5),V(J,T*.5,WallH*.5),Cream);
                    K.Solid(Front,V(X,YIn,Base+(DoorH+WallH)*.5),V(DoorW*.5,T*.5,(WallH-DoorH)*.5),Cream);
                    K.Box(Front,V(X,YIn-Side*(T*.5+1.),Base+DoorH),V(DoorW*.5+10.,2.,5.),Brass);
                    }
                    // shared partition on the -X side of this room, plus the far end wall
                    for(int e=0;e<=1;++e)
                    {
                        if(e==1&&i<PerSide-1) continue;
                        const int Part=K.Panel(ENightPart::Masonry);
                        K.RestOn(Part,Fl[Si][i]);
                        if(e==1 || i==0)Sunset(Part,Level,e?1:-1,Side,X+(e?1:-1)*W*.5);
                        const double WallX=X+(e?1:-1)*W*.5;
                        K.Solid(Part,V(WallX,Side*Yc,Base+WallH*.5),V(T*.5,Yh,WallH*.5),Cream);
                        SuiteWall(Part,Level,Side,i,WallX,e?-1:1);
                        if(!e && i>0)SuiteWall(Part,Level,Side,i-1,WallX,-1);
                    }
                    // exterior window wall
                    const int Window=GuestWall(X,YOut,Base,W*.5,Fl[Si][i],N,Level%2==1);
                    HangDrapes(Window,Level,Side,i,X);
                    Colonnade(Level,Side,i,X,Window,Fl[Si][i]);
                    K.Chest(V(X,Side*1020.,Base),-Side*UE_DOUBLE_PI*.5,Fl[Si][i]);
                    Furnish(Level,Side,i,Fl[Si][i],X,Base);
                    // Test each room from both entrances, independently.
                    for(auto* Path:{&East,&West})
                    {
                        TArray<V> P=*Path;
                        P.Add(V(X,0,Base));
                        P.Add(V(X,Side*884.,Base));
                        K.Walk(MoveTemp(P));
                    }
                }
            }
        }

        // Projecting side wings fold back to roof terraces at the two
        // setbacks. The pool court and reception are on opposite sides.
        void Veranda(int Side,int Level,int Deck)
        {
            const double H=Level*Step,S=Side;
            const double Start=Level<=8?1290.:860.;
            const double End=Level<=3?2690.:Level<=6?2130.:1710.;
            for(int Dir:{-1,1})
            {
                const double D=Dir;
                const int Floor=K.Panel(ENightPart::Floor);
                const double Left=(End+Start)*.5,Half=(End-Start)*.5;
                if(Level>0)K.RestOn(Floor,Deck);
                // Main strip meets the gallery. Behind the stairs a
                // narrower strip clears the edge of the landing turn.
                K.Solid(Floor,V(S*(Start+1710.)*.5,D*790,H-10),V((1710.-Start)*.5,490,10),Marble);
                if(End>1710.)
                    K.Solid(Floor,V(S*(End+1710.)*.5,D*835,H-10),V((End-1710.)*.5,445,10),Marble);
                K.Box(Floor,V(S*Left,D*1280,H-10),V(Half,10,8),Brass);
                K.Box(Floor,V(S*End,D*835,H-10),V(9,445,8),Jade);
                const int Rail=K.Panel(ENightPart::Masonry);
                K.RestOn(Rail,Floor);
                const double R=Level?86.:111.;
                K.Solid(Rail,V(S*Left,D*1269,H+R*.5),V(Half,11,R*.5),JadeDark);
                K.Box(Rail,V(S*Left,D*1269,H+R),V(Half+5,15,4),Brass);
                if(Level || Dir<0)
                {
                    K.Solid(Rail,V(S*(End-10),D*829,H+R*.5),V(10,430,R*.5),JadeDark);
                    K.Box(Rail,V(S*(End-10),D*829,H+R),V(14,432,4),Brass);
                }
                if(End>1710.)
                {
                    K.Solid(Rail,V(S*(End+1710.)*.5,D*399,H+43),V((End-1710.)*.5,9,43),JadeDark);
                    K.Box(Rail,V(S*(End+1710.)*.5,D*399,H+88),V((End-1710.)*.5,13,4),Brass);
                }
                // Paired fluted columns and a shade band follow each
                // step of the silhouette. Keep the doorway unobstructed.
                for(int I=0;I<2;++I)
                {
                    const double U=End-57.,Y=D*(I?1204.:453.);
                    const int Pillar=K.Panel(ENightPart::Masonry);
                    K.RestOn(Pillar,Floor);
                    const double Top=Level==3||Level==6||Level==10?144.:360.;
                    K.Solid(Pillar,V(S*U,Y,H+Top*.5),V(26,26,Top*.5),CoralLight);
                    for(int E:{-1,1})
                    {
                        K.Box(Pillar,V(S*(U+27),Y+E*15,H+Top*.5),V(3,3,Top*.46),Saffron);
                        K.Box(Pillar,V(S*(U+E*15),Y+D*27,H+Top*.5),V(3,3,Top*.46),Saffron);
                    }
                    K.Box(Pillar,V(S*U,Y,H+12),V(35,35,12),Jade);
                    K.Box(Pillar,V(S*U,Y,H+Top-16),V(34,34,12),JadeDark);
                    K.Box(Pillar,V(S*U,Y,H+Top-4),V(41,41,4),Brass);
                    if(Top<180.)K.Rod(Pillar,V(S*U,Y,H+Top),V(S*U,Y,H+Top+54),18,GlassLit,8);
                    else if(!I)
                    {
                        K.Box(Pillar,V(S*(U+23),D*832,H+345),V(32,420,15),Coral);
                        K.Box(Pillar,V(S*(U+48),D*832,H+327),V(10,420,4),Saffron);
                        K.Box(Pillar,V(S*Left,D*1248,H+345),V(Half,32,15),Coral);
                        K.Box(Pillar,V(S*Left,D*1276,H+328),V(Half,10,4),Saffron);
                    }
                }
                if(!Level && Dir>0)Portico(Side,Floor);
                else if(Level==3 || Level==6)
                    Setback(Side,Dir,Level,H,Level==3?2130.:1710.,End,Floor);
                else if(End-Start>610.)
                {
                    const int Bed=K.Panel(ENightPart::Prop);
                    K.RestOn(Bed,Floor);
                    const V P(S*Left,D*1090,H);
                    K.Solid(Bed,P+V(0,0,32),V(Half*.52,76,32),Level%2?Coral:Teak);
                    K.Box(Bed,P+V(0,0,65),V(Half*.52+7,83,5),Cream);
                    K.Box(Bed,P+V(0,0,72),V(Half*.52-10,66,3),Level?Soil:Water);
                    for(int I=-2;I<=2;++I)
                    {
                        V Spot=P+V(I*.20*Half,0,72);
                        K.Rod(Bed,Spot,Spot+V(0,0,39),Level?9.:4.,Level?Jade:Brass,5);
                        for(int T=0;T<5;++T)
                        {
                            const double Az=1.25664*T+I;
                            const V A=Spot+V(0,0,33);
                            K.Rod(Bed,A,A+V(41*cos(Az),41*sin(Az),T*9+14),Level?9.:3.,Level?(T%2?Leaf:Jade):Water,5);
                        }
                    }
                }
            }
        }

        // Fold the leaf along a bright vein. The edge and spine follow
        // separate arcs so a frond catches light even seen from below.
        void Fronds(int Id,V Centre,double Radius,double Rise,double Curl,int Count,double Seed)
        {
            auto& M=K.Art(Id);
            const V C=K.At(Centre);
            const Ink Fern(0x136342,.78f),Spring(0x94c63e,.62f),Lagoon(0x198260,.7f);
            for(int J=0;J<Count;++J)
            {
                const double A=Seed+J*2.39996;
                const double Age=(J+.5)/Count;
                const V Out=K.Heading.RotateVector(V(cos(A),sin(A),0.));
                const V Side(-Out.Y,Out.X,0.);
                const double Extent=Radius*(.46+.56*Age+.06*cos(7.*A));
                const double Tip=Rise*(1.-Age)-Curl*Age,Arch=.36*Radius;
                const V Bend=Side*(.11*Radius*sin(A*2.));
                const int N=Radius>60.?7:4;
                for(int Lobe:{-1,1})for(int Face:{-1,1})
                {
                    for(int I=0;I<=N;++I)
                    {
                        const double T=I/double(N),Phase=UE_DOUBLE_PI*T;
                        const double Width=(.045+sin(.13+Phase*.958))*(Radius*.172);
                        const V Mid=C+Out*(T*Extent)+Bend*(T*T)+V(0,0,T*Tip+Arch*sin(Phase));
                        const V Along=Out*Extent+Bend*(2.*T)+V(0,0,Tip+Arch*UE_DOUBLE_PI*cos(Phase));
                        const V Cross=Side*Lobe+(.23+.15*T)*(Out*(1.-T)-V(0,0,T));
                        const V Normal=(Along^Cross).GetSafeNormal()*(Lobe*Face);
                        Ink Rim=J%3?Leaf:Lagoon,Spine=Rim;
                        Rim.Color=FMath::Lerp(Fern.Color,Rim.Color,float(.2+.8*T));
                        Spine.Color=FMath::Lerp(Rim.Color,Spring.Color,float(.18+.57*T-.1*Age));
                        if(Face<0){Rim.Color*=.77f;Spine.Color*=.68f;}
                        const int First=M.P.Num();
                        M.Vertex(Mid,Normal,Spine);
                        M.Vertex(Mid+Cross*Width,Normal,Rim);
                        if(!I)continue;
                        if(Lobe*Face>0)
                        {
                            M.Tri(First-2,First+1,First);
                            M.Tri(First-2,First-1,First+1);
                        }
                        else
                        {
                            M.Tri(First-2,First,First+1);
                            M.Tri(First-2,First+1,First-1);
                        }
                    }
                }
            }
        }

        void Jardiniere(int Id,V Centre,double Radius,double Pot,Ink Glaze,Ink Flower,bool Tall)
        {
            K.Block(Id,Centre+V(0,0,Pot*.5),V(Radius*.85,Radius*.85,Pot*.5));
            const V Root=K.At(Centre);
            auto& M=K.Art(Id);
            M.Drum(Root+V(0,0,4.),Radius*.75,8.,JadeDark,12);
            M.Lathe(Root,6.,Pot,Radius*.62,Radius,Glaze,12);
            M.Drum(Root+V(0,0,Pot-3.),Radius+2.,6.,Brass,12);
            M.Drum(Root+V(0,0,Pot+1.),Radius,5.,Glaze,12);
            M.Drum(Root+V(0,0,Pot+4.),Radius-6.,2.,Soil,12);
            const V Plant=Centre+V(0,0,Pot+3.);
            const double Seed=Centre.X*.031+Centre.Y*.019;
            if(Tall)
            {
                const V Tip=Plant+V(9.*sin(Seed),-6.,121.);
                M.Rod(K.At(Plant),K.At(Tip),6.,Teak,8);
                M.Lathe(K.At(Tip),-14.,2.,9.,16.,Leaf,9);
                Fronds(Id,Tip,83.,59.,42.,12,Seed);
                Fronds(Id,Plant,33.,29.,5.,7,-Seed);
            }
            else
            {
                Fronds(Id,Plant,Radius+14.,54.,9.,11,Seed);
                K.Small(Id,[&](auto& Mesh)
                {
                    for(int I=0;I<5;++I)
                    {
                        const double A=Seed+I*2.39996;
                        const V Tip=K.At(Plant+V(21.*cos(A),21.*sin(A),46.+12.*sin(3.*A)));
                        Mesh.Rod(K.At(Plant),Tip,1.5,Leaf,4);
                        Mesh.Lathe(Tip,-3.,6.,3.,10.,Flower,7);
                        Mesh.Drum(Tip+V(0,0,6.),9.8,2.,Flower,7);
                        Mesh.Globe(Tip+V(0,0,8.),V(5.,5.,4.),Saffron,6);
                    }
                });
            }
        }

        // Levels 3 and 6: the two great setbacks become open-air lounges.
        // A striped deco canopy on slim posts covers the outer corner, a
        // deep runner marks the clear route past the stair, and each corner
        // gets its own seating group. Open is the slab lip overhead, End the
        // terrace edge. u runs outward, v toward the back rail.
        void Setback(int Side,int Dir,int Level,double H,double Open,double End,int Floor)
        {
            const double S=Side,D=Dir;
            const int Motif=((Side>0?0:1)+(Dir>0?0:2)+(Level==6?1:0))%4;
            int Lounge=K.Panel(ENightPart::Prop);K.RestOn(Lounge,Floor);
            const int Alcove=K.Panel(ENightPart::Prop);K.RestOn(Alcove,Floor);
            const int Shade=K.Panel(ENightPart::Masonry);K.RestOn(Shade,Floor);
            static constexpr double Cs[4]={1.,0.,-1.,0.},Sn[4]={0.,1.,0.,-1.};
            const Ink Acc[4]={Coral,JadeDark,Saffron,Coral},Cloth[4]={Cream,Velvet,Saffron,Velvet};
            const Ink Frame=Motif==1?JadeDark:Coral;
            const Ink RugColor((Motif==1?Coral:JadeDark).Color,.97f),Felt(Velvet.Color,.97f);
            // Quarter turns a piece about its foot after shifting it by
            // Du,Dv. Heavy pieces block. Flat lays a 2 cm floor inlay.
            auto Piece=[&](int Id,double u,double v,double Z,double Hu,double Hv,double Hz,Ink Coat,int Quarter,double Du,double Dv,bool Heavy)
            {
                const V At(S*(u+Du*Cs[Quarter]-Dv*Sn[Quarter]),D*(v+Du*Sn[Quarter]+Dv*Cs[Quarter]),H+Z);
                const FQuat Turn(V::UpVector,(S*D>0?1.:-1.)*UE_DOUBLE_PI*.5*Quarter);
                if(Heavy)K.Solid(Id,At,V(Hu,Hv,Hz),Coat,Turn);
                else K.Box(Id,At,V(Hu,Hv,Hz),Coat,Turn);
            };
            auto Flat=[&](double u,double v,double Z,double Hu,double Hv,Ink Coat,int Bias=0)
            {K.Box(Floor,V(S*u,D*v,H+Z+.5),V(Hu,Hv,1.),Coat,FQuat(V::UpVector,S*D*UE_DOUBLE_PI*.25*Bias));};
            auto Settee=[&](double u,double v,double Length,int Quarter)
            {
                Piece(Lounge,u,v,20.,26.,Length*.5,20.,Teak,Quarter,0.,0.,true);
                Piece(Lounge,u,v,23.,27.,Length*.5+1.,3.,Brass,Quarter,0.,0.,false);
                Piece(Lounge,u,v,48.,5.,Length*.5,28.,Frame,Quarter,-26.,0.,true);
                Piece(Lounge,u,v,77.,6.,Length*.5,2.,Brass,Quarter,-26.,0.,false);
                for(int E:{-1,1})
                {
                    Piece(Lounge,u,v,31.,27.,4.,26.,Frame,Quarter,0.,E*(Length*.5-4.),false);
                    Piece(Lounge,u,v,58.,28.,5.,2.,Brass,Quarter,0.,E*(Length*.5-4.),false);
                }
                const FQuat Turn(V::UpVector,(S*D>0?1.:-1.)*UE_DOUBLE_PI*.5*Quarter);
                const int Seats=FMath::Clamp(int(Length/58.),1,4);
                const double Space=(Length-16.)/Seats;
                auto& M=K.Art(Lounge);
                for(int J=0;J<Seats;++J)
                {
                    const double Offset=(J-(Seats-1)*.5)*Space;
                    auto At=[&](double Du,double Z)
                    {
                        return K.At(V(S*(u+Du*Cs[Quarter]-Offset*Sn[Quarter]),
                                  D*(v+Du*Sn[Quarter]+Offset*Cs[Quarter]),H+Z));
                    };
                    Piece(Lounge,u,v,43.,22.,Space*.5-.45,3.5,Cloth[Motif],Quarter,2.,Offset,false);
                    M.Globe(At(2.,45.),V(24.,Space*.55,5.),Cloth[Motif],8,K.Turn(Turn));
                    M.Globe(At(-19.,59.),V(9.,Space*.57,18.),Cloth[Motif],8,K.Turn(Turn));
                    if(Seats>=3 && (J==0 || J==Seats-1))
                    {
                        M.Globe(At(-9.,57.),V(8.,15.,13.),J==0?Velvet:Jade,8,K.Turn(Turn));
                        M.Drum(At(-1.,57.),2.,2.,Brass,6,K.Turn(Turn*FQuat(V::RightVector,UE_DOUBLE_PI*.5)));
                    }
                }
            };
            auto Chair=[&](double u,double v,int Quarter){Settee(u,v,61.,Quarter);};
            auto Stool=[&](double u,double v)
            {
                K.Block(Lounge,V(S*u,D*v,H+26.),V(17.,17.,26.));
                K.Rod(Lounge,V(S*u,D*v,H),V(S*u,D*v,H+46.),5.,Brass,5);
                const V At=K.At(V(S*u,D*v,H));
                auto& M=K.Art(Lounge);
                M.Drum(At+V(0,0,3.),16.,6.,Teak,10);
                M.Drum(At+V(0,0,45.),18.,4.,Brass,10);
                M.Globe(At+V(0,0,49.),V(18.,18.,5.),Felt,14);
            };
            auto Pouf=[&](double u,double v)
            {
                K.Block(Lounge,V(S*u,D*v,H+21.),V(17.,17.,21.));
                const V At=K.At(V(S*u,D*v,H));
                auto& M=K.Art(Lounge);
                const Ink Fabric=Motif%2?Saffron:Velvet;
                M.Drum(At+V(0,0,18.),18.,36.,Fabric,10);
                M.Drum(At+V(0,0,35.),19.,3.,Brass,10);
                M.Globe(At+V(0,0,37.),V(19.,19.,7.),Fabric,10);
            };
            // Two cups, a pot with a spout, and a gilded tray. Surface
            // coordinates start on top of the table rather than its pivot.
            auto Tea=[&](double u,double v,double Top)
            {
                const V C=K.At(V(S*u,D*v,H+Top));
                K.Small(Lounge,[&](auto& M)
                {
                    const V Up=V::UpVector;
                    M.Drum(C+Up,27.,2.,Brass,10);
                    M.Drum(C+Up*2.,25.,1.6,JadeDark,10);
                    const V Pot=C+K.Heading.RotateVector(V(S*7.,0.,3.));
                    M.Globe(Pot+Up*9.,V(10.,10.,9.),Linen,10);
                    M.Drum(Pot+Up*16.,7.,3.,Jade,10);
                    M.Globe(Pot+Up*19.,V(2.5,2.5,2.5),Brass,6);
                    const V Across=K.Heading.RotateVector(V(0,D,0));
                    M.Rod(Pot+Across*5.+Up*6.,Pot+Across*18.+Up*16.,3.,Linen,7);
                    M.Hoop(Pot-Across*10.+Up*9.,5.5,1.6,Brass,8,4,
                        K.Turn(FQuat(V::RightVector,UE_DOUBLE_PI*.5)));
                    for(int E:{-1,1})
                    {
                        const V Cup=C+K.Heading.RotateVector(V(-S*10.,D*E*12.,3.));
                        M.Drum(Cup,8.,1.7,Cream,9);
                        M.Lathe(Cup,1.,9.,3.8,6.,Linen,9);
                        M.Drum(Cup+Up*8.,5.85,1.,Teak,9);
                        M.Lathe(Cup,8.5,9.,6.,5.,Brass,9);
                    }
                });
            };
            auto Table=[&](double u,double v,double Radius)
            {
                K.Block(Lounge,V(S*u,D*v,H+74.),V(Radius,Radius,5.));
                K.Rod(Lounge,V(S*u,D*v,H),V(S*u,D*v,H+5.),16.,JadeDark,6);
                K.Rod(Lounge,V(S*u,D*v,H),V(S*u,D*v,H+70.),5.,Brass,5);
                K.Rod(Lounge,V(S*u,D*v,H+70.),V(S*u,D*v,H+78.),Radius,Teak,12);
                Tea(u,v,78.);
            };
            auto LowTable=[&](double u,double v,double Half)
            {
                Piece(Lounge,u,v,16.,Half,Half,16.,JadeDark,0,0.,0.,true);
                Piece(Lounge,u,v,35.,Half+3.,Half+3.,3.,Brass,0,0.,0.,false);
            };
            auto CardTable=[&](double u,double v)
            {
                K.Solid(Lounge,V(S*u,D*v,H+72.),V(36.,36.,4.),Teak);
                Piece(Lounge,u,v,78.,33.,33.,2.,Felt,0,0.,0.,false);
                K.Small(Lounge,[&](auto& M)
                {
                    // Four hands around a velvet games table. Offset
                    // their edges and top cards to avoid co-planar faces.
                    const V C=K.At(V(S*u,D*v,H+80.));
                    for(int I=0;I<4;++I)
                    {
                        const FQuat R=K.Turn(FQuat(V::UpVector,UE_DOUBLE_PI*.5*I));
                        for(int J=0;J<3;++J)
                        {
                            const V At=C+R.RotateVector(V((J-1)*6.,24.+(J%2),.4+.47*J));
                            const FQuat Fan=R*FQuat(V::UpVector,(J-1)*.17);
                            M.Box(At,V(4.,5.8,.22),Linen,Fan);
                            M.Box(At+Fan.RotateVector(V(-2.2,3.,.27)),V(.85,1.,.12),
                                (J+I)%2?JadeDark:Velvet,Fan*FQuat(V::UpVector,UE_DOUBLE_PI*.25));
                        }
                        for(int J=0;J<2;++J)
                        {
                            const double T=1.+(I+J*2)%3;
                            const V At=C+R.RotateVector(V(12.,4.-J*7.,T));
                            M.Drum(At,3.,2.*T,(I+J)%2?Coral:Jade,8);
                            M.Drum(At+V(0,0,T),2.,.4,Cream,8);
                        }
                    }
                    M.Box(C+V(0,0,1.5),V(4.,5.8,1.5),Cream,K.Heading);
                    M.Box(C+V(0,0,3.1),V(3.5,5.,.24),Jade,K.Heading);
                });

                for(int E:{-1,1})for(int G:{-1,1})
                    K.Rod(Lounge,V(S*(u+E*28.),D*(v+G*28.),H),V(S*(u+E*28.),D*(v+G*28.),H+68.),4.,Brass,4);
            };
            auto Console=[&](double v,double Length)
            {
                Piece(Lounge,1334.,v,40.,24.,Length*.5,40.,Teak,0,0.,0.,true);
                Piece(Lounge,1334.,v,84.,28.,Length*.5+4.,4.,Cream,0,0.,0.,false);
                Piece(Lounge,1359.,v,44.,2.,Length*.5-16.,28.,Coral,0,0.,0.,false);
            };
            auto Potted=[&](double u,double v,double Half,double Pot,Ink Coat,Ink Bloom,bool Tall)
            {
                const int Planter=K.Panel(ENightPart::Prop);
                K.RestOn(Planter,Floor);
                Jardiniere(Planter,V(S*u,D*v,H),Half,Pot,Coat,Bloom,Tall);
            };
            auto Hedge=[&](double u,double v,double Half,double Pot,Ink Coat,Ink Bloom)
            {
                Potted(u,v,Half,Pot,Coat,Bloom,false);
            };
            auto Palm=[&](double u,double v,double Half,double Pot,Ink Coat)
            {
                Potted(u,v,Half,Pot,Coat,Saffron,true);
            };
            // Canopy: five boards run outward, cream alternating with the
            // corner colour, under a jade crown and brass crest.
            const double X0=Open+50.,X1=End-45.,V0=700.,V1=1245.,Pitch=(V1-V0)*.2;
            const double Mid=(X0+X1)*.5,Reach=(X1-X0)*.5,Vm=(V0+V1)*.5;
            // Match each step of the roof. Gliders can land here and
            // bullets stop on the same surfaces from either side.
            K.Block(Shade,V(S*Mid,D*Vm,H+260.),V(Reach,(V1-V0)*.5,8.));
            K.Block(Shade,V(S*Mid,D*Vm,H+276.),V(Reach-45.,(V1-V0)*.5-55.,8.));
            K.Block(Shade,V(S*Mid,D*Vm,H+290.),V(Reach-95.,(V1-V0)*.5-105.,6.));
            const bool Lead=Motif==3;
            for(int I=0;I<5;++I)
            {
                const double v=V0+Pitch*(I+.5);
                K.Box(Shade,V(S*Mid,D*v,H+260.),V(Reach,Pitch*.5,8.),(I%2==0)==Lead?Acc[Motif]:Cream);
                if(!(I%2))
                {
                    const V Light=K.At(V(S*Mid,D*v,H+239.));
                    auto& M=K.Art(Shade);
                    M.Drum(Light+V(0,0,10.),19.,8.,JadeDark,10);
                    M.Drum(Light+V(0,0,6.),21.,3.,Brass,10);
                    M.Globe(Light+V(0,0,5.),V(16.,16.,12.),GlassLit,10);
                    M.Drum(Light-V(0,0,6.),7.,3.,Brass,8);
                }
            }
            K.Box(Shade,V(S*Mid,D*Vm,H+276.),V(Reach-45.,(V1-V0)*.5-55.,8.),JadeDark);
            K.Box(Shade,V(S*Mid,D*Vm,H+290.),V(Reach-95.,(V1-V0)*.5-105.,6.),Brass);
            for(int U:{0,1})
            {
                K.Box(Shade,V(S*(U?X1-2.:X0+2.),D*Vm,H+260.),V(3.,(V1-V0)*.5+2.,6.),Brass);
                for(int E:{-1,1})
                {
                    const double u=U?X1-45.:X0+45.,v=915.+E*175.;
                    K.Solid(Shade,V(S*u,D*v,H+126.),V(11.,11.,126.),Coral);
                    K.Box(Shade,V(S*u,D*v,H+8.),V(17.,17.,8.),Jade);
                    K.Box(Shade,V(S*u,D*v,H+247.),V(15.,15.,5.),Brass);
                    for(int F:{-1,1})K.Box(Shade,V(S*(u+F*12.),D*v,H+126.),V(2.,2.,110.),Saffron);
                    K.Rod(Shade,V(S*u,D*v,H+196.),V(S*(U?u-60.:u+60.),D*v,H+252.),4.,Brass,4);
                }
            }
            // Folded striped valance on the two exposed sides. The hem
            // dips to 2.21 m, clear of the player. The soft fabric never
            // adds invisible bullet blockers below the hard roof edge.
            auto Valance=[&](V Corner,V Along,V Out,double Span)
            {
                auto& M=K.Art(Shade);
                auto Rib=[&](int Bay,int StepIndex,double Height)
                {
                    const double T=StepIndex/6.,Belly=sin(UE_DOUBLE_PI*T);
                    return K.At(Corner+Along*(Span*(Bay+T)/5.)+
                        Out*((3.+6.*Belly)*(1.-Height))+V(0.,0.,H+FMath::Lerp(236.-15.*Belly,258.,Height)));
                };
                auto Sew=[&](V A,V B,V C,V E,Ink Swatch)
                {
                    M.Quad(A,B,C,E,Swatch);
                    M.Quad(A,E,C,B,Swatch);
                };
                for(int J=0;J<5;++J)for(int I=0;I<6;++I)
                {
                    const V A=Rib(J,I,0.),B=Rib(J,I+1,0.),Lip(0.,0.,3.);
                    Sew(A+Lip,B+Lip,Rib(J,I+1,1.),Rib(J,I,1.),J%2?Cream:Acc[Motif]);
                    Sew(A,B,B+Lip,A+Lip,Brass);
                }
                K.Box(Shade,Corner+Along*(Span*.5)+V(0.,0.,H+260.)+Out,
                    Along.GetAbs()*(Span*.5+1.)+Out.GetAbs()*3.+V(0.,0.,4.),Brass);
            };
            const V Start(S*X1,D*V0,0.);
            Valance(Start,V(-S,0.,0.),V(0.,-D,0.),Reach*2.);
            Valance(Start,V(0.,D,0.),V(S,0.,0.),V1-V0);
            // Runner along the clear route, brass threshold under the slab
            // lip, a rug under the canopy and a motif on the open deck.
            const double R0=1310.,R1=End-100.,Rc=(R0+R1)*.5,Rh=(R1-R0)*.5;
            Flat(Rc,554.,1.,Rh,85.,RugColor);
            for(int E:{-1,1})Flat(Rc,554.+E*87.,2.,Rh,2.,Brass);
            Flat(Open-8.,824.,2.,4.,425.,Brass);
            Flat(Mid,972.,1.,Reach-20.,240.,RugColor);
            Flat(Mid,972.,2.,Reach-50.,190.,Cream);
            const double Oc=(Open+End)*.5;
            if(Motif==0)
            {
                // sunrise: brass hub and eight rays
                Flat(Oc,554.,3.,28.,28.,Brass);
                for(int I=0;I<4;++I)
                {
                    Flat(Oc+80.*Cs[I],554.+80.*Sn[I],2.,52.,8.,I%2?Jade:Acc[Motif]);
                    const double dx=Cs[I]+Cs[(I+1)%4],dy=Sn[I]+Sn[(I+1)%4];
                    Flat(Oc+57.*dx,554.+57.*dy,2.,52.,8.,I%2?Acc[Motif]:Jade,1);
                }
            }
            else if(Motif==1)
                // chevrons point outward
                for(int C=0;C<2;++C)for(int E:{-1,1})
                    Flat(Oc+30.-C*70.,554.+E*26.,2.,37.,7.,C?Jade:JadeDark,-E);
            else if(Motif==2)
            {
                // nested rugs
                Flat(Oc,554.,2.,150.,120.,Cream);
                Flat(Oc,554.,3.,110.,80.,Saffron);
                Flat(Oc,554.,4.,30.,24.,Brass);
            }
            else
            {
                // diamonds
                Flat(Oc,554.,2.,100.,100.,Cream,1);
                Flat(Oc,554.,3.,62.,62.,Coral,1);
                Flat(Oc,554.,4.,22.,22.,Brass,1);
            }
            // Brass compass rose on the indoor marble, with alternating
            // kites cut into the dark glaze. It belongs to the slab.
            const double CentreU=Level==3?1615.:1500.;
            const V Rose=K.At(V(S*CentreU,D*793.,H));
            auto& Tile=K.Art(Floor);
            Tile.Lathe(Rose,1.,1.,126.,119.,Brass,32);
            Tile.Lathe(Rose,1.,1.,119.,0.,RugColor,32);
            Tile.Lathe(Rose,1.8,1.8,106.,102.,Cream,32);
            Tile.Lathe(Rose,1.8,1.8,29.,0.,Saffron,16);
            for(int J=0;J<16;++J)
            {
                const double A=(J+Motif*.5)*UE_DOUBLE_PI/8.;
                auto Petal=[&](double Offset,double Length)
                {
                    return Rose+K.Heading.RotateVector(V(Length*cos(A+Offset),Length*sin(A+Offset),2.2));
                };
                Tile.Quad(Petal(0.,32.),Petal(-.17,53.),Petal(0.,J%2?70.:96.),Petal(.17,53.),
                    J%2?Jade:(Motif%2?Saffron:CoralLight));
            }
            // Seating. The lounge sits under the canopy, past the 290 cm
            // route; the loggia pieces keep clear of the end wall mural.
            const double Lx=X0+72.;
            switch(Motif)
            {
            case 0: // sun parlor: settee to the view, cafe table, poufs
                Settee(Lx,955.,Level==3?220.:160.,0);
                Table(Lx+128.,955.,38.);
                Pouf(Lx+128.,877.);Pouf(Lx+128.,1033.);
                Lounge=Alcove;
                Console(1150.,180.);
                Tea(1334.,1150.,88.);
                Palm(1440.,1170.,42.,46.,Coral);
                break;
            case 1: // tea corner: two chairs across a low table
                Chair(Lx+30.,870.,1);Chair(Lx+30.,1040.,3);
                LowTable(Lx+30.,955.,40.);
                Hedge(X1-100.,1180.,36.,40.,Jade,Saffron);
                Tea(Lx+30.,955.,38.);
                Lounge=Alcove;
                Table(1500.,980.,36.);
                Stool(1500.,892.);Stool(1500.,1068.);Stool(1586.,980.);
                Hedge(1400.,1180.,40.,40.,Coral,Velvet);
                break;
            case 2: // palm court: U banquette round a low table
                Settee(Lx,955.,220.,0);
                Settee(Lx+76.,875.,90.,1);Settee(Lx+76.,1035.,90.,3);
                LowTable(Lx+86.,955.,33.);
                Pouf(Lx+158.,914.);Pouf(Lx+158.,996.);
                Lounge=Alcove;
                Settee(Level==3?1600.:1500.,1200.,300.,3);
                Palm(1450.,1050.,40.,46.,Teak);
                break;
            default: // card room: square table, four stools, bar nook
                CardTable(Lx+60.,955.);
                for(int E:{-1,1})
                {
                    Stool(Lx+60.+E*62.,955.);Stool(Lx+60.,955.+E*62.);
                }
                Lounge=Alcove;
                Piece(Lounge,1340.,1150.,50.,30.,90.,50.,Teak,0,0.,0.,true);
                Piece(Lounge,1340.,1150.,104.,36.,96.,4.,Brass,0,0.,0.,false);
                Piece(Lounge,1371.,1150.,56.,2.,78.,26.,Coral,0,0.,0.,false);
                Stool(1440.,1090.);Stool(1440.,1150.);Stool(1440.,1210.);
                Tea(1340.,1150.,108.);
                Hedge(1560.,1170.,42.,40.,Jade,Velvet);
                break;
            }
            // The deeper third-level loggia also seats two beside a palm.
            if(Level==3)
            {
                Chair(Open-260.,880.,1);Chair(Open-260.,1040.,3);
                LowTable(Open-260.,960.,40.);
                Tea(Open-260.,960.,38.);
                Palm(Open-90.,1180.,42.,50.,Jade);
            }
        }

        void Build()
        {
            TArray<V> East,West;
            TArray<int> Posts;
            TArray<int> Mounts[2];
            int Tower[2]={INDEX_NONE,INDEX_NONE};
            for(int S:{-1,1})
            {
                auto& Path=S>0?East:West;
                // The world path grid excludes both paved aprons. Start
                // outside their 3320 cm edge before handing off to the
                // indoor paths, including when leaving a damaged roof.
                V Street(S*3570,780,0);
                const V Ground=K.At(Street);
                Street.Z=K.Site.Height(Ground.X,Ground.Y)-Ground.Z;
                Path.Add(Street);
                Path.Add(V(S*3320,780,0));
                Path.Add(V(S*1605,780,0));
                Path.Add(V(S*1605,0,0));
            }
            for(int Level=0;Level<=Storeys;++Level)
            {
                const double H=Step*Level;
                const int Deck=K.Panel(ENightPart::Floor,360);
                K.Solid(Deck,V(0,0,H-Slab*.5),V(1710.,300.,Slab*.5),Marble);
                for(int Id:Posts)K.RestOn(Deck,Id);
                Posts.Reset();
                if(Level==Storeys)
                {
                    // The thin clock hands and sign filigree form the
                    // signature at a distance. Retain their contrast.
                    const TGuardValue<bool> Outline(K.Landmark,true);
                    SunCrown(Deck,H);
                    Marquee(1,Mounts[0]);
                    Marquee(-1,Mounts[1]);
                    for(int S:{-1,1})
                    {
                        K.Chest(V(S*905.,0,H),S>0?0.:UE_DOUBLE_PI,Deck);
                        auto& Path=S>0?East:West;
                        Path.Add(V(S*1041.,0.,H));
                        // Keep both exits reachable on the deck. Otherwise a
                        // looter changing sides would descend eleven floors
                        // before going back up the opposite stair.
                        TArray<V> Across=Path;
                        for(V P:TArray<V>{{1041.,210.,H},{627.,210.,H},{627.,540.,H},
                            {-627.,540.,H},{-627.,210.,H},{-1041.,210.,H},{-1041.,0.,H}})
                            Across.Add(V(S*P.X,P.Y,P.Z));
                        K.Walk(MoveTemp(Path));
                        K.Walk(MoveTemp(Across));
                    }
                    break;
                }
                Runner(Level,Deck);
                GuestFloor(Level,Deck,East,West,Posts);
                // Two independent towers and the lintels above the rooms
                // carry each gallery. Opening one wall cannot drop a floor.
                for(int S:{-1,1})
                {
                    int& Leg=Tower[S>0?0:1];
                    Leg=Lantern(S,Level,Leg);
                    if(Level==2 || Level==5 || Level==8)Mounts[S>0?0:1].Add(Leg);
                    Posts.Add(Leg);
                    const int Flight=StairWing(S,Level,Deck,S>0?East:West);
                    Posts.Add(Flight);
                    Veranda(S,Level,Deck);
                }
            }
        }

        // The window, flutes and moulding break together per suite. A
        // balcony has its own slab, supported by this room alone.
        void Colonnade(int Level,int Side,int Bay,double Centre,int Front,int Floor)
        {
            const double Base=Level*Step,S=Side;
            const bool Low=Level<=7,Up=(Level==7 || Level==10);
            const int Last=Low?2:1;
            const Ink Jewel[5]={Velvet,Saffron,Jade,Water,CoralLight};
            int Id=Front;
            auto B=[&](double x,double y,double z,double hx,double hy,double hz,Ink c){K.Box(Id,V(x,S*y,Base+z),V(hx,hy,hz),c);};
            auto D=[&](double x,double y,double z,double hx,double hy,double hz,Ink c){K.Solid(Id,V(x,S*y,Base+z),V(hx,hy,hz),c);};
            auto R=[&](V a,V b,double r,Ink c,int n=6){a.Y*=S;b.Y*=S;a.Z+=Base;b.Z+=Base;K.Rod(Id,a,b,r,c,n);};

            auto Band=[&](double Inset,double Y,double Z,double Depth,double Height,Ink Coat,bool Solid=false)
            {
                const double Start=Centre-430.+(Bay==0?Inset:0.);
                const double End=Centre+430.-(Bay==Last?Inset:0.);
                if(Solid)D((Start+End)*.5,Y,Z,(End-Start)*.5,Depth,Height,Coat);
                else B((Start+End)*.5,Y,Z,(End-Start)*.5,Depth,Height,Coat);
            };
            Band(-20.,1300.,364.,20.,4.,CoralLight);
            Band(-20.,1308.,371.,28.,3.,Cream,true);
            Band(0.,1312.,376.,32.,2.,Saffron);
            Band(20.,1315.,378.,35.,2.,Brass);
            Band(-14.,1284.,352.,4.,4.,Brass);

            for(int i=Bay;i<=Bay+(Bay==Last?1:0);++i)
            {
                const double x=Centre+(i==Bay?-430.:430.);
                D(x,1292.,180.,22.,14.,180.,Jade);
                B(x,1294.,14.,28.,18.,14.,JadeDark);
                B(x,1308.,14.,30.,6.,2.,Brass);
                for(int g=-1;g<=1;++g)
                {
                    B(x+g*12.,1307.,190.,2.5,1.,150.,JadeDark);
                    B(x+g*12.,1308.,190.,0.8,0.8,150.,g?GlassLit:Saffron);
                }
                // flared cap, larger at each setback top
                B(x,1293.,338.,26.,16.,8.,Saffron);
                B(x,1294.,350.,Up?40.:30.,Up?20.:17.,6.,JadeDark);
                B(x,1295.,357.,Up?46.:34.,Up?22.:19.,3.,Brass);
                R(V(x,1306.,328.),V(x,1320.,328.),5.,GlassLit,6);
                if(Up)
                {
                    R(V(x,1300.,358.),V(x,1300.,470.),5.,Brass,6);
                    R(V(x,1300.,470.),V(x,1300.,520.),7.,GlassLit,6);
                }
                R(V(x,1314.,30.),V(x,1330.,30.),6.,GlassLit,6);
                // stained jewel fan motif, drawn from a brass hub
                for(int Sg=-1;Sg<=1;Sg+=2)
                    for(int r=0;r<9;++r)
                    {
                        const double A=(-1.+r/4.)*1.1,Len=r%2?62.:46.;
                        R(V(x,1307.,200.),V(x+FMath::Sin(A)*Len,1312.,200.+Sg*FMath::Cos(A)*Len),3.,Jewel[(r+Level+i)%5],4);
                    }
                R(V(x,1305.,200.),V(x,1314.,200.),9.,Brass,8);
            }
            if(Level%2==0)return;
            Id=K.Panel(ENightPart::Masonry);
            K.RestOn(Id,Floor);
            const double HX=Low?330.:300.,x=Centre;
            D(x,1390.,-10.,HX,120.,10.,Marble);
            B(x,1380.,-24.,HX-40.,100.,4.,Jade);
            B(x,1390.,-31.,HX-90.,110.,3.,Saffron);
            // low shootable balustrade for cover
            D(x,1502.,48.,HX,6.,48.,Cream);
            B(x,1502.,100.,HX,8.,4.,Brass);
            B(x,1508.5,50.,HX-10.,1.5,22.,JadeDark);
            for(int Sg=-1;Sg<=1;Sg+=2)
            {
                D(x+Sg*(HX-5.),1395.,40.,5.,105.,40.,Cream);
                B(x+Sg*(HX-5.),1395.,84.,7.,110.,4.,Brass);
                B(x+Sg*(HX-5.),1502.,104.,9.,9.,14.,Saffron);
            }
            // occasional vase
            if((Level+Bay+(Side>0?1:0))%2==0)
            {
                const double px=x+HX-70.;
                B(px,1468.,22.,16.,16.,22.,Teak);
                B(px,1468.,46.,18.,18.,3.,Brass);
                R(V(px-14.,1468.,44.),V(px-26.,1462.,92.),5.,Leaf,5);
                R(V(px+14.,1468.,44.),V(px+26.,1474.,92.),5.,Leaf,5);
                R(V(px,1468.,44.),V(px,1468.,100.),5.,Leaf,5);
                B(px-26.,1462.,96.,8.,8.,6.,Saffron);B(px+26.,1474.,96.,8.,8.,6.,Velvet);
            }
        }

        // Roof crown: four-faced brass radiant sun, clocktower and spire rising ~16m above Base.
        void SunCrown(int Deck,double Base)
        {
            const int Id=K.Panel(ENightPart::Masonry);
            K.RestOn(Id,Deck);
            auto B=[&](double x,double y,double z,double hx,double hy,double hz,Ink c){K.Box(Id,V(x,y,z),V(hx,hy,hz),c);};
            auto S=[&](double x,double y,double z,double hx,double hy,double hz,Ink c){K.Solid(Id,V(x,y,z),V(hx,hy,hz),c);};
            auto R=[&](V a,V b,double r,Ink c,int n=6){K.Rod(Id,a,b,r,c,n);};

            // stepped coral plinth (blocking), 740 footprint max
            S(0,0,Base+30.,370.,370.,30.,Coral);
            B(0,0,Base+62.,330.,330.,4.,Brass);
            S(0,0,Base+95.,300.,300.,30.,CoralLight);
            B(0,0,Base+127.,265.,265.,4.,Jade);

            // tower shaft (blocking) with saffron and brass banding
            const double S0=Base+130.,SH=520.,SZ=S0+SH*.5;
            S(0,0,SZ,230.,230.,SH*.5,Coral);
            B(0,0,S0+90.,236.,236.,8.,Saffron);
            B(0,0,S0+180.,236.,236.,8.,Brass);
            B(0,0,S0+420.,236.,236.,8.,Saffron);
            // jade corner fins on shaft
            for(int Sx=-1;Sx<=1;Sx+=2)for(int Sy=-1;Sy<=1;Sy+=2)
                B(Sx*222.,Sy*222.,SZ,10.,10.,SH*.5,JadeDark);

            // four-faced radiant sun + clock at Zc
            const double Zc=S0+300.,F=230.;   // face plane offset, face half-width
            const double Rr[4]={62.,100.,142.,178.};  // ray ring radii
            for(int f=0;f<4;++f)
            {
                const V N(f==0?V(1,0,0):f==1?V(-1,0,0):f==2?V(0,1,0):V(0,-1,0));
                const V T(f<2?V(0,1,0):V(1,0,0));
                const V U(0,0,1);
                const V C=N*(F+11.)+U*Zc;
                // proud face plate
                B(N.X*(F+4.),N.Y*(F+4.),Zc,f<2?4.:F-10.,f<2?F-10.:4.,F-25.,Slate);
                // inset concentric rings: brass, jade enamel, brass
                const double Ring[3]={56.,120.,168.};
                for(int i=0;i<3;++i)
                {
                    const int Seg=20+(i*6);
                    for(int s=0;s<Seg;++s)
                    {
                        const double A0=s*2.*UE_DOUBLE_PI/Seg,A1=(s+1)*2.*UE_DOUBLE_PI/Seg;
                        const V P0=C+T*(cos(A0)*Ring[i])+U*(sin(A0)*Ring[i]),P1=C+T*(cos(A1)*Ring[i])+U*(sin(A1)*Ring[i]);
                        R(P0,P1,3.5,i==1?Jade:Brass,4);
                    }
                }
                // polished convex disk (hub)
                K.Rod(Id,C-N*2.,C+N*14.,30.,Brass,12);
                K.Rod(Id,C+N*14.,C+N*22.,16.,Saffron,8);
                // bold clock hands: 10:08
                R(C+N*11.,C+N*11.-T*74.+U*53.,7.,GlassLit,6);
                R(C+N*11.,C+N*11.+T*104.+U*91.,5.,GlassLit,6);
                // stylized radiant cheeks: saffron wedges flanking the disk
                for(int Sgn=-1;Sgn<=1;Sgn+=2)
                {
                    const V Cheek=C+T*(Sgn*86.)-U*8.;
                    R(Cheek-T*(Sgn*26.),Cheek+T*(Sgn*26.)+U*20.,7.,Saffron,4);
                    R(Cheek+T*(Sgn*8.)+U*22.,Cheek-T*(Sgn*18.)-U*4.,5.,CoralLight,4);
                }
                // cut brass rays, two concentric tiers, alternating long/short
                for(int i=0;i<16;++i)
                {
                    const double A=(i/16.)*2.*UE_DOUBLE_PI+.1;
                    const V D=T*cos(A)+U*sin(A);
                    const bool Long=i%2==0;
                    R(C+D*Rr[0],C+D*(Long?Rr[3]:Rr[1]),5.,Brass,4);
                    R(C+D*Rr[1],C+D*(Long?Rr[3]+8.:Rr[2]),3.,Long?Saffron:Brass,4);
                    // jade enamel inlay studs between rays
                    R(C+D*(Rr[0]-18.),C+D*(Rr[0]-8.),3.,Jade,4);
                }
                // proud fins at the four corners of the face
                for(int Sgn=-1;Sgn<=1;Sgn+=2)
                    B(N.X*(F+5)+T.X*Sgn*(F-10),N.Y*(F+5)+T.Y*Sgn*(F-10),Zc,6.,6.,F-21.,Brass);
            }

            // ornate stepped clocktower cap (blocking)
            S(0,0,S0+560.,250.,250.,20.,Saffron);
            B(0,0,S0+586.,222.,222.,6.,Brass);
            S(0,0,S0+620.,190.,190.,30.,CoralLight);
            B(0,0,S0+654.,165.,165.,5.,Jade);
            // clocktower corner pinnacles
            for(int Sx=-1;Sx<=1;Sx+=2)for(int Sy=-1;Sy<=1;Sy+=2)
            {
                R(V(Sx*205.,Sy*205.,S0+580.),V(Sx*205.,Sy*205.,S0+700.),8.,Brass,6);
                R(V(Sx*205.,Sy*205.,S0+700.),V(Sx*205.,Sy*205.,S0+740.),4.,Saffron,4);
            }
            // lantern crown
            S(0,0,S0+690.,120.,120.,35.,Brass);
            B(0,0,S0+712.,100.,100.,6.,GlassLit);
            // spire: tapering brass rod with jade collars and beacons
            const double Sp=S0+725.,Top=Base+1650.;
            R(V(0,0,Sp),V(0,0,Sp+120.),16.,Brass,8);
            R(V(0,0,Sp+120.),V(0,0,Sp+260.),9.,Brass,6);
            R(V(0,0,Sp+260.),V(0,0,Top),4.,Brass,4);
            for(int i=1;i<=3;++i)
                R(V(0,0,Sp+60.*i),V(0,0,Sp+60.*i+10.),18.-i*3.,Jade,6);
            // beacons: hub lights and tip
            for(int f=0;f<4;++f)
            {
                const V N(f==0?V(1,0,0):f==1?V(-1,0,0):f==2?V(0,1,0):V(0,-1,0));
                R(N*150.+V(0,0,S0+690.),N*172.+V(0,0,S0+690.),7.,GlassLit,6);
            }
            R(V(0,0,Top-20.),V(0,0,Top+30.),7.,GlassLit,6);
        }

        void SkyClub(int Left,int Right,double Base,int Side)
        {
            const double S=Side;
            const Ink Aqua(0x2fd0d8,.35f,.08f), AquaDeep(0x0f8fa8,.4f,.05f), Cobalt(0x1f4fa0,.6f),
                Vermilion(0xd9432a,.7f), Ivory(0xf6eedc,.7f), Gold(0xd8b24a,.35f,.85f), White(0xf4f1ea,.85f),
                Ripple(0xbff6f8,.15f,.0f,.6f), Bottle(0x2e7d3a,.3f,.1f), Banana(0x4fa832,.75f), Steel(0xc8ccd0,.3f,.8f);
            auto Mk=[&](ENightPart P){const int Id=K.Panel(P);K.RestOn(Id,Left);K.RestOn(Id,Right);return Id;};
            auto Y=[&](double y){return y*S;};

            // shared: striped sun loungers, brass frames, tilted back rests, on the outer side of the through-lane
            {
                const int Id=Mk(ENightPart::Prop);
                auto B=[&](double x,double y,double z,double hx,double hy,double hz,Ink c,FQuat R=FQuat::Identity){K.Box(Id,V(x,Y(y),Base+z),V(hx,hy,hz),c,R);};
                auto R=[&](double x,double y0,double z0,double x1,double y1,double z1,double r,Ink c){K.Rod(Id,V(x,Y(y0),Base+z0),V(x1,Y(y1),Base+z1),r,c,6);};
                for(int g=-1;g<=1;g+=2)
                {
                    const double X=g*622.;
                    for(int e=-1;e<=1;e+=2) R(X+e*34.,745.,0.,X+e*34.,745.,36.,3.,Brass);
                    for(int e=-1;e<=1;e+=2) R(X+e*34.,930.,0.,X+e*34.,930.,36.,3.,Brass);
                    R(X-34.,745.,36.,X+34.,745.,36.,3.,Brass); R(X-34.,930.,36.,X+34.,930.,36.,3.,Brass);
                    R(X-34.,745.,36.,X-34.,930.,36.,3.,Brass); R(X+34.,745.,36.,X+34.,930.,36.,3.,Brass);
                    R(X,745.,36.,X,930.,36.,3.,Brass);
                    for(int k=0;k<7;++k)  // striped canvas seat (non-blocking)
                        B(X,770.+k*22.,42.,38.,10.,3.,k%2?Vermilion:Ivory);
                    B(X,862.,45.,36.,48.,6.,White);   // white cushion
                    K.Block(Id,V(X,Y(840.),Base+25.),V(38.,92.,24.));
                    K.Block(Id,V(X,Y(984.),Base+96.),V(38.,78.,5.),FQuat(V::ForwardVector,S*.72));  // blocking pad under cushion
                    for(int k=0;k<5;++k)  // tilted back rest
                        B(X,960.+k*16.,70.+k*14.,38.,8.,3.,k%2?Ivory:Vermilion,FQuat(V::ForwardVector,S*.72));
                    B(X,1024.,140.,34.,6.,16.,White,FQuat(V::ForwardVector,S*.72));  // headrest pillow
                    R(X-34.,930.,36.,X-34.,1030.,150.,3.,Brass); R(X+34.,930.,36.,X+34.,1030.,150.,3.,Brass);
                }
            }

            if(Side<0)
            {
                // NORTH: turquoise tiled spa pool on striped blue-gold sun deck
                const int Deck=Mk(ENightPart::Floor), Pool=K.Panel(ENightPart::Masonry), Kit2=Pool;
                K.RestOn(Pool,Deck);
                // striped sun deck (blocking edge slabs)
                for(int k=0;k<8;++k)
                {
                    const double y=760.+k*52.;
                    K.Box(Deck,V(0,Y(y),Base+5.),V(560.,26.,5.),k%2?Cobalt:Gold);
                }
                K.Block(Deck,V(0,Y(942.),Base+5.),V(560.,208.,5.));
                // pool basin with tiled lip (lip blocking)
                K.Box(Pool,V(0,Y(960.),Base+14.),V(300.,120.,10.),AquaDeep);
                K.Solid(Pool,V(0,Y(835.),Base+22.),V(330.,20.,18.),Aqua);
                K.Solid(Pool,V(0,Y(1085.),Base+22.),V(330.,20.,18.),Aqua);
                K.Solid(Pool,V(-310.,Y(960.),Base+22.),V(20.,125.,18.),Aqua);
                K.Solid(Pool,V(310.,Y(960.),Base+22.),V(20.,125.,18.),Aqua);
                K.Box(Pool,V(0,Y(960.),Base+22.),V(290.,106.,4.),Aqua);
                K.Block(Pool,V(0,Y(960.),Base+18.),V(290.,105.,8.));
                // specular ripple inlays
                for(int i=0;i<7;++i)
                {
                    const double x=-220.+i*72.,y=900.+(i%3)*60.;
                    K.Box(Pool,V(x,Y(y),Base+27.),V(26.,4.,1.),Ripple);
                    K.Box(Pool,V(x+10.,Y(y+18.),Base+27.),V(18.,3.,1.),Ripple);
                }
                // ladder at +X end
                for(int e=-1;e<=1;e+=2) K.Rod(Kit2,V(300.,Y(960.+e*22.),Base+30.),V(300.,Y(960.+e*22.),Base+120.),3.,Steel,6);
                for(int k=0;k<3;++k) K.Rod(Kit2,V(300.,Y(938.),Base+50.+k*25.),V(300.,Y(982.),Base+50.+k*25.),3.,Steel,6);
                // diving float and rolled towels
                K.Rod(Kit2,V(-180.,Y(1020.),Base+36.),V(-140.,Y(1020.),Base+36.),22.,Vermilion,10);
                K.Rod(Kit2,V(-140.,Y(1020.),Base+36.),V(-100.,Y(1020.),Base+36.),22.,Ivory,10);
                for(int i=0;i<3;++i) K.Rod(Kit2,V(-260.+i*40.,Y(800.),Base+14.),V(-260.+i*40.,Y(840.),Base+14.),9.,Linen,8);
            }
            else
            {
                // SOUTH: flamboyant parasol bar, segmented ivory/vermilion parasols, gold poles, teak counter
                const int Bar=Mk(ENightPart::Timber), Umb=Mk(ENightPart::Prop), Glass2=Bar;
                K.Solid(Bar,V(0,Y(960.),Base+50.),V(260.,40.,50.),Teak);                       // teak counter (blocking)
                K.Box(Bar,V(0,Y(960.),Base+104.),V(272.,48.,4.),Gold);                        // gold bartop
                K.Box(Bar,V(0,Y(1004.),Base+150.),V(240.,8.,60.),Teak);                       // back shelf
                K.Box(Bar,V(0,Y(1004.),Base+215.),V(250.,12.,6.),Gold);
                for(int i=0;i<9;++i) K.Rod(Bar,V(-200.+i*50.,Y(979.),Base+106.),V(-200.+i*50.,Y(979.),Base+150.),6.,i%2?Bottle:Vermilion,6);
                // banana-leaf motif fan over the bar
                for(int i=0;i<7;++i)
                {
                    const double a=(i-3)*.22;
                    K.Rod(Bar,V(0,Y(1004.),Base+215.),V(FMath::Sin(a)*200.,Y(1004.),Base+215.+FMath::Cos(a)*75.),7.,Banana,4);
                }
                // stools
                for(int i=0;i<4;++i)
                {
                    const double x=-150.+i*100.;
                    K.Rod(Bar,V(x,Y(900.),Base+0.),V(x,Y(900.),Base+62.),4.,Gold,6);
                    K.Rod(Bar,V(x,Y(900.),Base+62.),V(x,Y(900.),Base+70.),18.,Vermilion,10);
                }
                // two segmented parasols, striped ivory/vermilion by segment
                for(int p=-1;p<=1;p+=2)
                {
                    const double X=p*380.;
                    K.Rod(Umb,V(X,Y(960.),Base+0.),V(X,Y(960.),Base+250.),5.,Gold,8);
                    K.Rod(Umb,V(X,Y(960.),Base+300.),V(X,Y(960.),Base+318.),8.,Gold,6);
                    K.Block(Umb,V(X,Y(960.),Base+124.),V(5,5,124));
                    K.Block(Umb,V(X,Y(960.),Base+266.),V(112,112,6));
                    const V Center=K.At(V(X,Y(960.),Base));
                    for(int s=0;s<12;++s)
                    {
                        const double A=s*UE_DOUBLE_PI/6.,End=A+UE_DOUBLE_PI/6.;
                        auto& Mesh=K.Art(Umb);
                        const Ink T=s%2?Ivory:Vermilion;
                        Mesh.Lathe(Center,252,301,155,4,T,3,A,End);
                        Mesh.Lathe(Center,244,252,155,155,T,3,A,End);
                        Mesh.Lathe(Center,299,250,4,154,T,3,A,End);
                        K.Rod(Umb,V(X,Y(960.),Base+294),V(X+155*cos(A),Y(960.)+155*sin(A),Base+251),1.5,Brass,4);
                    }
                    K.Rod(Umb,V(X,Y(960.),Base+250.),V(X,Y(960.),Base+300.),4.,Gold,6);
                }
                // ice buckets
                for(int i=0;i<2;++i) K.Rod(Glass2,V(-80.+i*160.,Y(930.),Base+106.),V(-80.+i*160.,Y(930.),Base+140.),14.,Steel,10);
            }
        }

        void Marquee(int Side,const TArray<int>& Mounts)
        {
            const int Id=K.Panel(ENightPart::Masonry);
            for(int Support:Mounts)K.RestOn(Id,Support);
            const double S=Side;
            const Ink Enamel(0x122447,.4f,.2f), NeonCream(0xffefc0,.3f,.0f,.9f), NeonAmber(0xffb347,.3f,.0f,.8f);
            auto B=[&](double u,double y,double z,double hx,double hy,double hz,Ink c){K.Box(Id,V(u*S,y,z),V(hx,hy,hz),c);};
            auto R=[&](V a,V b,double r,Ink c,int n=6){a.X*=S;b.X*=S;K.Rod(Id,a,b,r,c,n);};

            // enamel blade with brass edge rails and saffron pinstripes
            K.Solid(Id,V(S*2580.,0.,2010.),V(20.,262.,1310.),Enamel);
            K.Block(Id,V(S*2580.,0.,3450.),V(20.,200.,130.));
            for(int g=-1;g<=1;g+=2)
            {
                B(2585.,g*256.,2010.,25.,6.,1310.,Brass);
                B(2600.,g*250.,2010.,3.,3.,1300.,Saffron);
            }
            // mounting bars back to the landings at Z=380*n+225 (n=2,5,8), on a wall rail
            B(2552.,0.,1945.,4.,6.,960.,Brass);
            for(int i=0;i<3;++i)
            {
                const double z=380.*(2+i*3)+225.;
                R(V(2544.,0.,z),V(2582.,0.,z),6.,Brass,4);
            }

            // inverted chevron tip, stepped wider toward the blade, with glowing chevron stripes
            for(int k=0;k<7;++k)
                B(2580.,0.,570.+k*20.,20.,36.+k*(226./6.),10.,k%2?Slate:Enamel);
            B(2585.,0.,562.,22.,34.,3.,Brass);
            for(int g=-1;g<=1;g+=2)
            {
                R(V(2612.,g*200.,690.),V(2612.,0.,585.),4.,NeonAmber,4);
                R(V(2610.,g*245.,700.),V(2610.,0.,562.),3.,Brass,4);
            }
            B(2603.,0.,724.,5.,250.,4.,Saffron);
            B(2608.,0.,736.,3.,236.,2.,NeonCream);

            // "HOTEL" top to bottom: 5x7 masks, inset in dark recesses with brass frames
            static const char* M[5][7]={
                {"10001","10001","10001","11111","10001","10001","10001"},
                {"01110","10001","10001","10001","10001","10001","01110"},
                {"11111","00100","00100","00100","00100","00100","00100"},
                {"11111","10000","10000","11110","10000","10000","11111"},
                {"10000","10000","10000","10000","10000","10000","11111"}};
            const double LZ=3280.,P=512.;
            for(int L=0;L<5;++L)
            {
                const double zc=LZ-256.-L*P;
                B(2601.,0.,zc,2.5,170.,250.,Dark);
                for(int g=-1;g<=1;g+=2)
                {
                    B(2603.,0.,zc+g*250.,5.,176.,3.,Brass);
                    B(2603.,g*172.,zc,5.,4.,246.,Brass);
                }
                for(int r=0;r<7;++r)for(int c=0;c<5;++c)
                    if(M[L][r][c]=='1') B(2610.,S*(2-c)*60.,zc+192.-r*64.,5.,24.,28.,NeonCream);
                // deco ornament inset between letters: saffron bar, brass diamond, amber stud
                if(L<4)
                {
                    const double zb=zc-256.;
                    B(2603.,0.,zb,4.,236.,3.,Saffron);
                    for(int g=-1;g<=1;g+=2)
                    {
                        R(V(2612.,0.,zb+26.),V(2612.,g*26.,zb),3.,Brass,4);
                        R(V(2612.,g*26.,zb),V(2612.,0.,zb-26.),3.,Brass,4);
                    }
                    R(V(2608.,0.,zb),V(2620.,0.,zb),6.,NeonAmber,8);
                }
            }
            B(2603.,0.,3296.,5.,250.,4.,Saffron);

            // fan-shaped top: stepped half-disc, brass rim arc, cut rays
            const double FZ=3568.;
            for(int k=0;k<13;++k)
            {
                const double z=3330.+k*20.,d=z-FZ,hw=FMath::Sqrt(FMath::Max(1.,262.*262.-d*d));
                B(2580.,0.,z,20.,hw,10.,k%2?Enamel:Slate);
            }
            for(int a=0;a<12;++a)
                R(V(2612.,cos(a*UE_DOUBLE_PI/12.)*250.,FZ+sin(a*UE_DOUBLE_PI/12.)*250.),V(2612.,cos((a+1)*UE_DOUBLE_PI/12.)*250.,FZ+sin((a+1)*UE_DOUBLE_PI/12.)*250.),4.,Brass,4);
            for(int a=0;a<=8;++a)
            {
                const double A=a*UE_DOUBLE_PI/8.;
                R(V(2606.,cos(A)*100.,FZ+sin(A)*100.),V(2606.,cos(A)*(a%2?196.:232.),FZ+sin(A)*(a%2?196.:232.)),5.,a%2?Saffron:Brass,4);
            }
            // flaming sun jewel: amber hub, cream core, tongues of flame rising to the apex
            R(V(2585.,0.,FZ),V(2640.,0.,FZ),72.,NeonAmber,12);
            R(V(2640.,0.,FZ),V(2648.,0.,FZ),46.,NeonCream,10);
            R(V(2648.,0.,FZ),V(2654.,0.,FZ),20.,GlassLit,8);
            for(int i=-2;i<=2;++i)
            {
                const double T=(2-FMath::Abs(i))*30.;
                R(V(2620.,i*22.,FZ+56.),V(2620.,i*40.,FZ+150.+T),7.,i%2?Saffron:NeonAmber,4);
                R(V(2620.,i*40.,FZ+150.+T),V(2620.,i*52.,FZ+190.+T),4.,NeonCream,4);
            }
            R(V(2606.,0.,FZ),V(2628.,0.,FZ),30.,CoralLight,8);
        }


        // Illuminated porte cochere and foyer for one ground entrance (Side=+1 east, -1 west). U runs outward, Y is always positive.
        void Portico(int Side,int Deck)
        {
            auto Mk=[&](auto P){const int Id=K.Panel(P);K.RestOn(Id,Deck);return Id;};
            const double S=Side;
            const Ink Nickel(0xc9ccd0,.3f,.9f), Gold(0xe8c25a,.3f,.9f), Ruby(0xc0244a,.4f,.3f),
                Sapphire(0x2a5fd0,.35f,.3f), Amber(0xffb340,.4f,.2f,.6f);
            const Ink Jewel[5]={Ruby,Sapphire,Jade,Amber,Velvet};
            // B: box, D: blocking solid, R: rod. Local U is mirrored by Side; Y and Z are world offsets from the deck.
            auto B=[&](int Id,double u,double y,double z,double hx,double hy,double hz,Ink c){K.Box(Id,V(u*S,y,z),V(hx,hy,hz),c);};
            auto D=[&](int Id,double u,double y,double z,double hx,double hy,double hz,Ink c){K.Solid(Id,V(u*S,y,z),V(hx,hy,hz),c);};
            auto R=[&](int Id,V a,V b,double r,Ink c,int n=6){a.X*=S;b.X*=S;K.Rod(Id,a,b,r,c,n);};
            // deco sun sign: brass hub, alternating cut rays, brass ring, jewel studs
            auto Sun=[&](int Id,V C,V N,V T,double Hub,double Rout,double Depth)
            {
                R(Id,C-N*2.,C+N*Depth,Hub,Brass,12);
                R(Id,C+N*Depth,C+N*(Depth+6.),Hub*.55,Saffron,8);
                const V Uz(0,0,1);
                for(int i=0;i<12;++i)
                {
                    const bool L=i%2==0;
                    const V Dir=T*cos(i*UE_DOUBLE_PI/6.)+Uz*sin(i*UE_DOUBLE_PI/6.);
                    R(Id,C+Dir*(Hub+4.),C+Dir*(L?Rout:Rout*.62),L?5.:3.,L?Brass:Saffron,4);
                    R(Id,C+Dir*(Hub+1.),C+Dir*(Hub+3.),3.,Jewel[i%5],4);
                }
                for(int i=0;i<10;++i)
                    R(Id,C+(T*cos(i*UE_DOUBLE_PI/5.)+Uz*sin(i*UE_DOUBLE_PI/5.))*Rout,C+(T*cos((i+1)*UE_DOUBLE_PI/5.)+Uz*sin((i+1)*UE_DOUBLE_PI/5.))*Rout,3.,Brass,4);
            };

            // --- monumental fluted portal arch straddling the drive at U=1960, piers clear of the path
            const int Arch=Mk(ENightPart::Masonry);
            const double PY[2]={555.,1005.};
            for(int e=0;e<2;++e)
            {
                const double y=PY[e];
                D(Arch,1960.,y,135.,22.,22.,135.,Coral);
                B(Arch,1960.,y,8.,30.,30.,8.,Slate);
                B(Arch,1960.,y,20.,27.,27.,4.,Brass);
                for(int f=-1;f<=1;f+=2)for(int g=-2;g<=2;++g)
                    R(Arch,V(1960.+f*24.,y+g*8.,26.),V(1960.+f*24.,y+g*8.,232.),3.,g?Nickel:Saffron,4);
                for(int f=-1;f<=1;f+=2)for(int g=-1;g<=0;++g)
                    R(Arch,V(1960.+g*9.,y+f*24.,26.),V(1960.+g*9.,y+f*24.,232.),3.,Nickel,4);
                B(Arch,1960.,y,244.,26.,26.,8.,Jade);
                B(Arch,1960.,y,256.,30.,30.,4.,Saffron);
                B(Arch,1960.,y,264.,34.,34.,4.,Brass);
            }
            B(Arch,1960.,780.,282.,22.,247.,10.,Cream);
            B(Arch,1960.,780.,274.,26.,250.,2.,Brass);
            D(Arch,1960.,780.,325.,22.,195.,25.,Coral);
            B(Arch,1960.,780.,304.,26.,200.,4.,Saffron);
            B(Arch,1960.,780.,332.,22.,150.,20.,CoralLight);
            B(Arch,1960.,780.,315.,26.,155.,3.,Jade);
            B(Arch,1960.,780.,347.,22.,110.,8.,Saffron);
            B(Arch,1960.,780.,353.,26.,60.,2.,Brass);
            Sun(Arch,V(1985.,780.,325.),V(1,0,0),V(0,1,0),14.,27.,10.);

            // --- cantilevered canopy over the drive, hung from the arch by brass rods
            const int Can=Mk(ENightPart::Roof);
            D(Can,2320.,780.,329.,320.,220.,7.,Slate);
            B(Can,2320.,780.,318.,310.,205.,3.,Cream);
            B(Can,2642.,780.,322.,4.,224.,14.,Saffron);
            B(Can,2648.,780.,322.,2.,228.,10.,Brass);
            for(int g=-1;g<=1;g+=2) {B(Can,2320.,780.+g*222.,322.,322.,4.,14.,Saffron);B(Can,2320.,780.+g*228.,322.,322.,2.,10.,Brass);}
            for(int g=-1;g<=1;++g) R(Can,V(1988.,780.+g*214.,346.),V(2636.,780.+g*214.,334.),3.,Brass,4);

            // --- breakable lights: jewel fanlight in the arch, globe lamps under the canopy, pier lanterns
            const int Lit=K.Tether(Arch,Can);
            for(int f=-1;f<=1;f+=2)
            {
                const V C(1960.+f*26.,780.,292.),Uz(0,0,1),T(0,1,0);
                for(int a=0;a<=12;++a) R(Lit,C+T*cos(a*UE_DOUBLE_PI/12.)*32.+Uz*sin(a*UE_DOUBLE_PI/12.)*32.,C+T*cos(a*UE_DOUBLE_PI/12.)*58.+Uz*sin(a*UE_DOUBLE_PI/12.)*58.,3.5,Jewel[a%5],4);
                for(int a=0;a<12;++a)
                    R(Lit,C+T*cos(a*UE_DOUBLE_PI/12.)*58.+Uz*sin(a*UE_DOUBLE_PI/12.)*58.,C+T*cos((a+1)*UE_DOUBLE_PI/12.)*58.+Uz*sin((a+1)*UE_DOUBLE_PI/12.)*58.,3.,Brass,4);
            }
            for(int e=0;e<2;++e)for(int f=-1;f<=1;f+=2)
            {
                R(Lit,V(1960.+f*22.,PY[e],160.),V(1960.+f*30.,PY[e],160.),4.,Brass,4);
                R(Lit,V(1960.+f*30.,PY[e],166.),V(1960.+f*30.,PY[e],190.),12.,GlassLit,8);
            }
            for(int g=-1;g<=1;g+=2)for(int i=0;i<6;++i)
            {
                const double u=2090.+i*90.,y=780.+g*200.;
                R(Lit,V(u,y,322.),V(u,y,302.),2.,Brass,4);
                R(Lit,V(u,y,278.),V(u,y,300.),11.,GlassLit,8);
            }
            for(int i=0;i<4;++i)
            {
                const double y=655.+i*83.;
                R(Lit,V(2636.,y,322.),V(2636.,y,302.),2.,Brass,4);
                R(Lit,V(2636.,y,278.),V(2636.,y,300.),11.,GlassLit,8);
            }

            // --- red carpet with brass inlays: along the drive, then turning toward the main corridor
            const int Cmp=Deck;
            B(Cmp,2000.,780.,1.5,680.,110.,1.5,Velvet);
            B(Cmp,1500.,485.,1.5,110.,185.,1.5,Velvet);
            for(int g=-1;g<=1;g+=2)
            {
                B(Cmp,2000.,780.+g*108.,3.,680.,3.,.5,Brass);
                B(Cmp,1500.+g*108.,587.5,3.,3.,192.5,.5,Brass);
            }
            for(int i=0;i<7;++i)
            {
                B(Cmp,1400.+i*200.,780.,3.,3.,104.,.5,Brass);
                B(Cmp,1400.+i*200.,780.,3.5,14.,14.,.5,Saffron);
            }
            for(int i=0;i<2;++i) B(Cmp,1500.,460.+i*180.,3.,104.,3.,.5,Brass);

            // - foyer: brass check-in desk, lettering, giant sun sign on a teak screen, queue posts
            const int Dsk=Mk(ENightPart::Prop);
            D(Dsk,1510.,1065.,55.,165.,35.,55.,JadeDark);
            for(int i=0;i<6;++i) B(Dsk,1355.+i*62.,1028.,52.,3.,2.,48.,Brass);
            B(Dsk,1510.,1028.,104.,168.,3.,6.,Saffron);
            B(Dsk,1510.,1065.,114.,172.,40.,4.,Marble);
            B(Dsk,1510.,1026.,118.,172.,2.,1.5,Brass);
            R(Dsk,V(1600.,1060.,118.),V(1600.,1060.,132.),8.,Brass,10);
            for(int g=-1;g<=1;g+=2)
            {
                R(Dsk,V(1510.+g*120.,1080.,118.),V(1510.+g*120.,1080.,160.),2.5,Brass,4);
                R(Dsk,V(1510.+g*120.,1080.,158.),V(1510.+g*120.,1080.,176.),14.,GlassLit,8);
            }
            B(Dsk,1510.,1250.,160.,180.,6.,160.,Teak);
            B(Dsk,1510.,1246.,320.,186.,4.,4.,Brass);
            for(int g=-1;g<=1;g+=2) B(Dsk,1510.+g*180.,1246.,160.,6.,4.,160.,Brass);
            for(int i=0;i<12;++i) B(Dsk,1335.+i*32.,1240.,140.,7.,2.,8.+(i%3)*4,Brass);
            Sun(Dsk,V(1510.,1240.,232.),V(0,-1,0),V(1,0,0),34.,88.,10.);
            B(Dsk,1510.,1236.,78.,180.,8.,2.,Brass);
            for(int i=0;i<5;++i) B(Dsk,1440.+i*35.,1232.,86.,7.,5.,6.,Jewel[i]);
            for(int g=-1;g<=1;g+=2)
            {
                R(Dsk,V(1510.+g*150.,985.,0.),V(1510.+g*150.,985.,96.),5.,Brass,6);
                R(Dsk,V(1510.+g*150.,985.,96.),V(1510.+g*150.,985.,104.),8.,Brass,8);
            }
            R(Dsk,V(1360.,985.,90.),V(1510.,985.,72.),3.,Velvet,4);
            R(Dsk,V(1510.,985.,72.),V(1660.,985.,90.),3.,Velvet,4);

            // --- luggage: stacked cases and a brass bell cart
            const int Lug=Mk(ENightPart::Prop);
            for(int g=-1;g<=1;g+=2)
            {
                const double y=g>0?1150.:450.;
                D(Lug,1750.,y,22.,40.,26.,22.,Teak); B(Lug,1750.,y,46.,3.,27.,23.,Brass);
                B(Lug,1756.,y,74.,34.,22.,24.,Velvet); B(Lug,1756.,y,74.,35.,3.,25.,Brass);
                B(Lug,1744.,y+2.,120.,28.,20.,20.,Cream);
                R(Lug,V(1750.,y-26.,30.),V(1750.,y-26.,44.),3.,Brass,4);
            }
            B(Lug,1600.,1185.,30.,55.,30.,3.,Teak);
            for(int a=-1;a<=1;a+=2)for(int b=-1;b<=1;b+=2) R(Lug,V(1600.+a*40.,1185.+b*32.,12.),V(1600.+a*40.,1185.+b*27.,12.),10.,Dark,8);
            for(int b=-1;b<=1;b+=2) R(Lug,V(1550.,1185.+b*28.,32.),V(1550.,1185.+b*28.,124.),3.,Brass,4);
            R(Lug,V(1550.,1157.,124.),V(1550.,1213.,124.),3.,Brass,4);
            B(Lug,1600.,1185.,48.,45.,24.,15.,Slate); B(Lug,1600.,1185.,48.,46.,3.,16.,Brass);
            B(Lug,1610.,1185.,78.,32.,20.,14.,Ruby);

            // --- gold drums in jewel bands, flanking the drive
            const int Drm=Mk(ENightPart::Prop);
            const double DG[4][2]={{1790.,480.},{1790.,1080.},{2260.,510.},{2260.,1050.}};
            for(int i=0;i<4;++i)
            {
                const double u=DG[i][0],y=DG[i][1];
                K.Block(Drm,V(u*S,y,50),V(32,32,50));
                R(Drm,V(u,y,0.),V(u,y,92.),42.,Gold,8);
                R(Drm,V(u,y,22.),V(u,y,28.),44.,Jewel[i%5],8);
                R(Drm,V(u,y,64.),V(u,y,70.),44.,Jewel[(i+2)%5],8);
                R(Drm,V(u,y,92.),V(u,y,100.),44.,Brass,8);
            }

            // --- potted palms with spreading fronds
            const int Plm=Mk(ENightPart::Prop);
            const double PG[5][2]={{1400.,1180.},{1880.,455.},{1880.,1105.},{2600.,500.},{2600.,1060.}};
            for(int i=0;i<5;++i)
            {
                const double u=PG[i][0],y=PG[i][1];
                K.Block(Plm,V(u*S,y,25),V(21,21,25));
                R(Plm,V(u,y,0.),V(u,y,44.),30.,Jade,8);
                R(Plm,V(u,y,44.),V(u,y,50.),33.,Brass,8);
                R(Plm,V(u,y,50.),V(u,y,52.),27.,Soil,8);
                R(Plm,V(u,y,50.),V(u,y,200.),7.,Teak,4);
                for(int a=0;a<6;++a)
                {
                    const double c=cos(a*UE_DOUBLE_PI/3.+.4),s=sin(a*UE_DOUBLE_PI/3.+.4);
                    R(Plm,V(u,y,200.),V(u+c*38.,y+s*38.,258.),5.,Leaf,4);
                    R(Plm,V(u+c*38.,y+s*38.,258.),V(u+c*80.,y+s*80.,222.),4.,Leaf,4);
                }
            }
            Forecourt(Side,Deck);
        }

        // Arrival forecourt beyond the canopy, U 2700..3320 and Y 90..1600, one per end. The slab sits on
        // the foundation with its top flush with the marble floor, so the walk stays at Z=0.
        void Forecourt(int Side,int Deck)
        {
            const double S=Side;
            const Ink Onyx(0x1e1d24,.25f),Nickel(0xc9ccd0,.3f,.9f),Ruby(0xc0244a,.4f,.3f);
            // B: box, D: blocking solid, R: rod, F: flat inlay turned about Z. Local U is mirrored by Side.
            auto B=[&](int Id,double u,double y,double z,double hx,double hy,double hz,Ink c){K.Box(Id,V(u*S,y,z),V(hx,hy,hz),c);};
            auto D=[&](int Id,double u,double y,double z,double hx,double hy,double hz,Ink c){K.Solid(Id,V(u*S,y,z),V(hx,hy,hz),c);};
            auto R=[&](int Id,V a,V b,double r,Ink c,int n=6){a.X*=S;b.X*=S;K.Rod(Id,a,b,r,c,n);};
            auto F=[&](int Id,double u,double y,double z,double hx,double hy,double hz,double A,Ink c){K.Box(Id,V(u*S,y,z),V(hx,hy,hz),c,FQuat(V::UpVector,A*S));};
            const int Pav=K.Panel(ENightPart::Floor);
            K.RestOn(Pav,Deck);
            auto Mk=[&](auto P){const int Id=K.Panel(P);K.RestOn(Id,Pav);return Id;};

            // --- paved base: polished dark slab, cream field inside a brass pinstripe, slate arrival band,
            // marble walk carrying the carpet line out to the street, and a diamond stage in each wing
            D(Pav,3005.,845.,-4.5,315.,755.,4.5,Onyx);
            B(Pav,3010.,845.,.75,265.,710.,.75,Cream);
            for(int g=-1;g<=1;g+=2)
            {
                B(Pav,3010.+g*265.,845.,1.25,3.,710.,1.25,Brass);
                B(Pav,3010.,845.+g*710.,1.25,262.,3.,1.25,Brass);
            }
            B(Pav,2986.5,780.,1.,238.5,130.,1.,Marble);
            B(Pav,3250.,845.,1.,25.,710.,1.,Slate);
            B(Pav,2696.,780.,1.25,16.,110.,1.25,Brass);
            for(int g=-1;g<=1;g+=2) B(Pav,3156.5,780.+g*131.,1.5,68.5,3.,1.5,Brass);
            for(int i=0;i<2;++i)
            {
                const double y=i?1230.:300.;
                F(Pav,2985.,y,1.,100.,100.,1.,UE_DOUBLE_PI*.25,Onyx);
                F(Pav,2985.,y,1.5,90.,90.,1.5,UE_DOUBLE_PI*.25,Marble);
            }

            // Marble and rose inlay cut to the radius of the brass sun.
            // Angles share vertices along the rings and the two short
            // sides follow the threshold. Keep relief under four cm.
            const Ink Rose(0xd9917e,.3f,.05f);
            const V Centre=K.At(V(S*2760.,780.,0.));
            auto& Stone=K.Art(Pav);
            const double Horizon=S>0?-UE_DOUBLE_PI*.5:UE_DOUBLE_PI*.5;
            const double Arc=UE_DOUBLE_PI/9.;
            auto Ring=[&](double Inner,double Outer,double Height,Ink Hue)
            {
                Stone.Lathe(Centre,Height,Height,Outer,Inner,Hue,54,Horizon,Horizon+UE_DOUBLE_PI);
            };
            Ring(0.,330.,2.7,Brass);
            Stone.Lathe(Centre,.65,2.7,330.,330.,Brass,54,Horizon,Horizon+UE_DOUBLE_PI);
            Ring(47.,323.,2.95,Slate);
            Ring(0.,40.,3.1,CoralLight);
            Ring(55.,65.,3.15,Brass);
            Ring(273.,278.,3.15,Brass);
            Ring(305.,313.,3.15,Brass);
            for(int i=0;i<9;++i)
            {
                const double A=Horizon+Arc*i;
                Stone.Lathe(Centre,3.2,3.2,273.,65.,i%2?Rose:Marble,6,A+.029,A+Arc-.029);
                Stone.Lathe(Centre,3.2,3.2,305.,278.,i%2?Marble:Rose,6,A+.029,A+Arc-.029);
                // An inset brass spine between adjacent tiles.
                if(i)Stone.Lathe(Centre,3.4,3.4,305.,45.,Brass,2,A-.009,A+.009);
            }

            // --- entry lamps: coral pedestals with boxwood tops and stepped brass standards, one pair at the
            // fan rim and one on the arrival band, both clear of the walk
            for(int i=0;i<4;++i)
            {
                const int Lmp=Mk(ENightPart::Prop);
                const double u=i<2?3110.:3250.,y=i%2?1025.:535.;
                D(Lmp,u,y,24.,36.,36.,24.,Coral);
                B(Lmp,u,y,47.,39.,39.,3.,Brass);
                B(Lmp,u,y,51.,31.,31.,2.,Leaf);
                B(Lmp,u,y,59.,26.,26.,6.,Slate);
                B(Lmp,u,y,69.,20.,20.,4.,Slate);
                B(Lmp,u,y,76.,21.,21.,3.,Brass);
                D(Lmp,u,y,174.5,11.,11.,95.5,CoralLight);
                B(Lmp,u,y,274.,14.,14.,4.,Jade);
                B(Lmp,u,y,282.,16.,16.,4.,Brass);
                R(Lmp,V(u,y,286.),V(u,y,338.),13.,GlassLit,8);
                K.Kindle(Lmp,K.At(V(u*S,y,312.)),436.,0xffcc83);
                for(int a=-1;a<=1;a+=2)for(int b=-1;b<=1;b+=2)
                    R(Lmp,V(u+a*11.,y+b*11.,284.),V(u+a*11.,y+b*11.,342.),2.5,Brass,4);
                B(Lmp,u,y,346.,16.,16.,4.,Brass);
                B(Lmp,u,y,355.,11.,11.,5.,Slate);
                R(Lmp,V(u,y,360.),V(u,y,382.),4.,Brass,6);
            }

            // --- manicured greenery: raised coral beds too tall to step, brass lips, boxwood in two tiers and
            // cone topiary; a long bed along the back of each wing and a square bed at each outer corner
            auto Bed=[&](double u,double y,double hx,double hy)
            {
                const int Plt=Mk(ENightPart::Prop);
                D(Plt,u,y,23.,hx,hy,23.,Coral);
                B(Plt,u,y,47.,hx+3.,hy+3.,3.,Brass);
                B(Plt,u,y,49.,hx-8.,hy-8.,2.,Soil);
                D(Plt,u,y,69.,hx-12.,hy-12.,19.,Leaf);
                B(Plt,u,y,96.,hx-26.,hy-26.,8.,Jade);
                return Plt;
            };
            auto Tree=[&](int Plt,double u,double y)
            {
                // Clipped bay trees. Each tuft rolls over a dark
                // undercut, with a sunlit tip above the second skirt.
                R(Plt,V(u,y,46.),V(u,y,171.),6.,Teak,7);
                const V Root=K.At(V(u*S,y,0.));
                auto& Crown=K.Art(Plt);
                const Ink Mid(0x5d9434,.83f),Tip(0x80b33c,.81f);
                Crown.Lathe(Root,148.,155.,0.,31.,JadeDark,12);
                Crown.Lathe(Root,155.,172.,31.,43.,Leaf,12);
                Crown.Lathe(Root,172.,185.,43.,42.,Leaf,12);
                Crown.Lathe(Root,185.,204.,42.,28.,Mid,12);
                Crown.Lathe(Root,204.,211.,28.,14.,Mid,12);
                Crown.Lathe(Root,211.,216.,14.,25.,Leaf,12);
                Crown.Lathe(Root,216.,225.,25.,29.,Mid,12);
                Crown.Lathe(Root,225.,244.,29.,22.,Mid,12);
                Crown.Lathe(Root,244.,260.,22.,0.,Tip,12);
            };
            for(int i=0;i<2;++i)
            {
                const double y=i?1470.:160.,cornerY=i?1315.:255.;
                // A lane on the hotel side of the beds connects the
                // garden promenades past the taxi bench and bell cart.
                const int Hedge=Bed(3080.,y,180.,34.);
                Tree(Hedge,2945.,y); Tree(Hedge,3210.,y);
                Tree(Bed(3235.,cornerY,45.,45.),3235.,cornerY);
            }

            if(Side>0)
            {
                // --- east story, upper wing: wheeled brass bell cart piled with a steamer trunk, suitcases,
                // hat boxes and a vanity case, parked beside the walk
                const int Lug=Mk(ENightPart::Prop);
                const double u=2960.,y=1150.;
                K.Block(Lug,V(u*S,y,91.),V(76.,36.,91.));
                B(Lug,u,y,32.,65.,35.,3.,Teak);
                B(Lug,u,y,36.,66.,36.,1.5,Brass);
                for(int a=-1;a<=1;a+=2)for(int b=-1;b<=1;b+=2)
                {
                    R(Lug,V(u+a*50.,y+b*28.,15.),V(u+a*50.,y+b*21.,15.),12.,Dark,10);
                    R(Lug,V(u+a*50.,y+b*28.,15.),V(u+a*50.,y+b*28.,30.),3.,Brass,4);
                }
                for(int b=-1;b<=1;b+=2)
                {
                    R(Lug,V(u-58.,y+b*30.,36.),V(u-58.,y+b*30.,182.),3.,Brass,6);
                    R(Lug,V(u+58.,y+b*30.,36.),V(u+58.,y+b*30.,116.),3.,Brass,6);
                    R(Lug,V(u-58.,y+b*30.,116.),V(u+58.,y+b*30.,116.),3.,Brass,6);
                    R(Lug,V(u+58.,y+b*30.,116.),V(u+76.,y+b*26.,100.),3.,Brass,6);
                }
                R(Lug,V(u-58.,y-30.,182.),V(u-58.,y+30.,182.),3.,Brass,6);
                R(Lug,V(u+76.,y-26.,100.),V(u+76.,y+26.,100.),3.,Brass,6);
                B(Lug,u-24.,y,62.,40.,26.,26.,Teak);
                for(int a=-1;a<=1;a+=2) B(Lug,u-24.+a*26.,y,62.,3.,27.,27.,Brass);
                B(Lug,u-24.,y,80.,41.,27.,1.5,Brass);
                B(Lug,u-22.,y+2.,100.,32.,22.,12.,Velvet); B(Lug,u-22.,y+2.,100.,4.,23.,13.,Brass);
                B(Lug,u-17.,y-4.,120.,27.,18.,8.,Cream); B(Lug,u-17.,y-4.,120.,3.,19.,9.,Teak);
                R(Lug,V(u+38.,y-16.,38.),V(u+38.,y-16.,80.),16.,CoralLight,10);
                R(Lug,V(u+38.,y-16.,80.),V(u+38.,y-16.,84.),17.,Brass,10);
                R(Lug,V(u+38.,y+16.,38.),V(u+38.,y+16.,96.),14.,Cream,8);
                R(Lug,V(u+38.,y+16.,96.),V(u+38.,y+16.,99.),15.,Brass,8);
                B(Lug,u+38.,y+16.,108.,16.,11.,9.,Ruby);

                // --- east story, lower wing: taxi shelter on two nickel-fluted pylons, cantilevered canopy with
                // saffron fascia and lit soffit, stacked TAXI blade facing the street, teak bench with velvet pads
                const int Pyl=Mk(ENightPart::Masonry),Bn=Mk(ENightPart::Prop);
                const int Shl=K.Panel(ENightPart::Roof);K.RestOn(Shl,Pyl);
                const double SU=3100.,SY=315.,LZ[4]={430.,400.,370.,340.};
                for(int g=-1;g<=1;g+=2)
                {
                    D(Pyl,2980.+g*100.,240.,150.,9.,9.,150.,CoralLight);
                    B(Pyl,2980.+g*100.,240.,10.,14.,14.,10.,Saffron);
                    B(Pyl,2980.+g*100.,240.,285.,12.,12.,5.,Brass);
                    B(Pyl,2980.+g*100.,250.5,150.,3.,1.5,130.,Nickel);
                    R(Shl,V(2980.+g*100.,246.,232.),V(2980.+g*100.,390.,300.),2.5,Brass,4);
                    R(Shl,V(2980.+g*60.,330.,300.),V(2980.+g*60.,330.,290.),9.,GlassLit,8);
                    B(Shl,2980.+g*133.,315.,306.,3.,80.,6.,Saffron);
                    // TAXI lettering top to bottom on both faces of the blade: bars and crossed rods
                    const double Fc=SU+g*7.;
                    B(Shl,Fc,SY,LZ[0]+9.,1.5,9.,3.,Dark); B(Shl,Fc,SY,LZ[0]-1.5,1.5,3.,10.5,Dark);
                    R(Shl,V(Fc,SY-9.,LZ[1]-12.),V(Fc,SY,LZ[1]+12.),2.5,Dark,4);
                    R(Shl,V(Fc,SY+9.,LZ[1]-12.),V(Fc,SY,LZ[1]+12.),2.5,Dark,4);
                    B(Shl,Fc,SY,LZ[1]-3.,1.5,6.,2.,Dark);
                    R(Shl,V(Fc,SY-9.,LZ[2]-12.),V(Fc,SY+9.,LZ[2]+12.),2.5,Dark,4);
                    R(Shl,V(Fc,SY+9.,LZ[2]-12.),V(Fc,SY-9.,LZ[2]+12.),2.5,Dark,4);
                    B(Shl,Fc,SY,LZ[3],1.5,3.,12.,Dark);
                }
                D(Shl,2980.,315.,306.,130.,80.,6.,Slate);
                B(Shl,2980.,315.,318.,134.,84.,6.,Cream);
                B(Shl,2980.,397.,306.,130.,3.,6.,Saffron);
                D(Shl,SU,SY,388.,6.,26.,64.,Cream);
                B(Shl,SU,SY,388.,4.,30.,67.,Brass);
                D(Bn,2980.,345.,24.,100.,22.,24.,Teak);
                D(Bn,2980.,325.,78.,100.,3.,32.,Teak);
                B(Bn,2980.,347.,50.,96.,18.,2.,Velvet);
                B(Bn,2980.,329.,84.,96.,2.,22.,Velvet);
                R(Bn,V(2880.,369.,8.),V(3080.,369.,8.),2.5,Brass,4);
                for(int g=-1;g<=1;g+=2)
                {
                    R(Bn,V(2980.+g*100.,327.,48.),V(2980.+g*100.,327.,74.),3.,Brass,6);
                    R(Bn,V(2980.+g*100.,327.,74.),V(2980.+g*100.,369.,74.),3.,Brass,6);
                }
            }
            if(Side<0)
            {
                // --- west story, lower wing: "Winged Sunrise", an original statue. Brass disc with cut rays and
                // ruby jewels on a nickel stem, six swept nickel wings, on a stepped slate plinth
                const int Scp=Mk(ENightPart::Prop);
                const double u=2960.,y=300.;
                D(Scp,u,y,20.,45.,90.,20.,Slate);
                B(Scp,u,y,44.,38.,80.,4.,Marble);
                B(Scp,u,y,52.,30.,70.,4.,Brass);
                K.Block(Scp,V(u*S,y,135.),V(10.,72.,95.));
                const V C(u,y,190.);
                R(Scp,V(u,y,54.),V(u,y,130.),10.,Nickel,6);
                R(Scp,C-V(7.,0.,0.),C+V(7.,0.,0.),72.,Brass,12);
                R(Scp,C-V(9.,0.,0.),C-V(7.,0.,0.),24.,Ruby,10);
                R(Scp,C+V(7.,0.,0.),C+V(9.,0.,0.),24.,Ruby,10);
                for(int i=0;i<9;++i)
                {
                    const double A=i*UE_DOUBLE_PI/8.;
                    const V Dir(0.,cos(A),sin(A));
                    R(Scp,C+Dir*66.,C+Dir*(i%2?104.:126.),i%2?3.:5.,i%2?Saffron:Brass,4);
                }
                for(int g=-1;g<=1;g+=2)for(int i=0;i<3;++i)
                    R(Scp,C+V(0.,g*40.,-20.+i*20.),C+V(0.,g*(150.+i*15.),10.+i*35.),5.-1.*i,Nickel,4);

                // --- west story, upper wing: wayfinding pylon with lit strip, cream directory faces and a
                // saffron chevron toward the walk; open teak coach bench facing the walk
                const int Way=Mk(ENightPart::Prop);
                D(Way,3120.,1140.,120.,10.,30.,120.,Slate);
                B(Way,3120.,1140.,6.,13.,34.,6.,Brass);
                B(Way,3120.,1140.,124.,12.,32.,4.,Brass);
                B(Way,3120.,1140.,230.,13.,32.,10.,Brass);
                R(Way,V(3120.,1140.,240.),V(3120.,1140.,254.),18.,Saffron,8);
                R(Way,V(3120.,1140.,254.),V(3120.,1140.,266.),9.,Brass,6);
                for(int g=-1;g<=1;g+=2)
                {
                    B(Way,3120.+g*10.5,1140.,190.,1.,26.,28.,Cream);
                    B(Way,3120.+g*10.5,1140.,80.,1.,24.,50.,Cream);
                    B(Way,3120.+g*12.,1140.,146.,1.,24.,3.,GlassLit);
                    R(Way,V(3120.+g*12.,1160.,172.),V(3120.+g*12.,1120.,192.),3.,Saffron,4);
                    R(Way,V(3120.+g*12.,1160.,212.),V(3120.+g*12.,1120.,192.),3.,Saffron,4);
                }
                const int Bn=Mk(ENightPart::Prop);
                D(Bn,2960.,1130.,24.,90.,22.,24.,Teak);
                D(Bn,2960.,1141.,78.,90.,3.,32.,Teak);
                B(Bn,2960.,1128.,50.,86.,18.,2.,Velvet);
                B(Bn,2960.,1137.,84.,86.,2.,22.,Velvet);
                R(Bn,V(2870.,1105.,8.),V(3050.,1105.,8.),2.5,Brass,4);
                for(int g=-1;g<=1;g+=2)
                {
                    R(Bn,V(2960.+g*90.,1139.,48.),V(2960.+g*90.,1139.,74.),3.,Brass,6);
                    R(Bn,V(2960.+g*90.,1139.,74.),V(2960.+g*90.,1097.,74.),3.,Brass,6);
                }
            }
        }
    };
}

void Skyhotel(FNightLandscape& Site,FVector Origin,double Yaw)
{
    using namespace SkyhotelArt;
    // Leave the solid marble slightly proud of the foundation. The
    // floor owns the chest traces, including at the outside entrances.
    Kit K(Site,Origin+FVector(0,0,9.),Yaw);
    FHotel H(K);
    H.Build();
}
}
