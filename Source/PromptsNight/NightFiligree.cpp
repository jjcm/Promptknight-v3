#include "NightFiligree.h"
#include "NightRules.h"
#include "ReefGeometry.h"

using namespace Reef;

namespace
{
    // All measurements in local weapon centimetres. The muzzle, stock
    // and moving slides use the same pivots as Tools/Forge/arsenal.py.
    struct FInlay
    {
        FReefMesh Form;
        const int Tier;
        const bool Royal;
        const FPaint Midnight,Metal,Highlight,Light,Gem;
        explicit FInlay(int Rank)
            :Tier(Rank),Royal(Rank==NightRules::MaxTier),
             Midnight(Royal?0x271637:0x171535,.34,.27,.074),
             Metal(Royal?0xffb321:Rank==3?0xcd70ff:Rank==1?0x4fc087:0x5cb6fc,.22,.85,.25),
             Highlight(Royal?0xffe192:Rank==3?0xffbffc:0x90feff,.18,.77,.38),
             Light(Royal?0xfff8cb:Rank==3?0xff9ee8:0x64faff,.16,.32,1.64),
             Gem(Royal?0xea2557:0x64faff,.14,.39,.93){}

        // Layered bevels keep the rim catching light as the gun turns.
        void Collar(V At,double Radius,double Width)
        {
            const auto Q=FQuat(V::RightVector,PI*.5);
            const double H=Width*.5;
            auto Ring=[&](double L,double R,double Inner,double Outer,FPaint P)
            {
                Form.Lathe(At,L,R,Radius+Inner,Radius+Outer,P,24,0,2.*PI,Q);
            };
            Ring(-H,-H+.155,-.39,.18,Metal);
            Ring(-H+.155,-H+.36,.18,.18,Highlight);
            Ring(-H+.36,H-.36,.145,.145,Midnight);
            Ring(H-.36,H-.155,.18,.18,Highlight);
            Ring(H-.155,H,.18,-.39,Metal);
            Ring(-.112,.112,.163,.163,Light);
        }

        void Crest(V At,double Sign,double Size)
        {
            const V N(0,Sign,0);
            const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,N);
            auto Disc=[&](double D,double Rad,double Depth,FPaint Coat,int Steps=24)
            {
                Form.Drum(At+N*(Size*D),Rad*Size,Depth*Size,Coat,Steps,Q);
            };
            Disc(0.,1.,.21,Midnight);
            Disc(.11,.92,.10,Metal);
            Disc(.153,.78,.06,Midnight);
            Form.Hoop(At+N*(Size*.176),Size*.78,.038*Size,Highlight,24,5,Q);
            const V Center=At+N*(Size*.213);
            const V Along=V::ForwardVector*Size;
            const V High=V::UpVector*Size;
            // PromptKnight's four-point spark, as an actual cut-metal relief.
            for(int I=0;I<4;++I)
            {
                const double A=I*PI*.5;
                const V Ray=Along*cos(A)+High*sin(A);
                const V Side=High*cos(A)-Along*sin(A);
                const V Root=Center+Ray*.19;
                const V Tip=Center+Ray*(I%2?.73:.63);
                const V Ridge=Center+N*(Size*.115)+Ray*.14;
                auto Half=[&](double HalfSign,FPaint Color)
                {
                    const V Edge=Root+Side*(.168*HalfSign);
                    const int J=Form.P.Num();
                    const V Normal=(N+Side.GetSafeNormal()*(HalfSign*.32)).GetSafeNormal();
                    Form.Vertex(Edge,Normal,Color);
                    Form.Vertex(Tip,Normal,Highlight);
                    Form.Vertex(Ridge,Normal,Color);
                    if(Sign*HalfSign>0)Form.Tri(J,J+2,J+1);
                    else Form.Tri(J,J+1,J+2);
                };
                Half(1.,Light);
                Half(-1.,Metal);
            }
            Disc(.326,.199,.055,Highlight,8);
            Disc(.351,.143,.062,Gem,8);
        }

