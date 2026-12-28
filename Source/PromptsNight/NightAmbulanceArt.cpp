#include "NightAmbulance.h"
#include "NightSound.h"
#include "ReefGeometry.h"
#include "Engine/World.h"

namespace NightClinic
{
using namespace Reef;

// Batches shared between all lots. Keep moving light and recovery geometry
// independent of the opaque shell so a whole station stays one shadow caster.
struct FTruck
{
    FReefMesh Hull,Lenses,Shaft,Orbit;

    void Enamel(V At,V Half,double R,FPaint Paint,FQuat Rot=FQuat::Identity)
    {
        // Round every edge in local space, keeping the same normals across
        // adjacent face grids. Four samples on the fillet and one flat span.
        V Inner=Half-V(R);
        for(int Axis=0;Axis<3;++Axis)for(int S:{-1,1})
        {
            int K=Hull.P.Num();
            for(int J=0;J<6;++J)for(int I=0;I<6;++I)
            {
                auto Rim=[&](int Id,int N)
                {
                    return N<3?-Inner[Id]-R*(2-N)*.5:Inner[Id]+R*(N-3)*.5;
                };
                V P=V::ZeroVector;
                P[Axis]=Half[Axis]*S;
                P[(Axis+1)%3]=Rim((Axis+1)%3,I);
                P[(Axis+2)%3]=S*Rim((Axis+2)%3,J);
                const V Base=P.ComponentMax(-Inner).ComponentMin(Inner);
                const V N=(P-Base).GetSafeNormal();
                Hull.Vertex(At+Rot.RotateVector(Base+N*R),Rot.RotateVector(N),Paint);
                if(I>0 && J>0)
                {
                    int A=K+I+6*J;
                    Hull.Tri(A-7,A,A-6);
                    Hull.Tri(A-7,A-1,A);
                }
            }
        }
    }

