#include "NightStructure.h"
#include "NightLandscape.h"
#include "NightSunshade.h"

// Grand Sunspire, Goldwind. Local +X is north on the HUD and the taxi approach.
namespace ShoalArt
{
void SunspireHerons(FNightBuild& K,int Basin,FVector Base,double Extent);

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
    constexpr double BalconyRadius(int Level){return Level<=7?330.:300.;}
    constexpr double DoorH=260., DoorW=220.;

#include "NightSkyPrint.inl"
#include "NightSkyLetters.inl"
#include "NightSkyDetails.inl"
#include "NightSkyStairs.inl"
#include "NightSkyPostcards.inl"
#include "NightSkyRelief.inl"
#include "NightSkyRooms.inl"
#include "NightSkyBar.inl"
#include "NightSkyLounger.inl"
#include "NightSkyPool.inl"
#include "NightSkyMeridian.inl"
#include "NightSkyWelcome.inl"
#include "NightSkyBotany.inl"

    struct FHotel
    {
        Kit& K;
        FCeilingPlan Ceilings;
        int SkyTiles[2][2]={{INDEX_NONE,INDEX_NONE},{INDEX_NONE,INDEX_NONE}};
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
            Fanlight(K,Id,V(X,Y,Base),N,Balcony);
            for(double Xc:{X0+PierW*.5,X1-PierW*.5})
                GuestReeds(K,Id,V(Xc,Y,Base),N,Balcony);
            return Id;
        }