        // The upper sight on a pistol follows the slide, and extra ammo
        // belongs to the moving magazine. Pickups contain the whole gun.
        void Lens(V At,double Radius,FPaint Glass)
        {
            const FQuat Axis(V::RightVector,PI*.5);
            Form.Drum(At,Radius,.22,Glass,24,Axis);
            for(double Side:{-1.,1.})
            {
                Form.Hoop(At+V(Side*.16,0,0),Radius,.14,Highlight,24,6,Axis);
                Form.Drum(At+V(Side*.13,-Radius*.33,Radius*.42),Radius*.17,.04,Light,10,Axis);
            }
        }
        void AddOptic(int Kind)
        {
            const FQuat Axis(V::RightVector,PI*.5);
            if(Kind==NightRules::Sniper)
            {
                Collar(V(-9.3,0,21.42),4.1,3.3);
                for(int K=0;K<9;++K)
                {
                    const double Angle=2.*PI*K/9.;
                    Form.Box(V(-9.3,4.23*cos(Angle),21.42+4.23*sin(Angle)),V(.65,.11,.25),
                        Highlight,FQuat(V::ForwardVector,Angle));
                }
                return;
            }
            const FPaint Glass(0x155790,.13,.58,.43);
            if(Kind==NightRules::Pistol)
            {
                Form.Box(V(2.95,0,12.66),V(3.7,2.67,.5),Midnight);
                Form.Box(V(2.95,0,13.19),V(3.15,2.18,.17),Metal);
                const V Eye(4.44,0,15.3);
                Form.Drum(Eye,2.85,1.71,Midnight,24,Axis);
                Collar(Eye,2.8,1.63);
                for(double Side:{1.,-1.})
                {
                    const V Face=Eye+V(.88*Side,0,0);
                    Lens(Face,2.31,Glass);
                    Form.Drum(Face+V(.16*Side,0,0),.45,.08,FPaint(0xff4532,.14,.15,2.),12,Axis);
                }
                return;
            }
            const bool Small=Kind==NightRules::SMG;
            const double X=Small?5.48:7.58,R=Small?2.76:3.22,Half=Small?2.9:5.05;
            const V Eye(X,0,19.26);
            Form.Box(V(X,0,16.44),V(Half-.35,2.77,.68),Midnight);
            Form.Drum(Eye,R,2.*Half,Midnight,24,Axis);
            for(double Side:{1.,-1.})
            {
                Collar(Eye+V(Side*(Half-1.),0,0),R+.32,1.91);
                Lens(Eye+V(Side*Half,0,0),R-.33,Glass);
                Form.Box(V(X,Side*2.8,16.47),V(Half*.64,.21,.23),Metal);
            }
            if(!Small)
            {
                Form.Drum(Eye+V(0,0,R),1.45,1.85,Midnight,16);
                Form.Drum(Eye+V(0,0,R+1.),1.3,.31,Metal,16);
            }
        }
        void Finder()
        {
            // Paired objective and receiver tucked against the main optic.
            Form.Box(V(5.4,-4.21,20.9),V(4.2,1.97,1.81),Midnight);
            for(double Z:{20.14,21.79})
            {
                Form.Drum(V(9.8,-4.63,Z),.85,.63,Metal,16,FQuat(V::RightVector,PI*.5));
                Form.Drum(V(10.14,-4.63,Z),.59,.14,Gem,16,FQuat(V::RightVector,PI*.5));
            }
            Form.Box(V(5.4,-6.24,21.2),V(2.6,.12,.25),Light);
        }
        void MoreRounds(int Kind)
        {
            if(Kind==NightRules::SMG)
            {
                const V Center(12.37,0,-6.55);
                const FQuat Q(V::ForwardVector,PI*.5);
                Form.Drum(Center,4.48,8.62,Midnight,28,Q);
                for(double Side:{-1.,1.})
                {
                    const V Face=Center+V(0,4.33*Side,0);
                    Form.Drum(Face,4.1,.44,Metal,28,Q);
                    Form.Drum(Face+V(0,.23*Side,0),3.55,.17,Midnight,24,Q);
                    Form.Hoop(Face+V(0,.36*Side,0),2.8,.18,Light,24,6,Q);
                    Form.Drum(Face+V(0,.38*Side,0),1.37,.23,Highlight,12,Q);
                }
                return;
            }
            const bool Pistol=Kind==NightRules::Pistol;
            const V Base=Pistol?V(-2.92,0,-10.91):V(13.54,0,-10.82);
            const FQuat Q(V::RightVector,Pistol?.21:-.26);
            const V Half(Pistol?2.65:3.42,2.47,Pistol?1.48:2.36);
            Form.Box(Base,Half,Midnight,Q);
            for(int I=0;I<3;++I)
                Form.Box(Base-Q.GetAxisZ()*(Half.Z-.34-.61*I),V(Half.X+.11,Half.Y+.12,.14),
                         I==1?Light:Metal,Q);
        }

