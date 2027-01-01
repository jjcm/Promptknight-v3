// Shallow water follows the collision surface, including the subdivided snow.
// There are no per-rock actors, simulated bodies, planar captures or light sources.
namespace NightBrooks
{
using namespace Reef;

static void Plant(FReefMesh& M,V Base,FRandomStream& Draw,bool Lily)
{
    if(Lily)
    {
        const double R=Draw.FRandRange(12,31);
        M.Globe(Base,V(R,R*.81,2.),FPaint(0x68ad52,.39f),7);
        if(Draw.FRand()<.39f)
        {
            for(int I=0;I<6;I++)
            {
                const double A=I*UE_DOUBLE_PI/3.;
                M.Globe(Base+V(6.*FMath::Cos(A),6.*FMath::Sin(A),5.),V(5,5,5),
                    FPaint(I%2?0xffaed6:0xffebd7,.42f,0,.28f),5);
            }
            M.Globe(Base+V(0,0,9),V(4,4,3),FPaint(0xffc754,.52f,0,.34f),5);
        }
        return;
    }
    for(int I=0;I<6;++I)
    {
        const V Tip=Base+V(Draw.FRandRange(-26,26),Draw.FRandRange(-26,26),Draw.FRandRange(29,93));
        M.Rod(Base,Tip,1.7,FPaint(I%2?0x69974e:0xa9be57),4);
        if(I%3==0)M.Rod(Tip,Tip+(Tip-Base)*.19,3.1,FPaint(0x9f5338),5);
    }
}

static void Marsh(const FPool& Pool,USceneComponent* Root)
{
    FRandomStream Draw(int(Pool.At.X));
    FReefMesh M;
    constexpr int Sides=96;
    auto Radial=[&](int K,double T)
    {
        const double A=K*UE_DOUBLE_TWO_PI/Sides;
        return Pool.At+XY(Pool.X*FMath::Cos(A),Pool.Y*FMath::Sin(A))*(Rim(A)*T);
    };
    TArray<TPair<V,bool>> Plants;
    TArray<V> Ripples;
    for(int I=0;I<Sides;++I)
    {
        for(int J=0;J<=8;++J)
        {
            const double T=J/8.;
            const XY P=Radial(I,T);
            const double Shoal=FMath::SmoothStep(0.,16.,Pool.Level-NightReach::Height(P.X,P.Y));
            const C Hue=FMath::Lerp(Dye(0x338164,.04f),Dye(0x033a32,.02f),float(Shoal));
            const int K=M.P.Num();
            M.Vertex(V(P,Pool.Level-(J==8?6.:0.)),V::UpVector,FPaint(Hue,.20f,.12f));
            if(J)
            {
                const int L=(I+1)%Sides*9+J;
                if(J>1)M.Tri(K-1,L-1,L);
                M.Tri(K-1,L,K);
            }
        }
        const double T=Draw.FRandRange(.34f,.96f);
        const XY P=Radial(I,T);
        const double Bed=NightReach::Height(P.X,P.Y);
        if(Bed>Pool.Level-2.)continue;
        const V Q(P,Pool.Level+1.);
        if(I%3==1 || T>.79)Plants.Emplace(Q,T<.78);
        else Ripples.Add(Q);
    }
    for(auto& Sprig:Plants)Plant(M,Sprig.Key,Draw,Sprig.Value);
    for(V Q:Ripples)
    {
        const V X(Draw.FRandRange(18,65),3.,0.),Y(0,2.5,0);
        M.Quad(Q-X,Q-Y,Q+X,Q+Y,FPaint(0x6ac99f,.19f,0,.18f));
    }
    M.Render(Root,TEXT("Lacquer"),false);
}

static void Channel(const FRun& Run,USceneComponent* Root)
{
    FReefMesh M;
    FRandomStream Draw(9383+int(Run.Kind));
    const bool Fenland=Run.Kind==Reed;
    constexpr int Strips=16;
    int Previous=0;
    for(int I=0;I<Run.Rows.Num();++I)
    {
        const auto& Row=Run.Rows[I];
        const V Along(Row.Tangent,0.),Across=V::UpVector^Along;
        const bool Ice=Run.Kind==Snow && NightReach::Climate(Row.P).Weight[1]>.506f;
        const double Slope=I?FMath::Max(0.,(NightReach::Height(Run.Rows[I-1].P.X,Run.Rows[I-1].P.Y)-
            NightReach::Height(Row.P.X,Row.P.Y))/65.):0.;
        const double Rapids=FMath::SmoothStep(.14,.49,Slope);
        auto Surface=[&](double U)
        {
            const XY P=Row.Across(U);
            const double Lift=FMath::Lerp(13.+4.*Rapids,1.,FMath::SmoothStep(.72,1.,FMath::Abs(U)));
            return V(P,ANightIsland::Height(P.X,P.Y)+Lift);
        };
        const int First=M.P.Num();
        for(int J=0;J<=Strips;++J)
        {
            const double U=2.*J/Strips-1.;
            const V P=Surface(U);
            const double Facet=.5+.24*FMath::Sin(.003*P.X+.005*P.Y)+.26*FMath::Cos(.004*P.X-.002*P.Y);
            const double Shallow=FMath::SmoothStep(.38,1.,FMath::Abs(U));
            C Deep=Dye(Ice?0x0756c2:Fenland?0x043b33:0x005e84,.029f);
            const C Bright=Dye(Ice?0x2cdaff:Fenland?0x369e64:0x1bb9ae,.084f);
            C Tone=FMath::Lerp(Deep,Bright,float(.17*Facet+.62*Shallow+.09*Rapids));
            if(Ice && FMath::Abs(U)>.81+.105*FMath::Sin(.34*I+U*2.))
                Tone=Dye(FMath::Abs(U)>.94?0xe2faff:0x9ce9ff,.23f);
            // Soften the last stretch into the tidal shelf, burying the
            // end of the strip below the sea even on an oblique beach.
            V Top=P;
            if(P.Z<56.)
            {
                const float T=float(1.-FMath::SmoothStep(-4.,56.,P.Z));
                Tone=FMath::Lerp(Tone,Dye(0x6acfb1,.04f),T);
                Top.Z-=T*8.;
            }
            if(!Ice && FMath::Abs(U)>.865)
            {
                const C Edge=Dye(Fenland?0x708845:Run.Kind==Downs?0xa3bf93:0x63b7ad,.017f);
                Tone=FMath::Lerp(Tone,Edge,float(.32+.54*Facet));
            }
            M.Vertex(Top,V::UpVector,FPaint(Tone,.26f,.09f));
            if(J && I)
            {
                const int K=First+J,L=Previous+J;
                M.Tri(L-1,L,K);
                M.Tri(L-1,K,K-1);
            }
        }
        Previous=First;
        if(Row.Width<86.)continue;
        const double Side=Draw.FRand()<.5f?-1.:1.;
        const double Cross=Side*Draw.FRandRange(.64,.92);
        const V Bank=Surface(Cross);
        if(Fenland && I%3==1)Plant(M,Bank,Draw,I%2);
        if(!Ice && !Fenland && Rapids<.22 && Draw.FRand()<.14f)
            Plant(M,Surface(Side*.955),Draw,false);
        if(!Fenland && Draw.FRand()<.21+.38*Rapids)
        {
            const V R=V(Draw.FRandRange(.65,1.14),.83,.59)*Draw.FRandRange(18.,56.);
            M.Globe(Bank-V::UpVector*8.,R,FPaint(Ice?0x6587a5:0x495968),6);
            if(Ice)M.Globe(Bank+V::UpVector*(R.Z*.52),R*V(.96,.92,.48),FPaint(0xe0f7ff),6);
        }
        if(Draw.FRand()<.33+.41*Rapids)
        {
            const V Flow=Along-V::UpVector*Slope;
            const V P=Surface(Draw.FRandRange(-.71,.71))+V(0,0,3.4);
            const V L=Flow*Draw.FRandRange(11.,42.);
            const V R=Across*Draw.FRandRange(1.,3.9);
            M.Quad(P-L,P-R,P+L,P+R,FPaint(Fenland?0x67b691:0x74cee2,.21f,0,.13f));
            if(Rapids>.18)
            {
                // A broken tongue of whitewater and a curl of bubbles.
                const double Scale=Draw.FRandRange(.42,1.12)*Rapids;
                for(int J=0;J<5;++J)
                {
                    const double T=J-2.;
                    const V Q=P+(Across*(T*11.)+Flow*(T*T*4.))*Scale;
                    const double H=Draw.FRandRange(7.,17.)*Scale;
                    M.Globe(Q,V(H,H*.8,H*.59),FPaint(J%2?0x75dfee:0xd2fafa,.28f,0,.22f),5);
                }
            }
        }
    }
    M.Render(Root,TEXT("Lacquer"),false);
}

static void DrawWaters(USceneComponent* Root)
{
    for(const auto& Pool:Pools)Marsh(Pool,Root);
    for(int I=0;I<4;++I)Channel(Runs()[I],Root);
}
}
