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
             Metal(Royal?0xffb321:Rank==3?0xcd70ff:0x5cb6fc,.22,.85,.25),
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
    if(Tier<2 || (!Whole && !Static && !Top))return;
    const int Kind=Whole?Index:(Index-6)%5;
    FInlay Design(Tier);
    if(Kind==NightRules::Pistol)Design.Sidearm(Whole||Static,Whole||Top,Tip);
    else Design.Rifle(Kind,Tip);
    if(!Design.Form.P.IsEmpty())Design.Form.Section(&Part,1,TEXT("Enamel"));
}
