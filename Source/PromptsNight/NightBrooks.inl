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

// One section per water body. UV0 remains a valid cheap still-water
// finish. The optional material gets flow coordinates, optical depth
// (cm), whitewater, heading and fall. No scene captures or translucency.
struct FWaterMesh: FReefMesh
{
    TArray<XY> Course,Water,Tilt;
    void Show(USceneComponent* Root,FNightLightRig& Light)
    {
        auto* Sheet=Make<UProceduralMeshComponent>(Root);
        Sheet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Sheet->SetGenerateOverlapEvents(false);
        Sheet->SetCastShadow(false);
        Sheet->CreateMeshSection_LinearColor(0,P,I,N,UV,Course,Water,Tilt,Colors,{},false,false);
        Sheet->SetMaterial(0,Material(Light.Flowing?TEXT("Brook"):TEXT("Lacquer")));
        Light.Channels.Add(Sheet);
    }
};

static void Marsh(const FPool& Pool,USceneComponent* Root,FNightLightRig& Light)
{
    FRandomStream Draw(int(Pool.At.X));
    FReefMesh M;
    FWaterMesh Skin;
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
            const int K=Skin.P.Num();
            Skin.Course.Add((P-Pool.At)*.01);
            Skin.Water.Emplace(2.+24.*Shoal,-1.);
            Skin.Tilt.Emplace(0.,0.);
            Skin.Vertex(V(P,Pool.Level-(J==8?6.:0.)),V::UpVector,FPaint(Hue,.26f,float(.15*FMath::Min(1.,(1.-T)*Pool.Y/190.))));
            if(J)
            {
                const int L=(I+1)%Sides*9+J;
                if(J>1)Skin.Tri(K-1,L-1,L);
                Skin.Tri(K-1,L,K);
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
    Skin.Show(Root,Light);
    for(auto& Sprig:Plants)Plant(M,Sprig.Key,Draw,Sprig.Value);
    for(V Q:Ripples)
    {
        const V X(Draw.FRandRange(18,65),3.,0.),Y(0,2.5,0);
        M.Quad(Q-X,Q-Y,Q+X,Q+Y,FPaint(0x6ac99f,.19f,0,.18f));
    }
    M.Render(Root,TEXT("Lacquer"),false);
}

// A point bar grades from wet silt to dry sand. Opposite it, expose
// low shelves of the local bedrock. Bed height is sampled on both sides
// so the dry lip disappears into the terrain even on a steep crossfall.
static void Banks(const FRun& Run,FReefMesh& M)
{
    constexpr int Steps=10;
    for(double Side:{-1.,1.})
    {
        int Last=INDEX_NONE;
        for(const auto& Row:Run.Rows)
        {
            const double Inside=Row.Bar(Side),Outside=Row.Bar(-Side);
            const double Spread=Row.Shelf(Side);
            if(Spread<2. || Row.Grade>.58 || Row.Curtain>.02 || Row.Foam>.1){Last=INDEX_NONE;continue;}
            const int First=M.P.Num();
            const XY Edge=Row.Across(Side);
            const XY Out=XY(-Row.Tangent.Y,Row.Tangent.X)*Side;
            const auto Zone=NightReach::Climate(Edge);
            const bool Ice=Zone.Weight[1]>.38f;
            const bool Silt=Run.Kind==Reed;
            const V Up=ANightIsland::Normal(Edge.X,Edge.Y);
            const double Grade=FMath::SmoothStep(.77,.99,Up.Z);
            const double Strength=Inside+Outside;
            // The strata cut across the river. Keep shelves interrupted
            // and make them taller where the terrain rises away from us.
            const double A=.007*Edge.X+.012*Edge.Y;
            const double B=.017*Edge.X-.005*Edge.Y;
            const double Exposure=FMath::SmoothStep(-.35,.81,
                FMath::Cos(A)+.64*FMath::Sin(B)+.29*FMath::Cos(A*3.-B)+.7*(1.-Grade));
            const double Scatter=.75+.14*FMath::Sin(A)+.11*FMath::Cos(B*1.54);
            const double Width=Spread*(Inside>0.?(.46+.54*Grade)*Scatter:.36+.64*Exposure);
            const double Wet=FMath::Min(39.,Spread*.26);
            const C Rock=NightBeds::Stone(Zone);
            const C Sand=Dye(Ice?0xc8cdcc:Silt?0xb69771:0xf6cd90,0.f);
            for(int J=0;J<=Steps;++J)
            {
                const double T=double(J)/Steps;
                const XY Q=Edge+Out*FMath::Lerp(-Wet,Width,T);
                const double Ridge=.5+.3*FMath::Sin(.017*Q.X+.003*Q.Y)+.2*FMath::Cos(.011*Q.Y-.009*Q.X);
                const double Toe=FMath::SmoothStep(.04,.34,T);
                const double Dry=1.-FMath::SmoothStep(.57,1.,T);
                const double Scarp=FMath::SmoothStep(.12,.29,T)*(.74+.26*FMath::SmoothStep(.37,.48,T));
                const double High=Inside*(8.+5.*Grade)*Toe+Outside*(32.+12.*Ridge)*Exposure*Scarp;
                const double Lift=High*Dry-4.*(1.-Toe*Dry)-3.*(1.-Strength);
                C Tone=FMath::Lerp(Rock*.52f,Sand,float(.1+.85*FMath::SmoothStep(.18,.49,T+.12*Ridge)));
                if(Outside>0.)Tone=Rock*float(.33+.36*Toe+.31*Ridge+(J==4?-.22:0.));
                Tone*=float(.81+.36*Ridge);
                Tone=FMath::Lerp(Tone,Zone.Paint,float(.82*FMath::SmoothStep(.55,.94,T)));
                Tone.A=.01f;
                const V Top=ANightIsland::At(Q.X,Q.Y,Lift);
                M.Vertex(Top,Up,FPaint(Tone,float(.34+.48*Toe)));
                if(Last==INDEX_NONE || J==0)continue;
                const int K=First+J,L=Last+J;
                const V Cross=(M.P[K]-M.P[K-1])*Side;
                const V Normal=((M.P[K]-M.P[L])^Cross).GetSafeNormal();
                if(Normal.Z>0.)M.N[K-1]=FMath::Lerp(Up,Normal,Outside>0.?.88:.42).GetSafeNormal();
                if(Side>0.){M.Tri(L-1,L,K);M.Tri(L-1,K,K-1);}
                else {M.Tri(L-1,K,L);M.Tri(L-1,K-1,K);}
            }
            Last=First;
        }
    }
}

// Level lake surface, with an underwater skirt at the spillway. Optical
// depth and the wavelet mask follow the cut bed, including the inlet.
static void Basin(EWater Kind,USceneComponent* Root,FNightLightRig& Light)
{
    const auto& Lake=Lakes[Kind];
    const bool Ice=Kind==Snow,Fenland=Kind==Reed;
    const C Deep=Dye(Ice?0x0756c2:Fenland?0x043b33:0x005e84,.029f);
    const C Bright=Dye(Ice?0x52deff:Fenland?0x5ba768:0x31c0a9,.084f);
    FWaterMesh Skin;
    FReefMesh M;
    FRandomStream Draw(7191+int(Kind));
    constexpr int Sides=112,Rings=27;
    for(int I=0;I<Sides;++I)
    {
        const double A=I*UE_DOUBLE_TWO_PI/Sides;
        const XY Arm=XY(FMath::Cos(A)*Lake.Rx,FMath::Sin(A)*Lake.Ry)*(NightReach::Pitch*Lake.Rim(A));
        for(int J=0;J<=Rings;++J)
        {
            const double R=J*1.23/Rings;
            const XY P=Lake.Center()+Arm*R;
            const double Depth=Lake.Level-ANightIsland::Height(P.X,P.Y);
            const double Shoal=FMath::SmoothStep(0.,78.,Depth);
            const double Bedew=FMath::SmoothStep(0.,38.,Depth);
            const int K=Skin.P.Num();
            Skin.Course.Add((P-Lake.Center())*.023);
            Skin.Water.Emplace(FMath::Max(1.,Depth),-1.);
            Skin.Tilt.Emplace(0.,0.);
            const C Hue=FMath::Lerp(Bright,Deep,float(.94*Shoal));
            Skin.Vertex(V(P,Lake.Level-105.*FMath::SmoothStep(.96,1.23,R)),V::UpVector,
                FPaint(Hue,.26f,float(.15*Bedew)));
            if(J)
            {
                const int L=(I+1)%Sides*(Rings+1)+J;
                if(J>1)Skin.Tri(K-1,L-1,L);
                Skin.Tri(K-1,L,K);
            }
            if(Depth<4. || Depth>25. || R>1. || Draw.FRand()>.44f)continue;
            const V Shore(P,Lake.Level);
            if(Fenland)Plant(M,Shore,Draw,Depth>15.);
            if(Ice && FMath::Sin(5.*A)>.31)M.Globe(Shore,V(66,48,8),FPaint(0xc9efff,.23f),7);
        }
    }
    Skin.Show(Root,Light);
    if(M.P.Num())M.Render(Root,TEXT("Lacquer"),false);
}

static void Spring(const FRun& Run,FReefMesh& M)
{
    const auto& Row=Run.Rows[0];
    const XY Forward=Row.Tangent,Right(-Forward.Y,Forward.X);
    const C Stone=NightBeds::Stone(NightReach::Climate(Row.P));
    const FQuat Turn(V::UpVector,FMath::Atan2(Forward.Y,Forward.X));
    // Split the seam between two shoulders. Bury the uphill end of the
    // ribbon, leaving an open, dark throat that widens downstream.
    const double Width=Row.Width;
    for(int J=-2;J<=2;++J)
    {
        const XY P=Row.P+Forward*(J==0?-64.:FMath::Abs(J)==1?24.:119.)+Right*(J*Width*1.26);
        const V Base=ANightIsland::At(P.X,P.Y,-13.);
        const V Radii(129.+J*14.,J==0?Width*1.72:Width*(J<0?1.14:.96),J==-1?188.:J==1?116.:J==0?159.:68.);
        const FQuat Tilt=Turn*FQuat(V(0,1,0),.32-.09*J);
        const FQuat TurnRock=Tilt*FQuat(V::UpVector,.7*J+.25);
        M.Globe(Base,Radii,FPaint(Stone*float(.50+.06*J),.57f),6,TurnRock);
        M.Globe(Base+V(0,0,Radii.Z*.45),Radii*V(1.08,.87,.49),FPaint(Stone*float(.72-.06*J),.55f),5,TurnRock);
        if(Run.Kind==Snow)M.Globe(Base+V(0,0,Radii.Z*.61),Radii*V(.85,.93,.46),FPaint(0xe0f7ff),6,Tilt);
    }
}

static void Channel(const FRun& Run,USceneComponent* Root,FNightLightRig& Light)
{
    FWaterMesh Skin;
    double Distance=0.;
    FReefMesh M;
    FRandomStream Draw(9383+int(Run.Kind));
    Banks(Run,M);
    Spring(Run,M);
    Basin(Run.Kind,Root,Light);
    const bool Fenland=Run.Kind==Reed;
    constexpr int Strips=32;
    double Heading=0.;
    int Previous=0;
    for(int I=0;I<Run.Rows.Num();++I)
    {
        const auto& Row=Run.Rows[I];
        const V Along(Row.Tangent,0.),Across=V::UpVector^Along;
        const bool Ice=Run.Kind==Snow && NightReach::Climate(Row.P).Weight[1]>.506f;
        // Integrate travel time, so texture phase stays continuous at
        // each change of speed. The same profile drives the moving crests.
        if(I)Distance+=(Row.P-Run.Rows[I-1].P).Size()/Row.Pace();
        const double Slope=Row.Grade;
        const auto& Lake=Lakes[Run.Kind];
        const double Rapids=FMath::Max(Row.Rapids(),Row.Foam);
        Heading+=FMath::UnwindRadians(FMath::Atan2(Along.Y,Along.X)-Heading);
        auto Surface=[&](double U)
        {
            const XY P=Row.Across(U);
            const double Crest=FMath::Sin(.72*I+7.*U)+.5*FMath::Sin(.32*I-17.*U);
            // Bridge the last steep triangle at the toe. The stream's
            // sampled chord can otherwise clip through a convex rock lip.
            const double Lift=FMath::Lerp(18.+9.*Rapids+35.*Row.Curtain+24.*Row.Foam+
                122.*Row.Curtain*FMath::SmoothStep(.30,1.,Row.Foam)+(1.+5.*Rapids)*Crest,0.,
                FMath::SmoothStep(.53,1.,FMath::Abs(U)));
            const double Bed=ANightIsland::Height(P.X,P.Y);
            return V(P,Row.Surface(Bed,Lift,U));
        };
        const int First=Skin.P.Num();
        for(int J=0;J<=Strips;++J)
        {
            const double U=2.*J/Strips-1.;
            const V P=Surface(U);
            const double Facet=.5+.24*FMath::Sin(.003*P.X+.005*P.Y)+.26*FMath::Cos(.004*P.X-.002*P.Y);
            // The deepest, fastest thread shifts towards the cut bank.
            const double Shallow=FMath::SmoothStep(.48+.32*Row.Bar(U<0.?1.:-1.),1.,
                FMath::Abs(U)+.37*U*Row.Bend*(1.-FMath::Abs(U)));
            C Deep=Dye(Ice?0x0756c2:Fenland?0x043b33:0x005e84,.029f);
            const C Bright=Dye(Ice?0x2cdaff:Fenland?0x369e64:0x1bb9ae,.084f);
            C Tone=FMath::Lerp(Deep,Bright,float(.17*Facet+.62*Shallow+.09*Rapids));
            if(Ice && FMath::Abs(U)>.91+.095*FMath::Sin(.15*I+U*2.))
                Tone=Dye(FMath::Abs(U)>.94?0xe2faff:0x9ce9ff,.23f);
            V Top=P;
            double Cover=1.;
            if(!Ice && FMath::Abs(U)>.865)
            {
                const double Bar=Row.Bar(U<0.?-1.:1.);
                const C Edge=Dye(Bar>.18?0xc5b37f:Fenland?0x708845:Run.Kind==Downs?0xa3bf93:0x63b7ad,.017f);
                Tone=FMath::Lerp(Tone,Edge,float(.32+.54*Facet));
            }
            const double Foam=Row.Foam*(.65+.29*FMath::Cos(17.*U+.73*I))+
                FMath::SmoothStep(40.,260.,Row.Fall)*(.27+.22*FMath::Sin(32.*U+.21*I));
            Tone=FMath::Lerp(Tone,Dye(0xdcffff,.19f),float(FMath::Min(1.,Foam)*(1.-Shallow)));
            double Depth=1.+(1.-Shallow)*(21.+19.*Facet+6.*Rapids);
            if(P.Z<150. && Run.Kind!=Wood && Row.Pool<.01)
            {
                // Carry the darker channel out over the shelf, feather
                // across the current and sink under the sea at -2 cm.
                const double Break=11.*FMath::Sin(.008*P.X+.006*P.Y)+7.*FMath::Sin(.011*P.Y-.003*P.X);
                const double T=1.-FMath::SmoothStep(-16.,130.,P.Z+Break);
                const double Shoal=FMath::SmoothStep(.52,1.,FMath::Abs(U));
                Tone=FMath::Lerp(Tone,Dye(0x008c7d,.04f)*float(.84+.27*Facet+.38*Shoal),float(T));
                Depth+=T*43.;
                const double Bed=ANightIsland::Height(P.X,P.Y);
                // Blend only over submerged ground, with a few metres of
                // overlap before either mesh intersects the other.
                Cover=FMath::SmoothStep(-39.,-3.,Bed);
                const double Fan=1.-U*U;
                Top.Z+=T*Fan*(24.+Break*.41);
            }
            if(Row.Pool>.01)
            {
                // Blend per vertex at a flared outlet. Across a single
                // row one bank can still be well inside the still water.
                const double R=Lake.Radius((XY(P)-Lake.Center())/NightReach::Pitch);
                const double Still=1.-FMath::SmoothStep(.79,1.30,R);
                const double Below=Lake.Level-ANightIsland::Height(P.X,P.Y);
                const double Quiet=Still*FMath::SmoothStep(0.,34.,Below);
                const C BasinColor=Dye(Run.Kind==Snow?0x0756c2:Fenland?0x043b33:0x005e84,.029f);
                Tone=FMath::Lerp(Tone,BasinColor,float(Quiet));
                Depth=FMath::Lerp(Depth,FMath::Max(1.,Below),Quiet);
                Top.Z=FMath::Lerp(Top.Z,Lake.Level-7.,Quiet);
            }
            Skin.Course.Emplace(.01*U*Row.Bank(U<0.?-1.:1.),.01*Distance);
            Skin.Water.Emplace(Depth,Fenland && Rapids<.1?-1.:Rapids);
            Skin.Tilt.Emplace(Heading,FMath::Min(5.,Slope));
            // Encode distance from this irregular bank in the spare finish
            // channel. On the cheap material this is just a soft metallic ramp.
            const double Gap=(1.-FMath::Abs(U))*Row.Bank(U<0.?-1.:1.);
            Skin.Vertex(Top,(V::UpVector+Along*Slope).GetSafeNormal(),
                FPaint(Tone,float(.12+.14*Cover),float(.15*FMath::Min(1.,Gap/190.))));
            if(J && I)
            {
                const int K=First+J,L=Previous+J;
                Skin.Tri(L-1,L,K);
                Skin.Tri(L-1,K,K-1);
            }
        }
        Previous=First;
        if(Row.Foam>.27 && Row.Fall<1.)
        {
            for(int J=0;J<7;++J)
            {
                const double Lane=Draw.FRandRange(-.89,.89),R=Row.Foam*Draw.FRandRange(12.,43.);
                const V P=Surface(Lane)+V(0,0,Draw.FRandRange(-11.,4.));
                M.Globe(P,V(R,R*.86,R*.69),FPaint(J%3?0xc9f4fd:0x71cbe4,.28f,0,.19f),6);
            }
        }
        if(Row.Pool>.05 || Row.Curtain>.01 || Row.Width<86. || Surface(0.).Z<54.)continue;
        const double Side=Draw.FRand()<.5f?-1.:1.;
        const double Cross=Side*Draw.FRandRange(.61,.95);
        if(Ice && Slope<.28 && FMath::Cos(.081*I+Side)>.84 && Draw.FRand()<.24f)
        {
            const V RimPoint=Surface(.94*Side);
            const V Radius(Draw.FRandRange(43.,89.),Draw.FRandRange(23.,51.),Draw.FRandRange(8.,21.));
            const FQuat Turn(V::UpVector,FMath::Atan2(Along.Y,Along.X));
            M.Globe(RimPoint,Radius,FPaint(0x6dcbe9,.19f),7,Turn);
            M.Globe(RimPoint+V::UpVector*Radius.Z*.62,Radius*V(.94,1.,.61),FPaint(0xdcfaff,.29f),7,Turn);
        }
        const V Bank=Surface(Cross);
        if(Fenland && I%3==1)Plant(M,Bank,Draw,I%2);
        if(!Ice && !Fenland && Rapids<.22 && Row.Shelf(Side)<15. && Draw.FRand()<.064f)
            Plant(M,Surface(Side*.955),Draw,false);
        if(!Fenland && Row.Bar(Side)<.12 && Draw.FRand()<.012+.06*Rapids+.04*Row.Bar(-Side))
        {
            const V R=V(Draw.FRandRange(.65,1.14),.83,.59)*Draw.FRandRange(22.,68.);
            M.Globe(Bank-V::UpVector*8.,R,FPaint(Ice?0x6587a5:0x495968),6);
            if(Ice)M.Globe(Bank+V::UpVector*(R.Z*.52),R*V(.96,.92,.48),FPaint(0xe0f7ff),6);
        }
        if(Draw.FRand()<.13+.18*Rapids)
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
    Skin.Show(Root,Light);
    M.Render(Root,TEXT("Lacquer"),false);
}

static void DrawWaters(USceneComponent* Root,FNightLightRig& Light)
{
    for(const auto& Pool:Pools)Marsh(Pool,Root,Light);
    for(int I=0;I<RunCount;++I)Channel(Runs()[I],Root,Light);
}
}