        void Rifle(int Kind,V Tip)
        {
            const bool Scatter=Kind==NightRules::Shotgun;
            const bool Small=Kind==NightRules::SMG;
            const double Radius=Scatter?4.55:3.88;
            Collar(Tip-V(8.86,0,0),Radius,2.68);
            if(Tier<3)return;
            const double Butt=Small?17.:Kind==NightRules::Rifle?28.:Scatter?30.:32.;
            for(double Side:{1.,-1.})
            {
                // Clear the slot swept by the breech, the trigger and grips.
                Crest(V(4.98,4.05*Side,10.96),Side,2.38);
                if(!Royal)continue;
                const double X=4.1-Butt;
                Form.Box(V(X+1.2,Side*3.55,8.82),V(4.44,.098,1.41),Midnight);
                for(double Z:{7.42,10.22})
                    Form.Box(V(X+1.2,Side*3.65,Z),V(4.49,.067,.09),Highlight);
                for(int I=0;I<3;++I)
                {
                    const V Mid(X+1.7+1.35*I,Side*3.72,8.85);
                    for(double Sign:{1.,-1.})
                        Form.Box(Mid+V(0,0,.5*Sign),V(.16,.07,.7),I==0?Light:Metal,
                                 FQuat(V::RightVector,Sign*.58));
                }
                Crest(V(X-.45,3.93*Side,8.91),Side,1.89);
                const double Grip=Small?17.:Kind==NightRules::Rifle?27.:Scatter?31.:32.;
                const double Length=Tip.X*.139;
                Form.Box(V(Grip,Side*3.675,11.64),V(Length,.077,.26),Midnight);
                Form.Box(V(Grip,Side*3.76,11.62),V(Length*.92,.049,.10),Highlight);
                for(int I=0;I<3;++I)
                    Form.Box(V(Grip+Length*.74-I*.73,Side*3.81,11.64),V(.115,.046,.39),Metal,FQuat(V::RightVector,-.31));
            }
            if(Royal)
            {
                Collar(Tip-V(2.1,0,0),Scatter?4.52:3.59,1.52);
                if(Kind==NightRules::Sniper)
                {
                    Collar(V(19.3,0,21.42),5.77,2.14);
                    Collar(V(-15.,0,21.42),4.74,2.64);
                }
            }
        }

        void Sidearm(bool Base,bool Moving,V Tip)
        {
            if(Base)Collar(Tip-V(1.4,0,0),2.92,1.68);
            if(!Moving || Tier<3)return;
            for(double Side:{1.,-1.})
            {
                Crest(V(6.28,Side*3.37,9.47),Side,2.21);
                if(Royal)
                {
                    for(double Z:{7.1,11.82})
                        Form.Box(V(11.3,Side*3.11,Z),V(5.8,.095,.14),Highlight);
                    for(int I=0;I<3;++I)
                    {
                        const V Mid(10.4+I*1.97,Side*3.16,9.47);
                        Form.Box(Mid,V(.49,.105,1.57),Midnight,FQuat(V::RightVector,.32));
                        Form.Box(Mid,V(.14,.13,1.42),Metal,FQuat(V::RightVector,.32));
                    }
                }
            }
        }
    };
}