    FTruck()
    {
        auto& H=Hull;
        const FPaint Pearl(0xfff4da,.35,.22),Ink(0x102333,.56,.23),Tire(0x222237,.83),
            Mint(0x05b7a5,.29,.26),Jade(0x06606a,.36,.28),Yellow(0xffbc2c,.34,.32),
            Steel(0xbad9dc,.29,.76),Glass(0x194768,.17,.48),Glint(0x5391ae,.17,.52),
            Signal(0xbaffef,.27,.16,1.9),Amber(0xffab29,.22,.2,1.3);
        FQuat Axle(V::ForwardVector,PI/2),Nose(V::RightVector,PI/2);
        H.Box(V(0,0,48),V(237,87,15),Ink);
        Enamel(V(-99,0,148),V(157,111,108),13,Pearl);
        Enamel(V(-99,0,81),V(158,111.6,36),9,Jade);
        Enamel(V(-99,0,244),V(156,111.8,13),10,Mint);
        H.Box(V(-104,0,261),V(67,53,4),Ink);
        for(int I=-5;I<=5;++I)H.Box(V(-105+I*11,0,265),V(3,48,2),Steel);
        Enamel(V(147,0,88),V(112,104,49),17,Mint);
        Enamel(V(128,0,153),V(67,102,59),11,Pearl);
        Enamel(V(142,0,167),V(69,100,37),8,Ink);
        Enamel(V(141,0,211),V(77,106,10),9,Pearl);
        Enamel(V(228,0,123),V(35,102,15),11,Pearl);
        const FQuat Slope(V::RightVector,-.245);
        Enamel(V(214,0,168),V(11,99,38),8,Ink,Slope);
        H.Box(V(222,0,169),V(4,91,31),Glass,Slope);
        H.Box(V(227,0,169),V(1.5,3,31),Steel,Slope);
        H.Box(V(222,0,191),V(1,88,4),Glint,Slope);
        H.Box(V(262,0,76),V(4,52,25),Ink);
        for(int I=0;I<5;++I)H.Box(V(266,0,64+I*8),V(1,49,1.25),Steel);
        Enamel(V(256,0,46),V(13,106,12),9,Ink);
        H.Box(V(269,0,47),V(1,79,4),Steel);
        H.Drum(V(269,0,86),14,5,Jade,24,Nose);
        H.Box(V(272,0,86),V(1,9,3),Signal);
        H.Box(V(272,0,86),V(1,3,9),Signal);
        Enamel(V(-257,0,42),V(14,105,9),7,Ink);
        for(int I=0;I<4;++I)H.Box(V(-268+5*I,0,51),V(1,92,1),Steel);
        for(double S:{-1.,1.})
        {
            // Glazed cab, outriggers, running boards and strobes.
            H.Box(V(144,S*101,169),V(58,1.6,28),Glass);
            H.Box(V(140,S*103,190),V(54,.8,2.5),Glint);
            H.Box(V(104,S*102,169),V(2,2,29),Ink);
            H.Box(V(84,S*105,118),V(11,2,2.75),Ink);
            H.Box(V(111,S*108,45),V(45,6,3),Steel);
            H.Rod(V(197,94*S,145),V(197,117*S,151),2.1,Steel);
            Enamel(V(194,S*117,161),V(5,9,14),4,Ink);
            H.Box(V(188,S*117,161),V(.7,6.5,11),Glint);
            H.Drum(V(260,S*78,94),17,8,Ink,24,Nose);
            H.Drum(V(265,S*78,94),13,5,Signal,24,Nose);
            H.Hoop(V(267,S*78,94),14,1.8,Steel,24,5,Nose);
            H.Box(V(263,76*S,69),V(2,10,3),Amber);
            H.Rod(V(228,8*S,147),V(224,57*S,161),1.3,Ink);
            H.Rod(V(227,31*S,154),V(226,79*S,159),1.6,Ink);
            Enamel(V(147,S*46,227),V(13,41,6.5),5,Ink);
            Lenses.Box(V(147,S*46,234),V(11,38,4),S>0?Signal:Amber);

            // Paired tail doors with inset handles, hinges and safety strips.
            H.Box(V(-256,S*45,140),V(2,44,86),Steel);
            H.Box(V(-258,S*45,140),V(1.5,42,83),Pearl);
            Enamel(V(-261,S*45,183),V(3.5,34,30),3,Ink);
            H.Box(V(-265,S*45,183),V(1,30,26),Glass);
            H.Box(V(-266,S*45,198),V(.5,28,5),Glint);
            H.Box(V(-260,S*45,84),V(1,42,26),Jade);
            for(int I=0;I<4;++I)
                H.Box(V(-262,S*(14+I*20),84),V(1,5,19),Yellow,FQuat(V::ForwardVector,-S*.44));
            for(double Z:{74.,136.,193.})
            {
                H.Box(V(-259,S*88,Z),V(2,9,3),Ink);
                H.Rod(V(-262,S*88,Z-5),V(-262,S*88,Z+5),2,Steel);
            }
            H.Box(V(-262,12*S,133),V(2,4,10),Ink);
            H.Box(V(-265,12*S,133),V(2,2,6),Steel);
            H.Box(V(-256,98*S,75),V(3,5,15),Ink);
            for(double Z:{69.,81.})H.Box(V(-260,98*S,Z),V(2,4,5),Z>70?Amber:Signal);

            // Side belt, medical emblem and cardiogram.
            H.Box(V(-100,S*111.8,124),V(143,1,3.5),Yellow);
            H.Box(V(-100,S*111.8,175),V(143,1,5.2),Jade);
            H.Box(V(-100,S*111.8,161),V(143,1,2.7),Mint);
            for(double X:{-224.,20.})
            {
                H.Box(V(X,S*112,241),V(14,2,7),Ink);
                Lenses.Box(V(X,S*115,241),V(12,1.5,5),X<0?Signal:Amber);
                H.Box(V(X,S*112,91),V(14,1,8),Ink);
                for(int I=0;I<3;++I)H.Box(V(X,S*114,85+I*5),V(12,.8,1),Steel);
            }
            H.Drum(V(-95,S*113,175),49,4,Ink,56,Axle);
            H.Drum(V(-95,S*116,175),43,3,Jade,56,Axle);
            H.Hoop(V(-95,S*118,175),45,2,Steel,48,6,Axle);
            H.Box(V(-95,S*119,175),V(30,2,10),Signal);
            H.Box(V(-95,S*119,175),V(10,1.98,30),Signal);
            for(double Sign:{-1.,1.})
            {
                const V Pulse[]={{48,0,0},{61,0,0},{69,0,13},{78,0,-19},{88,0,21},{95,0,0},{120,0,0}};
                for(int J=1;J<UE_ARRAY_COUNT(Pulse);++J)
                {
                    auto At=[&](int I){return V(-95+Sign*Pulse[I].X,S*114.5,175+Pulse[I].Z);};
                    H.Rod(At(J-1),At(J),1.85,Mint,6);
                }
            }
            for(double X:{-165.,184.})
            {
                const V At(X,99*S,41);
                H.Drum(At,41,29,Tire,36,Axle);
                H.Hoop(At+V(0,10*S,0),36,5,Tire,36,8,Axle);
                H.Drum(At+V(0,15*S,0),26,4,Steel,28,Axle);
                H.Drum(At+V(0,17*S,0),21,3,Ink,28,Axle);
                H.Drum(At+V(0,19*S,0),11,4,Mint,20,Axle);
                for(int I=0;I<6;++I)
                {
                    double A=I*PI/3;
                    H.Drum(At+V(15*cos(A),S*19,15*sin(A)),2.3,4,Steel,8,Axle);
                }
                H.Hoop(At+V(0,11*S,0),45,5,Ink,26,7,Axle,0,PI);
            }
        }
        H.Drum(V(-99,0,267),36,7,Steel,36);
        H.Drum(V(-99,0,272),29,4,Ink,36);
        Lenses.Drum(V(-99,0,276),21,5,Signal,32);
        // Nested light columns fade into the sky at different heights.
        for(int I=0;I<4;++I)
        {
            int K=Shaft.P.Num();
            double R=14.+16.*I;
            Shaft.Lathe(V::ZeroVector,0,21800.-1400*I,R,R*2.8,
                FPaint(Dye(I<1?0xe1ffff:0x26ffde,I==0?.9f:.32f/I)),28);
            for(int L=K+1;L<Shaft.P.Num();L+=2)Shaft.Colors[L].A=0.f;
        }
        for(int I=0;I<32;++I)
        {
            double T=I*.618034, R=71.+49.*cos(I*2.);
            V At(cos(T*2*PI)*R,sin(T*2*PI)*R,I*17);
            Orbit.Globe(At,V(2.8,2.8,9),FPaint(Dye(0x56ffea,.8f)),6);
        }
        for(int I=0;I<3;++I)Orbit.Hoop(V(0,0,8+I*180),60+I*29,2.3,FPaint(Dye(0x87fff0,.75f)),40,5);
    }
};
}