        // One landing per level on each side. Keep the return flight over
        // the stair footprint, clear of the doors into the entrance halls.
        int StairWing(int Side,int Level,int Below,TArray<V>& Route)
        {
            const double Base=Level*Step,S=Side,Rise=Step*.5,Mid=Base+Rise;
            const double Out=S>0?0.:UE_DOUBLE_PI;
            const int Lift=K.Stairs(V(S*1710.,-185.,Base),Out,480.,Rise,290.,SkyTread,JadeDark);
            K.RestOn(Lift,Below);
            const int Turn=K.Panel(ENightPart::Floor);
            K.RestOn(Turn,Lift);
            K.Solid(Turn,V(S*2365.,0,Mid-10.),V(175,360,10),Marble);
            K.Box(Turn,V(S*2365.,0,Mid-24.),V(171,356,4),SkySoffit);
            const int Return=K.Stairs(V(S*2190.,185.,Mid),Out+UE_DOUBLE_PI,480.,Rise,290.,SkyTread,JadeDark);
            K.RestOn(Return,Turn);
            // Flat quads for inlay and openwork: corners are wound clockwise from
            // the side the face is seen from, so the X mirror stays solid.
            auto Face=[&](int Id,V A,V B,V C,V D,const Ink&Dye,const V&Facing)
            {
                if(((B-A)^(C-A)).Dot(Facing)<0.){const V T=B;B=D;D=T;}
                K.Small(Id,[&](Reef::FReefMesh& Mesh)
                {
                    Mesh.Quad(K.At(A),K.At(B),K.At(C),K.At(D),Dye);
                });
            };
            // The open balusters belong to the steps, so they come down
            // with the flight. A single tilted box catches the player.
            auto Rails=[&](int Id,V Foot,V End,const Ink&Enamel)
            {
                const V Rail=End-Foot;
                const FQuat Frame=Rail.Rotation().Quaternion();
                const V Up=Frame.GetAxisZ();
                const double Dir=Rail.X>0.?1.:-1.;
                const FQuat Twist=FQuat(V::UpVector,UE_DOUBLE_PI*.25);
                for(int Edge:{-1,1})
                {
                    const V A=Foot+V(0,Edge*141,0),B=End+V(0,Edge*141,0);
                    K.Block(Id,(A+B)*.5+V(0,0,42),V(Rail.Size()*.5-13.,4.,37.),Frame);
                    K.Rod(Id,A+V(0,0,88),B+V(0,0,88),5.,Brass,6);
                    K.Rod(Id,A+V(0,0,30),B+V(0,0,30),3.,Jade,4);
                    for(int I=1;I<6;++I)
                    {
                        const V P=A+Rail*(I/6.);
                        K.Rod(Id,P,P+V(0,0,90),3.,JadeDark,5);
                    }
                    // The existing stringer is ten centimetres wide and
                    // runs from +6 to -24 in the flight's tilted frame.
                    const V Span=(A+B)*.5;
                    const double Len=Rail.Size()*.5-7.;
                    K.Box(Id,Span+Up*5.3,V(Len,5.8,1.45),Brass,Frame);
                    K.Box(Id,Span-Up*8.,V(Len,5.3,6.),Enamel,Frame);
                    K.Box(Id,Span-Up*23.,V(Len,5.7,1.6),Brass,Frame);
                    // Carved brass newel wrapping each end baluster: diamond plinth,
                    // twisted shaft, enamel collar and diamond cap.
                    auto Newel=[&](V P)
                    {
                        K.Box(Id,P+V(0,0,5.),V(11.,11.,5.),Brass,Twist);
                        K.Box(Id,P+V(0,0,50.),V(6.4,6.4,40.),Brass,Twist);
                        K.Box(Id,P+V(0,0,58.),V(9.5,9.5,4.),Enamel);
                        K.Box(Id,P+V(0,0,93.),V(9.2,9.2,5.),Brass,Twist);
                    };
                    Newel(A);
                    Newel(B);
                    // Wrought openwork in the railing plane between balusters:
                    // brass diamonds with an enamel heart alternate with fans.
                    const V Skin=V(0,Edge*.8,0);
                    auto Bar=[&](V P,V Q,double W,const Ink&Dye)
                    {
                        const V Lg=Q-P,Wd=V(-Lg.Z,0.,Lg.X).GetSafeNormal()*(W*.5);
                        Face(Id,P+Wd+Skin,Q+Wd+Skin,Q-Wd+Skin,P-Wd+Skin,Dye,V(0,Edge,0));
                        Face(Id,P+Wd-Skin,Q+Wd-Skin,Q-Wd-Skin,P-Wd-Skin,Dye,V(0,-Edge,0));
                    };
                    auto Plate=[&](V P,V Q,V R,V T,const Ink&Dye)
                    {
                        Face(Id,P+Skin,Q+Skin,R+Skin,T+Skin,Dye,V(0,Edge,0));
                        Face(Id,P-Skin,Q-Skin,R-Skin,T-Skin,Dye,V(0,-Edge,0));
                    };
                    for(int Bay=0;Bay<6;++Bay)
                    {
                        const V P0=A+Rail*(Bay/6.),P1=A+Rail*((Bay+1)/6.),M=(P0+P1)*.5;
                        if(Bay%2==0)
                        {
                            const V Top=M+V(0,0,80.),Right=M+V(Dir*26.,0,58.),Bottom=M+V(0,0,36.),Left=M+V(-Dir*26.,0,58.);
                            // Thread the enamel lozenge onto a pin through both rails.
                            Bar(M+V(0.,0.,30.),M+V(0.,0.,46.),2.7,Brass);
                            Bar(M+V(0.,0.,70.),M+V(0.,0.,88.),2.7,Brass);
                            Bar(Top,Right,2.4,Brass);
                            Bar(Right,Bottom,2.4,Brass);
                            Bar(Bottom,Left,2.4,Brass);
                            Bar(Left,Top,2.4,Brass);
                            Plate(M+V(0,0,70.),M+V(Dir*11.,0,58.),M+V(0,0,46.),M+V(-Dir*11.,0,58.),Enamel);
                        }
                        else
                        {
                            const V Hub=M+V(0,0,32.);
                            V Prev=Hub;
                            for(int J=0;J<4;++J)
                            {
                                const double Fx=(J<2?-1.:1.)*(J==0||J==3?.6:.28),Fz=J==0||J==3?.8:.96;
                                const V Tip=Hub+V(Dir*Fx,0.,Fz)*46.;
                                Bar(Hub,Tip,2.2,Brass);
                                if(J)Bar(Prev,Tip,2.4,Brass);
                                Prev=Tip;
                            }
                        }
                    }
                }
                StairRunner(K,Id,Foot,End,Enamel);
            };
            Rails(Lift,V(S*1710.,-185.,Base),V(S*2190.,-185.,Mid),Livery(Level));
            Rails(Return,V(S*2190.,185.,Mid),V(S*1710.,185.,Base+Step),Livery(Level+1));
            // A compass sun set into the stone at the turn, with a
            // spoked lamp on the underside panel seen from the floor below.
            const double Q=.70710678118654752;
            const double Cx[8]={1.,Q,0.,-Q,-1.,-Q,0.,Q},Cy[8]={0.,Q,1.,Q,0.,-Q,-1.,-Q};
            const Ink Here=Livery(Level),Next=Livery(Level+1);
            const V UpFace=V(0.,0.,1.),DownFace=V(0.,0.,-1.);
            auto Ring=[&](double X,double R1,double R2,double Z,const Ink&Dye,int Parity,const V&Facing)
            {
                for(int k=0;k<8;++k)
                {
                    if(k%2!=Parity)continue;
                    const int n=(k+1)%8;
                    Face(Turn,V(S*(X+R1*Cx[k]),R1*Cy[k],Z),V(S*(X+R1*Cx[n]),R1*Cy[n],Z),
                        V(S*(X+R2*Cx[n]),R2*Cy[n],Z),V(S*(X+R2*Cx[k]),R2*Cy[k],Z),Dye,Facing);
                }
            };
            auto Ray=[&](double X,int k,double R1,double R2,double W1,double W2,double Z,const Ink&Dye,const V&Facing)
            {
                const V d=V(S*Cx[k],Cy[k],0.),p=V(-S*Cy[k],Cx[k],0.),c=V(S*X,0.,Z);
                Face(Turn,c+d*R1+p*W1,c+d*R1-p*W1,c+d*R2-p*W2,c+d*R2+p*W2,Dye,Facing);
            };
            Face(Turn,V(S*2411.,0.,Mid+.4),V(S*2425.,14.,Mid+.4),V(S*2439.,0.,Mid+.4),V(S*2425.,-14.,Mid+.4),Brass,UpFace);
            Ring(2425.,14.,24.,Mid+.4,Here,0,UpFace);
            Ring(2425.,14.,24.,Mid+.4,Next,1,UpFace);
            for(int k=0;k<8;++k)
                Ray(2425.,k,27.,k%2?62.:80.,k%2?4.:5.,1.,Mid+.4,k%2?Next:Brass,UpFace);
            if(Level)SkyLandingLamp(K,Turn,S,Mid-28.);
            else
            {
                Face(Turn,V(S*2351.,0.,Mid-28.4),V(S*2365.,14.,Mid-28.4),V(S*2379.,0.,Mid-28.4),V(S*2365.,-14.,Mid-28.4),Brass,DownFace);
                for(int k=0;k<8;++k)
                    Ray(2365.,k,18.,k%2?46.:66.,k%2?3.5:5.,1.,Mid-28.4,Brass,DownFace);
            }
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
            const double Mid=H+190.;
            const Ink Here=Livery(Level);
            const FQuat DiamondX=FQuat(V::ForwardVector,UE_DOUBLE_PI*.25),DiamondY=FQuat(V::RightVector,UE_DOUBLE_PI*.25),
                DiamondZ=FQuat(V::UpVector,UE_DOUBLE_PI*.25);
            if(Level)K.RestOn(Frame,LandingSupport);
            for(int E:{-1,1})
            {
                // Jade piers with one broad gilt spine run the full
                // height of the stair tower on both sides of the sign.
                K.Solid(Frame,V(S*2516,E*350,H+190),V(31,30,190),SkyJade);
                K.Box(Frame,V(S*2548,E*350,H+190),V(5,21,175),JadeDark);
                K.Box(Frame,V(S*2554,E*350,H+190),V(2,7,161),Saffron);
                for(int Flute:{-1,1})
                    K.Box(Frame,V(S*2554,E*350+Flute*15,H+190),V(1.5,2,161),Brass);
                K.Box(Frame,V(S*2516,E*350,H+17),V(39,39,17),Jade);
                K.Box(Frame,V(S*2516,E*350,H+33),V(44,44,4),Saffron);
                K.Box(Frame,V(S*2516,E*350,H+365),V(40,40,15),JadeDark);
                K.Solid(Frame,V(S*2340,E*355,H+226),V(150,8,46),JadeDark);
                K.Box(Frame,V(S*2340,E*355,H+276),V(151,11,5),Brass);
                // Landing-level treatment: livery enamel on the stair-facing and
                // landing-facing faces, JadeDark outside, brass diamonds, stepped
                // brass shoulders and skirting where the pier meets the landing.
                K.Box(Frame,V(S*2483.,E*350.,Mid+5.),V(2.,19.,150.),Here);
                K.Box(Frame,V(S*2481.,E*350.,Mid+150.),V(2.,12.,12.),Brass,DiamondX);
                K.Box(Frame,V(S*2504.,E*318.5,Mid+5.),V(15.,1.5,150.),Here);
                K.Box(Frame,V(S*2504.,E*316.5,Mid+150.),V(12.,2.,12.),Brass,DiamondY);
                K.Box(Frame,V(S*2516.,E*382.,Mid+5.),V(19.,2.,150.),JadeDark);
                FSkyFace::Wall(K,Frame,V(S*2516.,E*384.,H),V(0,E,0)).Rect(-6.,52.,6.,318.,1.,Saffron);
                K.Box(Frame,V(S*2483.,E*350.,Mid+86.),V(8.,30.,5.),Brass);
                K.Box(Frame,V(S*2483.,E*350.,Mid+94.),V(4.,30.,2.),Brass);
                K.Box(Frame,V(S*2504.,E*319.,Mid+86.),V(18.,5.,5.),Brass);
                K.Box(Frame,V(S*2483.,E*350.,Mid+4.),V(8.,30.,4.),Brass);
                // Bracket lantern on the landing-facing face, sconce outside.
                K.Box(Frame,V(S*2516.,E*318.5,Mid+149.),V(6.,1.5,12.),Brass);
                K.Box(Frame,V(S*2516.,E*304.,Mid+155.),V(2.,14.,2.),Brass);
                K.Box(Frame,V(S*2516.,E*288.,Mid+150.5),V(10.,10.,2.5),Brass);
                K.Rod(Frame,V(S*2516.,E*288.,Mid+127.),V(S*2516.,E*288.,Mid+148.),7.5,GlassLit,6);
                K.Box(Frame,V(S*2516.,E*288.,Mid+125.),V(11.,11.,2.),Brass,DiamondZ);
                K.Rod(Frame,V(S*2516.,E*288.,Mid+116.),V(S*2516.,E*288.,Mid+123.),2.5,Brass,4);
                K.Box(Frame,V(S*2516.,E*383.,Mid+150.),V(8.,2.,14.),Brass);
                K.Box(Frame,V(S*2516.,E*387.,Mid+150.),V(5.,2.,9.),GlassLit);
            }
            K.Solid(Frame,V(S*2533,0,H+224),V(9,322,54),Jade);
            K.Box(Frame,V(S*2533,0,H+281),V(16,322,5),Brass);
            K.Box(Frame,V(S*2539,0,H+171),V(16,322,5),Saffron);
            for(int I=-3;I<=3;++I)
            {
                K.Box(Frame,V(S*2544,90*I,H+224),V(5,21,21),JadeDark,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
                K.Box(Frame,V(S*2549,90*I,H+224),V(3,13,13),I?Brass:GlassLit,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
            }
            LandingSigns(K,Frame,Side,Level,Livery(Level),Livery(Level+1));
            SkyLandingTrim(K,Frame,S,H);
            return Frame;
        }

        void Furnish(int Level,int Side,int Index,int Floor,double X,double Base)
        {
            const Ink Accent[6]={Velvet,Jade,JadeDark,Slate,Saffron,Coral};
            const Ink Cloth[6]={Linen,Cream,Linen,Marble,Linen,Cream};
            const int Ci=(Level+Index*2+(Side>0?1:0))%6,Type=RoomType(Level,Side,Index);
            const Furnishings Room{K,Ceilings,Floor,X,Base,double(Side),Index%2?1.:-1.,Accent[Ci],Cloth[Ci]};
            const int P=Room.Group();
            Ceilings.Finishes.Add({X,double(Side),Base,Type});
            Room.Inlay(Type);
            switch(Type)
            {
            case 0: Room.Bedroom(P);break;
            case 1: Room.Library(P,Ci);break;
            case 2: Room.Concierge(P);break;
            case 3: Room.Kitchen(P);break;
            case 4: Room.Cafe(P);break;
            case 5: Room.Recital(P);break;
            case 6: Room.Bath(P);break;
            default:Room.Study(P);break;
            }
            if(Type==6 || (Level%3==1 && Type!=3 && Type!=4))Room.Palm();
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
            // Upper bays share one warm dusk. The floor colour survives
            // in the water and in a narrow inlay on each clay pilaster.
            const Ink Sea=Level?SkyBlend(C,Ink(0x8e2c2c,.7f),.5f):C;
            if(Level)SkyEndFacing(K,Part,X,U,Side,H);
            for(int Sign:{-1,1})
            {
                B(1,405*Sign,-7,7,16,179,JadeDark);
                B(8,405*Sign,-6,3,6,161,Saffron);
                B(4,316*Sign,-3,6,39,126,Level?SkyClay:C);
                if(Level)B(10,316*Sign,-3,1,17,108,C);
                B(12,316*Sign,-7,4,5,96,Brass);
                B(13,316*Sign,15,4,12,36,GlassLit);
            }
            if(!Level)
            {
                SkyArrivalMural(K,Part,X,U,Side,H);
                return;
            }
            B(0,0,0,7,226,130,Teak);
            B(8,0,0,4,218,122,Brass);
            B(13,0,0,3,211,115,SkyClay);
            SkyDuskField(K,Part,Mid+V(U*17.,0.,0.),U,C);
            const V Ctr=Mid+V(U*18.,0.,-27.);
            K.Rod(Part,Ctr-V(U*2.5,0.,0.),Ctr+V(U*4.,0.,0.),92,Ink(0xf0b443,.5f,.3f,.1f),20);
            for(int I=-6;I<=6;++I)
            {
                const double A=.225*I;
                const V Ray(0,sin(A),cos(A));
                K.Rod(Part,Ctr+Ray*98.,Ctr+Ray*(I%2?117.:133.),3.,Saffron,4);
            }
            B(21,0,-69,6,211,46,Sea);
            for(int I=0;I<4;++I)B(28,0,-39-I*18,2,117-I*24,3,Saffron);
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
            if(Type==2)
            {
                SkyPorterWall(K,Id,X,Side,Base,Facing,Facing==-ArtWall);
                if(Facing==-ArtWall)return;
            }
            if(Facing!=-ArtWall)
            {
                // Ribbed opal wall lights over the furniture, clear of
                // the bookcase, the hanging pans and the spa screen.
                if(Type==6)return;
                if(Type==3)
                {
                    Galley(K,Id,X,Side*668.,Base,Facing,Side);
                    return;
                }
                const double Height=Base+(Type==1?289.:227.);
                for(double Station:{553.,997.})
                {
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
            if(Type==4)CoffeeHouse(K,Id,X,Side*849.,Base+206.,Facing);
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

        void GuestFloor(int Level,int Deck,const TArray<V>& North,const TArray<V>& South,TArray<int>& Lintels)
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
                    Ceilings.Add(Rf,V(Cs[i],Side*Yc,Base-Slab*.5),V(W*.5,Yh,Slab*.5));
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
                        Ceilings.Add(Top,V(e*X,Side*Yc,Base+Step-10.),V(Radius,Yh,10.));
                        K.Solid(Top,V(e*X,Side*Yc,Base+Step-10.),V(Radius,Yh,10.),Marble);
                        K.Solid(Top,V(e*X,Side*1268,Base+Step+39.),V(Radius,12,39),JadeDark);
                        K.Box(Top,V(e*X,Side*1268,Base+Step+80.),V(Radius,15,4),Brass);
                        if(Level==Storeys-1)
                        {
                            K.Solid(Top,V(e*850,Side*Yc,Base+Step+39.),V(10,Yh-21,39),JadeDark);
                            K.Box(Top,V(e*850,Side*Yc,Base+Step+80.),V(14,Yh-22,4),Brass);
                            SkyTiles[Side>0][e>0]=Top;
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
                    if(RoomType(Level,Side,i)==2)SkyPorterWindow(K,Window,X,N,Base,Level%2==1);
                    Colonnade(Level,Side,i,X,Window,Fl[Si][i]);
                    K.Chest(V(X,Side*1020.,Base),-Side*UE_DOUBLE_PI*.5,Fl[Si][i]);
                    Furnish(Level,Side,i,Fl[Si][i],X,Base);
                    // Test each room from both entrances, independently.
                    for(auto* Path:{&North,&South})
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
                const bool Lobby=!Level && Dir>0;
                const Ink Paving=Level?SkySandstone:Lobby?SkyLimestone:Marble;
                K.Solid(Floor,V(S*(Start+1710.)*.5,D*790,H-10),V((1710.-Start)*.5,490,10),Paving);
                if(End>1710.)
                    K.Solid(Floor,V(S*(End+1710.)*.5,D*835,H-10),V((End-1710.)*.5,445,10),Paving);
                if(Level)SkyDeckMargin(K,Floor,S,D,H,Start,End);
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
                if(Level)SkyParapetCourse(K,Rail,S,D,H,Start,End,Level==3 || Level==6);
                if(Lobby)
                {
                    SkyLobbyParapet(K,Rail,V(S*2150.,1258.,H),V(0,-1,0),430.,R);
                    SkyLobbyParapet(K,Rail,V(S*2155.,408.,H),V(0,1,0),425.,86.);
                }
                // Paired fluted columns and a shade band follow each
                // step of the silhouette. Keep the doorway unobstructed.
                for(int I=0;I<2;++I)
                {
                    const double U=End-57.,Y=D*(I?1204.:453.);
                    const int Pillar=K.Panel(ENightPart::Masonry);
                    K.RestOn(Pillar,Floor);
                    const double Top=Level==3||Level==6||Level==10?144.:360.;
                    K.Solid(Pillar,V(S*U,Y,H+Top*.5),V(26,26,Top*.5),SkyJade);
                    SkyColumnReeds(K,Pillar,V(S*U,Y,H),S,D,Top,!Level);
                    K.Box(Pillar,V(S*U,Y,H+12),V(35,35,12),Jade);
                    K.Box(Pillar,V(S*U,Y,H+Top-16),V(34,34,12),JadeDark);
                    K.Box(Pillar,V(S*U,Y,H+Top-4),V(41,41,4),Brass);
                    if(Top<180.)K.Rod(Pillar,V(S*U,Y,H+Top),V(S*U,Y,H+Top+54),18,GlassLit,8);
                    else if(!I)
                    {
                        const Ink Lintel=Lobby?Ink(0xd9a04a,.5f,.25f,.08f):Coral;
                        K.Box(Pillar,V(S*(U+23),D*832,H+345),V(32,420,15),Lintel);
                        K.Box(Pillar,V(S*(U+48),D*832,H+327),V(10,420,4),Saffron);
                        K.Box(Pillar,V(S*Left,D*1248,H+345),V(Half,32,15),Lintel);
                        K.Box(Pillar,V(S*Left,D*1276,H+328),V(Half,10,4),Saffron);
                        if(Lobby)SkyEntranceFrieze(K,Pillar,S,H,End);
                    }
                }
                if(Dir<0 && !Level)HeronWalk(K,Floor,V(S*Left,-730.,H));
                if(Dir<0 && Level==1)PoolCeiling(K,Floor,V(S*Left,-746.,H-20.));
                if(Dir>0 && Level==1)SkyLobbySoffit(K,Floor,S,H-20.);
                if(!Level && Dir>0)Portico(Side,Floor);
                else if(Level==3 || Level==6)
                    Setback(Side,Dir,Level,H,Level==3?2130.:1710.,End,Floor);
                else if(End-Start>610.)
                {
                    const int Bed=K.Panel(ENightPart::Prop);
                    K.RestOn(Bed,Floor);
                    const V P(S*Left,D*1090,H);
                    if(!Level)
                    {
                        K.Block(Bed,P+V(0,0,34.),V(Half*.52,78,34.));
                        SunspireHerons(K,Bed,P,Half*.52);
                        continue;
                    }
                    const double Span=Half*.52;
                    const int Tone=(Level+int(Side>0)+int(Dir>0))%3;
                    const Ink Hue[]={Ink(0xff6928,.47f,.05f,.2f),Ink(0xee3a62,.5f,.04f,.2f),Ink(0xffc144,.52f,.03f,.18f)};
                    K.Solid(Bed,P+V(0,0,32),V(Span,76,32),Level%2?Coral:Teak);
                    K.Box(Bed,P+V(0,0,7.),V(Span+4.,79.,7.),JadeDark);
                    K.Box(Bed,P+V(0,0,16.),V(Span+2.,77.,2.),Brass);
                    K.Box(Bed,P+V(0,0,56.),V(Span+2.,77.,2.),Brass);
                    K.Box(Bed,P+V(0,0,65.),V(Span+7.,83.,5.),Cream);
                    K.Box(Bed,P+V(0,0,72.),V(Span-10.,66.,3.),Soil);
                    for(double EndCap:{-1.,1.})
                        for(int I=-2;I<=2;++I)
                        {
                            const V Tile=P+V(Span*I*.38,EndCap*77.,36.);
                            const FQuat Rot(V::RightVector,.25*UE_DOUBLE_PI);
                            K.Box(Bed,Tile,V(12.,2.,12.),Saffron,Rot);
                            K.Box(Bed,Tile+V(0,EndCap*2.,0),V(9.8,1.,9.8),I%2?JadeDark:Jade,Rot);
                        }
                    // Alternate clusters on the two stair towers. At the
                    // upper setbacks a shorter planter holds three clumps.
                    const int N=Span>260.?2:1;
                    for(int I=-N;I<=N;++I)
                    {
                        const double Seed=I*5.2+Level*.73+Side*1.7+Dir*.83;
                        const V Root=P+V((Span-64.)*I/N,sin(Seed)*12.,74.);
                        const double Height=80.+25.*cos(Seed)+12.*(I==0);
                        Fronds(Bed,Root,64.+10.*sin(Seed*5.),Height,10.,8,Seed);
                        const double Angle=.72*cos(Seed)+Dir*.33+(I==N || (!I && Side<0)?UE_DOUBLE_PI:0.);
                        CraneFlower(K,Bed,Root,Angle,Height+15.,Hue[I==1?(Tone+1)%3:Tone]);
                        if(I<N)
                            CoverLeaves(K,Bed,P+V((Span-64.)*(I+.5)/N,-Dir*12.,72.),Seed*1.7);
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
            TArray<V> North,South;
            TArray<int> Posts;
            TArray<int> Mounts[2];
            int Tower[2]={INDEX_NONE,INDEX_NONE};
            for(int S:{-1,1})
            {
                auto& Path=S>0?North:South;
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
                    FMeridian Rose{K,Deck,H};
                    for(double X:{-1.,1.})
                    {
                        for(double Y:{-1.,1.})Rose.Quarter(SkyTiles[Y>0.][X>0.],X,Y);
                        Rose.Approach(X);
                    }
                    // The thin clock hands and sign filigree form the
                    // signature at a distance. Retain their contrast.
                    const TGuardValue<bool> Outline(K.Landmark,true);
                    SunCrown(Deck,H);
                    Marquee(1,Mounts[0]);
                    Marquee(-1,Mounts[1]);
                    for(int S:{-1,1})
                    {
                        K.Chest(V(S*905.,0,H),S>0?0.:UE_DOUBLE_PI,Deck);
                        auto& Path=S>0?North:South;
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
                GuestFloor(Level,Deck,North,South,Posts);
                // Two independent towers and the lintels above the rooms
                // carry each gallery. Opening one wall cannot drop a floor.
                for(int S:{-1,1})
                {
                    int& Leg=Tower[S>0?0:1];
                    Leg=Lantern(S,Level,Leg);
                    if(Level==2 || Level==5 || Level==8)Mounts[S>0?0:1].Add(Leg);
                    Posts.Add(Leg);
                    const int Flight=StairWing(S,Level,Deck,S>0?North:South);
                    Posts.Add(Flight);
                    Veranda(S,Level,Deck);
                }
            }
            Ceilings.Attach(K);
        }

        // The window, flutes and moulding break together per suite. A
        // balcony has its own slab, supported by this room alone.
        void Colonnade(int Level,int Side,int Bay,double Centre,int Front,int Floor)
        {
            const double Base=Level*Step,S=Side;
            const bool Low=Level<=7,Up=(Level==7 || Level==10);
            const int Last=Low?2:1;
            int Id=Front;
            auto B=[&](double x,double y,double z,double hx,double hy,double hz,Ink c){K.Box(Id,V(x,S*y,Base+z),V(hx,hy,hz),c);};
            auto D=[&](double x,double y,double z,double hx,double hy,double hz,Ink c){K.Solid(Id,V(x,S*y,Base+z),V(hx,hy,hz),c);};
            auto R=[&](V a,V b,double r,Ink c,int n=6){a.Y*=S;b.Y*=S;a.Z+=Base;b.Z+=Base;K.Rod(Id,a,b,r,c,n);};

            auto Band=[&](double Inset,double Y,double Z,double Depth,double Height,Ink Coat,bool Solid=false)
            {
                const double Start=Centre-430.+(Bay==0?Inset:0.);
                const double End=Centre+430.-(Bay==Last?Inset:0.);
                auto Segment=[&](double From,double To)
                {
                    const double CentreX=(From+To)*.5,HalfX=(To-From)*.5;
                    if(Solid)D(CentreX,Y,Z,HalfX,Depth,Height,Coat);
                    else B(CentreX,Y,Z,HalfX,Depth,Height,Coat);
                };
                // The projecting floor above replaces these courses.
                // A continuous cap lay flush in the balcony, causing a
                // flashing gold stripe and a ledge after demolition.
                if(Level%2==0 && Level+1<Storeys && Z-Height>=WallH)
                {
                    const double Next=BalconyRadius(Level+1);
                    Segment(Start,Centre-Next);
                    Segment(Centre+Next,End);
                }
                else Segment(Start,End);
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
                PierMedal(K,Id,x,S,Base,Level);
            }
            if(Level%2==0)return;
            Id=K.Panel(ENightPart::Masonry);
            K.RestOn(Id,Floor);
            const double HX=BalconyRadius(Level),x=Centre;
            D(x,1395.,-10.,HX,115.,10.,Marble);
            DoorSaddle(K,Floor,x,S,Base);
            BalconyMosaic(K,Id,x,S,Base,HX,Level,Bay);
            B(x,1380.,-24.,HX-40.,100.,4.,Jade);
            B(x,1390.,-31.,HX-90.,110.,3.,Saffron);
            // low shootable balustrade for cover
            D(x,1502.,48.,HX,6.,48.,Cream);
            B(x,1502.5,94.5,HX,8.5,1.5,JadeDark);
            B(x,1503.5,100.,HX,9.5,4.,Brass);
            B(x,1508.5,50.,HX-10.,1.5,22.,JadeDark);
            B(x,1511.,73.5,HX-10.,2.,1.5,Brass);
            B(x,1511.,26.5,HX-10.,2.,1.5,Brass);
            B(x,1509.5,9.5,HX-10.,2.5,3.5,Jade);
            B(x,1511.,14.,HX-10.,3.,1.,Brass);
            const int Style=(Level/2)%3;
            const V Anchor(x,0,Base);
            RailFans(K,Id,Anchor,S,HX,Style);
            BalconyCheeks(K,Id,Anchor,S,HX);
            BalconyCoffer(K,Id,Anchor,S,HX);
            B(x,1495.,52.,HX-10.,1.,8.,Saffron);
            for(int Sg=-1;Sg<=1;Sg+=2)
            {
                const double ex=x+Sg*(HX-5.);
                D(ex,1395.,40.,5.,105.,40.,Cream);
                B(ex,1395.,83.,4.5,110.,3.,Brass);
                B(ex-Sg*5.,1395.,52.,1.,90.,5.,Jade);
                B(ex,1503.,102.5,4.5,8.5,5.5,JadeDark);
                B(ex,1502.,109.5,3.5,8.,1.5,Brass);
            }
            // Keep every leaf clear of the sprint path through the doorway.
            if((Level+Bay+(Side>0?1:0))%2==0)
            {
                const V Pot(x+(HX-24.)*5./6.,S*1447.,Base+1.45);
                const V Root=PorchFlowers(K,Id,Pot,S,Style);
                Fronds(Id,Root,32.,39.,6.,9,Level*.7+Bay*.53);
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
            // Dial enamels: warm ivory field, oxblood chapter ring, amber hand glow.
            const Ink Enamel(0xf4ecd8,.32f,.04f),Chapter(0x7a1b38,.5f,.08f),HandGlow(0xffb648,.3f,.0f,.9f);
            auto& Craft=K.Art(Id);

            // stepped coral plinth (blocking), 740 footprint max
            S(0,0,Base+30.,370.,370.,30.,Coral);
            S(0,0,Base+62.,330.,330.,4.,Brass);
            S(0,0,Base+95.,300.,300.,30.,CoralLight);
            S(0,0,Base+127.,265.,265.,4.,Jade);

            // tower shaft (blocking) with saffron and brass banding
            const double S0=Base+130.,SH=520.,SZ=S0+SH*.5;
            S(0,0,SZ,230.,230.,SH*.5,SkyCrownJade);
            B(0,0,S0+90.,236.,236.,8.,Saffron);
            B(0,0,S0+180.,236.,236.,8.,Brass);
            B(0,0,S0+420.,236.,236.,8.,Saffron);
            // jade corner fins on shaft
            for(int Sx=-1;Sx<=1;Sx+=2)for(int Sy=-1;Sy<=1;Sy+=2)
                B(Sx*222.,Sy*222.,SZ,10.,10.,SH*.5,JadeDark);

            // Four enamel dials at Zc, each reading ten past ten. T is the
            // viewer's right on every face, so no dial is mirrored.
            const double Zc=S0+300.,F=230.;   // shaft skin offset
            const double Ma=UE_DOUBLE_PI/3.,Ha=55.*UE_DOUBLE_PI/180.;   // hand angles from twelve
            for(int f=0;f<4;++f)
            {
                const V N(f==0?V(1,0,0):f==1?V(-1,0,0):f==2?V(0,1,0):V(0,-1,0));
                const V T(N.Y,-N.X,0);
                const V U(0,0,1);
                // P: box at (a) along T, (b) along U, (d) out from the shaft skin. Q: point there.
                auto P=[&](double a,double b,double d,double ha,double hb,double hd,Ink c){
                    B(N.X*(F+d)+T.X*a,N.Y*(F+d)+T.Y*a,Zc+b,FMath::Abs(N.X*hd)+FMath::Abs(T.X*ha),FMath::Abs(N.Y*hd)+FMath::Abs(T.Y*ha),hb,c);};
                auto Q=[&](double a,double b,double d){return N*(F+d)+T*a+U*(Zc+b);};
                const V C=Q(0.,0.,15.);
                const auto Dial=K.Turn(FQuat(T,UE_DOUBLE_PI*.5));
                // slate backing meets the shaft skin, brass frame around it
                B(N.X*(F+4.),N.Y*(F+4.),Zc,f<2?4.:F-10.,f<2?F-10.:4.,F-25.,Slate);
                P(0.,F-25.,10.5,F-6.,4.,2.5,Brass);P(0.,25.-F,10.5,F-6.,4.,2.5,Brass);
                P(F-10.,0.,10.5,4.,F-29.,2.5,Brass);P(10.-F,0.,10.5,4.,F-29.,2.5,Brass);
                // ivory enamel dial, turned brass bezel and oxblood chapter ring
                K.Rod(Id,Q(0.,0.,8.),C,150.,Enamel,24);
                Craft.Hoop(K.At(C),156.,8.,Brass,36,5,Dial);
                Craft.Hoop(K.At(C),135.,5.,Chapter,36,4,Dial);
                // Face the lettering towards the viewer on all four sides.
                // The dial sits 15 cm proud of the masonry, behind the hands.
                const V Ra=K.Heading.RotateVector(T),Out=K.Heading.RotateVector(N);
                const FSignPaint Digits{Craft,K.At(Q(0.,0.,15.84)),Ra,Out};
                const Ink Midnight(0x311e32,.4f),Blue(0x0c4d64,.38f,.16f);
                // The sign is at eye level on the roof. Left and right
                // reverse when you come up the opposite set of stairs.
                const double Eye=Base+172.-Zc;
                P(0.,Eye,1.5,205.,30.,1.5,Brass);
                P(0.,Eye,4.0,200.,26.,1.,Blue);
                const FSignPaint Guide{Craft,K.At(Q(0.,Eye,5.7)),Ra,Out};
                const Ink Lettering(0xffedc7,.42f,.05f,.32f),StepGold(0xf8be52,.32f,.26f,.46f);
                for(double Side:{-1.,1.})
                {
                    const bool ToStairs=f>=2,Pool=T.Y*Side<0.;
                    const Ink Tint=ToStairs?StepGold:Pool?Ink(0x5af0ed,.26f,.11f,.56f):HandGlow;
                    const double X=Side*(ToStairs?102.:93.);
                    const char* Place=ToStairs?(T.X*Side>0.?"NORTH":"SOUTH"):Pool?"POOL":"SUNSET";
                    const double Half=ToStairs?49.5:Pool?39.:60.;
                    if(ToStairs)
                    {
                        for(int StepIndex=0;StepIndex<3;++StepIndex)
                        {
                            const double StartX=Side*(28.+StepIndex*6.4),Rise=-10.+StepIndex*6.4;
                            Guide.Bar(StartX+Side*3.2,Rise,8.8,2.4,Tint);
                            Guide.Bar(StartX+Side*6.4,Rise+4.4,2.4,6.4,Tint);
                        }
                    }
                    Guide.Label(Place,X-Half,-12.,24.,Lettering);
                    // Raised twin chevrons and warm screws in the four corners.
                    for(double Y:{-1.,1.})
                    {
                        R(Q(Side*162.,Eye+Y*13.,6.),Q(Side*175.,Eye,6.),2.6,Tint);
                        R(Q(Side*175.,Eye+Y*13.,6.),Q(Side*188.,Eye,6.),2.6,Tint);
                        Guide.Disc(Side*194.,Y*21.,2.,Saffron,.22,8);
                    }
                    Guide.Bar(X,-19.,Half*2.,1.5,Tint);
                }
                Guide.Disc(0.,0.,23.,Brass);
                Guide.Disc(0.,0.,20.,JadeDark,.6);
                // A four-point star picks up the points of the floor compass.
                for(int Ray=0;Ray<4;++Ray)
                {
                    const double A=Ray*UE_DOUBLE_PI*.5;
                    const FVector2D Arrow(cos(A),sin(A)),Edge(-sin(A),cos(A));
                    const auto Tip=Arrow*17.,Foot=(Arrow+Edge)*4.,Foot2=(Arrow-Edge)*4.;
                    const V C0=Guide.At(0.,0.,1.1),A0=Guide.At(Tip.X,Tip.Y,1.1);
                    Craft.Quad(C0,Guide.At(Foot.X,Foot.Y,1.1),A0,Guide.At(Foot2.X,Foot2.Y,1.1),GlassLit);
                }
                // Corner straps wrap both steps, leaving a wide quiet centre.
                for(double Side:{-1.,1.})
                {
                    for(int Tier=0;Tier<2;++Tier)
                    {
                        const double Edge=Tier?300.:370.;
                        const double H=(Tier?Base+95.:Base+30.)-Zc;
                        P(Side*(Edge-13.),H,Edge-F+1.,13.,28.,1.,Brass);
                        P(Side*(Edge-9.),H,Edge-F+2.4,8.,23.,.65,JadeDark);
                        for(double Along:{-15.,15.})
                            R(Q(Side*(Edge-9.),H+Along,Edge-F+3.),Q(Side*(Edge-9.),H+Along,Edge-F+4.5),2.8,Saffron,8);
                    }
                }

                Digits.Label("12",-18.,80.,24.,Midnight);
                Digits.Label("3",83.5,-12.,24.,Midnight);
                Digits.Label("6",-7.5,-104.,24.,Midnight);
                Digits.Label("9",-98.5,-12.,24.,Midnight);
                // In each corner, wings fold around a turquoise cabochon.
                // Four shorter lines carry the pattern towards the sun and moon.
                const FSignPaint Frame{Craft,K.At(Q(0.,0.,8.8)),Ra,Out};
                for(double X:{-1.,1.})for(double Y:{-1.,1.})
                {
                    auto Line=[&](double X0,double Y0,double X1,double Y1,double W)
                    {
                        Frame.Stroke({X*X0,Y*Y0},{X*X1,Y*Y1},W,Brass);
                    };
                    Line(38.,187.,167.,187.,2.6);
                    Line(167.,187.,201.,153.,2.6);
                    Line(201.,153.,201.,18.,2.6);
                    for(int J=0;J<3;++J)
                    {
                        const double H=175.-J*10.;
                        const double Span=66.+29.*J;
                        Line(Span,H,148.-J*7.,H,3.6);
                        Line(H+14.,Span-36.,H+14.,117.-J*7.,3.6);
                    }
                    Frame.Disc(171.*X,144.*Y,21.,Brass,.5,12);
                    Frame.Disc(171.*X,144.*Y,17.,Blue,1.1,12);
                    const FSignPaint Star{Craft,K.At(Q(X*171.,Y*144.,10.8)),Ra,Out};
                    Star.Stroke({0.,-11.},{0.,11.},3.6,GlassLit);
                    Star.Stroke({-9.,0.},{9.,0.},3.6,GlassLit);
                    Frame.Disc(X*198.,Y*181.,6.,Saffron,.7,8);
                }
                // hour marks, minute ticks and jade beads on the chapter ring
                for(int k=0;k<60;++k)
                {
                    const double A=k*UE_DOUBLE_PI/30.;
                    const V D=T*sin(A)+U*cos(A);
                    if(k%5)R(Q(0.,0.,16.)+D*123.,Q(0.,0.,16.)+D*130.,1.5,Brass,4);
                    else
                    {
                        R(Q(0.,0.,16.)+D*112.,Q(0.,0.,16.)+D*130.,3.5,Brass,4);
                        K.Rod(Id,Q(0.,0.,16.)+D*135.,Q(0.,0.,22.)+D*135.,3.,Jade,4);
                    }
                }
                // hands: minute 60 degrees clockwise, hour 55 degrees counter-clockwise from twelve
                const V Minute=T*sin(Ma)+U*cos(Ma),Hour=T*(-sin(Ha))+U*cos(Ha);
                const V Hub=Q(0.,0.,19.);
                R(Hub,Hub+Minute*108.,4.,Dark,6);R(Hub,Hub-Minute*26.,4.,Dark,4);
                R(Hub,Hub+Hour*90.,6.,Dark,6);R(Hub,Hub-Hour*24.,6.,Dark,4);
                R(Hub+Minute*20.+N*3.5,Hub+Minute*102.+N*3.5,1.5,HandGlow,4);
                R(Hub+Hour*20.+N*5.5,Hub+Hour*86.+N*5.5,1.5,HandGlow,4);
                // brass hub and saffron boss
                K.Rod(Id,C,Q(0.,0.,28.),16.,Brass,10);
                K.Rod(Id,Q(0.,0.,28.),Q(0.,0.,36.),8.,Saffron,6);
                // sun above, crescent moon below: brass medallions in the spandrels
                K.Rod(Id,Q(0.,182.,8.),Q(0.,182.,15.),8.,Saffron,8);
                for(int k=0;k<6;++k)
                {
                    const double A=k*UE_DOUBLE_PI/3.;
                    const V D=T*cos(A)+U*sin(A);
                    R(Q(0.,182.,10.)+D*7.,Q(0.,182.,10.)+D*17.,2.,Brass,4);
                }
                for(int k=0;k<5;++k)
                {
                    const double A0=(60.+k*48.)*UE_DOUBLE_PI/180.,A1=(108.+k*48.)*UE_DOUBLE_PI/180.;
                    R(Q(0.,-182.,10.5)+T*(cos(A0)*11.)+U*(sin(A0)*11.),Q(0.,-182.,10.5)+T*(cos(A1)*11.)+U*(sin(A1)*11.),2.5,Brass,4);
                }
                // proud fins at the four corners of the face
                for(int Sgn=-1;Sgn<=1;Sgn+=2)
                    B(N.X*(F+5)+T.X*Sgn*(F-10),N.Y*(F+5)+T.Y*Sgn*(F-10),Zc,6.,6.,F-21.,Brass);
            }

            // ornate stepped clocktower cap (blocking)
            // Carry the shaft all the way into the cornice. Every thin
            // horizontal course here also has to stop a shot.
            S(0,0,S0+530.,222.,222.,10.,JadeDark);
            S(0,0,S0+560.,250.,250.,20.,SkyJadeDeep);
            S(0,0,S0+586.,222.,222.,6.,Brass);
            S(0,0,S0+620.,190.,190.,30.,SkyCrownJade);
            S(0,0,S0+654.,165.,165.,5.,Brass);
            // gilt lips along both edges of the cornice
            B(0,0,S0+544.,252.,252.,3.,Brass);
            B(0,0,S0+576.,252.,252.,3.,Brass);
            const V Axis=K.At(V(0.,0.,S0));
            auto At=[&](double z){return K.At(V(0.,0.,S0+z));};
            // dentil frieze under the cornice; above it an ivory frieze, an amber
            // frieze on the jade stage and a gilt half sun on each face
            for(int f=0;f<4;++f)
            {
                const V N(f==0?V(1,0,0):f==1?V(-1,0,0):f==2?V(0,1,0):V(0,-1,0));
                const V T(N.Y,-N.X,0);
                auto PB=[&](double a,double d,double z,double ha,double hd,double hz,Ink c){
                    B(N.X*d+T.X*a,N.Y*d+T.Y*a,z,FMath::Abs(N.X*hd)+FMath::Abs(T.X*ha),FMath::Abs(N.Y*hd)+FMath::Abs(T.Y*ha),hz,c);};
                for(int k=-5;k<=5;++k)PB(k*36.,225.,S0+530.,6.,4.,6.,Brass);
                SkyCrownFace(K,Id,N,S0);
            }
            // stepped jade finials bind the corners of the ziggurat
            for(int Sx=-1;Sx<=1;Sx+=2)for(int Sy=-1;Sy<=1;Sy+=2)
                SkyCrownFinial(K,Id,Sx*204.,Sy*204.,S0);
            // lantern crown: blocking jade core, lit windows and seated corner orbs
            S(0,0,S0+690.,120.,120.,35.,SkyCrownJade);
            for(int Sx=-1;Sx<=1;Sx+=2)for(int Sy=-1;Sy<=1;Sy+=2)
                R(V(Sx*100.,Sy*100.,S0+715.),V(Sx*100.,Sy*100.,S0+737.),9.,GlassLit,8);
            // glass lantern: brass base ring and ledge, lit octagonal body with brass ribs,
            // flared shoulder, cap ring, stepped roof and jade collar
            Craft.Lathe(Axis,724.,731.,50.,50.,Brass,8);
            Craft.Lathe(Axis,731.,735.,50.,44.,Brass,8);
            Craft.Lathe(Axis,735.,771.,44.,44.,GlassLit,8);
            Craft.Lathe(Axis,771.,783.,44.,50.,GlassLit,8);
            Craft.Lathe(Axis,783.,791.,50.,50.,Brass,8);
            Craft.Lathe(Axis,791.,806.,50.,22.,SkyCrownJade,8);
            Craft.Lathe(Axis,806.,812.,22.,22.,Jade,8);
            for(int k=0;k<8;++k)
            {
                const double A=k*UE_DOUBLE_PI/4.;
                R(V(cos(A)*44.,sin(A)*44.,S0+728.),V(cos(A)*44.,sin(A)*44.,S0+786.),3.,Brass,4);
            }
            // coronet: eight tapered blades springing from the cap, glass beads at the
            // outward bend threaded on a brass hoop, tips socketed into the lower collar
            const double Rib[5][2]={{42.,787.},{95.,825.},{120.,880.},{90.,925.},{12.,950.}};
            const double Blade[5]={5.,10.,11.,8.,3.};
            for(int k=0;k<8;++k)
            {
                const double A=k*UE_DOUBLE_PI/4.,Ca=cos(A),Sa=sin(A);
                const V Wide=K.Heading.RotateVector(V(-Sa,Ca,0.));
                V Prev(Ca*Rib[0][0],Sa*Rib[0][0],S0+Rib[0][1]);
                for(int i=1;i<5;++i)
                {
                    const V Next(Ca*Rib[i][0],Sa*Rib[i][0],S0+Rib[i][1]);
                    const V From=K.At(Prev),To=K.At(Next),Along=(To-From).GetSafeNormal();
                    const V Thick=(Along^Wide).GetSafeNormal();
                    // Overlap the joints slightly so the bends stay closed.
                    SkyBlade(Craft,From-Along*2.,To+Along*2.,Wide,Thick,Blade[i-1],Blade[i],4.5,4.,
                        i==4?Saffron:SkyCrownGold,i==4?SkyGiltDeep:Brass);
                    Prev=Next;
                }
                R(V(Ca*120.-Sa*9.,Sa*120.+Ca*9.,S0+880.),V(Ca*120.+Sa*9.,Sa*120.-Ca*9.,S0+880.),8.,GlassLit,6);
            }
            Craft.Hoop(At(880.),120.,4.,Brass,32,4,K.Turn(FQuat::Identity));
            // sculpted needle with bead collars where the meridians cross it
            Craft.Lathe(Axis,810.,832.,22.,14.,Brass,8);
            Craft.Lathe(Axis,832.,945.,14.,12.,Brass,8);
            Craft.Lathe(Axis,945.,950.,12.,18.,Jade,8);
            Craft.Lathe(Axis,950.,955.,18.,12.,Jade,8);
            Craft.Lathe(Axis,955.,1205.,12.,9.,Brass,8);
            Craft.Lathe(Axis,1205.,1210.,9.,16.,Jade,8);
            Craft.Lathe(Axis,1210.,1215.,16.,9.,Jade,8);
            Craft.Lathe(Axis,1215.,1470.,9.,3.,Brass,8);
            Craft.Lathe(Axis,1470.,1475.,3.,9.,Saffron,8);
            Craft.Lathe(Axis,1475.,1480.,9.,3.,Saffron,8);
            Craft.Lathe(Axis,1480.,1500.,3.,3.,Brass,8);
            // armillary: equator, two meridians and a tilted ecliptic ring, on four struts
            Craft.Hoop(At(1080.),130.,4.,Brass,36,4,K.Turn(FQuat::Identity));
            Craft.Hoop(At(1080.),130.,4.,Brass,36,4,K.Turn(FQuat(V::XAxisVector,UE_DOUBLE_PI*.5)));
            Craft.Hoop(At(1080.),130.,4.,Saffron,36,4,K.Turn(FQuat(V::YAxisVector,UE_DOUBLE_PI*.5)));
            SkyEcliptic(K,Id,V(0.,0.,S0+1080.),130.);
            for(int k=0;k<4;++k)
            {
                const double A=k*UE_DOUBLE_PI/2.+UE_DOUBLE_PI*.25;
                R(V(cos(A)*6.,sin(A)*6.,S0+1058.),V(cos(A)*130.,sin(A)*130.,S0+1080.),3.,Brass,4);
            }
            // A warm centre and four coloured planets make the equator
            // and the inclined orbital plane distinct against bright clouds.
            const Ink StarGold(0xffb438,.26f,.2f,1.6f);
            const V Sun=At(1080.);
            Craft.Globe(Sun,V(39.,39.,39.),StarGold,18);
            Craft.Hoop(Sun,38.,2.8,Brass,30,5,K.Turn(FQuat::Identity));
            SkySunRays(K,Id,V(0.,0.,S0+1080.));
            for(int J=0;J<4;++J)
            {
                const double Phi=UE_DOUBLE_PI*(.125+J*.5);
                const V Centre=Sun+K.Heading.RotateVector(V(cos(Phi),sin(Phi)*.70710678,sin(Phi)*.70710678))*130.;
                // Sized to stand clear of the broader ecliptic band.
                const double Radius=J==0?20.:J==1?15.:J==2?21.:14.;
                const Ink Planet=J==0?CoralLight:J==1?GlassLit:J==2?Jade:Enamel;
                Craft.Globe(Centre,V(Radius),Planet,12);
                if(J%2==0)Craft.Hoop(Centre,Radius+3.,3.5,Brass,16,4,K.Turn(FQuat(V::YAxisVector,.4)));
            }
            // Only the solid centre of the lantern, the mast, the sun and
            // the tip block players and shots. Leave the open cage clear.
            auto Shaft=[&](double Bottom,double Upper,double Radius)
            {
                K.Block(Id,V(0,0,S0+(Bottom+Upper)*.5),V(Radius,Radius,(Upper-Bottom)*.5));
            };
            Shaft(725.,806.,39.);
            Shaft(806.,1046.,10.);
            Shaft(1046.,1114.,28.);
            Shaft(1114.,1500.,6.);
            Shaft(1500.,1550.,7.);
            // tip beacon
            const double Top=Base+1650.;
            R(V(0,0,Top-20.),V(0,0,Top+30.),7.,GlassLit,6);
        }

        void SkyClub(int Left,int Right,double Base,int Side)
        {
            const double S=Side;
            DeckChair(K,Left,-622.,S,Base);
            DeckChair(K,Right,622.,S,Base);
            if(Side<0)
            {
                FSkyPool(K,Left,Right,Base).Assemble();
                SkyPoolParapet(K,Left,-1.,Base);
                SkyPoolParapet(K,Right,1.,Base);
            }
            else FSunset{K,Left,Right,Base}.Assemble();
        }

        void Marquee(int Side,const TArray<int>& Mounts)
        {
            const int Id=K.Panel(ENightPart::Masonry);
            for(int Support:Mounts)K.RestOn(Id,Support);
            TravelPosters(K,Id,Side);
            const double S=Side;
            const Ink Enamel(0x122447,.4f,.2f), NeonCream(0xffefc0,.3f,.0f,.9f), NeonAmber(0xffb347,.3f,.0f,.8f),
                Copper(0xb86f42,.45f,.85f);
            auto B=[&](double u,double y,double z,double hx,double hy,double hz,Ink c){K.Box(Id,V(u*S,y,z),V(hx,hy,hz),c);};
            auto R=[&](V a,V b,double r,Ink c,int n=6){a.X*=S;b.X*=S;K.Rod(Id,a,b,r,c,n);};
            // screen-space box: d is measured toward screen right (0,-Side,0), so lettering reads correctly on both blades
            auto LB=[&](double u,double d,double z,double hx,double hd,double hz,Ink c){B(u,-S*d,z,hx,hd,hz,c);};

            // enamel blade with layered brass edge rails: base rail (starts inside the plate, never flush with the rear
            // face), raised rib, amber pinstripe on the outer edge, stepped brackets at every letter bay, bulbs on the ribs
            K.Solid(Id,V(S*2580.,0.,2010.),V(20.,262.,1310.),Enamel);
            for(int g=-1;g<=1;g+=2)
            {
                B(2604.,g*258.,2010.,10.,6.,1310.,Brass);
                B(2618.,g*255.,2010.,6.,4.,1300.,Brass);
                B(2616.,g*261.,2010.,3.,2.5,1300.,NeonAmber);
                B(2606.,g*257.,706.,12.,7.5,10.,Brass);
                for(int i=0;i<4;++i)B(2606.,g*257.,2763.-i*512.,12.,7.5,8.,Brass);
                for(int i=0;i<20;++i)R(V(2618.,g*255.,784.+i*128.),V(2632.,g*255.,784.+i*128.),6.,GlassLit,6);
            }
            // mounting bars back to the landings at Z=380*n+225 (n=2,5,8), on a wall rail
            B(2552.,0.,1945.,4.,6.,960.,Brass);
            for(int i=0;i<3;++i)
            {
                const double z=380.*(2+i*3)+225.;
                R(V(2544.,0.,z),V(2582.,0.,z),6.,Brass,4);
            }

            // inverted chevron tip: stepped slate/enamel courses with brass nosings, brass shoe with amber jewel,
            // nested amber/copper chevrons bedded into the step faces, brass sill with a cream neon lip
            for(int k=0;k<7;++k)
            {
                const double z=570.+k*20.,hw=36.+k*(226./6.);
                K.Solid(Id,V(S*2580.,0.,z),V(20.,hw,10.),k%2?Slate:Enamel);
                B(2603.,0.,z-8.,5.,hw,2.,Brass);
            }
            B(2586.,0.,560.,23.,30.,5.,Brass);
            R(V(2600.,0.,560.),V(2614.,0.,560.),6.,NeonAmber,8);
            const double ChevZ[3]={578.,600.,622.},ChevY[3]={100.,150.,195.},ChevR[3]={50.,66.,78.};
            for(int i=0;i<3;++i)for(int g=-1;g<=1;g+=2)
            {
                // Brass stand-offs keep the lit arrows clear of the nosings.
                const double End=ChevZ[i]+ChevR[i];
                R(V(2598.,g*ChevY[i],End),V(2616.,g*ChevY[i],End),6.,Brass,8);
                R(V(2616.,0.,ChevZ[i]),V(2616.,g*ChevY[i],End),i==0?6.:5.,i==1?Copper:NeonAmber,8);
            }
            B(2604.,0.,709.,5.,250.,7.,Brass);
            B(2610.,0.,704.,3.,236.,2.,NeonCream);

            // "HOTEL" top to bottom: hand-built dimensional lettering, one per bay. Each stroke is (d0,d1,z0,z1) in
            // screen space, d toward screen right, z up from the bay centre. Every stroke is layered as amber halo,
            // brass return, projecting brass lip and thick cream face, so the gold edge and 3D return read in profile.
            // Keep open counters when the entire letter is only 17 px high.
            static constexpr double Strokes[][4]={
                {-108.,-62.,-208.,208.},{62.,108.,-208.,208.},{-62.,62.,-22.,22.},
                {-62.,62.,164.,208.},{-62.,62.,-208.,-164.},{-108.,-62.,-164.,164.},{62.,108.,-164.,164.},
                {-85.,-62.,164.,186.},{62.,85.,164.,186.},{-85.,-62.,-186.,-164.},{62.,85.,-186.,-164.},
                {-112.,112.,164.,208.},{-23.,23.,-208.,164.},{-34.,34.,-208.,-180.},
                {-102.,-56.,-208.,208.},{-56.,102.,164.,208.},{-56.,76.,-22.,22.},{-56.,102.,-208.,-164.},
                {-102.,-56.,-208.,208.},{-56.,102.,-208.,-164.}};
            static constexpr int First[]={0,3,11,14,18,20};
            static_assert(First[5]==UE_ARRAY_COUNT(Strokes));
            const double LZ=3280.,P=512.;
            for(int L=0;L<5;++L)
            {
                const double zc=LZ-256.-L*P;
                B(2601.,0.,zc,2.5,170.,250.,Dark);
                for(int g=-1;g<=1;g+=2)
                {
                    B(2605.,0.,zc+g*250.,7.,180.,4.,Brass);
                    B(2612.,0.,zc+g*250.,4.,176.,5.,Brass);
                    B(2617.,0.,zc+g*250.,2.,150.,2.,NeonAmber);
                    B(2605.,g*175.,zc,7.,5.,246.,Brass);
                    R(V(2610.,0.,zc+g*250.),V(2624.,0.,zc+g*250.),6.,NeonCream,8);
                    for(int i=0;i<4;++i)
                    {
                        const double bz=zc-192.+i*128.;
                        B(2602.,g*214.,bz,4.,9.,9.,Brass);
                        R(V(2596.,g*214.,bz),V(2616.,g*214.,bz),6.,GlassLit,6);
                    }
                }
                for(int s=First[L];s<First[L+1];++s)
                {
                    const double ds=(Strokes[s][0]+Strokes[s][1])*.5,hd=(Strokes[s][1]-Strokes[s][0])*.5,
                        zs=(Strokes[s][2]+Strokes[s][3])*.5,hzs=(Strokes[s][3]-Strokes[s][2])*.5;
                    LB(2606.,ds,zc+zs,5.,hd+10.,hzs+10.,NeonAmber);
                    LB(2614.,ds,zc+zs,10.,hd+3.,hzs+3.,Brass);
                    LB(2626.,ds,zc+zs,3.,hd+5.,hzs+5.,Brass);
                    LB(2633.,ds,zc+zs,6.,hd,hzs,NeonCream);
                }
            }
            B(2604.,0.,3300.,5.,250.,8.,Brass);
            B(2610.,0.,3304.,3.,236.,2.,NeonCream);

            // ziggurat crown with sunburst: gilded cornice with amber line and a row of marquee bulbs, four stepped
            // enamel setbacks with brass nosings and amber pinstripes (rear gallery backing untouched), then a slate
            // half-disc above the setbacks carrying a brass rim, 17 rays running hub to rim, amber hub with cream core
            // and copper wing bars: a winged sunrise
            K.Solid(Id,V(S*2598.,0.,3350.),V(38.,265.,30.),Brass);
            B(2634.,0.,3326.,3.,250.,2.,NeonAmber);
            for(int i=0;i<13;++i)R(V(2630.,-240.+i*40.,3352.),V(2642.,-240.+i*40.,3352.),6.,GlassLit,6);
            const double Setback[4]={244.,222.,202.,181.};
            for(int k=0;k<4;++k)
            {
                const double z0=3380.+k*60.;
                K.Solid(Id,V(S*2586.,0.,z0+30.),V(26.,Setback[k],30.),Enamel);
                // Leave the horizon clear for the horizontal rays and wing bars.
                if(k<3)B(2592.,0.,z0+56.,26.,Setback[k],4.,Brass);
                B(2611.,0.,z0+(k<3?6.:4.),4.,Setback[k]-16.,1.5,NeonAmber);
            }
            const double FZ=3612.;
            R(V(2564.,0.,FZ),V(2610.,0.,FZ),184.,Slate,24);
            // Match the top of the half sun with narrow horizontal
            // courses. A single box would stop shots through the sky.
            for(int Row=0;Row<6;++Row)
            {
                const double Z=22.+28.*Row;
                const double W=FMath::Sqrt(184.*184.-Z*Z);
                K.Block(Id,V(S*2587.,0.,FZ+Z),V(23.,W,14.));
            }
            for(int a=0;a<12;++a)
                R(V(2611.,cos(a*UE_DOUBLE_PI/12.)*188.,FZ+sin(a*UE_DOUBLE_PI/12.)*188.),V(2611.,cos((a+1)*UE_DOUBLE_PI/12.)*188.,FZ+sin((a+1)*UE_DOUBLE_PI/12.)*188.),5.,Brass,4);
            for(int a=0;a<17;++a)
            {
                const double A=a*UE_DOUBLE_PI/16.,ca=cos(A),sa=sin(A);
                if(a%2)R(V(2616.,ca*60.,FZ+sa*60.),V(2616.,ca*184.,FZ+sa*184.),4.,NeonAmber,4);
                else R(V(2616.,ca*60.,FZ+sa*60.),V(2616.,ca*210.,FZ+sa*210.),6.,a%4?Saffron:Brass,4);
            }
            R(V(2596.,0.,FZ),V(2636.,0.,FZ),64.,NeonAmber,12);
            R(V(2636.,0.,FZ),V(2646.,0.,FZ),42.,NeonCream,10);
            R(V(2646.,0.,FZ),V(2652.,0.,FZ),18.,GlassLit,8);
            const double WingY[3]={172.,154.,136.},WingZ[3]={12.,26.,40.},WingH[3]={5.,4.,3.};
            for(int j=0;j<3;++j)for(int g=-1;g<=1;g+=2)
                B(2613.,g*(46.+WingY[j])*.5,FZ-WingZ[j],6.,(WingY[j]-46.)*.5,WingH[j],Copper);
        }


        // Illuminated porte cochere and foyer for one ground entrance (Side=+1 north, -1 south). U runs outward, Y is always positive.
        void Portico(int Side,int Deck)
        {
            auto Mk=[&](auto P){const int Id=K.Panel(P);K.RestOn(Id,Deck);return Id;};
            const double S=Side;
            const Ink Ruby(0xc0244a,.4f,.3f),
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
                D(Arch,1960.,y,135.,22.,22.,135.,Cream);
                B(Arch,1960.,y,8.,30.,30.,8.,JadeDark);
                B(Arch,1960.,y,20.,27.,27.,4.,Brass);
                for(int f=-1;f<=1;f+=2)for(int g=-2;g<=2;++g)
                    R(Arch,V(1960.+f*24.,y+g*8.,26.),V(1960.+f*24.,y+g*8.,232.),3.,g?Brass:Saffron,4);
                for(int f=-1;f<=1;f+=2)for(int g=-1;g<=1;++g)
                    R(Arch,V(1960.+g*11.,y+f*24.,26.),V(1960.+g*11.,y+f*24.,232.),3.,Brass,4);
                B(Arch,1960.,y,244.,26.,26.,8.,Jade);
                B(Arch,1960.,y,256.,30.,30.,4.,Saffron);
                B(Arch,1960.,y,264.,34.,34.,4.,Brass);
            }
            D(Arch,1960.,780.,281.,22.,247.,11.,Cream);
            D(Arch,1960.,780.,296.,21.,198.,4.,Teak);
            B(Arch,1960.,780.,274.,26.,250.,2.,Brass);
            D(Arch,1960.,780.,325.,22.,195.,25.,Coral);
            B(Arch,1960.,780.,304.,26.,200.,4.,Saffron);
            B(Arch,1960.,780.,332.,22.,150.,20.,CoralLight);
            B(Arch,1960.,780.,315.,26.,155.,3.,Jade);
            B(Arch,1960.,780.,347.,22.,110.,8.,Saffron);
            B(Arch,1960.,780.,353.,26.,60.,2.,Brass);
            Sun(Arch,V(1985.,780.,325.),V(1,0,0),V(0,1,0),14.,27.,10.);

            // --- cantilevered canopy over the drive, hung from the arch by brass rods
            const int Can=K.Panel(ENightPart::Roof);
            K.RestOn(Can,Arch);
            for(int F:{-1,1})
            {
                B(Can,1996.,780.+F*196.,319.,17.,19.,14.,Teak);
                R(Can,V(1980.,780.+F*211.,284.),V(2063.,780.+F*211.,321.),5.,Brass,8);
            }
            D(Can,2320.,780.,329.,320.,220.,7.,Slate);
            B(Can,2320.,780.,318.,310.,205.,3.,Cream);
            B(Can,2642.,780.,322.,4.,224.,14.,Saffron);
            B(Can,2648.,780.,322.,2.,228.,10.,Brass);
            for(int g=-1;g<=1;g+=2) {B(Can,2320.,780.+g*222.,322.,322.,4.,14.,Saffron);B(Can,2320.,780.+g*228.,322.,322.,2.,10.,Brass);}
            for(int g:{-1,1}) R(Can,V(1978.,780.+g*187.,346.),V(2636.,780.+g*214.,334.),3.,Brass,6);

            // Pier sconces belong to the portal even when the canopy falls.
            for(int f=-1;f<=1;f+=2)
            {
                const V C(1960.+f*26.,780.,292.),Uz(0,0,1),T(0,1,0);
                for(int a=0;a<=12;++a) R(Arch,C+T*cos(a*UE_DOUBLE_PI/12.)*32.+Uz*sin(a*UE_DOUBLE_PI/12.)*32.,C+T*cos(a*UE_DOUBLE_PI/12.)*58.+Uz*sin(a*UE_DOUBLE_PI/12.)*58.,3.5,Jewel[a%5],4);
                for(int a=0;a<12;++a)
                    R(Arch,C+T*cos(a*UE_DOUBLE_PI/12.)*58.+Uz*sin(a*UE_DOUBLE_PI/12.)*58.,C+T*cos((a+1)*UE_DOUBLE_PI/12.)*58.+Uz*sin((a+1)*UE_DOUBLE_PI/12.)*58.,3.,Brass,4);
            }
            for(int e=0;e<2;++e)for(int f=-1;f<=1;f+=2)
            {
                const V End(1960.+f*39.,PY[e],164.);
                R(Arch,V(1960.+f*22.,PY[e],164.),End,4.,Brass,6);
                R(Arch,End,End+V(0,0,5),13.,Brass,10);
                R(Arch,End+V(0,0,5),End+V(0,0,29),11.,GlassLit,10);
                R(Arch,End+V(0,0,29),End+V(0,0,32),13.,JadeDark,10);
            }

            // Clear a continuous route through the portico to the gallery.
            const FWelcome Reception{{K,Ceilings,Deck,0.,0.,1.,S,Jade,Cream}};
            Reception.Marquee(Can);
            Reception.Assemble();
            SkyLobbyFloor(K,Deck,S);
            for(const V& P:{V(1357,1159,0),V(1905,465,0),V(1937,1166,0),V(2523,468,0),V(2530,1099,0)})
                Jardiniere(Mk(ENightPart::Prop),V(P.X*S,P.Y,0),33.,55.,Jade,CoralLight,P.X>1360.);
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
            SkyThreshold(K,Pav,S);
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

            // Camellias on the two sides of the forecourt. The whole
            // planting breaks with its own enamel box.
            auto Bed=[&](double u,double y,double hx,double hy)
            {
                const int Plt=Mk(ENightPart::Prop);
                D(Plt,u,y,23.,hx,hy,23.,Coral);
                B(Plt,u,y,47.,hx+3.,hy+3.,3.,Brass);
                B(Plt,u,y,49.,hx-8.,hy-8.,2.,Soil);

                // Copper skirting with enamel coffers facing the drive.
                B(Plt,u,y,5.,hx+1.,hy+1.,3.,JadeDark);
                B(Plt,u,y,9.,hx+1.4,hy+1.4,1.4,Brass);
                B(Plt,u,y,40.,hx+1.4,hy+1.4,1.4,Brass);
                const int Slots=hx>100.?5:1;
                for(int J=0;J<Slots;++J)for(int Flank:{-1,1})
                {
                    const double Half=hx/Slots;
                    const double PanelX=u-hx+Half+J*2.*Half;
                    B(Plt,PanelX,y+Flank*hy,25.,Half-3.,1.3,11.6,Brass);
                    B(Plt,PanelX,y+Flank*(hy+1.4),25.,Half-4.7,.8,10.,JadeDark);
                    FQuat Q(V(0,1,0),UE_DOUBLE_PI*.25);
                    K.Box(Plt,V(PanelX*S,y+Flank*(hy+2.),25.),V(5.8,.9,5.8),Saffron,Q);
                }
                for(int End:{-1,1})
                {
                    B(Plt,u+hx*End,y,25.,1.3,hy-5.,11.6,Brass);
                    B(Plt,u+(hx+1.4)*End,y,25.,.8,hy-6.7,10.,JadeDark);
                    K.Box(Plt,V(S*(u+(hx+2.)*End),y,25.),V(.9,5.8,5.8),Saffron,FQuat(V(1,0,0),UE_DOUBLE_PI*.25));
                }
                const Ink Bay(0x246947,.72f),BudGreen(0x699f34,.69f);
                D(Plt,u,y,69.,hx-12.,hy-12.,19.,Bay);
                // Nested mounds overlap the collision band below. Keep
                // the rounded boxwood silhouette at distant LODs.
                for(int J=0;J<2*Slots+1;++J)
                {
                    const double T=double(J)/(2.*Slots);
                    const double X=u+(2.*T-1.)*(hx-(Slots==1?29.:36.));
                    K.Art(Plt).Globe(K.At(V(X*S,y+sin(6.*T)*2.,85.)),
                        V(Slots==1?20.:26.,hy-11.,15.+2.*sin(J*2.)),J%2?Leaf:Bay,10,K.Heading);
                }
                K.Small(Plt,[&](Reef::FReefMesh& M)
                {
                    for(int J=0;J<Slots*10;++J)
                    {
                        const double X=u+((J+.5)/(10.*Slots)*2.-1.)*(hx-13.);
                        const V C=K.At(V(X*S,y+sin(J*2.4)*(hy-17.),90.));
                        M.Globe(C,V(9.,9.,8.+6.*cos(J*3.8)),J%4?Leaf:BudGreen,6);
                    }
                });
                return Plt;
            };
            auto Tree=[&](int Plt,double u,double y)
            {
                Camellia(K,Plt,V(u*S,y,0.),u*.083+y*.058+S,Side>0);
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
                // --- north side, upper wing: wheeled brass bell cart piled with a steamer trunk, suitcases,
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

                // --- north side, lower wing: taxi shelter on two nickel-fluted pylons, cantilevered canopy with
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
                // --- south side, lower wing: "Winged Sunrise", an original statue. Brass disc with cut rays and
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

                // --- south side, upper wing: wayfinding pylon with lit strip, cream directory faces and a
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