void NightFiligree::Fit(UProceduralMeshComponent& Part,int Index,int Tier,V Tip)
{
    // 0..4 complete pickups, 6..10 bodies, 11..15 magazines, 16..20
    // slides. The small sidearm's entire decorated receiver reciprocates.
    if(Part.GetNumSections()>1)Part.ClearMeshSection(1);
    const bool Whole=Index>=0 && Index<5;
    const bool Static=Index>=6 && Index<11;
    const bool Top=Index==16;
    const bool Magazine=Index>=11 && Index<16;
    if(Tier<1 || (!Whole && !Static && !Top && !Magazine))return;
    const int Kind=Whole?Index:(Index-6)%5;
    FInlay Design(Tier);
    if(Tier>=2 && !Magazine)
    {
        if(Kind==NightRules::Pistol)Design.Sidearm(Whole||Static,Whole||Top,Tip);
        else Design.Rifle(Kind,Tip);
    }
    const bool Receiver=Whole || (Kind==NightRules::Pistol?Top:Static);
    const auto Stats=NightRules::RankedGun(Kind,Tier);
    if(Receiver && Stats.Optic)Design.AddOptic(Kind);
    if(Receiver && Stats.Rangefinder)Design.Finder();
    if((Whole || Magazine) && Stats.Magazine>NightRules::Gun(Kind).Magazine)Design.MoreRounds(Kind);
    if(!Design.Form.P.IsEmpty())Design.Form.Section(&Part,1,TEXT("Enamel"));
}

