#include "NightStructure.h"
#include "NightLandscape.h"
#include "NightSkyDrive.h"

namespace ShoalArt
{
namespace SunGateArt
{
using V=FVector;
using Paint=Reef::FPaint;
const Paint Onyx(0x142133,.62f),Glaze(0x12635c,.32f,.14f),Leaf(0x259783,.34f),
    Rose(0xcb4f37,.75f),Ochre(0xf0a153,.56f),Umber(0x743525,.72f),Bone(0xffe6bd,.47f),
    Brass(0xdba145,.36f,.72f),Gilt(0xffbf54,.32f,.48f,.11f),
    Tube(0xffe6a5,.36f,.07f,1.1f),Dawn(0xffab48,.27f,.21f,.54f);

// The avenue comes downhill along +X here. Measure each stone plinth on
// its own side of the crossfall. Only the crosshead needs both piers.
struct FArch
{
    FNightBuild& K;
    static constexpr double Span=523.;

    int Pier(double Y)
    {
        const int Id=K.Panel(ENightPart::Masonry,245);
        auto& M=K.Art(Id);
        const V Root=K.At(V(0,Y,0));
        const double Base=K.Site.Height(Root.X,Root.Y)-Root.Z;
        auto Block=[&](double Bottom,double Top,double W,Paint Tone)
        {
            K.Box(Id,V(0,Y,(Bottom+Top)*.5),V(W,W,(Top-Bottom)*.5),Tone);
        };
        auto Band=[&](double Z,double Thick,double Radius,Paint Tone)
        {
            M.Drum(Root+V(0,0,Z),Radius,Thick,Tone,12,K.Heading);
        };

        Block(Base-70.,Base+14.,77.,Onyx);
        Block(Base+14.,Base+23.,73.,Brass);
        Block(Base+23.,Base+91.,64.,Rose);
        Block(Base+91.,Base+100.,68.,Bone);
        Block(Base+100.,Base+108.,71.,Glaze);
        K.Block(Id,V(0,Y,Base+19.),V(70.,70.,89.));
        for(double F:{-1.,1.})
        {
            K.Box(Id,V(65.*F,Y,Base+56.),V(1.5,45.,22.),Umber);
            for(int J=-1;J<=1;++J)
                K.Box(Id,V(67.5*F,Y+J*26.,Base+56.),V(1.5,9.,9.),Ochre,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
        }
        Band(Base+113.,10.,60.,Leaf);
        Band(Base+124.,12.,51.,Brass);
        const double Foot=Base+130.;
        M.Lathe(Root,Foot,449.,45.,36.,Glaze,12,0.,2.*UE_DOUBLE_PI,K.Heading);
        for(int I=0;I<12;++I)
        {
            const double R=I*UE_DOUBLE_PI/6.;
            const V Axis(cos(R),sin(R),0.);
            K.Rod(Id,V(0,Y,Foot)+Axis*45.,V(0,Y,450.)+Axis*36.,I%3?2.1:3.2,I%3?Leaf:Brass,5);
        }
        K.Block(Id,V(0,Y,(Base+108.+425.)*.5),V(40.,40.,(425.-Base-108.)*.5));
        Band(430.,9.,44.,Brass);
        Band(440.,11.,48.,Leaf);
        Band(451.,11.,54.,Ochre);
        Block(456.,469.,59.,Glaze);
        Block(469.,588.,52.,Rose);
        Block(588.,598.,60.,Onyx);
        Block(598.,607.,64.,Brass);
        K.Block(Id,V(0,Y,516.),V(53.,53.,91.));

        // Frosted cylindrical lantern, with six narrow bronze mullions.
        Band(617.,20.,45.,Glaze);
        Band(634.,14.,38.,Brass);
        Band(685.,88.,29.,Tube);
        for(int I=0;I<6;++I)
        {
            const double R=I*UE_DOUBLE_PI/3.;
            const V Off(30.*cos(R),Y+30.*sin(R),0.);
            K.Rod(Id,Off+V(0,0,640.),Off+V(0,0,729.),2.7,Onyx,6);
        }
        Band(732.,9.,37.,Brass);
        Band(741.,9.,43.,Glaze);
        M.Lathe(Root,745.,769.,43.,8.,Leaf,12,0.,2.*UE_DOUBLE_PI,K.Heading);
        M.Globe(Root+V(0,0,772.),V(10.,10.,12.),Gilt,10);
        K.Block(Id,V(0,Y,678.),V(29.,29.,71.));
        K.Kindle(Id,Root+V(0,0,687.),425.,0xffc175);
        return Id;
    }

    // The two wheel guards carry salt-glazed urns. Each blade curls from
    // a folded centre vein. The outside rank bends over the lip, while
    // the younger leaves lift and show their paler undersides.
    void Urn(double S)
    {
        const int Id=K.Panel(ENightPart::Prop,80);
        const V Foot(149.,Span*S,0.);
        V C=K.At(Foot);
        const double Z=K.Site.Height(C.X,C.Y)-C.Z;
        C.Z+=Z;
        K.Block(Id,Foot+V(0,0,Z+38.),V(42.,42.,85.));
        auto& M=K.Art(Id);
        M.Drum(C-V(0,0,18.),54.,82.,Onyx,12);
        M.Drum(C+V(0,0,25.),49.,9.,Gilt,16);
        M.Lathe(C,29.,53.,36.,24.,Rose,18);
        M.Drum(C+V(0,0,53.),30.,9.,Glaze,18);
        M.Lathe(C,57.,70.,28.,51.,Glaze,24);
        M.Lathe(C,70.,98.,51.,59.,Leaf,24);
        M.Drum(C+V(0,0,99.),62.,9.,Brass,24);
        M.Drum(C+V(0,0,109.),60.,11.,Glaze,24);
        M.Drum(C+V(0,0,115.),53.,3.,Paint(0x463721,.98f),24);
        for(int I=0;I<12;++I)
        {
            const double R=I*UE_DOUBLE_PI/6.;
            const V Axis(cos(R),sin(R),0.);
            M.Rod(C+Axis*50.+V(0,0,70.),C+Axis*58.+V(0,0,96.),2.8,Bone,5);
        }
        const Paint Jade(0x147046),Sea(0x27904a),Lime(0x98c93c),Sun(0xf4db61);
        for(int J=0;J<20;++J)
        {
            const double A=J*2.4+S*.58,Age=J/19.;
            const double Reach=43.+51.*Age+12.*sin(A*3.);
            const double Peak=114.-41.*Age+13.*sin(J*4.);
            const V Out(cos(A),sin(A),0.),Side(-sin(A),cos(A),0.);
            const Paint Light=J<3?Sun:(J%3==0?Lime:Sea);
            const float Bud=float(1.-Age);
            const V Raised=Out*(Reach*(.70+.29*Age))+V(0,0,Peak-87.*Age);
            const double Arch=25.+36.*Age;
            for(double Face:{1.,-1.})for(int H:{-1,1})
            {
                // A shared pair of vertices at each cross-section keeps
                // normals smooth along the curl and sharp over the fold.
                for(int I=0;I<=9;++I)
                {
                    const double T=I/9.,A1=T*UE_DOUBLE_PI*.86;
                    const double W=(.025+sin((.135+.865*T)*UE_DOUBLE_PI))*(11.+6.*Age);
                    const V Spine=C+Out*(5.+Age*8.)+Raised*T+Side*(T*T*10.*cos(A*2.))+
                        V(0,0,110.+sin(A1)*Arch);
                    const V Along=Raised+Side*(20.*T*cos(A*2.))+V(0,0,cos(A1)*Arch*UE_DOUBLE_PI*.86);
                    const V Wing=Side*H+(-Out*(1.-T)+V(0,0,T))*.32;
                    const V Normal=(Along^Wing).GetSafeNormal()*(Face*H);
                    const float Change=float(FMath::SmoothStep(.0,.85,T));
                    Paint Vein=Light,Fringe=Light;
                    Vein.Color=FMath::Lerp(Jade.Color,Light.Color,Change);
                    Fringe.Color=FMath::Lerp(Vein.Color,Lime.Color,.18f+.32f*Bud);
                    if(Face<0.)
                    {
                        Vein.Color*=.68f;
                        Fringe.Color*=.77f;
                    }
                    const int First=M.P.Num();
                    M.Vertex(Spine,Normal,Vein);
                    M.Vertex(Spine+Wing*W,Normal,Fringe);
                    if(!I)continue;
                    if(Face*H>0.)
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
        // Moss and river stones over the planting soil.
        for(int I=0;I<14;++I)
        {
            const double A=I*2.4+S,R=25.+1.52*I,W=7.+2.*sin(A*4.);
            M.Globe(C+V(R*cos(A),R*sin(A),117.),V(W,W*.7,W*.5),I%5==0?Ochre:I%3?Jade:Onyx,8,
                FQuat(V::UpVector,A+1.2));
        }
    }

    // Raised cream enamel letters. The broad strokes and clipped corners
    // stay legible at the turnoff. Read left to right from either direction.
    void Letters(int Id,double F)
    {
        constexpr TCHAR Name[]=TEXT("SUNSPIRE");
        for(int I=0;I<8;++I)
        {
            const double Offset=(I-3.5)*73.;
            int Layer=0;
            auto Stroke=[&](double A,double B,double C,double D)
            {
                const double DY=-F*(C-A),DZ=D-B;
                const double Half=.5*FMath::Sqrt(DY*DY+DZ*DZ);
                K.Box(Id,V(F*(34.+.07*(Layer++%3)),-F*(Offset+.5*(A+C)),526.+.5*(B+D)),V(4.,Half+1.8,5.),
                    Tube,FQuat(V::ForwardVector,FMath::Atan2(DZ,DY)));
            };
            switch(Name[I])
            {
            case 'S':
                Stroke(20,31,-12,31); Stroke(-12,31,-21,22); Stroke(-21,22,-21,10);
                Stroke(-21,10,-13,2); Stroke(-13,2,13,-2); Stroke(13,-2,21,-10);
                Stroke(21,-10,21,-22); Stroke(21,-22,12,-31); Stroke(12,-31,-20,-31);
                break;
            case 'U':
                Stroke(-21,31,-21,-19); Stroke(-21,-19,-9,-31); Stroke(-9,-31,9,-31);
                Stroke(9,-31,21,-19); Stroke(21,-19,21,31);
                break;
            case 'N':
                Stroke(-21,-31,-21,31); Stroke(-21,31,21,-31); Stroke(21,-31,21,31);
                break;
            case 'R':
            case 'P':
                Stroke(-21,-31,-21,31); Stroke(-21,31,12,31); Stroke(12,31,21,22);
                Stroke(21,22,21,8); Stroke(21,8,12,-1); Stroke(12,-1,-20,-1);
                if(Name[I]=='R')Stroke(0,-1,22,-31);
                break;
            case 'I':
                Stroke(-16,31,16,31); Stroke(0,31,0,-31); Stroke(-16,-31,16,-31);
                break;
            case 'E':
                Stroke(-21,-31,-21,31); Stroke(-21,31,20,31);
                Stroke(-21,1,13,1); Stroke(-21,-31,20,-31);
                break;
            }
        }
    }

    void Build()
    {
        const int North=Pier(-Span);
        const int South=Pier(Span);
        Urn(-1.);
        Urn(1.);
        const int Id=K.Tether(North,South);
        K.Site.Architecture.Panels[Id].Strength=165;
        auto& M=K.Art(Id);
        K.Solid(Id,V(0,0,526.),V(30.,472.,58.),Onyx);
        K.Box(Id,V(0,0,462.),V(42.,471.,6.),Glaze);
        K.Box(Id,V(0,0,455.),V(41.,469.,2.),Brass);
        K.Box(Id,V(0,0,590.),V(39.,471.,6.),Leaf);
        K.Box(Id,V(0,0,600.),V(46.,460.,4.),Brass);
        // Short fan-shaped braces in the corners leave the whole lane open.
        for(double S:{-1.,1.})
        {
            for(int I=0;I<3;++I)
            {
                const V Start(0.,S*(Span-36.),343.+I*32.);
                const V End(0,S*(327.+I*32.),456.);
                const double Radius=I==2?9.:6.;
                K.Rod(Id,Start,End,Radius,I==1?Glaze:Brass,8);
                if(I==0)K.Block(Id,(Start+End)*.5,V(Radius,Radius,(End-Start).Size()*.5),
                    FQuat::FindBetweenNormals(V::UpVector,(End-Start).GetSafeNormal()));
            }
            for(double F:{-1.,1.})
            {
                for(int J=0;J<3;++J)
                {
                    const double Wide=67.-J*13.;
                    K.Box(Id,V(34.*F,S*(389.+J*6.),523.+J*19.),V(4.,Wide,4.5),J==0?Gilt:Brass);
                }
                K.Box(Id,V(33.*F,S*234.,480.),V(3.,234.,2.),Brass);
                K.Box(Id,V(33.*F,S*234.,572.),V(3.,234.,2.),Gilt);
                K.Box(S<0?North:South,V(F*55.,S*Span,526.),V(4.,31.,31.),
                    Glaze,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
                K.Box(S<0?North:South,V(F*60.,S*Span,526.),V(2.,17.,17.),
                    Gilt,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
            }
        }
        Letters(Id,1.);
        Letters(Id,-1.);

        // Sunrise fan. Bronze ribs alternate with short fins. Cap the back
        // of each face so players coming down the hill see the same enamel.
        const V Root=K.At(V(0,0,603.));
        const FQuat Turn=K.Turn(FQuat(V::RightVector,.5*UE_DOUBLE_PI));
        constexpr double Start=.5*UE_DOUBLE_PI,End=1.5*UE_DOUBLE_PI;
        M.Lathe(Root,-14.,14.,154.,154.,Glaze,36,Start,End,Turn);
        for(double F:{-1.,1.})
        {
            const double Z=14.*F;
            M.Lathe(Root,Z,Z,F>0?154.:0.,F>0?0.:154.,Glaze,36,Start,End,Turn);
            M.Hoop(Root+Turn.GetAxisZ()*Z,150.,4.,Gilt,38,6,Turn,Start,End);
            for(int J=1;J<=13;++J)
            {
                const double R=J*UE_DOUBLE_PI/14.;
                const V Axis(0,cos(R),sin(R));
                const V A(F*19.,0,603.);
                K.Rod(Id,A+Axis*59.,A+Axis*(J%2?133.:105.),J%2?5.2:3.,J%2?Gilt:Ochre,6);
            }
            for(int I=0;I<3;++I)
                K.Box(Id,V(F*24.,0,619.+I*16.),V(6.,264.-I*37.,4.5),I==0?Brass:Gilt);
            const V Sun=Root+Turn.GetAxisZ()*(F*31.);
            M.Lathe(Sun,-8.,8.,59.,59.,Gilt,24,Start,End,Turn);
            M.Lathe(Sun,8.*F,8.*F,F>0?58.:0.,F>0?0.:58.,Dawn,24,Start,End,Turn);
            M.Hoop(Sun+Turn.GetAxisZ()*(8.*F),58.,3.8,Tube,24,5,Turn,Start,End);
        }
        K.Block(Id,V(0,0,647.),V(18.,132.,63.));
        K.Block(Id,V(0,0,730.),V(16.,77.,20.));
    }
};
}

void SunGate(FNightLandscape& Site)
{
    const FTransform Frame=NightSkyDrive::Gateway();
    const FVector Forward=Frame.GetUnitAxis(EAxis::X);
    FNightBuild Kit(Site,Frame.GetLocation(),FMath::Atan2(Forward.Y,Forward.X));
    SunGateArt::FArch{Kit}.Build();
}
}