void ANightAmbulance::Build()
{
    static const NightClinic::FTruck Art;
    auto* Root=GetRootComponent();
    auto* Body=Art.Hull.Render(Root);
    Body->SetCullDistance(72000.f);
    Lamps=Art.Lenses.Render(Root,TEXT("Enamel"),false);
    Lamps->SetCullDistance(52000.f);
    Pillar=Art.Shaft.Render(Root,TEXT("Add"),false);
    Flare=Art.Orbit.Render(Root,TEXT("Add"),false);
    Pillar->SetVisibility(false);
    Flare->SetVisibility(false);
    Flare->SetCullDistance(60000.f);
    UpdateLights(GetWorld()->GetTimeSeconds());
}

void ANightAmbulance::UpdateLights(float Time)
{
    const bool On=Active();
    auto* Root=GetRootComponent();
    const FVector Beacon=Root->GetComponentTransform().TransformPosition(FVector(-99,0,278));
    if(On!=Pillar->IsVisible())
    {
        Pillar->SetVisibility(On);
        Flare->SetVisibility(On);
        if(auto* Audio=GetWorld()->GetSubsystem<UNightSound>())
        {
            if(On)Audio->At(nullptr,TEXT("Latch"),Beacon,.74f,.78f);
            else if(Wait()>0)Audio->At(nullptr,TEXT("GoldRise"),Beacon,.87f,1.04f);
        }
    }
    bool Lit=On?FMath::Fmod(Time,.44f)<.31f:Wait()<=0;
    if(Lit!=Lamps->IsVisible())Lamps->SetVisibility(Lit);
    if(!On)return;
    const double Wave=.94+.11*sin(6.2*Time);
    Pillar->SetWorldTransform(FTransform(FQuat::Identity,Beacon,FVector(Wave,Wave,1.)));
    Flare->SetWorldTransform(FTransform(FQuat(FVector::UpVector,Time*1.55),
        Beacon+FVector(0.,0.,FMath::Frac(Time*.95f)*179.),FVector(Wave,Wave,1.)));
}