// Replace the sealed third-person optic on the local receiver. Open
// concentric bevels leave the world visible all the way down the tube.
FVector NightFiligree::MountSight(UProceduralMeshComponent& Part,int Kind,int Tier)
{
    const bool Pistol=Kind==NightRules::Pistol,Small=Kind==NightRules::SMG;
    // Arsenal models include an iron sight (a sealed carry handle on
    // long guns). Remove it above the mounting rail on this copy only.
    if(const auto* Whole=Part.GetProcMeshSection(0))
    {
        FProcMeshSection Receiver=*Whole;
        auto& Faces=Receiver.ProcIndexBuffer;
        const double Rail=Pistol?12.4:16.4;
        int Out=0;
        for(int I=0;I<Faces.Num();I+=3)
        {
            bool Clear=true;
            for(int K=0;K<3;++K)
            {
                const auto& Point=Receiver.ProcVertexBuffer[Faces[I+K]].Position;
                // The illuminated front post sits below the carry handle,
                // ahead of the receiver. Remove it from the window as well.
                if(Point.Z>Rail || (!Pistol && Point.X>18. && Point.Z>14.25))Clear=false;
            }
            if(Clear)for(int K=0;K<3;++K)Faces[Out++]=Faces[I+K];
        }
        Faces.SetNum(Out);
        Part.SetProcMeshSection(0,Receiver);
    }
    const V Eye(Pistol?4.44:Small?5.48:7.58,0.,Pistol?16.72:21.24);
    const double H=Pistol?.93:Small?1.47:3.1;
    const double R=Pistol?2.97:Small?3.38:3.73;
    const FQuat Axis(V::RightVector,PI*.5);
    FInlay D(Tier);
    auto& M=D.Form;
    const FPaint Steel(0x45576b,.38,.44,.14),Rubber(0x111927,.68,.05,.06);
    const FPaint Edge(0x94aabb,.32,.65,.15),Alloy(0x253347,.4,.34,.12);
    // A low round pistol sight, a wide squarish reflex window and a
    // deep prism. Flare the far lip to preserve the usable aperture.
    const double Fall=Pistol?.12:Small?.24:.46;
    const double Wall=Pistol?.40:Small?.52:.73;
    const double Back=-H-.15;
    auto Rim=[&](double A,double B,double Inner,double Outer,FPaint Paint)
    {
        M.Lathe(Eye,A,B,R+Inner,R+Outer,Paint,64,0.,2.*PI,Axis);
    };
    Rim(H,-H,Fall,0.,Alloy);
    Rim(-H,Back,0.,.11,Steel);
    Rim(Back,Back,.11,Wall-.10,Rubber);
    Rim(Back,-H,Wall-.10,Wall,Steel);
    Rim(-H,H,Wall,Wall+Fall,Rubber);
    Rim(H,H,Wall+Fall,Fall,Steel);
    Rim(H-.11,H-.11,Fall-.06,Fall,Edge);
    if(Small)
    {
        // A scaled superellipse maps every bevel to the same rounded
        // rectangle. Transform normals along with the metal.
        for(int I=0;I<M.P.Num();++I)
        {
            V& Point=M.P[I];
            V& Normal=M.N[I];
            const V Unit=V(0,Point.Y,Point.Z-Eye.Z).GetSafeNormal();
            const double K=1./FMath::Sqrt(FMath::Sqrt(FMath::Pow(Unit.Y,4.)+FMath::Pow(Unit.Z,4.)));
            Point.Y*=1.24*K;
            Point.Z=Eye.Z+(Point.Z-Eye.Z)*.93*K;
            const double Out=Normal|Unit;
            Normal=V(Normal.X,Out*FMath::Cube(Unit.Y*K)/1.24,Out*FMath::Cube(Unit.Z*K)/.93).GetSafeNormal();
        }
    }
    else
    {
        M.Hoop(Eye+V(Back,0,0),R+.13,.035,D.Metal,64,6,Axis);
        if(!Pistol)
        {
            // Cut registration marks into the rear collar, clear of the glass.
            for(int I=0;I<32;++I)
            {
                const double A=2.*PI*I/32.;
                const bool Major=I%8==0;
                const FQuat Turn(V::ForwardVector,A);
                M.Box(Eye+Turn.RotateVector(V(Back,0.,R+.383)),V(.024,Major?.085:.045,Major?.16:.075),
                    Major?D.Highlight:Steel,Turn);
            }
            M.Drum(Eye+V(0,0,R+.96),1.08,.92,Rubber,24);
            M.Drum(Eye+V(0,0,R+1.42),1.12,.17,Steel,24);
        }
    }

    const V Foot(Eye.X,0.,Pistol?12.55:16.62);
    const double Width=Pistol?2.67:Small?3.59:2.93;
    M.Box(Foot,V(H+.86,Width,.46),Rubber);
    M.Box(Foot+V(0,0,.51),V(H+.61,Width-.14,.11),D.Metal);
    M.Box(Foot+V(0,0,.84),V(H+.44,Width-.28,.38),Alloy);
    M.Box(Foot+V(-H-.46,0,.9),V(.08,1.15,.18),Rubber);
    M.Box(Foot+V(-H-.55,0,.9),V(.025,.64,.057),D.Highlight);
    for(double Side:{-1.,1.})
    {
        const V Pin=Foot+V(-H-.46,Side*(Width-.79),.87);
        M.Drum(Pin,.274,.14,Steel,12,Axis);
        M.Drum(Pin-V(.08,0,0),.157,.045,Rubber,6,Axis);
        M.Box(Pin-V(.11,0,0),V(.018,.118,.03),Edge,FQuat(V::ForwardVector,Side*.72));
    }
    if(!Pistol)
    {
        const double Y=Small?1.24*(R+Wall):R+Wall;
        const FQuat SideAxis(V::ForwardVector,-PI*.5);
        M.Drum(Eye+V(0,Y,0),1.09,.96,Alloy,16,SideAxis);
        for(int I=0;I<4;++I)
            M.Drum(Eye+V(0,Y+.22*I,0),1.15,.105,I==2?D.Metal:Steel,16,SideAxis);
    }

    // The back of the rail fills much of the near field. Seat the clamp
    // on the actual slide, with a ribbed pad and paired witness marks.
    const double X0=Pistol?-3.7:Small?-5.5:-7.5;
    const double X1=Eye.X-H-.66;
    const double Span=X1-X0;
    const V Deck((X0+X1)*.5,0.,Pistol?12.37:16.38);
    M.Box(Deck,V(Span*.5,2.12,.09),Alloy);
    M.Box(Deck+V(0,0,.09),V(Span*.47,1.52,.058),Rubber);
    const int Ribs=Pistol?4:Small?6:8;
    for(int I=0;I<Ribs;++I)
    {
        const double At=Span*(.5-(I+.5)/Ribs)*.92;
        M.Box(Deck+V(At,0,.173),V(.17,1.39,.049),Alloy);
        M.Box(Deck+V(At-.16,0,.218),V(.027,1.31,.014),Steel);
    }
    for(double Side:{-1.,1.})
    {
        M.Box(Deck+V(0,Side*1.87,.112),V(.47*Span,.082,.048),Steel);
        M.Box(Deck+V(.32*Span,Side*1.87,.17),V(.106*Span,.087,.028),D.Metal);
    }
    M.Section(&Part,1,TEXT("Enamel"));
    return Eye;
}
