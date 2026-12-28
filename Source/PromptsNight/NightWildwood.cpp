#include "NightWildwood.h"

namespace ShoalArt
{
namespace Wildwood
{
using V=Reef::V;
using C=Reef::C;
using XY=FVector2D;
using Reef::FPaint;

constexpr double Tau=UE_DOUBLE_TWO_PI;
// Successive leaves turn by this angle, so no two ever stack.
constexpr double Golden=2.39996323;
// The lower half of a billow is this much flatter than its crown.
constexpr double Paunch=.62;
// No leaf hangs lower. Fighters and their sights pass underneath.
constexpr double Headroom=278.;
// One repeat of a leaf map and of a bark map in centimetres. The maps are
// drawn to these sizes in Tools/Art/leafwork.py.
constexpr double LeafTile=170.,BarkTile=90.;

static V Ray(double A,double Z=0.){return V(cos(A),sin(A),Z);}
static V Lift(double Z){return V(0,0,Z);}
static V Unit(V P,V Otherwise=V(0,0,1)){return P.GetSafeNormal(1.e-8,Otherwise);}
static V Arc(V A,V B,V D,double T){return A*((1.-T)*(1.-T))+B*(2.*T*(1.-T))+D*(T*T);}
// A positive dip lowers the +X end.
static FQuat Pose(double Yaw,double Dip=0.){return FQuat(V::UpVector,Yaw)*FQuat(V::RightVector,Dip);}
static double Ease(double Lo,double Hi,double X){return FMath::SmoothStep(Lo,Hi,X);}
static C Blend(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
// Two axes across a unit direction, chosen so that X ^ Y = Z.
static void Basis(V Z,V& X,V& Y)
{
    X=((FMath::Abs(Z.Z)>.9?V::ForwardVector:V::UpVector)^Z).GetSafeNormal();
    Y=Z^X;
}

// Four pigments, from the shaded underside to the sunlit edge of a mass.
// Alpha is glow in M_Lacquer. A trace of it reads as light through leaves.
struct FTone
{
    C Deep,Body,Lit,Spark;
    FTone(uint32 Shade,uint32 Mid,uint32 Sun,uint32 Edge,float Glow=.015f)
        :Deep(Reef::Dye(Shade,Glow*.4f)),Body(Reef::Dye(Mid,Glow*.6f)),Lit(Reef::Dye(Sun,Glow)),Spark(Reef::Dye(Edge,Glow)){}
    C At(double T) const
    {
        if(T<.4)return Blend(Deep,Body,T/.4);
        if(T<.78)return Blend(Body,Lit,(T-.4)/.38);
        return Blend(Lit,Spark,(T-.78)/.22);
    }
};
// Groove and ridge, and whatever has settled around the foot of the tree.
struct FBark
{
    C Dark,Light,Moss;
    FBark(uint32 Groove,uint32 Ridge,uint32 Lichen)
        :Dark(Reef::Dye(Groove,0.f)),Light(Reef::Dye(Ridge,0.f)),Moss(Reef::Dye(Lichen,0.f)){}
};
struct FKnot
{
    V At;
    double R;
};
// A limb that bends, wanders off its line and tapers from a stout collar.
struct FBranch
{
    V A,B,D;
    double Thick,Thin;
    V Sway=V(0,0,0);
    V At(double T) const {return Arc(A,B,D,T)+Sway*sin(Tau*T);}
    V Run(double T) const {return Unit(At(T+.02)-At(T-.02));}
    double Girth(double T) const {return FMath::Lerp(Thick,Thin,pow(T,.7))*(1.+.3*exp(-12.*T));}
};
// One billow of leaf: half length, half width and the rise of its crown.
// Flow streams its leaves. Only ranks zero and one survive at a distance.
struct FPuff
{
    V At,Size;
    FQuat Turn=FQuat::Identity;
    V Flow=V(0,0,0);
    int Rank=0;
};
// A mass of foliage with its lesser billows, and the limb that holds it:
// the height where that leaves the bole and how thick it is there.
struct FMass
{
    V At,Size;
    double Yaw;
    int Pups;
    double From,Thick,Dip=0.;
};
// How a species lays on its leaves. Dabs counts the strokes on a billow one
// metre in radius. Wing, Notch and Tip place three lobes along each stroke.
struct FBrush
{
    double Dabs,Length,Width;
    double Wing=.56,Notch=.44,Tip=1.,Peel=.2,Swirl=.5;
    C Fleck=C(0,0,0,0);
    double Flecks=0.;
};
// How a crystal is finished up close. Sap is the colour of whatever it grows
// out of, and Graft is how much of that shows at its foot. Soft rolls the light
// over its edges, from flat facets at zero to a smooth drip at one. Edges on
// the side of Front are rubbed back by Worn centimetres.
struct FCut
{
    C Sap=C(0,0,0,0);
    double Graft=0.,Soft=.18,Worn=0.;
    V Front=V(0,0,0);
};
// What a crystal hands on to the next: its colour anywhere along its length.
struct FShoot
{
    C Root,Neck,Peak;
    double Cap;
    C At(double T) const {return T<1.-Cap?Blend(Root,Neck,T/(1.-Cap)):Blend(Neck,Peak,(T-1.+Cap)/Cap);}
};

// Centre and girth of a rising stem at a height.
static FKnot Climb(TArrayView<const FKnot> Knots,double Z)
{
    for(int J=1;J<Knots.Num();++J)
    {
        const FKnot& Foot=Knots[J-1];
        const FKnot& Head=Knots[J];
        if(Head.At.Z<Z)continue;
        const double T=(Z-Foot.At.Z)/(Head.At.Z-Foot.At.Z);
        return {FMath::Lerp(Foot.At,Head.At,T),FMath::Lerp(Foot.R,Head.R,T)};
    }
    return Knots.Last();
}
// Dial turns about the axis of a billow. Fall runs from zero at its crown
// to pi at its foot.
static V Facing(double Dial,double Fall){return V(cos(Dial)*sin(Fall),sin(Dial)*sin(Fall),cos(Fall));}
static V Extent(const FPuff& Puff,double Z){return Puff.Size*V(1,1,Z<0.?Paunch:1.);}
static V Shell(const FPuff& Puff,V Way,double Swell=1.)
{
    return Puff.At+Puff.Turn.RotateVector(Way*Extent(Puff,Way.Z)*Swell);
}
static V Crest(const FPuff& Puff,V Way){return Unit(Puff.Turn.RotateVector(Way/Extent(Puff,Way.Z)));}
// Below one inside a billow, one on its skin.
static double Depth(const FPuff& Puff,V P)
{
    const V L=Puff.Turn.UnrotateVector(P-Puff.At);
    return (L/Extent(Puff,L.Z)).Size();
}
static V Clear(V P){return V(P.X,P.Y,FMath::Max(P.Z,Headroom));}
// Plain paint has no seams to hide, so it is mapped by one slanting view of
// the whole tree.
static XY Slant(V P){return XY(P|V(.81,.52,.27),P|V(-.31,.55,.78))/BarkTile;}

struct FGrower
{
    FWildMesh& M;
    const bool Far;
    const uint32 Seed;
    // Written down as the tree grows, while somebody wants to know.
    FWildBones* const Bones;
    // Vertical span of the crown, and how strongly pigments warm toward the
    // top of it.
    double Low=300.,High=900.,Warmth=.24;
    // Centre and half extent of the crown.
    V Middle=V(0,0,600),Breadth=V(300,300,300);
    TArray<FKnot,TInlineAllocator<14>> Bole;
    TArray<FPuff,TInlineAllocator<48>> Crown;
    int Serial=0,Leaves=0;
    // The coat of whatever is drawn as a leaf, how freely it flutters and the
    // beat it keeps. Petals of porcelain and pillows of snow are plain paint.
    ECoat Leafage=ECoat::Blade;
    double Supple=1.,Beat=0.;

    FGrower(FWildMesh& Mesh,bool Distant,uint32 Number,FWildBones* Notes)
        :M(Mesh),Far(Distant),Seed(Number),Bones(Notes){}

    // Noise by index, never by sequence. Skipping detail in the distant
    // mesh cannot move a branch of the tree it stands in for.
    double Dice(int K) const
    {
        uint32 H=(uint32(K)*0x9e3779b1u)^Seed;
        H^=H>>15;H*=0x85ebca6bu;
        H^=H>>13;H*=0xc2b2ae35u;
        H^=H>>16;
        return H/4294967296.;
    }
    double Dice(int K,double Lo,double Hi) const {return FMath::Lerp(Lo,Hi,Dice(K));}
    C Glaze(const FTone& Tone,double T,double Z) const
    {
        return Tone.At(T+Warmth*(FMath::Clamp((Z-Low)/(High-Low),0.,1.)-.5));
    }

    // Leaves are drawn one after another, and each keeps its own beat.
    void Wake(){Beat=Dice(60000+Leaves++);}
    // One point of a leaf. Side runs from -1 to 1 across it and Run from the
    // heel, which stays on its twig, to the tip. Plain paint never flutters.
    int Vein(V At,V Normal,C Color,double Side,double Run,double Rough=.84)
    {
        const FPaint Paint(Color,float(Rough),0.f);
        if(Leafage==ECoat::Plain)return M.Put(At,Normal,Paint,Leafage,Slant(At));
        return M.Put(At,Normal,Paint,Leafage,XY(Side,Run),Beat,Supple*Run*(.3+.7*Run));
    }
    // Notes for whoever takes the tree apart.
    void Note(TArrayView<const FKnot> Knots,C Dark,C Light,double Rough=.87,ECoat Coat=ECoat::Bark,int Turns=0) const
    {
        if(!Bones)return;
        FWildPole& Pole=Bones->Poles.AddDefaulted_GetRef();
        for(const FKnot& Knot:Knots)Pole.Rings.Add({Knot.At,Knot.R});
        Pole.Dark=Dark;
        Pole.Light=Light;
        Pole.Coat=Coat;
        Pole.Turns=Turns;
        Pole.Rough=Rough;
    }
    void Shed(V Heel,V Tip,V Sky,double Wide,C Root,C End,ECoat Coat) const
    {
        if(Bones)Bones->Leaves.Add({Heel,Tip-Heel,Sky,Wide,Root,End,Coat});
    }
    // Reef front faces wind clockwise. Out picks the side that faces the
    // world, and the collapsed half of a quad at a pole is dropped.
    void Face(int A,int B,int D,V Out)
    {
        const V Front=(M.P[D]-M.P[A])^(M.P[B]-M.P[A]);
        if(Front.SizeSquared()<1.e-2)return;
        if((Front|Out)<0.)M.Tri(A,D,B);
        else M.Tri(A,B,D);
    }
    void Face(int A,int B,int D){Face(A,B,D,M.N[A]+M.N[B]+M.N[D]);}

    // A sculpted sheet or tube. Rungs run along it and columns cross it.
    // Normals come from the finished form. Out only says which side is front.
    // Chart gives the place on the map, and how far the sheet flutters there.
    template<class TAt,class TOut,class TInk,class TChart>
    void Skin(int Rungs,int Cols,bool Ring,TAt At,TOut Out,TInk Ink,ECoat Coat,TChart Chart)
    {
        // A tube ends on a copy of its first column, so a map can run right
        // round it and close.
        const int K=M.P.Num(),Wide=Cols+1;
        auto Lap=[&](int S){return Ring?(S+Cols)%Cols:FMath::Clamp(S,0,Cols);};
        TArray<V,TInlineAllocator<160>> Net;
        Net.Reserve((Rungs+1)*Wide);
        for(int J=0;J<=Rungs;++J)for(int S=0;S<Wide;++S)Net.Add(At(J,Lap(S)));
        for(int J=0;J<=Rungs;++J)
        for(int S=0;S<Wide;++S)
        {
            const V Along=Net[FMath::Min(J+1,Rungs)*Wide+S]-Net[FMath::Max(J-1,0)*Wide+S];
            const V Across=Net[J*Wide+Lap(S+1)]-Net[J*Wide+Lap(S-1)];
            const V Hint=Out(J,Lap(S)).GetSafeNormal();
            V Normal=(Along^Across).GetSafeNormal(1.e-4,Hint);
            if((Normal|Hint)<0.)Normal=-Normal;
            const V Spot=Net[J*Wide+S],Place=Chart(J,S);
            M.Put(Spot,Normal,Ink(J,Lap(S)),Coat,Coat==ECoat::Plain?Slant(Spot):XY(Place.X,Place.Y),Beat,Supple*Place.Z);
        }
        for(int J=0;J<Rungs;++J)
        for(int S=0;S<Cols;++S)
        {
            const int A=K+J*Wide+S;
            Face(A,A+1,A+1+Wide);
            Face(A,A+1+Wide,A+Wide);
        }
    }
    template<class TAt,class TOut,class TInk>
    void Skin(int Rungs,int Cols,bool Ring,TAt At,TOut Out,TInk Ink)
    {
        Skin(Rungs,Cols,Ring,At,Out,Ink,ECoat::Plain,[](int,int){return V(0,0,0);});
    }

    // Rings sit exactly on the knots. The frame is carried along the curve,
    // so a bend never pinches, and Wind turns the pleats as they climb.
    // A map goes round in whole turns and keeps its shape along the stem, so
    // bark grows finer as a limb thins.
    template<class TPleat,class TInk>
    void Tube(TArrayView<const FKnot> Rings,int Sides,double Wind,TPleat Pleat,TInk Ink,
              ECoat Coat=ECoat::Plain,int Turns=0)
    {
        const double Tile=Coat==ECoat::Mass?LeafTile:BarkTile;
        if(!Turns)
        {
            double Stout=0.;
            for(const FKnot& Ring:Rings)Stout=FMath::Max(Stout,Ring.R);
            Turns=FMath::Max(1,FMath::RoundToInt32(.8*Tau*Stout/Tile));
        }
        TArray<double,TInlineAllocator<24>> Climbed;
        Climbed.Add(Dice(M.P.Num()+70000));
        for(int J=1;J<Rings.Num();++J)
        {
            const double Span=FMath::Clamp(.5*Tau*(Rings[J].R+Rings[J-1].R)/Turns,.28*Tile,1.3*Tile);
            Climbed.Add(Climbed[J-1]+(Rings[J].At-Rings[J-1].At).Size()/Span);
        }
        const int Rungs=Rings.Num()-1;
        TArray<V,TInlineAllocator<24>> Major,Minor;
        V Axis=V::ForwardVector;
        for(int J=0;J<=Rungs;++J)
        {
            const V Heading=(Rings[FMath::Min(J+1,Rungs)].At-Rings[FMath::Max(J-1,0)].At).GetSafeNormal();
            if(!J && FMath::Abs(Heading.X)>.8)Axis=V::RightVector;
            Axis=(Axis-Heading*(Axis|Heading)).GetSafeNormal();
            Major.Add(Axis);
            Minor.Add(Heading^Axis);
        }
        auto Spoke=[&](int J,int S)
        {
            const double A=Tau*S/Sides+Wind*J/Rungs;
            return Major[J]*cos(A)+Minor[J]*sin(A);
        };
        Skin(Rungs,Sides,true,
            [&](int J,int S){return Rings[J].At+Spoke(J,S)*(Rings[J].R*Pleat(J,S));},
            Spoke,Ink,Coat,[&](int J,int S){return V(double(Turns)*S/Sides,Climbed[J],0.);});
    }

    void Stem(TArrayView<const FKnot> Knots,int Sides,const FBark& Bark,double Flute=.07,double Wind=0.)
    {
        Note(Knots,Bark.Dark,Bark.Light);
        TArray<FKnot,TInlineAllocator<14>> Rings;
        if(Far)
        {
            const int End=Knots.Num()-1,Cuts=End>4?3:End>3?2:1;
            for(int J=0;J<=Cuts;++J)Rings.Add(Knots[J*End/Cuts]);
            Sides=3;
        }
        else Rings.Append(Knots.GetData(),Knots.Num());
        const int Key=977*++Serial;
        Tube(Rings,Sides,Wind,
            [&](int,int S){return Far?1.14:1.+(S%2?Flute:-Flute);},
            [&](int J,int S)
            {
                const double Ridge=Far?.42:.14+.34*Dice(Key+J*31+S*7)+(S%2?.26:0.);
                return FPaint(Blend(Bark.Dark,Bark.Light,Ridge),.87f);
            },ECoat::Bark);
    }
    // The bole stands on its own root flutes. They spread at the ground, fade
    // by the knee and wind a little way around as it climbs into its shade.
    void Trunk(TArrayView<const FKnot> Knots,int Toes,const FBark& Bark,double Spread=.52,double Wind=.8)
    {
        Bole.Append(Knots.GetData(),Knots.Num());
        if(Far){Stem(Knots,3,Bark);return;}
        Note(Knots,Bark.Dark,Bark.Light);
        const int Key=977*++Serial;
        Tube(Knots,Toes*2,Wind,
            [&](int J,int S)
            {
                const double Splay=.07+Spread*exp(-FMath::Max(0.,Knots[J].At.Z)/34.);
                return (S%2?1.+Splay*Dice(Key+S,.8,1.24):1.-.5*Splay)+Dice(Key+J*17+S*3+60,-.035,.035);
            },
            [&](int J,int S)
            {
                const double Z=Knots[J].At.Z;
                const double Ridge=.16+.32*Dice(Key+J*31+S*7+200)+(S%2?.3:0.)-.2*Ease(250.,430.,Z);
                const double Damp=(1.-Ease(10.,132.,Z))*(S%2?.7:.4)*Dice(Key+S+400,.35,1.25);
                return FPaint(Blend(Blend(Bark.Dark,Bark.Light,Ridge),Bark.Moss,Damp),.87f);
            },ECoat::Bark);
    }
    V Heart(double Z) const {return Climb(Bole,Z).At;}
    double Waist(double Z) const {return Climb(Bole,Z).R;}
    // Toes run on from the flutes, knuckle once and dive. They stay low
    // enough to step over.
    void Roots(int Toes,const FBark& Bark,double Stride=.9)
    {
        if(Far)return;
        const int Key=613*++Serial;
        for(int J=0;J<Toes;++J)
        {
            const double A=(J+.5)*Tau/Toes+.09,Turn=Dice(Key+J,-.36,.36),Long=Stride*Dice(Key+J+20,.84,1.2);
            const FKnot Path[]={{Ray(A)*20.+Lift(34),12.5},{Ray(A)*(48.*Long)+Lift(12),10.},
                {Ray(A+Turn)*(76.*Long),7.},{Ray(A+Turn*1.7)*(106.*Long)-Lift(34),2.5}};
            Tube(Path,4,.4,[](int,int){return 1.;},
                [&](int K,int S)
                {
                    const C Rind=Blend(Bark.Dark,Bark.Light,.16+.5*Dice(Key+J*40+K*5+S+80));
                    return FPaint(Blend(Rind,Bark.Moss,K==1 || K==2?.5*Dice(Key+J*40+K*5+S+300):0.),.87f);
                },ECoat::Bark);
        }
    }
    // A healed knot: a lip of bark around a dark scar.
    void Burl(double Z,double A,double Size,const FBark& Bark)
    {
        if(Far)return;
        const V Out=Ray(A),Round=Ray(A+UE_DOUBLE_HALF_PI),Seat=Heart(Z)+Out*(Waist(Z)*.95);
        auto Rim=[&](int S){return Round*cos(Tau*S/6.+.3)+Lift(1.25*sin(Tau*S/6.+.3));};
        Skin(2,6,true,
            [&](int J,int S){return Seat+Rim(S)*(Size*(J==0?0.:J==1?.6:1.2))+Out*(Size*(J==0?.14:J==1?.42:-.26));},
            [&](int J,int S){return Out+Rim(S)*(J==2?1.:.2);},
            [&](int J,int S)
            {
                return FPaint(J==0?Blend(Bark.Dark,C(0,0,0,0),.45):Blend(Bark.Dark,Bark.Light,J==1?.62+.06*S:.3),.87f);
            },
            ECoat::Bark,[&](int J,int S){return V(S/6.+A,.31*J+.01*Z,0.);});
    }
    void Limb(const FBranch& Arm,const FBark& Bark,int Sides=5,int Cuts=4,bool Keep=false)
    {
        if(Far && !Keep)return;
        TArray<FKnot,TInlineAllocator<8>> Knots;
        for(int J=0;J<=Cuts;++J)
        {
            const double T=double(J)/Cuts;
            Knots.Add({Arm.At(T),Arm.Girth(T)});
        }
        Stem(Knots,Sides,Bark,.06,.5);
    }

    // A main billow and the lesser ones that break from its shoulders. A
    // fourth sits up on top and spoils the dome. Returns the main one.
    int Billow(V At,V Size,double Yaw,int Pups,int Key,bool Echo=false,V Flow=V(0,0,0),double Dip=0.)
    {
        const int Main=Crown.Num(),Round=Pups>3?Pups-1:Pups;
        const FQuat Turn=Pose(Yaw,Dip);
        const double Stack=FMath::Max(Size.Z,.5*Size.X);
        // In the distance the main billow fills out for the ones left behind.
        Crown.Add({At,Size*(Far && Pups?1.13:1.),Turn,Flow,0});
        for(int K=0;K<Pups;++K)
        {
            const int Grain=Key+K*7;
            const bool Knob=K>=3 && K==Pups-1;
            const double A=(K+Dice(Grain,-.27,.27))*Tau/Round+Dice(Key+50)*Tau,Share=Dice(Grain+1,.5,.7);
            const V Shift=Knob?V(cos(A)*.36*Size.X,sin(A)*.36*Size.Y,.5*Size.Z):
                V(cos(A)*.82*Size.X,sin(A)*.82*Size.Y,Stack*Dice(Grain+2,-.32,.12));
            Crown.Add({At+Turn.RotateVector(Shift),Size*V(Share,Share*Dice(Grain+3,.86,1.12),FMath::Min(1.,Share*1.24)),
                Turn*Pose(A),Flow,Echo && K==0?1:2});
        }
        return Main;
    }
    // A limb climbs into a billow, then forks to the lesser ones around it.
    void Bough(int Main,int Forks,V Root,double Thick,const FBark& Bark,bool Keep=false)
    {
        if(Far && !Keep)return;
        const FPuff& Pad=Crown[Main];
        const V End=Pad.At-Lift(Pad.Size.Z*.2),Way=End-Root;
        const V Side=Unit(V::UpVector^Way,V(1,0,0))*(Dice(Main*19+7)<.5?-15.:15.);
        const FBranch Arm{Root,Root+Way*V(.46,.46,.74),End,Thick,Thick*.36,Side};
        Limb(Arm,Bark,Thick>13.5?6:5,4,Keep);
        if(Far)return;
        for(int K=1;K<=Forks;++K)
        {
            const FPuff& Pup=Crown[Main+K];
            const double T=K==1?.44:.68;
            const V Fork=Arm.At(T),Tip=Pup.At-Lift(Pup.Size.Z*.25);
            Limb({Fork,Fork+(Tip-Fork)*V(.4,.4,.2)+Arm.Run(T)*24.,Tip,Arm.Girth(T)*.6,2.6},Bark,4,2);
        }
    }

    // Measures the crown once every billow is in place.
    void Gather()
    {
        V Lo=Crown[0].At,Hi=Lo;
        for(const FPuff& Puff:Crown)
        {
            Lo=Lo.ComponentMin(Puff.At-Puff.Size*V(1,1,Paunch));
            Hi=Hi.ComponentMax(Puff.At+Puff.Size);
        }
        Middle=(Lo+Hi)*.5;
        Middle.Z=FMath::Lerp(Lo.Z,Hi.Z,.3);
        Breadth=((Hi-Lo)*.5).ComponentMax(V(80,80,80));
        Low=Lo.Z;
        High=Hi.Z;
    }
    bool Stands(int K) const {return !Far || Crown[K].Rank<2;}
    // Bits of the other billows that swallow a point.
    uint64 Cover(V P,int Self,double Limit) const
    {
        uint64 Bits=0;
        for(int K=0;K<Crown.Num();++K)
            if(K!=Self && Stands(K) && Depth(Crown[K],P)<Limit)Bits|=uint64(1)<<(K&63);
        return Bits;
    }
    // Zero in the open and one where two billows press together.
    double Nook(V P,int Self) const
    {
        double Close=2.;
        for(int K=0;K<Crown.Num();++K)
            if(K!=Self && Stands(K))Close=FMath::Min(Close,Depth(Crown[K],P));
        return 1.-Ease(.8,1.42,Close);
    }
    // Leaves take most of their light from the billow they lie on and some
    // from the whole crown, so a tree turns from sun to shade as one form.
    V Veil(V P,V Sky) const
    {
        const V Whole=Unit((P-Middle)/(Breadth*Breadth));
        return Unit(Sky*.62+Whole*.38+Lift(.14));
    }
    double Value(V P,V Sky,int Self) const
    {
        const double Rise=(P.Z-Low)/(High-Low),Open=((P-Middle)/Breadth).Size();
        return .47+.17*Sky.Z+Warmth*(Rise-.5)+.3*(FMath::Min(Open,1.1)-.8)-.44*Nook(P,Self);
    }

    // A billow is a loose sphere with a scalloped hem. Faces that lie wholly
    // inside a neighbour are never built.
    void Body(const FPuff& Puff,int Self,const FTone& Tone,double Bias,ECoat Coat=ECoat::Mass)
    {
        static constexpr double Falls[][3]={{1.3,0.,0.},{.82,1.8,0.},{.68,1.34,2.04}};
        const double Radius=sqrt(Puff.Size.X*Puff.Size.Y);
        const int Rings=Far?(Radius>130.?2:1):(Radius>128.?3:2);
        const int N=Far?5:Radius>128.?8:Radius>54.?7:5;
        const int Key=Self*97+1000,Base=M.P.Num();
        if(Bones && Coat==ECoat::Mass)Bones->Masses.Add({Puff.At,Puff.Size,Puff.Turn,Tone.At(.24),Tone.At(.8)});
        const XY Patch(Dice(Key+90),Dice(Key+91));
        TArray<uint64,TInlineAllocator<32>> Buried;
        auto Place=[&](double Dial,double Fall,double Swell,double Tint)
        {
            const V Way=Facing(Dial,Fall),Sky=Crest(Puff,Way),P=Clear(Shell(Puff,Way,Swell));
            // The map is laid over the crown of the billow like a cloth and
            // gathered again at its foot. No leaf is stretched and no seam
            // shows. Every billow is cut from another part of it.
            const double Half=sin(.5*Fall);
            const double Drop=Fall<3.?2.*Half*(1.+(Puff.Size.Z/Radius-1.)*Half*Half)/LeafTile:0.;
            const XY Map=Patch+XY(cos(Dial)*Puff.Size.X,sin(Dial)*Puff.Size.Y)*Drop;
            M.Put(P,Veil(P,Sky),FPaint(Tone.At(Value(P,Sky,Self)+Tint+Bias),.84f),Coat,Coat==ECoat::Plain?Slant(P):Map);
            Buried.Add(Cover(P,Self,.76));
        };
        Place(0.,0.,Far?.92:1.,Far?.05:.02);
        for(int J=0;J<Rings;++J)
        for(int S=0;S<N;++S)
        {
            const double Grain=Dice(Key+J*23+S*3)-.5,Tip=S%2?1.:-1.,Hem=J==Rings-1 && !Far?Tip*.12:0.;
            Place(Tau*(S+.5*J+Grain*.4)/N,Falls[Rings-1][J]+Hem,(Far?1.08:1.02)+Grain*.2,Far?.05:Tip*.045);
        }
        Place(0.,UE_DOUBLE_PI,.94,-.04);
        auto Close=[&](int A,int B,int D)
        {
            if(Buried[A]&Buried[B]&Buried[D])return;
            Face(Base+A,Base+B,Base+D,(M.P[Base+A]+M.P[Base+B]+M.P[Base+D])/3.-Puff.At);
        };
        const int Foot=1+Rings*N;
        for(int S=0;S<N;++S)
        {
            const int Next=(S+1)%N;
            Close(0,1+S,1+Next);
            for(int J=0;J+1<Rings;++J)
            {
                const int Here=1+J*N+S,There=1+J*N+Next;
                Close(Here,There,Here+N);
                Close(There,There+N,Here+N);
            }
            Close(Foot,Foot-N+S,Foot-N+Next);
        }
    }
    // One stroke of leaf: three leaves fanned from a dark heel. They are lit as
    // part of the crown beneath them, never as loose cards. Each has a midrib
    // of its own, and all three stir on the same beat.
    void Dab(V Base,V Along,V Sky,V Normal,double Long,double Wide,const FBrush& Brush,C Heel,C Tint)
    {
        Wake();
        const V Side=Unit(Sky^Along),Half=Side*(Wide*.5),Run=Along*Long,Lap=Sky*(Wide*.1);
        const C Mid=Blend(Heel,Tint,.55);
        const V Foot=Base-Run*.14-Sky*(Long*.1);
        const V West=Base+Run*Brush.Wing-Half-Lap,Peak=Base+Run*Brush.Tip-Lap*.6,East=Base+Run*(Brush.Wing+.08)+Half-Lap;
        const V Left=Base+Run*Brush.Notch-Half*.34+Lap*.4,Right=Base+Run*(Brush.Notch+.05)+Half*.3+Lap*.4;
        // The outer leaves are a little fuller than the straight line from
        // heel to tip.
        auto Hip=[&](V End,double Hand){return FMath::Lerp(Foot,End,.52)+Half*(.2*Hand)-Run*.04;};
        auto Lobe=[&](V Near,V End,V Off,double Lean)
        {
            const V Facet=Normal+Side*Lean;
            const int K=Vein(Clear(Foot),Normal,Heel,0.,0.);
            Vein(Clear(Near),Unit(Facet-Side*.2),Mid,-1.,.5);
            Vein(Clear(End),Unit(Facet),Tint,0.,1.);
            Vein(Clear(Off),Unit(Facet+Side*.2),Mid,1.,.5);
            Face(K,K+1,K+2,Sky);
            Face(K,K+2,K+3,Sky);
        };
        Lobe(Hip(West,-1.),West,Left,-.28);
        Lobe(Left,Peak,Right,0.);
        Lobe(Right,East,Hip(East,1.),.28);
        Shed(Foot,Peak,Sky,Wide*.52,Heel,Tint,Leafage);
        Shed(Foot,Leaves%2?West:East,Sky,Wide*.5,Heel,Mid,Leafage);
    }
    // Strokes run downhill, lean away from the heart of the tree and stream
    // with the flow of their billow.
    void Dapple(const FPuff& Puff,int Self,const FTone& Tone,const FBrush& Brush)
    {
        const V R=Puff.Size*.01;
        const int Key=Self*131+4000,Count=FMath::Max(3,int(Brush.Dabs*(R.X*R.Y+R.Y*R.Z+R.Z*R.X)/3.+.5));
        for(int I=0;I<Count;++I)
        {
            const int Grain=Key+I*11;
            const double Fall=acos(1.-1.62*(I+Dice(Grain,.2,.8))/Count),Dial=I*Golden+Dice(Key)*Tau;
            const V Way=Facing(Dial,Fall),Sky=Crest(Puff,Way),Base=Shell(Puff,Way);
            if(Cover(Base,Self,1.04))continue;
            const V Slope=Unit(Shell(Puff,Facing(Dial,Fall+.1))-Base),Away=Unit((Base-Middle)*V(1,1,0),V(0,0,0));
            V Along=Slope+Away*.35+(Sky^Slope)*(Brush.Swirl*Dice(Grain+1,-1.,1.));
            if(!Puff.Flow.IsNearlyZero())Along=Along*.45+Puff.Flow;
            Along=Unit(Along-Sky*(Along|Sky),Slope);
            const double T=Value(Base,Sky,Self)+Dice(Grain+4,-.08,.1);
            Dab(Base,Unit(Along+Sky*Brush.Peel),Sky,Veil(Base,Sky),
                Brush.Length*Dice(Grain+2,.8,1.22),Brush.Width*Dice(Grain+3,.82,1.2),Brush,
                Tone.At(T-.14),Dice(Grain+5)<Brush.Flecks?Brush.Fleck:Tone.At(T+.2));
        }
    }
    void Foliage(const FTone& Tone,const FBrush& Brush)
    {
        Gather();
        for(int J=0;J<Crown.Num();++J)
        {
            if(!Stands(J))continue;
            // Every billow is mixed a little differently.
            Body(Crown[J],J,Tone,Dice(J*7+55,-.06,.06));
            if(!Far)Dapple(Crown[J],J,Tone,Brush);
        }
    }
    // Snow settles on the top of each main billow and slumps to a soft edge.
    void Caps(const FTone& Snow)
    {
        if(Far)return;
        for(int Host=0;Host<Crown.Num();++Host)
        {
            FPuff Pile=Crown[Host];
            if(Pile.Rank)continue;
            Pile.At+=Pile.Turn.RotateVector(Lift(Pile.Size.Z*.3));
            Pile.Size*=V(.84,.84,.82);
            // No billow owns a negative number, so the host hides the
            // underside of its own snow.
            Body(Pile,-1-Host,Snow,.36,ECoat::Plain);
        }
    }

    // A small single leaf, lit mostly by the sky it faces. A negative fold
    // raises the edges into a channel.
    void Leaf(V Base,V Along,V Sky,double Width,C Root,C Tip,double Fold=.16,double Wide=.42,double Rough=.8)
    {
        Wake();
        const V Side=Unit(Sky^Along)*(Width*.5);
        const V Up=Unit(Along^Side),Tilt=Fold<0.?-Side:Side,Face0=Unit(Up*.5+Unit(Sky)*.5);
        const V Waist0=Base+Along*Wide-Up*(Width*Fold);
        const C Mid=Blend(Root,Tip,.5);
        const int A=Vein(Base,Face0,Root,0.,0.,Rough);
        const int B=Vein(Base+Along,Face0,Tip,0.,1.,Rough);
        const int L=Vein(Waist0-Side,Unit(Face0*Width-Tilt*.7),Mid,-1.,.5,Rough);
        const int R=Vein(Waist0+Side,Unit(Face0*Width+Tilt*.7),Mid,1.,.5,Rough);
        Face(A,L,B,Up);
        Face(A,B,R,Up);
        // Anything slimmer is a mark on the bark.
        if(Width>8.)Shed(Base,Base+Along,Up,Width,Root,Tip,Leafage);
    }
    // A longer leaf that bends at the belly. Five points and four facets.
    void Blade(V Base,V Bend,V Tip,V Sky,double Width,C Root,C Belly,C End,double Fold=.18,double Rough=.76)
    {
        Wake();
        const V Side=Unit(Sky^(Tip-Base))*(Width*.5);
        const V Rear=Unit((Bend-Base)^Side),Fore=Unit((Tip-Bend)^Side);
        const V Up=Unit(Rear+Fore),Tilt=Fold<0.?-Side:Side;
        const V Edge=Bend-Up*(Width*Fold);
        const C Rim=Blend(Belly,Root,.32);
        const int A=Vein(Base,Rear,Root,0.,0.,Rough);
        const int K=Vein(Bend,Up,Belly,0.,.5,Rough);
        const int B=Vein(Tip,Fore,End,0.,1.,Rough);
        const int L=Vein(Edge-Side,Unit(Up*Width-Tilt),Rim,-1.,.5,Rough);
        const int R=Vein(Edge+Side,Unit(Up*Width+Tilt),Rim,1.,.5,Rough);
        Face(A,L,K);Face(A,K,R);
        Face(K,L,B);Face(K,B,R);
        Shed(Base,Tip,Up,Width,Root,End,Leafage);
    }
    // A star fan: blossom, maple leaf, salt flake or cactus flower. Its petals
    // wear one half of a leaf and the mirror of it.
    void Star(V At,V Facet,double Radius,int Points,double Notch,double Cup,C Eye,C Rim,double Turn=0.,double Rough=.7)
    {
        Wake();
        const V Z=Unit(Facet);
        V X,Y;
        Basis(Z,X,Y);
        const int K=Vein(At,Z,Eye,0.,0.,Rough),N=Points*2;
        for(int J=0;J<N;++J)
        {
            const double A=Turn+Tau*J/N,R=Radius*(J%2?Notch:1.);
            const V D=X*cos(A)+Y*sin(A);
            Vein(At+D*R+Z*(Cup*R),Unit(Z-D*Cup),J%2?Blend(Eye,Rim,.5):Rim,J%2?1.:0.,J%2?.5:1.,Rough);
        }
        for(int J=0;J<N;++J)Face(K,K+1+J,K+1+(J+1)%N,Z);
        // Three points make a tuft of spines, and those are not worth a petal.
        if(Points>3)Shed(At,At+X*Radius,Z,Radius*.8,Eye,Rim,Leafage);
    }
    // A star folded out of blades. Each stands on its own ridge, sinks to a
    // crisp valley on either side and has a length of its own. It wears the map
    // and comes apart like any other star. 2*Points triangles as well.
    void Rosette(V At,V Facet,double Radius,int Points,double Notch,double Cup,C Eye,C Rim,double Turn,double Rough)
    {
        Wake();
        const V Z=Unit(Facet);
        V X,Y;
        Basis(Z,X,Y);
        const int Key=80000+Leaves*13;
        const double Step=Tau/Points;
        auto Spoke=[&](double A){return X*cos(A)+Y*sin(A);};
        for(int J=0;J<Points;++J)
        {
            const double A=Turn+Step*J,Long=Radius*Dice(Key+J,.82,1.08);
            const V D=Spoke(A),Aside=Z^D;
            const int K=Vein(At,Z,Eye,0.,0.,Rough);
            for(const double Hand:{-1.,1.})
            {
                const V E=Spoke(A+.5*Step*Hand);
                Vein(At+(E+Z*(Cup-.12))*(Radius*Notch),Unit(Z-E*Cup+Aside*(.5*Hand)),Blend(Eye,Rim,.5),1.,.5,Rough);
            }
            Vein(At+(D+Z*Cup)*Long,Unit(Z-D*Cup),Rim,0.,1.,Rough);
            Face(K,K+1,K+3,Z);
            Face(K,K+3,K+2,Z);
        }
        if(Points>3)Shed(At,At+X*Radius,Z,Radius*.8,Eye,Rim,Leafage);
    }

    // A stride that calls at every billow once before it repeats.
    int Hop() const {return Crown.Num()%5?5:Crown.Num()%7?7:11;}
    // Bare twigs fork out of the upper crown and carry its last few leaves.
    void Sprigs(int Count,double Long,const FBark& Bark,C Heel,C Tint)
    {
        if(Far)return;
        for(int I=0;I<Crown.Num() && Count>0;++I)
        {
            const int Self=(I*Hop()+1)%Crown.Num(),Grain=9000+I*17;
            const FPuff& Puff=Crown[Self];
            const V Way=Facing(I*Golden+.7,Dice(Grain,.2,1.05)),Sky=Crest(Puff,Way),Hide=Shell(Puff,Way);
            if(Puff.At.Z<Middle.Z || Cover(Hide,Self,1.15))continue;
            --Count;
            const V Rise=Unit(Sky+Lift(.5)),Side=Unit(Rise^Ray(I*Golden+1.3),V(1,0,0));
            const double Tall=Long*Dice(Grain+1,.78,1.25);
            const V Bend=Hide+Rise*(Tall*.45)-Side*(Tall*.08),End=Hide+Rise*Tall+Side*(Tall*.14);
            auto Rind=[&](int,int S){return FPaint(Blend(Bark.Dark,Bark.Light,.2+.2*S),.87f);};
            Tube({{Hide-Sky*(Tall*.35),Tall*.052},{Bend,Tall*.034},{End,0.}},3,0.,[](int,int){return 1.;},Rind,ECoat::Bark);
            for(int K=0;K<2;++K)
            {
                const double Hand=K?-1.:1.;
                const V Fork=FMath::Lerp(Hide,Bend,K?.96:.5),Tip=Fork+(Rise*.72+Side*(Hand*.8))*(Tall*(K?.4:.54));
                Tube({{Fork,Tall*.026},{Tip,0.}},3,0.,[](int,int){return 1.;},Rind,ECoat::Bark);
                Leaf(Tip-Rise*3.,Unit(Side*Hand+Rise*.5)*(Tall*.44),Sky,Tall*.21,Heel,Tint);
                Leaf(FMath::Lerp(Fork,Tip,.55),Unit(Rise-Side*(Hand*.7))*(Tall*.4),Sky,Tall*.2,Heel,Tint);
            }
            Leaf(End-Rise*4.,Unit(Rise+Side*.5)*(Tall*.46),Unit(Sky+Side*.3),Tall*.22,Heel,Tint);
        }
    }
    // Open flowers ride on the skin of the crown.
    void Blooms(int Count,double Size,int Petals,double Notch,double Cup,C Eye,C Rim)
    {
        if(Far)return;
        for(int I=0;I<Crown.Num()*3 && Count>0;++I)
        {
            const int Self=(I*Hop()+2)%Crown.Num();
            const FPuff& Puff=Crown[Self];
            const V Way=Facing(I*Golden+.4,Dice(7000+I,.45,1.75)),Seat=Shell(Puff,Way,1.03),Sky=Crest(Puff,Way);
            if(Cover(Seat,Self,1.08) || Seat.Z<Headroom+20.)continue;
            --Count;
            Star(Seat+Sky*5.,Sky+Lift(.2),Size*Dice(7300+I,.8,1.2),Petals,Notch,Cup,Eye,Rim,I);
        }
    }
    // A hanging spray. Strokes turn about a thin cord and shrink to its tip.
    void Strand(V Top,V End,double Bow,int Count,const FTone& Tone,const FBrush& Brush,C Cord,int Key)
    {
        const V Out=Unit((End-Middle)*V(1,1,0),V(1,0,0));
        const V Bend=FMath::Lerp(Top,End,.3)+Out*Bow+Lift((Top.Z-End.Z)*.16);
        if(Far)
        {
            Tube({{Top,0.},{Arc(Top,Bend,End,.45),Brush.Width*.5},{End,0.}},3,0.,[](int,int){return 1.;},
                [&](int J,int){return FPaint(Tone.At(.36+.2*J),.84f);},ECoat::Mass);
            return;
        }
        Tube({{Top,2.6},{Arc(Top,Bend,End,.5),1.8},{End,0.}},3,0.,[](int,int){return 1.;},
            [&](int,int){return FPaint(Cord,.87f);},ECoat::Bark);
        for(int I=0;I<Count;++I)
        {
            const double T=(I+Dice(Key+I*5,.2,.6))/Count,A=I*Golden+Key,Taper=(1.-.45*T)*Dice(Key+I*5+1,.84,1.18);
            const V P=Arc(Top,Bend,End,T),Run=Unit(Arc(Top,Bend,End,T+.04)-P,V(0,0,-1));
            const V Side=Unit(Ray(A)-Run*(Ray(A)|Run),Out);
            const double Shade=.4+.24*T+.12*(Side|Out)+Dice(Key+I*5+2,-.08,.1);
            Dab(P,Unit(Run+Side*.36),Side,Veil(P,Unit(Side+Out*.7)),Brush.Length*Taper,Brush.Width*Taper,Brush,
                Tone.At(Shade-.18),Dice(Key+I*5+3)<Brush.Flecks?Brush.Fleck:Tone.At(Shade+.2));
        }
    }
    // A lick of foliage: billows strung along a curve and turned to face its
    // run, full near the root and pointed at the tip.
    void Plume(V A,V B,V D,double Width,int Count,const FTone& Tone)
    {
        if(Far)
        {
            static constexpr double Stops[]={0.,.3,.68,1.},Swells[]={0.,1.04,.74,0.};
            TArray<FKnot,TInlineAllocator<4>> Rings;
            for(int J=0;J<4;++J)Rings.Add({Arc(A,B,D,Stops[J]),Width*Swells[J]});
            Tube(Rings,4,.6,[](int,int){return 1.;},
                [&](int J,int S){return FPaint(Glaze(Tone,.24+.17*J+(S%2?.07:0.),Rings[J].At.Z),.84f);},ECoat::Mass);
            return;
        }
        // The first billow starts a little way out and leaves the limb bare.
        const double Step=1./(Count+.7);
        for(int K=0;K<Count;++K)
        {
            const double T=(K+1.)*Step,R=Width*(.72+1.3*T-2.05*T*T);
            const V Reach=Arc(A,B,D,T+Step*.5)-Arc(A,B,D,T-Step*.5),Run=Unit(Reach);
            Crown.Add({Arc(A,B,D,T),V(R,R*.9,Reach.Size()*1.05),FQuat::FindBetweenNormals(V::UpVector,Run),Run*1.3,2});
        }
    }

    // Hard-edged crystal. Each side keeps its own plane and its own tint, and
    // both run on over the neck into the point, so that no ring of paint marks
    // where it starts. Cap is the share of the length taken by the point. It
    // ends unevenly, as crystals do. A corner of the neck only slides along its
    // own edge, which leaves every wall flat. Seven points and three triangles
    // a side, and three more for each edge that is rubbed.
    FShoot Prism(V Foot,V Rise,double Thick,double Thin,double Cap,int Sides,const FTone& Tone,
                 double Rough=.24,double Metal=.12,const FCut& Cut=FCut())
    {
        const V Neck=Foot+Rise*(1.-Cap),Peak=Foot+Rise;
        // A slender needle breaks up with the crystal it stands on.
        if(Thick>=9.)Note({{Foot,Thick},{Neck,Thin},{Peak,0.}},Tone.At(.16),Tone.At(.72),Rough,ECoat::Mass);
        const FShoot Shoot{Blend(Tone.At(.12),Cut.Sap,Cut.Graft),Tone.At(.56),Tone.At(1.),Cap};
        const V Axis=Rise.GetSafeNormal();
        V X,Y;
        Basis(Axis,X,Y);
        const int Key=389*++Serial;
        const double Turn=Dice(Key)*Tau;
        if(Far)
        {
            Splinter(Foot,Neck,Peak,X,Y,Thick,Thin,Turn,Key,Tone,Rough,Metal);
            return Shoot;
        }

        // The point leans a little to one side of its axis.
        const double Lean=Dice(Key+100)*Tau,Slip=.56*Cap/(1.-Cap);
        const V Tip=Peak+(X*cos(Lean)+Y*sin(Lean))*(.22*Thin);
        TArray<V,TInlineAllocator<8>> Spokes,Feet,Necks,Walls,Bevels;
        for(int S=0;S<Sides;++S)
        {
            const double A=Turn+Tau*S/Sides;
            const V E=X*cos(A)+Y*sin(A);
            Spokes.Add(E);
            Feet.Add(Foot+E*Thick);
            Necks.Add(FMath::Lerp(Feet[S],Neck+E*Thin,1.+Slip*(Dice(Key+S+80)-.5)));
        }
        for(int S=0;S<Sides;++S)
        {
            const int Next=(S+1)%Sides;
            Walls.Add(((Feet[Next]-Feet[S])^(Necks[S]-Feet[S])).GetSafeNormal());
            Bevels.Add(((Necks[Next]-Necks[S])^(Tip-Necks[S])).GetSafeNormal());
        }
        // How the light would lie on a corner if the whole form were turned.
        auto Turned=[&](int S,bool Above)
        {
            const int Prior=(S+Sides-1)%Sides;
            const V Side=Walls[Prior]+Walls[S];
            return Unit(Above?Side+Bevels[Prior]+Bevels[S]:Side);
        };
        auto Soften=[&](V Facet,V Round){return Unit(FMath::Lerp(Facet,Round,Cut.Soft));};
        auto Rubbed=[&](int S){return Cut.Worn>0. && (Spokes[S]|Cut.Front)>-.35;};
        const int First=M.P.Num();
        for(int S=0;S<Sides;++S)
        {
            const int Next=(S+1)%Sides;
            const double Shift=(Dice(Key+S+1)-.5)*.34,Near=Rubbed(S)?Cut.Worn:0.,Off=Rubbed(Next)?Cut.Worn:0.;
            const V Wall=Walls[S],Bevel=Bevels[S];
            const V Across=(Feet[Next]-Feet[S]).GetSafeNormal(),Seam=(Necks[Next]-Necks[S]).GetSafeNormal();
            const V Low0=Feet[S]+Across*Near,Low1=Feet[Next]-Across*Off,Top0=Necks[S]+Seam*Near,Top1=Necks[Next]-Seam*Off;
            // Every facet is its own flat piece of the map, grown lengthwise and
            // folded over the neck without a break.
            const XY Patch(Dice(Key+S+40),Dice(Key+S+60));
            auto Lay=[&](V D){return Patch+XY(D|Across,(Wall^Across)|D)/BarkTile;};
            auto Corner=[&](V At,V Normal,C Color,XY Map)
            {
                return M.Put(At,Normal,FPaint(Color,float(Rough),float(Metal)),ECoat::Mass,Map);
            };
            const C Root=Blend(Tone.At(.12+Shift),Cut.Sap,Cut.Graft),Neckline=Tone.At(.56+Shift);
            const XY Here=Lay(Top0-Feet[S]),There=Lay(Top1-Feet[S]);
            const V Reach=Tip-Necks[S];
            const int K=Corner(Low0,Soften(Wall,Turned(S,false)),Root,Lay(Low0-Feet[S]));
            Corner(Low1,Soften(Wall,Turned(Next,false)),Root,Lay(Low1-Feet[S]));
            Corner(Top1,Soften(Wall,Turned(Next,true)),Neckline,There);
            Corner(Top0,Soften(Wall,Turned(S,true)),Neckline,Here);
            Face(K,K+1,K+2);
            Face(K,K+2,K+3);
            Corner(Top0,Soften(Bevel,Turned(S,true)),Neckline,Here);
            Corner(Top1,Soften(Bevel,Turned(Next,true)),Neckline,There);
            Corner(Tip,Soften(Bevel,Axis),Tone.At(1.),
                Lay(Necks[S]-Feet[S]+Seam*(Reach|Seam)+(Wall^Seam)*(Reach|(Bevel^Seam))));
            Face(K+4,K+5,K+6);
        }
        // A rubbed edge spans the gap between two walls, and then between two
        // facets of the point. It borrows their corners, so light rolls over it.
        for(int S=0;S<Sides;++S)
        {
            if(!Rubbed(S))continue;
            const int Here=First+7*S,Prior=First+7*((S+Sides-1)%Sides);
            Face(Prior+1,Prior+2,Here+3);
            Face(Prior+1,Here+3,Here);
            Face(Prior+5,Here+4,Here+6);
        }
        return Shoot;
    }
    // The same crystal at a distance, in three flat sides.
    void Splinter(V Foot,V Neck,V Peak,V X,V Y,double Thick,double Thin,double Turn,int Key,const FTone& Tone,double Rough,double Metal)
    {
        constexpr int Sides=3;
        for(int S=0;S<Sides;++S)
        {
            const double A=Turn+Tau*S/Sides,B=A+Tau/Sides;
            const V E=X*cos(A)+Y*sin(A),F=X*cos(B)+Y*sin(B);
            const double Shift=(Dice(Key+S+1)-.5)*.34;
            const V Low0=Foot+E*Thick,Low1=Foot+F*Thick,Top0=Neck+E*Thin,Top1=Neck+F*Thin;
            const V Wall=((Low1-Low0)^(Top0-Low0)).GetSafeNormal(),Bevel=((Top1-Top0)^(Peak-Top0)).GetSafeNormal();
            const C Root=Tone.At(.12+Shift),Neckline=Tone.At(.56+Shift);
            // Every facet is its own flat piece of the map, grown lengthwise.
            const V Across=(Low1-Low0).GetSafeNormal();
            const XY Patch(Dice(Key+S+40),Dice(Key+S+60));
            auto Cut=[&](V At,V Facet,C Color)
            {
                const V Off=At-Low0;
                return M.Put(At,Facet,FPaint(Color,float(Rough),float(Metal)),ECoat::Mass,
                    Patch+XY(Off|Across,(Facet^Across)|Off)/BarkTile);
            };
            const int K=Cut(Low0,Wall,Root);
            Cut(Low1,Wall,Root);
            Cut(Top1,Wall,Neckline);
            Cut(Top0,Wall,Neckline);
            Face(K,K+1,K+2);
            Face(K,K+2,K+3);
            Cut(Top0,Bevel,Tone.At(.74+Shift));
            Cut(Top1,Bevel,Tone.At(.74+Shift));
            Cut(Peak,Bevel,Tone.At(1.));
            Face(K+4,K+5,K+6);
        }
    }
    // A drop of cut glass that hangs by its point, fullest at Belly of its
    // length. Every facet is flat but for a breath of roundness, so the drops
    // wink one after another as they swing. 2*Sides triangles.
    void Drop(V Top,double Tall,double Wide,double Belly,int Sides,double Turn,const FTone& Glass,double Rough,double Metal)
    {
        const V Girdle=Top-Lift(Tall*Belly);
        for(int S=0;S<Sides;++S)
        {
            const double A=Turn+Tau*S/Sides,B=A+Tau/Sides;
            const V E=Ray(A),F=Ray(B),Left=Girdle+E*Wide,Right=Girdle+F*Wide;
            const C Waistline=Glass.At(S%2?.7:.5);
            for(const bool Under:{false,true})
            {
                const V Point=Under?Top-Lift(Tall):Top;
                V Facet=((Right-Left)^(Point-Left)).GetSafeNormal();
                if((Facet|(E+F))<0.)Facet=-Facet;
                auto Corner=[&](V At,V Round,C Color)
                {
                    return M.Put(At,Unit(FMath::Lerp(Facet,Round,.14)),FPaint(Color,float(Rough),float(Metal)),ECoat::Plain,Slant(At),Beat);
                };
                const int K=Corner(Left,E,Waistline);
                Corner(Right,F,Waistline);
                Corner(Point,Lift(Under?-1.:1.),Glass.At(Under?1.:.3));
                Face(K,K+1,K+2);
            }
        }
    }
};

// Raises every mass of a crown on its own forked limb. The first few limbs
// and the first pup of the first few masses also stand in the distance.
static void Raise(FGrower& G,TArrayView<const FMass> Masses,const FBark& Bark,int Limbs,int Echoes,V Flow=V(0,0,0))
{
    for(int J=0;J<Masses.Num();++J)
    {
        const FMass& Mass=Masses[J];
        const int Main=G.Billow(Mass.At,Mass.Size,Mass.Yaw,Mass.Pups,200+J*61,J<Echoes,Flow,Mass.Dip);
        G.Bough(Main,FMath::Min(Mass.Pups,J<4?2:1),G.Heart(Mass.From),Mass.Thick,Bark,J<Limbs);
    }
}

// ---- 0 Tea Terraces. Emerald meadows.

// A garden camphor clipped into floating clouds around an S-bend bole.
static void Cloudstep(FGrower& G)
{
    const FTone Tea(0x1a5f52,0x2f9358,0x8fcd4f,0xe8f08e,.014f);
    const FBark Bark(0x4b3040,0xa8775a,0x6f9a52);
    G.Trunk({{V(0,0,-40),37},{V(0,0,4),33},{V(1,-1,36),29},{V(4,-3,95),28},{V(0,2,175),26},{V(-4,3,250),25},
             {V(-9,4,322),24},{V(-54,14,430),20},{V(-42,4,545),16},{V(20,-14,650),12},{V(60,-12,836),5}},5,Bark,.52,.9);
    G.Roots(5,Bark);
    G.Burl(142.,2.4,14.,Bark);
    G.Burl(232.,-.7,11.,Bark);
    const FMass Pads[]={
        {V(240,50,428),V(138,116,90),.2,4,304.,15.},{V(-288,-36,504),V(130,110,86),3.3,4,350.,13.5},
        {V(46,228,578),V(116,102,82),1.5,3,430.,11.},{V(-80,-218,624),V(110,98,78),-1.9,3,470.,10.},
        {V(224,-88,688),V(122,104,82),-.3,3,570.,10.},{V(-138,106,768),V(112,98,80),2.5,3,610.,9.},
        {V(62,-12,872),V(132,118,104),.4,4,700.,8.}};
    Raise(G,Pads,Bark,2,4);
    G.Foliage(Tea,{13.,46.,42.,.56,.46,1.,.14,.5,Reef::Dye(0xf4f3a0,.014f),.08});
    // White camellias tucked into the clipped faces.
    G.Blooms(12,15.,5,.62,.3,Reef::Dye(0xffcf55,.02f),Reef::Dye(0xfff3e2,.02f));
    G.Sprigs(6,52.,Bark,Tea.Body,Tea.Lit);
}

// Six arching boughs under long leaves. Paper husks glow at their ends.
static void Lanternfall(FGrower& G)
{
    const FTone Jade(0x17605a,0x279a6a,0x86d569,0xecf596,.016f);
    const FBark Bark(0x4f3040,0xb57f60,0x74a05a);
    const C Paper=Reef::Dye(0xffb04a,.16f),Rind=Reef::Dye(0xf4573d,.1f);
    G.Trunk({{V(0,0,-40),38},{V(0,0,4),34},{V(-1,1,36),29},{V(-4,2,95),27},{V(3,-2,175),26},{V(5,-3,250),25},
             {V(6,-4,322),24},{V(24,-10,430),18},{V(20,-4,560),12},{V(13,-2,734),5}},5,Bark,.52,1.1);
    G.Roots(5,Bark);
    G.Burl(156.,1.2,14.,Bark);
    constexpr int Ribs=6;
    TArray<FBranch,TInlineAllocator<Ribs>> Arms;
    for(int J=0;J<Ribs;++J)
    {
        const double A=(J+(G.Dice(J)-.5)*.45)*Tau/Ribs,Wide=G.Dice(J+20,350.,440.);
        const V Out=Ray(A);
        Arms.Add({G.Heart(312.+J*34.),Out*(Wide*.5)+Lift(G.Dice(J+30,800.,900.)),Out*Wide+Lift(G.Dice(J+40,480.,570.)),
            14.5-J,2.4,Ray(A+UE_DOUBLE_HALF_PI)*G.Dice(J+50,-24.,24.)});
        G.Limb(Arms[J],Bark,5,5,!J);
        // Three billows shrink toward the end of a bough. Two wider ones
        // cover the same length at a distance.
        static constexpr double Stops[]={.46,.7,.9},Girths[]={114.,92.,66.},FarStops[]={.5,.84},FarGirths[]={118.,88.};
        for(int K=0;K<(G.Far?2:3);++K)
        {
            const double T=G.Far?FarStops[K]:Stops[K];
            const V Run=Arms[J].Run(T);
            G.Crown.Add({Arms[J].At(T)+Lift(14),V(1.,.84,.64)*(G.Far?FarGirths[K]:Girths[K]),Pose(A,asin(-Run.Z)),Run*.9});
        }
    }
    G.Billow(V(12,-4,744),V(114,102,86),.4,3,700);
    const FBrush Long{12.,70.,46.,.62,.32,1.,.12,.5,Reef::Dye(0xf6f3a2,.016f),.08};
    G.Foliage(Jade,Long);
    G.Sprigs(5,58.,Bark,Jade.Body,Jade.Lit);
    for(int J=0;J<Ribs;++J)
    {
        const V Top=Arms[J].At(.84);
        if(!G.Far)G.Strand(Top,Top*V(1.08,1.08,1)-Lift(G.Dice(J+60,110.,160.)),14.,4,Jade,Long,Bark.Dark,800+J*31);
    }
    for(int J=0;J<9;++J)
    {
        if(G.Far && J%2)continue;
        const FBranch& Arm=Arms[J%Ribs];
        const V Tip=Arm.At(J<Ribs?.99:.6),Knot=Tip-Lift(20.+30.*G.Dice(J+80));
        const double Size=G.Dice(J+90,.8,1.12);
        if(G.Far)
        {
            G.Tube({{Knot,0.},{Knot-Lift(30*Size),31.*Size},{Knot-Lift(84*Size),0.}},3,0.,
                [](int,int){return 1.;},[&](int,int){return FPaint(Paper,.6f);});
            continue;
        }
        G.Tube({{Tip,1.8},{Knot-Lift(4),1.8}},3,0.,[](int,int){return 1.;},[&](int,int){return FPaint(Bark.Dark,.8f);});
        G.Tube({{Knot,6.*Size},{Knot-Lift(22*Size),27.*Size},{Knot-Lift(53*Size),22.*Size},{Knot-Lift(84*Size),0.}},6,.5,
            [](int,int S){return S%2?1.12:.86;},
            [&](int K,int S){return FPaint(Blend(Paper,Rind,K==0?1.:K==3?.7:S%2?.0:.4),.6f);});
        // A husk tears into several scraps of paper, and they glow as they fall.
        for(int K=0;K<5;++K)
            G.Shed(Knot-Lift((8.+13.*K)*Size),Knot-Lift((30.+15.*K)*Size)+Ray(K*Golden)*(24.*Size),Ray(K*Golden),17.*Size,Rind,Paper,ECoat::Plain);
    }
}

// The great camphor. Wide wings of leaf step up a forked, buttressed bole.
static void Camphor(FGrower& G)
{
    const FTone Leaf(0x1f5c44,0x379446,0x9fd346,0xf2f082,.014f);
    const FBark Bark(0x483542,0xa47a60,0x7d9e4c);
    G.Trunk({{V(0,0,-40),41},{V(0,0,4),37},{V(1,0,34),32},{V(3,1,90),29.5},{V(-1,1,170),28},{V(-3,-2,245),27},
             {V(2,-3,318),27},{V(22,-6,420),20},{V(16,4,560),14},{V(20,22,858),6}},6,Bark,.56,.7);
    G.Roots(6,Bark,1.);
    G.Burl(118.,.4,17.,Bark);
    G.Burl(206.,3.1,13.,Bark);
    const FMass Wings[]={
        {V(330,86,500),V(178,146,118),.25,4,298.,19.},{V(-318,118,544),V(170,142,114),2.8,3,312.,18.},
        {V(32,-316,520),V(162,138,110),-1.5,3,304.,17.},{V(146,-62,712),V(172,150,128),-.3,3,400.,13.},
        {V(-150,84,758),V(154,136,120),2.6,3,420.,13.},{V(30,26,892),V(138,126,116),.8,3,600.,10.},
        {V(90,310,616),V(138,118,98),1.35,2,340.,14.},{V(-176,-204,650),V(120,106,90),-2.4,2,370.,12.}};
    Raise(G,Wings,Bark,1,2);
    G.Foliage(Leaf,{8.,56.,48.,.58,.44,1.,.2,.6,Reef::Dye(0xffe27a,.014f),.07});
    G.Sprigs(5,62.,Bark,Leaf.Body,Leaf.Lit);
}

// ---- 1 Beacon Hill. Indigo firs and pale birches under snow.

// One corner in a layer of a fir bough: how far out along the spine and how far
// to one side, in shares of its length and its width, how far it hangs there in
// shares of that width, how far it rises again in centimetres, and its colour.
// A small bough leaves out the fine ones.
struct FTwig
{
    double T,Share,Sag,Rise,Tint;
    bool Fine=false;
};
// Lays a layer out around its first twig. The others run from heel to tip along
// one side and back along the other. Normals come from the finished form: every
// facet lends its own to the corners it shares, and Round leans the rim outward,
// so a thin sheet takes the light like something full.
template<class TPut>
static void Thatch(FGrower& G,TConstArrayView<FTwig> Twigs,bool Broad,bool Closed,double Round,TPut Put)
{
    FWildMesh& M=G.M;
    const int Hub=M.P.Num(),Last=Twigs.Num()-1;
    auto Kept=[&](int J){return Broad || !Twigs[J].Fine;};
    Put(Twigs[0],0.);
    for(int J=1;J<=Last;++J)if(Kept(J))Put(Twigs[J],Twigs[J].Share>0.?1.:0.);
    for(int J=Last;J>0;--J)if(Kept(J) && Twigs[J].Share>0.)Put(Twigs[J],-1.);

    const int Rim=M.P.Num()-Hub-1,Facets=Closed?Rim:Rim-1;
    auto Corner=[&](int J){return Hub+1+J%Rim;};
    for(int J=0;J<=Rim;++J)M.N[Hub+J]=V(0,0,0);
    for(int J=0;J<Facets;++J)
    {
        const int A=Corner(J),B=Corner(J+1);
        const V Front=(M.P[A]-M.P[Hub])^(M.P[B]-M.P[Hub]),Sky=Front.Z<0.?-Front:Front;
        for(const int K:{Hub,A,B})M.N[K]+=Sky;
    }
    M.N[Hub]=Unit(M.N[Hub]);
    for(int J=0;J<Rim;++J)
    {
        const int K=Corner(J);
        M.N[K]=Unit(Unit(M.N[K])+Unit(M.P[K]-M.P[Hub])*Round);
    }
    for(int J=0;J<Facets;++J)G.Face(Hub,Corner(J),Corner(J+1));
}
// A cluster of needles with a body to it. It swells out of a heel that is Neck
// of its full girth, follows an arc and closes on a point. Sides counts the
// corners of its section and Turn is where the first one stands, a quarter turn
// for a ridge on top. It stands Rise above the arc and hangs Deep below it. Hue
// tints it by how far along it a corner is and how high, and Free is how far
// the tip stirs. No two corners swell alike, and normals come from the form.
template<class THue>
static void Tuft(FGrower& G,V Heel,V Bend,V Tip,V Sky,double Wide,double Rise,double Deep,double Neck,
                 int Rungs,int Sides,double Turn,double Free,int Key,THue Hue)
{
    // The edges of a spray hang this far below its middle, in shares of its width.
    constexpr double Droop=.12;
    struct FRib
    {
        V At,Flat,Up;
    };
    TArray<FRib,TInlineAllocator<6>> Ribs;
    for(int J=0;J<=Rungs;++J)
    {
        const double T=double(J)/Rungs;
        const V Fore=Unit(FMath::Lerp(Bend-Heel,Tip-Bend,T),V::ForwardVector),Flat=Unit(Sky^Fore,V::RightVector);
        Ribs.Add({Arc(Heel,Bend,Tip,T),Flat,Fore^Flat});
    }
    auto Girth=[&](int J,int S)
    {
        const double T=double(J)/Rungs;
        return FMath::Min(1.,Neck+2.*T)*sqrt(FMath::Max(0.,1.-T*T))*G.Dice(Key+J*8+S,.86,1.14);
    };
    G.Skin(Rungs,Sides,true,
        [&](int J,int S)
        {
            const double A=Turn+Tau*S/Sides,X=cos(A),Y=sin(A);
            // Nothing hangs into the room that fighters need.
            return Clear(Ribs[J].At+(Ribs[J].Flat*(X*Wide)+Ribs[J].Up*(Y*(Y>0.?Rise:Deep)-Droop*X*X*Wide))*Girth(J,S));
        },
        [&](int J,int S){const double A=Turn+Tau*S/Sides;return Ribs[J].Flat*cos(A)+Ribs[J].Up*sin(A);},
        [&](int J,int S){return FPaint(Hue(double(J)/Rungs,sin(Turn+Tau*S/Sides)),.84f);},
        G.Leafage,
        [&](int J,int S){const double T=double(J)/Rungs;return V(cos(Turn+Tau*S/Sides),T,Free*T*(.3+.7*T));});
}
// A drift of snow: a low mound, longer than it is wide, that swells unevenly,
// leans off its centre and rolls under at the lip. At lies under the middle of
// it, level with that lip, which belongs a little way inside whatever carries
// the snow. Normals are those of the smooth mound it is cut from, eased toward
// the sky, so no facet shows. The lip is the bluest part and the crown the
// palest.
static void Drift(FGrower& G,V At,V Fore,V Flat,double Long,double Wide,double Tall,int Spokes,int Rings,const FTone& Snow,int Key)
{
    // The lip turns in this far past the brow, in radians from the crown.
    constexpr double Reach=2.2,Soft=.15;
    FWildMesh& M=G.M;
    const V X=Unit(Fore,V::ForwardVector),Y=Unit(Flat-X*(Flat|X),V::RightVector);
    V Z=X^Y;
    if(Z.Z<0.)Z=-Z;
    const double Foot=cos(Reach),Turn=Tau*G.Dice(Key),Pale=G.Dice(Key+1,-.05,.05);
    const V Lee=X*(Long*G.Dice(Key+2,-.22,.22))+Y*(Wide*G.Dice(Key+3,-.28,.28));
    const int Hub=M.P.Num();
    auto Lay=[&](V P,V Normal,double High)
    {
        const V Spot=Clear(P);
        M.Put(Spot,Normal,FPaint(Snow.At(FMath::Lerp(.34,.94,pow(High,.8))+Pale),.62f),ECoat::Plain,Slant(Spot));
    };
    Lay(At+Lee+Z*Tall,Z,1.);
    for(int R=1;R<=Rings;++R)
    {
        const double Fall=Reach*R/Rings,Brim=sin(Fall),High=FMath::Max(0.,(cos(Fall)-Foot)/(1.-Foot));
        for(int S=0;S<Spokes;++S)
        {
            const double A=Turn+Tau*(S+G.Dice(Key+8+S,-.22,.22))/Spokes;
            const double Swell=G.Dice(Key+16+S,.84,1.16)*(R<Rings?G.Dice(Key+24+R*8+S,.92,1.08):1.);
            Lay(At+Lee*High+(X*(cos(A)*Long)+Y*(sin(A)*Wide))*(Brim*Swell)+Z*(Tall*High),
                Unit(X*(cos(A)*Brim*Tall/Long)+Y*(sin(A)*Brim*Tall/Wide)+Z*(cos(Fall)+Soft)),High);
        }
    }
    auto Node=[&](int R,int S){return Hub+1+(R-1)*Spokes+S%Spokes;};
    for(int S=0;S<Spokes;++S)
    {
        G.Face(Hub,Node(1,S),Node(1,S+1));
        for(int R=1;R<Rings;++R)
        {
            G.Face(Node(R,S),Node(R+1,S),Node(R+1,S+1));
            G.Face(Node(R,S),Node(R+1,S+1),Node(R,S+1));
        }
    }
}
// One bough of a fir, in the round. A spray of needles follows its spine to a
// point, and twigs rake forward out of both flanks and droop to tips of their
// own. Dark tassels hang underneath. Snow lies along its back in drifts, and on
// most of the twigs, and the needles show under it wherever it stops.
static void Frond(FGrower& G,V Root,V Out,double Length,double Drop,const FTone& Fir,const FTone& Snow,int Key,bool Broad)
{
    constexpr double Curl=.3;
    const double Width=Length*.32+10.,Shade=.46+G.Dice(Key,-.1,.1);
    const V Side=V::UpVector^Out;
    auto Spine=[&](double T){return Root+Out*(Length*T)+Lift(Length*(Curl*T*T-Drop*T));};
    auto Slope=[&](double T){return Unit(Lift(1)-Out*(2.*Curl*T-Drop));};
    auto Hue=[&](double Tint){return G.Glaze(Fir,Shade+Tint,Root.Z);};
    const C Inner=Hue(-.32),Mid=Hue(0.),Edge=Hue(.34);
    if(G.Far)
    {
        G.Blade(Root,Spine(.56),Spine(1.),Lift(1),Length*1.16,Inner,Blend(Edge,Snow.Lit,.6),Edge);
        return;
    }
    // Every bough draws its chances from a lot of its own, far from those that
    // place it, so nothing here can move a branch. The chance that shades a bough
    // also lets one flank reach further than the other. Snow lies thinner on a
    // small one, and no two carry quite the same load.
    const int Lot=1000000+Key*2048;
    const double Lean=1.4*(Shade-.46),Load=(.6+.0014*Length)*G.Dice(Lot,.82,1.14);

    // The bough itself is a spray with a ridge and a keel that follows the spine to
    // its point. Snow will lie along its back, so only the leader stirs much. The
    // spine is an arc, and Knee is the one point that bends it.
    const double Girth=Width*.4+5.,Crest=Width*.1+2.,Keel=Width*.1+2.;
    const V Knee=Root+(Out-Lift(Drop))*(.5*Length);
    G.Wake();
    Tuft(G,Root,Knee,Spine(1.),V::UpVector,Girth,Crest,Keel,.4,Broad?4:3,4,Tau/4.,.25,Lot+64,
        [&](double Run,double Y){return Hue(FMath::Lerp(-.32,.34,Run)+(Y<-.5?-.3:Y<.5?.1:0.));});
    // Tassels hang out from under it on alternate sides, the darkest needles on the
    // tree and the freest. They are rooted inside the keel and keep its beat.
    for(int N=0;N<(Broad?4:2);++N)
    {
        const double Stop=(Broad?.3+.16*N:.4+.3*N)+G.Dice(Lot+128+N,-.04,.04),Hand=N%2?-1.:1.;
        const double Long=(.24*Width+6.)*G.Dice(Lot+136+N,.8,1.25);
        const V Heel=Spine(Stop)+Side*(Hand*.4*Girth*sqrt(1.-Stop*Stop))-Slope(Stop)*(.3*Keel);
        const V Tip=Heel+(Out*.4+Side*(Hand*.45)-Lift(1))*Long;
        Tuft(G,Heel,FMath::Lerp(Heel,Tip,.5),Tip,Out,.3*Long,.3*Long,.3*Long,1.,1,3,Tau/4.,1.,Lot+192+N*16,
            [&](double Run,double){return Hue(FMath::Lerp(-.44,-.06,Run));});
    }

    // Twigs rake forward out of both flanks: where each leaves the spine, where its
    // tip lies along it and how far to the side, and how far that tip hangs, all as
    // the old fingers had them, so the outline of the tree is the one it always
    // had. A small bough leaves out the last pair. Each twig is flat on top with a
    // dark keel below, arches as it leaves and rolls away from the spine.
    struct FSpur{double From,To,Share,Sag;};
    static constexpr FSpur Spurs[]={{.22,.56,1.,.42},{.5,.9,.66,.3},{.06,.28,.76,.24}};
    const int Pairs=Broad?3:2;
    G.Wake();
    const double Stir=G.Beat;
    for(int N=0;N<Pairs;++N)
    for(const double Hand:{1.,-1.})
    {
        const FSpur& Spur=Spurs[N];
        const int Turn=2*N+(Hand<0.?1:0),Mine=Lot+256+Turn*128;
        const double Reach=(1.+Lean*Hand)*G.Dice(Mine,.86,1.14);
        const V Heel=Spine(Spur.From)+Side*(Hand*.25*Girth);
        const V End=Spine(Spur.To)+(Side*(Hand*Spur.Share)-Slope(Spur.To)*Spur.Sag)*(Width*Reach);
        const double Long=(End-Heel).Size(),Wide=.2*Long+3.,Tone=G.Dice(Mine+1,-.07,.07);
        const V Bow=FMath::Lerp(Heel,End,.5)+Slope(Spur.From)*(.14*Long),Sky=Unit(Lift(1)+Side*(Hand*.3));
        // One twig on each flank has shed its snow, a different one from bough to
        // bough, and stirs the more freely for it. Every twig keeps a beat of its
        // own, a step on from the one before.
        const bool Bare=(N+Key+(Hand<0.?1:0))%Pairs==0;
        G.Beat=FMath::Frac(Stir+.19*Turn);
        Tuft(G,Heel,Bow,End,Sky,Wide,.16*Wide+2.,.3*Wide+1.5,.5,2,3,Tau/12.,Bare?.9:.4,Mine+16,
            [&](double Run,double Y){return Hue(FMath::Lerp(-.26,.34,Run)+Tone-(Y<0.?.3:0.));});
        if(Bare)continue;
        // On the others a drift covers the nearer two thirds and leaves the tip
        // green. It is narrower than the twig, so needles fringe it all round.
        const double Stop=.42+G.Dice(Mine+2,-.05,.05);
        const V Fore=FMath::Lerp(Bow-Heel,End-Bow,Stop),Flat=Sky^Fore;
        Drift(G,Arc(Heel,Bow,End,Stop)-Unit(Fore^Flat)*(.03*Wide),Fore,Flat,.28*Long,.54*Wide,Load*(.34*Wide+3.),5,2,Snow,Mine+64);
    }
    G.Beat=Stir;
    // Two more beats go by, so that the next bough keeps the one it always had.
    G.Leaves+=2;

    // What a broken fir sheds is written down apart from how it is drawn: the spray,
    // two dark tassels and a slab of snow.
    G.Shed(Spine(.3),Spine(1.),Slope(.6),Width*1.5,Mid,Edge,G.Leafage);
    for(int K=0;K<2;++K)
    {
        const V Heel=Spine(.34+.3*K),Along=(Out*.3-Lift(1))*(Length*(.2-.05*K));
        G.Shed(Heel,Heel+Along,Unit(Along^Unit((Out+Lift(.2))^Along)),Length*.3,Inner,Blend(Inner,Mid,.6),G.Leafage);
    }
    const V Back=Spine(.02)+Lift(5),Brow=Spine(.46)+Lift(9),Toe=Spine(.92)+Lift(4),Across=Unit(V::UpVector^(Toe-Back));
    G.Shed(Back,Toe,Unit(Unit((Brow-Back)^Across)+Unit((Toe-Brow)^Across)),Width*.92,Snow.Body,Snow.Spark,ECoat::Plain);

    // Snow lies along the back in drifts that run into one another and thin out
    // toward the leader, which stays green: where each lies on the spine, its half
    // length in shares of the bough, its half width in shares of the girth and its
    // height against the load. A heavy bough carries the first three and a light
    // one the last two. Their lips are sunk into the ridge, which shows between
    // them wherever two drifts part.
    struct FHeap{double T,Long,Wide,Tall;int Spokes,Rings;};
    static constexpr FHeap Heaps[]={
        {.22,.18,.64,1.,6,3},{.5,.17,.64,.92,6,3},{.75,.1,.44,.6,5,2},
        {.3,.26,.62,1.,6,2},{.68,.13,.44,.66,5,2}};
    for(int N=Broad?0:3;N<(Broad?3:5);++N)
    {
        const FHeap& Heap=Heaps[N];
        const int Mine=Lot+1024+N*64;
        const double Stop=Heap.T+G.Dice(Mine+60,-.02,.02);
        Drift(G,Spine(Stop)+Slope(Stop)*(.1*Crest)+Side*(Girth*G.Dice(Mine+61,-.08,.08)),Out+Lift(2.*Curl*Stop-Drop),Side,
            Heap.Long*Length,Heap.Wide*Girth,Heap.Tall*Load*(.2*Width+4.),Heap.Spokes,Heap.Rings,Snow,Mine);
    }
}
// Thirteen whorls of heavy boughs on a mast that nods at the top.
static void Spruce(FGrower& G)
{
    const FTone Fir(0x285a70,0x2f7f82,0x6ab8a2,0xd2f0e2,.012f),Snow(0x9db4e6,0xcbdbf9,0xf1f6ff,0xffffff,.012f);
    const FBark Bark(0x453244,0x9a7468,0x8fa9cc);
    G.Low=330.;G.High=1120.;
    G.Trunk({{V(0,0,-40),36},{V(0,0,4),32},{V(1,-1,36),28},{V(2,-1,95),27},{V(1,1,175),25},{V(0,3,250),24},
             {V(0,4,322),22},{V(-7,6,560),15},{V(2,-2,800),9},{V(24,-11,1000),4},{V(60,-27,1126),0}},4,Bark,.5,.5);
    G.Roots(4,Bark);
    G.Burl(168.,2.,13.,Bark);
    // A shaded heart keeps daylight out from between the boughs.
    const double Fill=G.Far?2.1:1.;
    G.Tube({{V(0,4,404),G.Far?0.:20.},{V(-3,5,462),72.*Fill},{V(-4,4,660),50.*Fill},{V(8,-5,880),24.*Fill},{V(40,-18,1060),0.}},
        G.Far?5:6,.6,[](int,int S){return S%2?1.2:.82;},
        [&](int J,int S){return FPaint(Fir.At(.08+.05*J+(S%2?.06:0.)),.86f);},ECoat::Mass);
    static constexpr int Counts[]={8,7,7,6,6,6,5,5,4,4,3,3,2};
    constexpr int Whorls=UE_ARRAY_COUNT(Counts);
    for(int J=0,Key=0;J<Whorls;++J)
    {
        const double U=double(J)/(Whorls-1),Z=FMath::Lerp(424.,1078.,pow(U,.95)),Wide=FMath::Lerp(300.,36.,pow(U,.84));
        const int Count=G.Far?3:Counts[J];
        for(int K=0;K<Count;++K,++Key)
        {
            const double A=(K+G.Dice(Key+900,-.2,.2))*Tau/Count+J*Golden;
            const V Root=G.Heart(Z)+Lift(G.Dice(Key+400,-13.,13.)),Out=Ray(A);
            const double Length=Wide*G.Dice(Key+200,.84,1.16),Drop=.5-.34*U;
            // The six lowest whorls hang over whoever climbs the road, so they
            // are cut finer than the ones above.
            Frond(G,Root,Out,Length,Drop,Fir,Snow,Key,J<6);
            // The wood inside a bough only shows once the tree is broken.
            G.Note({{Root,3.+.016*Length},{Root+Out*(.5*Length)+Lift(Length*(.075-.5*Drop)),2.+.009*Length},
                {Root+Out*Length+Lift(Length*(.3-Drop)),.8}},Bark.Dark,Bark.Light);
        }
    }
}

// Rime settles on whatever looks at the sky. Everything drawn since First takes its
// share of it.
static void Hoar(FGrower& G,int First,C Frost,double Most)
{
    FWildMesh& M=G.M;
    for(int K=First;K<M.P.Num();++K)M.Colors[K]=Blend(M.Colors[K],Frost,Most*Ease(.15,.9,M.N[K].Z));
}
// A limb drawn finer than it is written down. Whoever takes the tree apart is told
// the same few knots as ever, and nothing at all about a limb that was never there.
// The bark is fluted, a little out of true at every ring, and frosted along its back.
static void Timber(FGrower& G,const FBranch& Arm,const FBark& Bark,int Sides,int Cuts,int Told,C Frost,double Most)
{
    TArray<FKnot,TInlineAllocator<10>> Knots;
    for(int J=0;Told && J<=Told;++J)Knots.Add({Arm.At(double(J)/Told),Arm.Girth(double(J)/Told)});
    if(Told)G.Note(Knots,Bark.Dark,Bark.Light);
    Knots.Reset();
    for(int J=0;J<=Cuts;++J)Knots.Add({Arm.At(double(J)/Cuts),Arm.Girth(double(J)/Cuts)});
    const int Key=977*++G.Serial,First=G.M.P.Num();
    G.Tube(Knots,Sides,.5,
        [&](int J,int S){return 1.+(S%2?.06:-.06)+G.Dice(Key+J*17+S*3+60,-.05,.05);},
        [&](int J,int S){return FPaint(Blend(Bark.Dark,Bark.Light,.14+.34*G.Dice(Key+J*31+S*7)+(S%2?.26:0.)),.87f);},
        ECoat::Bark);
    Hoar(G,First,Frost,Most);
}
// A bunch of needles on one bud. A leader runs on along Axis and the others splay
// around it, each a keeled brush that bows toward Bow at its tip. They take the
// light as one soft form with the shelf they grow from, never as loose cards, and
// stir on one beat. Four triangles a spike.
static void StormTuft(FGrower& G,V Bud,V Axis,V Bow,V Soft,double Long,int Spikes,C Heel,C Tint,int Key)
{
    G.Wake();
    V X,Y;
    Basis(Axis,X,Y);
    const double Turn=G.Dice(Key)*Tau;
    const C Mid=Blend(Heel,Tint,.55),Rim=Blend(Heel,Tint,.36);
    for(int K=0;K<Spikes;++K)
    {
        const int Grain=Key+K*5;
        const double A=Turn+Tau*(K+G.Dice(Grain+1,-.22,.22))/(Spikes-1);
        // The leader shows its face to the light. The rest turn theirs outward.
        const V Round=K?X*cos(A)+Y*sin(A):Unit(Soft-Axis*(Soft|Axis),X);
        const V Way=K?Unit(Axis+Round*G.Dice(Grain+2,.5,.82)):Axis;
        const double Reach=Long*(K?G.Dice(Grain+3,.7,1.):1.12),Wide=Reach*.28;
        const V Bend=Bud+Way*(Reach*.5),Tip=Bud+Unit(Way+Bow)*Reach;
        const V Side=Unit(Round^(Tip-Bud),Y),Rear=Unit((Bend-Bud)^Side,Round),Fore=Unit((Tip-Bend)^Side,Round);
        const V Up=Unit(Rear+Fore,Round),Edge=Bend-Up*(Wide*.2),Half=Side*(Wide*.5);
        auto Light=[&](V Facet){return Unit(Soft+Round*.5+Facet*.35,Soft);};
        const int Base=G.Vein(Clear(Bud),Light(Rear),Heel,0.,0.);
        G.Vein(Clear(Bend),Light(Up),Mid,0.,.5);
        G.Vein(Clear(Tip),Light(Fore),Tint,0.,1.);
        G.Vein(Clear(Edge-Half),Light(Up-Side*.6),Rim,-1.,.5);
        G.Vein(Clear(Edge+Half),Light(Up+Side*.6),Rim,1.,.5);
        G.Face(Base,Base+3,Base+1);G.Face(Base,Base+1,Base+4);
        G.Face(Base+1,Base+3,Base+2);G.Face(Base+1,Base+2,Base+4);
    }
    G.Shed(Bud,Bud+Axis*Long,Soft,Long*.6,Heel,Tint,G.Leafage);
}
// The shaded heart of a shelf: needles seen as one dark lens. It is flat underneath,
// where the twigs run, and keeps daylight out from between the bunches. The snow
// hides its crown, so the map is laid on from below.
static void Gloom(FGrower& G,const FPuff& Puff,int Self,bool Broad,const FTone& Tone)
{
    static constexpr double Wide[]={0.,1.2,1.65,2.2,2.7,UE_DOUBLE_PI},Slim[]={0.,1.3,1.9,2.6,UE_DOUBLE_PI};
    const double* const Falls=Broad?Wide:Slim;
    const int Rungs=Broad?5:4,Cols=Broad?10:7,Key=Self*97+1000;
    const double Turn=G.Dice(Key+92)*Tau;
    const XY Patch(G.Dice(Key+90),G.Dice(Key+91));
    auto Way=[&](int J,int S){return Facing(Turn+Tau*S/Cols,Falls[J]);};
    G.Skin(Rungs,Cols,true,
        [&](int J,int S)
        {
            const V Aim=Way(J,S);
            const double Swell=.78+(J && J<Rungs?G.Dice(Key+J*23+S*3,-.05,.05):0.);
            // The underside drops quickly at the rim and then runs level, so the lip
            // of the snow tucks into it and the twigs pass beneath.
            return Puff.At+Puff.Turn.RotateVector(V(Aim.X*Swell,Aim.Y*Swell,Aim.Z<0.?-.2*sqrt(-Aim.Z):.6*Aim.Z)*Puff.Size);
        },
        [&](int J,int S){return Crest(Puff,Way(J,S));},
        [&](int J,int S){return FPaint(Tone.At(.24-.04*J+.08*G.Dice(Key+J*29+S*5+7)),.84f);},
        ECoat::Mass,
        [&](int J,int S)
        {
            const double Dial=Turn+Tau*S/Cols,Spread=1.56*cos(.5*Falls[J])/LeafTile;
            return V(Patch.X+cos(Dial)*Puff.Size.X*Spread,Patch.Y+sin(Dial)*Puff.Size.Y*Spread,0.);
        });
}
// The boughs of one shelf. Twigs leave the end of its limb in a whorl, sag clear of
// the heart and climb to the rim, raked downwind. Bunches of needles ride on each.
// The first hangs in the shade, the next lean out to either side and the last
// streams from the tip, out past the hem of the snow. Windward bunches stand short
// and those in the lee run long. One twig in a few forks before its end.
static void Boughs(FGrower& G,int Self,bool Broad,const FTone& Needle,const FBark& Bark,C Fleck)
{
    const FPuff& Puff=G.Crown[Self];
    const int Key=Self*211+12000,Twigs=Broad?7:4,Stops=Broad?4:3,Cuts=Broad?3:2,Forked=int(G.Dice(Key+1)*Twigs);
    const V Hub=Puff.At-Lift(Puff.Size.Z*(Broad?.2:.25)),Gale=Unit(Puff.Flow,V(1,0,0));
    const double Reach=sqrt(Puff.Size.X*Puff.Size.Y),Long=18.+.22*Reach,Thick=Broad?3.:2.1;
    for(int K=0;K<Twigs;++K)
    {
        const int Grain=Key+K*37+10;
        const double Dial=(K+G.Dice(Grain,-.3,.3))*Tau/Twigs+G.Dice(Key)*Tau;
        const V Rim=Shell(Puff,Facing(Dial,G.Dice(Grain+1,1.62,1.9)),G.Dice(Grain+2,.86,1.02));
        const V Out=Unit((Rim-Hub)*V(1,1,0),V(1,0,0)),End=Rim+Gale*(Reach*(.1+.08*(Out|Gale)));
        const V Mid=FMath::Lerp(Hub,End,.5)+Gale*(Reach*.05)+(V::UpVector^Out)*(Reach*G.Dice(Grain+3,-.1,.1))
            -Lift(Puff.Size.Z*G.Dice(Grain+4,.24,.36));
        auto Path=[&](double T){return Arc(Hub,Mid,End,T);};
        auto Rind=[&](int J,int S){return FPaint(Blend(Bark.Dark,Bark.Light,.18+.34*G.Dice(Grain+J*5+S+80)),.87f);};
        TArray<FKnot,TInlineAllocator<4>> Wood;
        for(int J=0;J<=Cuts;++J)Wood.Add({Path(double(J)/Cuts),Thick*FMath::Lerp(1.,.26,pow(double(J)/Cuts,.8))});
        G.Tube(Wood,Broad?4:3,.4,[](int,int){return 1.;},Rind,ECoat::Bark);
        for(int I=0;I<Stops;++I)
        {
            const int Mote=Grain+I*7+20;
            const bool Last=I==Stops-1,Fork=I==Stops-2 && (K==Forked || (Broad && K==(Forked+3)%Twigs));
            const double T=Last?1.:(I+2.)/(Stops+1.2)+G.Dice(Mote,-.04,.04),Hand=(I+K)%2?1.:-1.;
            V Bud=Path(T),Lead=Unit(Path(T+.03)-Path(T-.03),Out);
            // A bunch swallowed by the next shelf is never seen.
            if(G.Cover(Bud,Self,.6))continue;
            const V Across=Unit(V::UpVector^Lead,V(0,1,0))*Hand;
            if(Fork)
            {
                const V Spur=Bud+(Lead*.6+Across*.7+Gale*.3+Lift(.2))*(Reach*.22);
                G.Tube({{Bud,Thick*.5},{FMath::Lerp(Bud,Spur,.5)-Lift(Reach*.03),Thick*.36},{Spur,Thick*.2}},3,0.,
                    [](int,int){return 1.;},Rind,ECoat::Bark);
                Lead=Unit(Spur-Bud,Lead);
                Bud=Spur;
            }
            const bool Tipped=Last || Fork;
            const V Axis=Unit(Tipped?Lead*.9+Gale*.5+Lift(.3):Lead*.45+Across*.8+Gale*.5+Lift(FMath::Lerp(-.6,.3,T)));
            const V Sky=Crest(Puff,Unit(Puff.Turn.UnrotateVector(Bud-Puff.At)));
            const double Shade=G.Value(Bud,Sky,Self)+G.Dice(Mote+1,-.08,.1);
            const double Length=Long*(Last?1.12:G.Dice(Mote+2,.8,1.))*(1.+.22*(Axis|Gale));
            StormTuft(G,Bud,Axis,Gale*.32-Lift(.12),G.Veil(Bud,Sky),Length,Last && Broad?5:I?4:3,
                Needle.At(Shade-.14),G.Dice(Mote+3)<(Tipped?.3:.1)?Fleck:Needle.At(Shade+.2),Mote+4);
        }
    }
}
// Snow on a shelf. A plump pillow, flattest on top, slumps over the edge in soft,
// uneven lobes and tucks back under itself, so that its rim has a thickness and a
// shaded lip. It is painted by the way each part of the finished form faces: white
// to the sky and blue underneath. Here and there a small tuft of needles has worked
// its way up through it.
static void Snowcap(FGrower& G,const FPuff& Pile,bool Broad,int Peeks,const FTone& Snow,const FTone& Needle,int Key)
{
    FWildMesh& M=G.M;
    const int Cols=Broad?14:8,Rungs=Broad?6:4,First=M.P.Num();
    // A small pillow has too few columns to carry three lobes cleanly.
    const double Turn=G.Dice(Key)*Tau,One=G.Dice(Key+1)*Tau,Two=G.Dice(Key+2)*Tau,Third=Broad?1.:.4;
    const V Seat=Pile.At-Pile.Turn.RotateVector(Lift(Pile.Size.Z*.5)),Gale=Unit(Pile.Flow,V(1,0,0));
    // How far down the pillow its hem hangs on each side.
    auto Hem=[&](double D){return 1.72+.17*sin(2.*D+One)+.12*Third*sin(3.*D+Two);};
    auto Lie=[&](double D,double F,bool Lip)
    {
        const double Wide=pow(sin(F),.8)*(1.+Ease(.2,1.5,F)*(.08*Third*sin(3.*D+Two+.6)+.06*sin(2.*D+One-.9)));
        const double Rise=cos(F),Tall=Rise<0.?-pow(-Rise,.8):pow(Rise,.8);
        const V Local=Lip?V(cos(D)*Wide*.84,sin(D)*Wide*.84,Tall-.14):V(cos(D)*Wide,sin(D)*Wide,Tall);
        return Pile.At+Pile.Turn.RotateVector(Local*Pile.Size);
    };
    auto Spot=[&](int J,int S)
    {
        const double Dial=Turn+Tau*S/Cols;
        return Lie(Dial,Hem(Dial)*FMath::Min(1.,pow(double(J)/(Rungs-1),.85)),J==Rungs);
    };
    G.Skin(Rungs,Cols,true,Spot,[&](int J,int S){return Spot(J,S)-Seat;},[&](int,int){return FPaint(Snow.Lit,.66f);});
    for(int K=First;K<M.P.Num();++K)M.Colors[K]=G.Glaze(Snow,.64+.32*M.N[K].Z,M.P[K].Z);
    for(int I=0;I<Peeks;++I)
    {
        const int Grain=Key+I*13+60;
        const double Dial=I*Golden+G.Dice(Key+3)*Tau;
        const V Rest=Lie(Dial,Hem(Dial)*G.Dice(Grain,.6,.9),false),Sky=Unit(Rest-Seat);
        const double Shade=.5+.2*Sky.Z+G.Dice(Grain+1,-.08,.1);
        StormTuft(G,Rest-Sky*5.,Unit(Sky*.6+Gale*.5+Lift(.5)),Gale*.3-Lift(.1),G.Veil(Rest,Sky),G.Dice(Grain+2,15.,23.),3,
            Needle.At(Shade-.14),G.Dice(Grain+3)<.3?Snow.Lit:Needle.At(Shade+.2),Grain+4);
    }
}

// A cliff pine combed flat by the gale. Snow lies on every shelf.
static void Stormpine(FGrower& G)
{
    const FTone Needle(0x2b5a68,0x31807a,0x6fb58d,0xcdeabf,.012f),Rime(0x2b5a68,0x3b8a86,0xdfeafa,0xffffff,.012f);
    const FTone Snow(0x9db4e6,0xcbdbf9,0xf1f6ff,0xffffff,.012f);
    const FBark Bark(0x4a3345,0xa87a68,0x8fa9cc),Bone(0x857fa0,0xe6e0ea,0xe6e0ea);
    G.Trunk({{V(0,0,-40),37},{V(0,0,4),33},{V(-1,1,36),29},{V(-3,2,95),28},{V(2,0,175),26},{V(4,-1,250),25},
             {V(8,-2,320),24},{V(58,-8,430),20},{V(132,-4,530),16},{V(196,8,628),11},{V(228,4,716),6}},5,Bark,.52,1.5);
    G.Roots(5,Bark,1.);
    G.Burl(128.,3.6,15.,Bark);
    G.Burl(214.,1.1,12.,Bark);
    const FMass Shelves[]={
        {V(266,112,484),V(142,94,58),.1,3,380.,12.,.04},{V(290,-126,568),V(150,98,60),-.08,3,440.,12.,.03},
        {V(150,28,684),V(134,104,64),.05,3,540.,10.},{V(378,8,672),V(138,92,58),0.,3,560.,10.,.03},
        {V(276,12,788),V(132,94,70),.1,3,640.,8.},{V(20,-90,582),V(86,72,48),-.4,2,440.,9.}};
    const V Gale(.8,0,.1);
    // The dead windward spar that every storm has stripped a little more.
    const FBranch Spar{G.Heart(470.),V(-34,26,500),V(-120,42,596),9.,1.4,V(0,8,0)};
    if(G.Far)
    {
        // From far off a shelf is one rimed billow, white above and dark below.
        Raise(G,Shelves,Bark,2,3,Gale);
        G.Foliage(Rime,{15.,58.,36.,.8,.42,1.,.18,.22,Snow.Lit,.24});
        G.Limb(Spar,Bone,5,4,true);
        return;
    }

    // The same billows on the same limbs, which now reach every one of them. A limb
    // forks to the first shelves around it as it always has, and to the rest from
    // nearer its end.
    constexpr int Count=UE_ARRAY_COUNT(Shelves);
    for(int J=0;J<Count;++J)
    {
        const FMass& Mass=Shelves[J];
        const int Main=G.Billow(Mass.At,Mass.Size,Mass.Yaw,Mass.Pups,200+J*61,J<3,Gale,Mass.Dip);
        const FPuff& Pad=G.Crown[Main];
        const V Root=G.Heart(Mass.From),End=Pad.At-Lift(Pad.Size.Z*.2),Way=End-Root;
        const V Side=Unit(V::UpVector^Way,V(1,0,0))*(G.Dice(Main*19+7)<.5?-15.:15.);
        const FBranch Arm{Root,Root+Way*V(.46,.46,.74),End,Mass.Thick,Mass.Thick*.36,Side};
        Timber(G,Arm,Bark,6,8,4,Snow.Body,.7);
        for(int K=1;K<=Mass.Pups;++K)
        {
            const FPuff& Pup=G.Crown[Main+K];
            const bool Old=K<=(J<4?2:1);
            const double T=K==1?.44:K==2?.68:.86;
            const V Fork=Arm.At(T),Tip=Pup.At-Lift(Pup.Size.Z*.25);
            Timber(G,{Fork,Fork+(Tip-Fork)*V(.4,.4,.2)+Arm.Run(T)*24.,Tip,Arm.Girth(T)*.6,Old?2.6:2.},Bark,
                Old?5:4,Old?4:3,Old?2:0,Snow.Body,.7);
        }
    }
    G.Gather();
    for(int J=0;J<G.Crown.Num();++J)
    {
        const FPuff& Puff=G.Crown[J];
        const bool Broad=!Puff.Rank;
        if(G.Bones)G.Bones->Masses.Add({Puff.At,Puff.Size,Puff.Turn,Needle.At(.24),Needle.At(.8)});
        Gloom(G,Puff,J,Broad,Needle);
        Boughs(G,J,Broad,Needle,Bark,Snow.Lit);
        // Snow lies where it always lay on a shelf, and now on the lesser ones too.
        FPuff Pile=Puff;
        Pile.At+=Pile.Turn.RotateVector(Lift(Pile.Size.Z*.3));
        Pile.Size*=V(.84,.84,.82);
        Snowcap(G,Pile,Broad,Broad?4:1,Snow,Needle,J*173+15000);
        if(!Broad)continue;
        // A second drift rides one shoulder of every great pillow.
        const double A=G.Dice(J*173+15900)*Tau;
        FPuff Drift=Pile;
        Drift.At+=Pile.Turn.RotateVector(V(cos(A)*.5,sin(A)*.5,.62)*Pile.Size);
        Drift.Size*=V(.46,.52,.5);
        Snowcap(G,Drift,false,1,Snow,Needle,J*173+15500);
    }
    G.Sprigs(4,60.,Bark,Needle.Body,Needle.Lit);
    Timber(G,Spar,Bone,6,8,4,Snow.Body,.4);
    for(int J=0;J<3;++J)
    {
        const V Snag=Spar.At(.44+.2*J);
        Timber(G,{Snag,Snag+V(-16,J%2?-26:26,22),Snag+V(-30-J*8,J%2?-54:58,66+J*12),4.6-J,.8},Bone,5,4,2,Snow.Body,.4);
    }
}

// Three papery stems from one root, hung with hoarfrost.
static void Moonbirch(FGrower& G)
{
    const FTone Frost(0x5168b2,0x86aade,0xc4e5f8,0xf9fdff,.018f);
    const FBark Paper(0xaeb0cf,0xfaf6f5,0x8fa9cc),Twig(0x53466e,0x9a90b2,0x8fa9cc);
    const FBrush Rime{17.,34.,32.,.54,.46,1.,.26,.8,Reef::Dye(0xffffff,.02f),.12};
    const FKnot Stems[3][8]={
        {{V(-6,-4,-40),25},{V(-6,-4,4),21},{V(-7,-5,60),17},{V(-9,-7,170),15.5},{V(-11,-10,316),14},{V(-46,-34,520),10.5},{V(-78,-62,720),6.5},{V(-84,-58,934),0}},
        {{V(9,3,-40),23},{V(10,4,4),19},{V(12,5,60),15},{V(14,6,170),13.5},{V(16,8,316),12},{V(66,22,500),9},{V(118,44,680),5.5},{V(140,40,856),0}},
        {{V(-2,11,-40),20},{V(-2,11,4),16},{V(-4,13,60),13},{V(-5,15,170),12},{V(-4,17,316),10.5},{V(-16,78,480),8},{V(-32,128,620),5},{V(-20,152,764),0}}};
    TArray<V,TInlineAllocator<15>> Tips;
    for(int J=0;J<3;++J)
    {
        const auto& Stem=Stems[J];
        const double Top=Stem[7].At.Z;
        if(G.Far)G.Stem(Stem,3,Paper);
        else
        {
            G.Tube(Stem,7,.5,[](int,int S){return S%2?1.04:.95;},
                [&](int K,int S)
                {
                    const C Peel=Blend(Paper.Dark,Paper.Light,.3+.7*G.Dice(J*90+K*11+S));
                    return FPaint(Blend(Peel,Twig.Dark,.75*exp(-FMath::Max(0.,Stem[K].At.Z)/34.)),.82f);
                },ECoat::Bark);
            G.Note(Stem,Paper.Dark,Paper.Light,.82);
            // Dark lenticels circle the bark at eye height and climb away.
            const TGuardValue<ECoat> Scar(G.Leafage,ECoat::Plain);
            for(int K=0;K<6;++K)
            {
                const FKnot Spot=Climb(Stem,50.+K*(52.+J*5.)+J*14.);
                const double A=G.Dice(J*9+K+700)*Tau;
                const V Out=Ray(A),Round=Ray(A+UE_DOUBLE_HALF_PI)*(Spot.R*.62);
                G.Leaf(Spot.At+Out*(Spot.R*1.06)-Round,Round*2.,Out,6.5,Twig.Dark,Twig.Dark,0.,.5);
            }
        }
        for(int K=0;K<5;++K)
        {
            const int Key=300+J*80+K*9;
            const double U=(K+.3)/5.,A=K*Golden+J*2.1+G.Dice(Key,-.3,.3),Wide=G.Dice(Key+1,132.,190.)*(1.-.45*U);
            const V Root=Climb(Stem,FMath::Lerp(392.,Top,U)).At;
            const V Tip=K==4?Stem[7].At-Lift(26):Root+Ray(A)*Wide+Lift(Wide*.42);
            if(K<4)G.Limb({Root,Root+Ray(A)*(Wide*.5)+Lift(Wide*.62),Tip,7.-3.*U,1.8},Twig,4,2);
            const int Main=G.Billow(Tip,V(1.,.84,.68)*((K==4?66.:80.-26.*U)*G.Dice(Key+2,.9,1.14)),A,2,Key+3);
            if(K==2)G.Crown[Main].Rank=2;
            Tips.Add(Tip);
        }
    }
    G.Roots(5,Twig,.86);
    G.Foliage(Frost,Rime);
    if(G.Far)return;
    // Rime hangs in short strings from the lower boughs.
    for(int J=0;J<Tips.Num();++J)
        if(J%5<3)
            G.Strand(Tips[J]-Lift(20),Tips[J]*V(1.1,1.1,1)-Lift(G.Dice(J+900,118.,168.)),10.,3,Frost,Rime,Twig.Dark,940+J*23);
    G.Sprigs(4,46.,Twig,Frost.Body,Frost.Spark);
}

// ---- 2 Koi Gardens. Blossom, bamboo and magnolia.

// An old cherry that leans over its pond. Low, heavy limbs carry its clouds.
static void Cherry(FGrower& G)
{
    const FTone Petal(0xa84a86,0xee8fb2,0xffc3d4,0xfff3ef,.018f);
    const FBark Bark(0x40283f,0x94656a,0x7f9a63);
    G.Trunk({{V(0,0,-40),41},{V(0,0,4),37},{V(2,-1,34),32},{V(4,-3,90),29},{V(-1,2,170),28},{V(-4,3,245),27.5},
             {V(2,0,316),27},{V(-22,12,415),19},{V(-8,24,535),13},{V(8,4,706),6}},6,Bark,.56,1.6);
    G.Roots(6,Bark,1.);
    G.Burl(134.,1.7,16.,Bark);
    G.Burl(222.,-2.3,13.,Bark);
    const FMass Clouds[]={
        {V(350,78,478),V(158,128,92),.2,4,300.,17.,.06},{V(156,-222,548),V(150,124,94),-.95,4,312.,15.,.04},
        {V(-236,-142,526),V(150,122,92),-2.6,4,306.,16.,.05},{V(-206,190,592),V(140,116,90),2.4,3,350.,13.,.04},
        {V(98,226,630),V(140,118,94),1.15,3,380.,12.},{V(6,2,724),V(160,138,112),.4,4,520.,10.}};
    Raise(G,Clouds,Bark,2,3);
    G.Foliage(Petal,{11.,46.,44.,.6,.58,.94,.2,.6,Petal.Spark,.12});
    G.Blooms(14,18.,5,.56,.24,Reef::Dye(0xf4648c,.02f),Reef::Dye(0xffffff,.024f));
    G.Sprigs(6,58.,Bark,Petal.Body,Petal.Lit);
}

// Seven stout limbs climb, bow over and let the blossom fall. The strands
// stop above head height at every length, so the hem is never a line.
static void Weeper(FGrower& G)
{
    const FTone Petal(0xa94d8a,0xef93b7,0xffc7d8,0xfff5f2,.02f);
    const FBark Bark(0x40283f,0x94656a,0x7f9a63);
    const FBrush Spill{12.,46.,42.,.6,.56,.96,.16,.5,Petal.Spark,.12};
    G.Trunk({{V(0,0,-40),39},{V(0,0,4),35},{V(-1,1,36),30},{V(-4,2,95),28},{V(3,-2,175),27},{V(5,2,250),26},
             {V(4,4,322),25},{V(-8,10,430),19},{V(4,-2,560),13},{V(9,0,732),6}},6,Bark,.55,-1.1);
    G.Roots(6,Bark,1.);
    G.Burl(152.,.6,15.,Bark);
    constexpr int Ribs=7;
    TArray<FBranch,TInlineAllocator<Ribs>> Arches;
    for(int J=0;J<Ribs;++J)
    {
        const double A=(J+G.Dice(J,-.24,.24))*Tau/Ribs,Wide=G.Dice(J+10,248.,336.);
        const V Out=Ray(A);
        Arches.Add({G.Heart(322.+J*36.),Out*(Wide*.48)+Lift(G.Dice(J+20,850.,990.)),Out*Wide+Lift(G.Dice(J+30,500.,620.)),
            15.5-J,3.6,Ray(A+UE_DOUBLE_HALF_PI)*G.Dice(J+40,-24.,24.)});
        const FBranch& Arch=Arches[J];
        G.Limb(Arch,Bark,J<4?6:5,4,J%3==1);
        // One wide billow stands for all three at a distance.
        static constexpr double Stops[]={.5,.74,.94},Girths[]={98.,80.,58.};
        for(int K=0;K<(G.Far?1:3);++K)
        {
            const double T=G.Far?.66:Stops[K];
            const V Run=Arch.Run(T);
            G.Crown.Add({Arch.At(T)+Lift(12),V(1.,.86,.66)*(G.Far?120.:Girths[K]),Pose(A,asin(-Run.Z)),Run*.8});
        }
    }
    G.Billow(V(8,0,744),V(114,100,80),.3,3,700);
    G.Foliage(Petal,Spill);
    G.Sprigs(4,58.,Bark,Petal.Body,Petal.Lit);
    for(int J=0;J<Ribs;++J)
    for(int K=0;K<4;++K)
    {
        // The longest falls from the end of the arch, the rest from its
        // shoulders, first to one side and then to the other.
        static constexpr double Starts[]={1.,.84,.68,.54};
        static constexpr int Strokes[]={6,5,5,4};
        if((K==3 && J%2) || (G.Far && (K>1 || K*J>4)))continue;
        const int Key=300+J*40+K*9;
        const FBranch& Arch=Arches[J];
        const V Across=Unit(V::UpVector^Arch.Run(Starts[K]),V(1,0,0))*(K%2?1.:-1.);
        const V Top=Arch.At(Starts[K])+(K?Across*G.Dice(Key,34.,66.)-Lift(14):V(0,0,0));
        const double Hem=FMath::Max(308.+60.*G.Dice(Key+1),Top.Z-G.Dice(Key+2,170.,300.));
        G.Strand(Top,V(Top.X*1.1,Top.Y*1.1,Hem),G.Dice(Key+3,8.,26.),Strokes[K],Petal,Spill,Bark.Dark,Key);
    }
}

// Nine culms from one crown. A pale ring sits on every node, and the leaves
// hang in soft plumes from the nodding heads.
static void Bamboo(FGrower& G)
{
    const FTone Leaf(0x1f6b55,0x3ea763,0xaade68,0xf1f6a2,.018f);
    const C Bloom=Reef::Dye(0xe9efb8,0.f);
    for(int J=0;J<9;++J)
    {
        const bool Hero=J<4;
        const double A=J*Golden+.4,Height=Hero?1050.-J*58.:846.-(J-4)*54.;
        const V Foot=Ray(A)*(J?J%2?18.:10.:2.),Out=Ray(A+G.Dice(J,-.35,.35));
        const V Head=Foot+Out*G.Dice(J+10,130.,270.)+Lift(Height),Bend=Foot+Out*6.+Lift(Height*.88);
        auto Cane=[&](double T){return Arc(Foot-Lift(40),Bend,Head,T);};
        const C Green=Reef::Dye(J==1?0xe2b84c:J%2?0x5aa651:0x82bb56,0.f),Node=Reef::Dye(J==1?0x9a6a34:0x35704a,0.f);
        if(!G.Far)
        {
            // Two rings make one node: a dark swelling, then a waxy step in.
            TArray<FKnot,TInlineAllocator<14>> Rings;
            Rings.Add({Cane(0.),Hero?8.8:6.4});
            const int Nodes=Hero?4:2;
            for(int K=0;K<Nodes;++K)
            {
                const double T=Hero?.052+.07*K+J*.008:.07+.12*K+J*.005,Girth=(Hero?8.:5.8)*(1.-T*.55);
                Rings.Add({Cane(T),Girth*1.2});
                Rings.Add({Cane(T+.008),Girth*.95});
            }
            Rings.Add({Cane(.5),Hero?5.6:4.});
            Rings.Add({Cane(.76),Hero?3.6:2.8});
            Rings.Add({Head,0.});
            G.Tube(Rings,Hero?6:4,0.,[](int,int){return 1.;},
                [&](int K,int S)
                {
                    if(K>Nodes*2)return FPaint(Blend(Green,Leaf.Lit,.14*(K-Nodes*2)),.5f);
                    return FPaint(K%2?Node:Blend(K?Bloom:Node,Green,.4+.14*(S%3)),.46f);
                },ECoat::Bark);
            G.Note(Rings,Node,Green,.5);
        }
        else if(Hero)
            G.Tube({{Cane(0.),10.},{Cane(.42),7.},{Head,0.}},3,0.,[](int,int){return 1.;},[&](int,int){return FPaint(Green,.5f);},ECoat::Bark);
        const int Plumes=Hero?5:3;
        for(int K=0;K<Plumes;++K)
        {
            const int Key=200+J*40+K*5;
            const double T=FMath::Lerp(Hero?.47:.54,.97,K/(Plumes-1.)),Turn=K*Golden+J;
            const double Size=G.Dice(Key,.88,1.18)*(Hero?1.12:1.)*(1.1-.32*T);
            const V Way=Ray(Turn);
            G.Crown.Add({Cane(T)+Way*(36.*Size)-Lift(10),V(74,48,38)*Size,Pose(Turn,.42),Way*.7-Lift(.55),
                Hero?K%2*2:J<7 && K==2?0:2});
        }
    }
    G.Foliage(Leaf,{24.,74.,48.,.8,.4,1.,.22,.5,Leaf.Spark,.12});
    if(G.Far)return;
    // Two new shoots push up through the litter, still in their sheaths.
    for(int J=0;J<2;++J)
    {
        const V Foot=Ray(J*2.4+3.)*(24.+J*2.);
        G.Tube({{Foot-Lift(14),6.5},{Foot+Lift(16+J*12),6.},{Foot*1.08+Lift(46+J*26),0.}},5,.6,
            [](int,int S){return S%2?1.14:.9;},
            [&](int K,int S){return FPaint(K==2?Leaf.Lit:Blend(Reef::Dye(0x7a4a3c,0.f),Bloom,K*.4+(S%2)*.24),.7f);},ECoat::Bark);
    }
}

// A candelabra in porcelain. Each arm runs out low, turns up and forks, and
// every branch ends in an open goblet above soft new leaf.
static void Magnolia(FGrower& G)
{
    const FTone Sage(0x2f6a4c,0x5c9a58,0xb4d67c,0xf0f3b0,.014f);
    const FBark Bark(0x4f3e50,0xb09694,0x88a662);
    const C Wine=Reef::Dye(0xc2468e,.006f),Blush=Reef::Dye(0xf9aecd,.014f),Milk=Reef::Dye(0xfff6ef,.022f);
    G.Trunk({{V(0,0,-40),36},{V(0,0,4),32},{V(1,1,36),28},{V(3,2,95),27},{V(-2,-2,175),25},{V(-1,-1,250),24},
             {V(2,1,318),23},{V(16,-6,430),17},{V(4,8,590),12},{V(12,0,742),6}},5,Bark,.52,.8);
    G.Roots(5,Bark);
    G.Burl(150.,2.8,14.,Bark);
    auto Goblet=[&](V Foot,V Lean,int Key)
    {
        const double Size=G.Dice(Key,.64,.9);
        if(G.Far)
        {
            G.Tube({{Foot,0.},{Foot+Lean*(40.*Size),40.*Size},{Foot+Lean*(88.*Size),0.}},3,0.,
                [](int,int){return 1.;},[&](int K,int){return FPaint(K==0?Wine:K==1?Blush:Milk,.6f);});
            return;
        }
        V X,Y;
        Basis(Lean,X,Y);
        for(int K=0;K<6;++K)
        {
            // Three petals lie open around three that are still closed. They
            // are porcelain and carry no veins.
            const TGuardValue<ECoat> China(G.Leafage,ECoat::Plain);
            const double A=Tau*(K+G.Dice(Key+1))/6.,Open=K%2?.42:G.Dice(Key+2+K,.95,1.45);
            const V Out=X*cos(A)+Y*sin(A);
            G.Blade(Foot,Foot+(Out*(20.+13.*Open)+Lean*35.)*Size,Foot+(Out*(11.+35.*Open)+Lean*(91.-21.*Open))*Size,
                Out-Lean*.2,44.*Size,Wine,Blush,Milk,.24,.5);
        }
        G.Tube({{Foot+Lean*(12.*Size),8.*Size},{Foot+Lean*(56.*Size),0.}},3,0.,[](int,int){return 1.;},
            [](int K,int){return FPaint(Reef::Dye(K?0xffe07a:0xc8783a,.02f),.7f);});
        for(int K=0;K<2;++K)
        {
            const V Way=Unit(Ray(Key*.7+K*2.6)+Lift(.1));
            G.Leaf(Foot-Lean*7.,Way*54.,Lift(1),25.,Sage.Body,Sage.Spark);
        }
    };
    for(int J=0;J<6;++J)
    {
        const double A=(J+G.Dice(J,-.2,.2))*Tau/6.,Wide=G.Dice(J+10,204.,318.);
        const V Out=Ray(A),Root=G.Heart(302.+J*27.),Tip=Out*Wide+Lift(G.Dice(J+20,600.,752.));
        const FBranch Arm{Root,Out*(Wide*.96)+Lift(Root.Z+46.),Tip,15.-J,5.,V(0,0,0)};
        G.Limb(Arm,Bark,5,4,J%2==0);
        Goblet(Tip,Unit(Lift(1)+Out*.24),60+J*10);
        G.Billow(Arm.At(.74)-Lift(4),V(98,84,62)*G.Dice(J+30,.9,1.16),A,2,700+J*31);
        for(int K=0;K<2;++K)
        {
            const int Key=140+J*24+K*11;
            const double T=K?.76:.5;
            const V Fork=Arm.At(T),Side=Ray(A+(K?-.95:.85));
            const V Cup=Fork+Side*G.Dice(Key,84.,132.)+Lift(G.Dice(Key+1,112.,190.));
            G.Limb({Fork,Fork+(Cup-Fork)*V(.8,.8,.3),Cup,Arm.Girth(T)*.62,3.2},Bark,4,2);
            if(!G.Far || (!K && J%2))Goblet(Cup,Unit(Lift(1)+Side*.26),Key+2);
        }
    }
    G.Billow(G.Heart(640.),V(98,88,66),.5,3,980);
    Goblet(G.Heart(742.),Unit(Lift(1)+Ray(.4)*.1),40);
    G.Foliage(Sage,{15.,48.,36.,.52,.44,1.,.24,.6,Blush,.06});
}

// ---- 3 Night Market. Vermilion, copper and gold.

// Three sinuous stems carry deep, tilted tiers of scarlet. Gold gathers on
// them wherever lantern light would catch.
static void Maple(FGrower& G)
{
    const FTone Scarlet(0x8c2440,0xd8432c,0xff8a35,0xffd765,.018f);
    const FBark Bark(0x402a40,0x8f6664,0x9a8f4c);
    G.Trunk({{V(0,0,-40),39},{V(0,0,4),35},{V(1,-1,34),31},{V(3,-2,92),28.5},{V(-2,2,172),27},{V(-4,3,246),26},
             {V(2,0,308),26},{V(-16,8,415),17},{V(-30,15,560),11},{V(-45,20,768),5}},5,Bark,.54,1.2);
    G.Roots(5,Bark,1.);
    G.Burl(126.,3.9,15.,Bark);
    const FBranch East{G.Heart(298.),V(62,-6,470),V(152,-40,684),18.,6.,V(0,14,0)};
    const FBranch North{G.Heart(306.),V(-30,72,460),V(-84,194,662),17.,6.,V(-12,0,0)};
    G.Limb(East,Bark,6,4,true);
    G.Limb(North,Bark,6,4,true);
    struct FTier{V At,Size;double Yaw,Dip;V Root;double Thick;int Pups;};
    const FTier Tiers[]={
        {V(312,50,462),V(142,116,56),.15,.1,G.Heart(304.),14.,3},
        {V(-286,112,494),V(138,114,56),2.75,.1,G.Heart(326.),13.,3},
        {V(72,-292,518),V(134,112,54),-1.35,.1,G.Heart(340.),13.,3},
        {V(-184,-198,598),V(124,104,52),-2.3,.07,G.Heart(450.),9.5,2},
        {V(216,182,608),V(130,108,54),.75,.08,East.At(.56),9.,3},
        {V(-80,234,674),V(122,102,52),1.9,.06,North.At(.72),8.,2},
        {V(146,-100,704),V(134,114,58),-.6,.04,East.At(.74),8.,3},
        {V(-46,20,788),V(144,124,68),.3,0.,G.Heart(640.),9.,4}};
    for(int J=0;J<UE_ARRAY_COUNT(Tiers);++J)
    {
        const FTier& Tier=Tiers[J];
        const int Main=G.Billow(Tier.At,Tier.Size,Tier.Yaw,Tier.Pups,200+J*61,J<2,V(0,0,0),Tier.Dip);
        G.Bough(Main,J<3?2:1,Tier.Root,Tier.Thick,Bark);
    }
    G.Foliage(Scarlet,{14.,46.,46.,.66,.36,1.,.14,.45,Reef::Dye(0xffd24a,.02f),.1});
    G.Blooms(10,24.,5,.42,-.2,Reef::Dye(0xd8362c,.01f),Reef::Dye(0xffb045,.022f));
    G.Sprigs(5,54.,Bark,Scarlet.Body,Scarlet.Lit);
}

// A copper beech caught mid-blaze. Tongues of leaf climb and turn together.
static void Ember(FGrower& G)
{
    const FTone Flame(0x7a2640,0xc2502e,0xf4912f,0xffe27a,.02f);
    const FBark Bark(0x443146,0x9a7672,0x9a8f4c);
    G.Low=300.;G.High=1160.;G.Warmth=.46;
    G.Trunk({{V(0,0,-40),38},{V(0,0,4),34},{V(-1,1,36),30},{V(-3,2,95),28},{V(3,-1,175),26},{V(2,-1,250),25},
             {V(0,0,320),24},{V(10,-4,480),17},{V(-6,6,680),11},{V(4,0,860),5}},5,Bark,.54,.6);
    G.Roots(5,Bark,1.);
    G.Burl(144.,5.2,14.,Bark);
    struct FLick{V Root,Bend,Tip;double Width;int Count;};
    TArray<FLick,TInlineAllocator<11>> Licks;
    for(int J=0;J<5;++J)
    {
        const double A=(J+G.Dice(J,-.2,.2))*Tau/5.;
        Licks.Add({G.Heart(312.+J*14.),Ray(A)*G.Dice(J+10,262.,316.)+Lift(478),
            Ray(A+.42)*G.Dice(J+20,160.,230.)+Lift(G.Dice(J+30,680.,810.)),112.,4});
    }
    for(int J=0;J<4;++J)
    {
        const double A=(J+.4+G.Dice(J+40,-.2,.2))*Tau/4.;
        Licks.Add({G.Heart(490.+J*16.),Ray(A)*G.Dice(J+50,164.,204.)+Lift(650),
            Ray(A+.62)*G.Dice(J+60,92.,140.)+Lift(G.Dice(J+70,900.,1010.)),96.,3});
    }
    Licks.Add({G.Heart(640.),V(-46,30,880),V(58,-26,1200),94.,3});
    Licks.Add({G.Heart(660.),V(74,48,850),V(104,92,1050),66.,2});
    for(int J=0;J<Licks.Num();++J)
    {
        const FLick& Lick=Licks[J];
        G.Limb({Lick.Root,(Lick.Root+Lick.Bend)*.5-Lift(12),Arc(Lick.Root,Lick.Bend,Lick.Tip,.5),J<5?13.-J*.6:8.,2.6},Bark,J<5?5:4,3);
        G.Plume(Lick.Root,Lick.Bend,Lick.Tip,Lick.Width,Lick.Count,Flame);
    }
    if(G.Far)return;
    G.Foliage(Flame,{12.,50.,40.,.54,.46,1.,.24,.35,Flame.Spark,.1});
    G.Sprigs(6,60.,Bark,Flame.Body,Flame.Lit);
}

// Ascending arms sheathed in gold, with sky left between them. Every stroke
// opens into a cleft fan.
static void Ginkgo(FGrower& G)
{
    const FTone Gilt(0xa4581f,0xe2a024,0xffd648,0xfff4ae,.022f);
    const FBark Bark(0x54424a,0xb59a86,0xa89c52);
    G.Trunk({{V(0,0,-40),36},{V(0,0,4),32},{V(1,1,36),28},{V(2,3,100),27},{V(-3,-2,180),25},{V(-1,0,250),24},
             {V(0,2,320),23},{V(7,-3,520),16},{V(-4,4,720),10},{V(5,0,960),4}},5,Bark,.52,.5);
    G.Roots(5,Bark);
    G.Burl(160.,4.4,13.,Bark);
    for(int J=0;J<10;++J)
    {
        const double U=J/9.,A=J*Golden+G.Dice(J,-.25,.25),Climbing=FMath::Lerp(.58,1.05,U);
        const double Length=FMath::Lerp(276.,112.,pow(U,.9))*G.Dice(J+20,.88,1.12);
        const V Root=G.Heart(318.+580.*U),Way=Ray(A)*cos(Climbing)+Lift(sin(Climbing));
        const FBranch Arm{Root,Root+Ray(A)*(Length*.5)+Lift(Length*.2),Root+Way*Length,12.5-7.*U,2.4,Ray(A+UE_DOUBLE_HALF_PI)*8.};
        G.Limb(Arm,Bark,5,3,J%4==0);
        const V Size(Length*.36+20.,Length*.2+28.,Length*.17+26.);
        G.Billow(Arm.At(.82),Size,A,2,300+J*31,J%2==0,Way*.5,-Climbing*.8);
        // A smaller tuft sheathes the arm nearer the bole.
        if(J<7)G.Crown.Add({Arm.At(.46)+Lift(8),Size*.58,Pose(A,-Climbing*.6),Way*.5,2});
    }
    G.Billow(V(6,0,994),V(58,52,64),.4,2,880);
    G.Foliage(Gilt,{17.,44.,54.,.7,.95,.8,.24,.7,Gilt.Spark,.14});
    G.Sprigs(5,50.,Bark,Gilt.Body,Gilt.Lit);
}

// ---- 4 Sunwash. Ochre desert.

// An umbrella thorn. Its arms fork wide under low, heaped banks of leaf.
static void Acacia(FGrower& G)
{
    const FTone Dust(0x5f6a2e,0x97a33c,0xe0cf52,0xfff3ae,.018f);
    const FBark Bark(0x5a3a3a,0xb78468,0xc9a060);
    G.Trunk({{V(0,0,-40),36},{V(0,0,4),32},{V(-1,0,36),28},{V(-4,2,95),27},{V(4,-1,175),25},{V(3,-2,250),24},
             {V(1,0,320),23},{V(-10,4,430),16},{V(4,6,560),10},{V(16,6,706),5}},5,Bark,.5,1.6);
    G.Roots(5,Bark,1.05);
    G.Burl(120.,.9,15.,Bark);
    G.Burl(206.,3.8,12.,Bark);
    const FMass Banks[]={
        {V(-250,76,580),V(150,124,48),2.9,3,304.,15.,.03},{V(264,-90,602),V(154,126,48),-.3,3,312.,14.5,.03},
        {V(50,278,630),V(142,118,46),1.4,3,324.,13.,.02},{V(-45,-283,648),V(138,114,46),-1.7,3,334.,13.,.02},
        {V(18,6,734),V(172,148,60),.5,4,470.,10.},{V(306,176,700),V(118,98,42),.5,2,460.,9.},
        {V(-258,-150,712),V(116,96,42),-2.6,2,466.,8.5}};
    Raise(G,Banks,Bark,2,3);
    G.Foliage(Dust,{18.,46.,32.,.64,.46,1.,.18,.8,Dust.Spark,.12});
    // Amber puffs of bloom.
    G.Blooms(12,18.,6,.66,-.35,Reef::Dye(0xfff2a0,.026f),Reef::Dye(0xffb52e,.026f));
    G.Sprigs(6,52.,Bark,Dust.Body,Dust.Lit);
}

// A pleated candelabra. Jade ribs, straw spines and a coral crown.
static void Candelero(FGrower& G)
{
    const C Groove=Reef::Dye(0x1f6a63,0.f),Crest=Reef::Dye(0x58b57c,0.f),Areole=Reef::Dye(0xece9ae,.01f);
    const C Coral=Reef::Dye(0xff5d6c,.026f),Honey=Reef::Dye(0xffd968,.026f);
    const FBark Cork(0x7a5648,0xb8906e,0xc9a060);
    // Succulent and stiff. Only the flowers tremble.
    G.Supple=.1;
    auto Column=[&](TArrayView<const FKnot> Rings,int Ribs)
    {
        G.Note(Rings,Groove,Crest,.6,ECoat::Bark,Ribs);
        // One rib to each repeat of the map, with its crest in the middle.
        G.Tube(Rings,G.Far?(Ribs>5?5:4):Ribs*2,G.Far?0.:.22,
            [&](int,int S){return G.Far?.96:S%2?1.:.74;},
            [&](int J,int S)
            {
                const double Rise=double(J)/Rings.Num();
                const C Hide=G.Far?Blend(Groove,Crest,.5+.4*Rise):S%2?Blend(Crest,Areole,J%2?.62:.1+.2*Rise):Blend(Groove,Crest,.16*Rise);
                // Old growth turns to cork around the foot.
                return FPaint(Blend(Hide,S%2?Cork.Light:Cork.Dark,.85*exp(-FMath::Max(0.,Rings[J].At.Z)/34.)),.6f);
            },ECoat::Bark,Ribs);
    };
    auto Garland=[&](V At,double Radius,int Count,int Key)
    {
        if(G.Far)
        {
            G.Star(At+Lift(6),Lift(1),Radius*2.5,3,.6,.3,Honey,Coral,Key);
            return;
        }
        for(int J=0;J<Count;++J)
        {
            const V Out=Ray(J*Tau/Count+Key);
            G.Star(At+Out*Radius,Unit(Lift(1)+Out*.75),G.Dice(Key+J,17.,23.),5,.5,.42,Honey,Coral,J);
        }
    };
    // Two waists mark the dry years.
    if(G.Far)Column({{V(0,0,-40),30},{V(0,0,316),30},{V(3,0,610),30},{V(4,0,722),24},{V(5,0,806),0}},7);
    else Column({{V(0,0,-40),31},{V(0,0,4),31},{V(0,0,60),29.5},{V(0,0,130),31},{V(1,0,232),31},{V(1,0,312),27.5},{V(1,0,392),32},
                 {V(2,0,486),31},{V(2,0,528),27},{V(3,0,610),30},{V(4,0,706),24},{V(5,0,778),13},{V(5,0,802),0}},7);
    Garland(V(5,0,784),14.,6,3);
    G.Roots(5,Cork,.72);
    for(int J=0;J<5;++J)
    {
        const V Out=Ray(J*Golden+.3+G.Dice(J,-.2,.2));
        const double Z=346.+J*56.,Wide=G.Dice(J+10,114.,150.)-J*8.,Tall=G.Dice(J+20,200.,292.)-J*20.;
        if(G.Far)Column({{Lift(Z),16},{Out*(Wide*.9)+Lift(Z+8.),20},{Out*(Wide+5.)+Lift(Z+Tall*.7),20},{Out*(Wide+6.)+Lift(Z+Tall),0}},5);
        else Column({{Out*12.+Lift(Z+4.),15},{Out*(Wide*.62)+Lift(Z),19},{Out*(Wide*.94)+Lift(Z+30.),21.5},
                     {Out*(Wide+4.)+Lift(Z+92.),21},{Out*(Wide+5.)+Lift(Z+Tall*.6),18.5},{Out*(Wide+5.)+Lift(Z+Tall*.82),20},
                     {Out*(Wide+6.)+Lift(Z+Tall-10.),10},{Out*(Wide+6.)+Lift(Z+Tall),0}},5);
        Garland(Out*(Wide+6.)+Lift(Z+Tall-8.),9.,3,30+J*5);
    }
    if(G.Far)return;
    // Tufts of spine stand on the ribs where a fighter would lean.
    for(int J=0;J<24;++J)
    {
        const double A=Tau*(2*((J*3)%7)+1)/14.+.06;
        G.Star(Ray(A)*30.+Lift(64.+J*10.4),Ray(A)+Lift(.2),9.5,3,.16,.55,Cork.Light,Areole,J);
    }
}

// A giant agave on a shaggy bole. Its one mast flowers in golden clouds.
static void Centurion(FGrower& G)
{
    const FTone Gold(0xbb5f26,0xf0a32a,0xffdb58,0xfff6b8,.026f);
    const FBark Rind(0x5f3f38,0xbf9068,0xc9a060),Mast(0x86344a,0xe28262,0xe28262);
    const C Husk=Reef::Dye(0x84523a,0.f),Straw=Reef::Dye(0xe4b474,0.f);
    const C Pool=Reef::Dye(0x2a6f78,0.f),Jade=Reef::Dye(0x66b5a1,.006f),Thorn=Reef::Dye(0xf6e49a,.012f);
    G.Trunk({{V(0,0,-40),36},{V(0,0,4),33},{V(1,-1,36),30},{V(2,-2,95),28},{V(-2,1,175),27},{V(-2,1,250),28},
             {V(0,0,318),29},{V(2,0,404),25},{V(0,0,452),14}},5,Rind,.46,.9);
    G.Roots(5,Rind);
    // The rosette opens from a tight spear to a wide skirt.
    const int Swords=G.Far?11:31;
    for(int J=0;J<Swords;++J)
    {
        static constexpr double Stops[]={0.,.4,.78,1.},Shares[]={.56,1.,.6,0.};
        const double U=(J+.5)/Swords,A=J*Golden,Climbing=1.32-1.55*U;
        const double Length=FMath::Lerp(156.,238.,U)*G.Dice(J,.9,1.1),Half=(25.-5.*U)*(G.Far?1.3:1.);
        const V Out=Ray(A),Side=Ray(A+UE_DOUBLE_HALF_PI),Way=Out*cos(Climbing)+Lift(sin(Climbing));
        const V Base=Out*(4.+12.*U)+Lift(446.-20.*U),Sky=Lift(cos(Climbing))-Out*sin(Climbing);
        const V Bend=Base+Way*(Length*.52)+Sky*10.,Tip=Base+Way*Length-Lift(Length*.22*U);
        const C Flesh=Blend(Jade,Pool,G.Dice(J+40,0.,.4));
        if(G.Far)
        {
            G.Blade(Base,Bend,Tip,Sky,Half*2.,Pool,Flesh,Thorn,-.2,.5);
            continue;
        }
        // Each sword is a deep channel with a pale, toothed edge.
        G.Wake();
        G.Skin(3,2,false,
            [&](int K,int S){return Arc(Base,Bend,Tip,Stops[K])+Side*((S-1)*Half*Shares[K])+Sky*((S==1?-.34:.1)*Half*Shares[K]);},
            [&](int,int S){return Sky-Side*((S-1)*.4);},
            [&](int K,int S){return FPaint(K==0?Pool:K==3?Thorn:S==1?Blend(Flesh,Pool,.3):Blend(Flesh,Thorn,.45),.5f);},
            ECoat::Blade,[&](int K,int S){return V(S-1.,Stops[K],.3*Stops[K]*Stops[K]);});
        G.Shed(Base,Tip,Sky,Half*2.,Flesh,Thorn,ECoat::Blade);
    }
    G.Stem({{V(0,0,440),15},{V(3,-1,610),11.5},{V(6,-4,780),9.5},{V(12,-7,950),6.5},{V(18,-10,1112),3}},6,Mast,.05);
    if(!G.Far)
        // Last year's leaves hang below the crown but stop above head height.
        for(int J=0;J<18;++J)
        {
            const bool Under=J%3==2;
            const V Out=Ray(J*Tau/18.+G.Dice(J+80,-.14,.14));
            G.Blade(Out*21.+Lift(430),Out*G.Dice(J+90,46.,58.)+Lift(Under?396:380),
                Out*G.Dice(J+100,34.,46.)+Lift(Under?G.Dice(J+110,336.,370.):G.Dice(J+110,288.,326.)),
                Out,28.,Husk,Blend(Husk,Straw,G.Dice(J+120,.4,1.)),Straw,.2,.86);
        }
    for(int J=0;J<11;++J)
    {
        const double U=J/10.,A=J*Golden+1.,Wide=FMath::Lerp(64.,42.,U);
        const V Root=FMath::Lerp(V(5,-3,744),V(17,-10,1070),U);
        const V Tip=Root+Ray(A)*(FMath::Lerp(180.,56.,U)*G.Dice(J+130,.9,1.1))+Lift(46.-10.*U);
        G.Limb({Root,FMath::Lerp(Root,Tip,.5)-Lift(12),Tip,5.4,2.6},Mast,4,2);
        const int Main=G.Billow(Tip,V(1.,.92,.62)*Wide,A,1,400+J*17);
        if(J%4==3)G.Crown[Main].Rank=2;
    }
    G.Billow(V(18,-10,1104),V(46,44,48),.4,0,700);
    G.Foliage(Gold,{30.,30.,30.,.56,.5,.96,.3,.8,Gold.Spark,.2});
}

// ---- 5 Windward. Golden hills under a steady sea wind.

// A poplar like a candle in a draught. Upswept billows wind around the mast
// and lean together into a bent tip.
static void Poplar(FGrower& G)
{
    const FTone Wheat(0x2f6b4c,0x79a948,0xd5dc5c,0xfff3b0,.018f);
    const FBark Bark(0x54454a,0xb99e84,0x9fae58);
    G.Trunk({{V(0,0,-40),37},{V(0,0,4),33},{V(-1,1,36),29},{V(-2,2,95),27},{V(3,-1,175),25},{V(2,-1,250),24},
             {V(1,0,322),23},{V(0,2,480),15},{V(4,0,640),9}},5,Bark,.54,.9);
    G.Roots(5,Bark,1.);
    G.Burl(132.,2.2,15.,Bark);
    G.Burl(228.,-.4,12.,Bark);
    auto Mast=[](double T){return Arc(V(0,0,330),V(-6,4,800),V(76,-14,1150),T);};
    auto Girth=[](double T){return 118.*pow(sin(UE_DOUBLE_PI*pow(.06+.92*T,.72)),.75);};
    auto Rise=[&](double T){return Unit(Mast(T+.03)-Mast(T-.03));};
    for(int J=0;J<5;++J)
    {
        const double T=.1+.2*J,Wide=Girth(T)*.74;
        G.Crown.Add({Mast(T),V(Wide,Wide*.94,112),FQuat::FindBetweenNormals(V::UpVector,Rise(T)),Rise(T),0});
    }
    constexpr int Flames=24;
    for(int J=0;J<Flames;++J)
    {
        const double T=.05+.88*(J+.5)/Flames,A=J*Golden,Wide=(Girth(T)*.5+15.)*G.Dice(J,.88,1.14);
        const V Out=Ray(A),Run=Unit(Rise(T)+Out*.24),At=Mast(T)+Out*(Girth(T)*.68);
        G.Crown.Add({At,V(Wide,Wide*.86,Wide*1.2+36.),FQuat::FindBetweenNormals(V::UpVector,Run),Run*1.1+Out*.25,J%2?2:1});
        if(J>6)continue;
        const V Root=G.Heart(300.+J*24.);
        G.Limb({Root,Root+Out*44.+Lift(16),At,9.-J*.6,2.2},Bark,4,3);
    }
    G.Foliage(Wheat,{15.,54.,40.,.56,.44,1.,.26,.3,Wheat.Spark,.1});
    G.Sprigs(5,60.,Bark,Wheat.Body,Wheat.Lit);
}

// The pine sailors steer by. A long lean pole under one deep parasol.
static void Parasol(FGrower& G)
{
    const FTone Pine(0x2a5f50,0x4c9449,0xbbd454,0xf9f0a0,.016f);
    const FBark Bark(0x59363c,0xc48668,0x9fae58);
    G.Trunk({{V(0,0,-40),38},{V(0,0,4),34},{V(1,0,36),29},{V(3,-1,95),27},{V(-2,1,175),26},{V(-1,1,250),25},
             {V(-1,2,322),23},{V(28,-4,480),18},{V(82,-10,640),14},{V(113,-11,846),6}},5,Bark,.54,.7);
    G.Roots(5,Bark,1.05);
    G.Burl(140.,3.,15.,Bark);
    G.Burl(236.,.7,11.,Bark);
    const FMass Shades[]={
        {V(334,20,780),V(138,118,82),.1,3,560.,11.,.04},{V(216,198,804),V(132,112,84),1.1,3,590.,10.,.04},
        {V(0,190,786),V(130,110,80),2.2,3,575.,10.,.04},{V(-116,-4,766),V(134,114,78),3.1,3,545.,11.,.05},
        {V(8,-206,794),V(132,112,82),-2.1,3,600.,10.,.04},{V(230,-206,780),V(130,110,80),-1.,3,585.,10.,.04},
        {V(112,-8,880),V(176,158,114),.4,4,700.,9.},{V(-84,96,606),V(84,72,52),2.3,2,470.,8.,.08}};
    Raise(G,Shades,Bark,2,0);
    G.Foliage(Pine,{12.,56.,38.,.8,.42,1.,.2,.5,Pine.Spark,.1});
    G.Sprigs(5,58.,Bark,Pine.Body,Pine.Lit);
}

// A cedar that has grown into the shape of the sea wind: smooth back,
// high crest, and tips that curl over the hollow on the lee side.
static void Breaker(FGrower& G)
{
    const FTone Wave(0x1f6672,0x35a087,0xaedd78,0xfff8d8,.02f);
    const FBark Bark(0x4a3846,0xa88270,0x9fae58);
    G.Low=340.;G.High=960.;
    G.Trunk({{V(0,0,-40),38},{V(0,0,4),34},{V(-2,1,36),30},{V(-5,2,95),28},{V(4,-2,175),27},{V(2,-1,250),26},
             {V(-1,0,322),25},{V(-16,2,430),19},{V(-6,4,560),13},{V(26,6,700),7}},5,Bark,.55,1.7);
    G.Roots(5,Bark,1.05);
    G.Burl(148.,3.5,15.,Bark);
    struct FCurl{V Root,Back,Tip;double Width;int Count;};
    const FCurl Curls[]={
        {V(8,0,420),V(-150,10,930),V(404,20,772),106.,5},
        {V(4,54,400),V(-112,136,820),V(352,176,676),94.,4},{V(4,-54,400),V(-122,-134,836),V(362,-156,704),96.,4},
        {V(18,18,540),V(-40,56,1050),V(306,72,908),86.,4},{V(14,-26,520),V(-56,-66,996),V(296,-62,856),82.,4},
        {V(26,46,372),V(48,200,600),V(344,256,500),78.,3},{V(26,-46,372),V(50,-206,610),V(336,-258,520),78.,3},
        {V(-4,24,384),V(-190,104,540),V(-96,206,740),68.,3},{V(-4,-24,384),V(-196,-92,560),V(-116,-186,760),68.,3}};
    for(int J=0;J<UE_ARRAY_COUNT(Curls);++J)
    {
        const FCurl& Curl=Curls[J];
        G.Limb({G.Heart(FMath::Max(304.,Curl.Root.Z-90.)),Curl.Root,Arc(Curl.Root,Curl.Back,Curl.Tip,.34),13.-J*.7,3.},Bark,J<3?5:4,3);
        G.Plume(Curl.Root,Curl.Back,Curl.Tip,Curl.Width,Curl.Count,Wave);
    }
    if(!G.Far)G.Foliage(Wave,{11.,54.,42.,.58,.42,1.,.2,.3,Wave.Spark,.1});
    // Foam. Pale sprays run off the end of each curl and hook downward.
    for(int J=0;J<UE_ARRAY_COUNT(Curls);++J)
    {
        const FCurl& Curl=Curls[J];
        const V Run=Unit(Curl.Tip-Curl.Back),Side=Unit(V::UpVector^Run);
        for(int K=0;K<4;++K)
        {
            if(G.Far && (K!=1 || J>4))continue;
            const double Hand=K-1.5,Size=G.Far?1.7:1.;
            const V Base=Arc(Curl.Root,Curl.Back,Curl.Tip,.8+.05*(K%3))+Side*(Hand*Curl.Width*.3);
            const V Bend=Base+Unit(Run+Side*(Hand*.4)+Lift(.24))*(50.*Size);
            const V Tip=Bend+Unit(Run+Side*(Hand*.6)-Lift(.5))*(G.Dice(J*9+K+600,44.,72.)*Size);
            G.Blade(Base,Bend,Tip,Lift(1)-Run*Run.Z,30.*Size,Wave.Body,Wave.Lit,Wave.Spark);
        }
    }
    G.Sprigs(4,56.,Bark,Wave.Body,Wave.Lit);
}

// ---- 6 Saltglass. Brine, salt and crystal.

// A mineral coral. Columns fuse into one trunk, every fork is a cut prism,
// and broad flakes of salt grow wherever the spray lands.
static void Brinecoral(FGrower& G)
{
    const FTone Ice(0x2f7fb2,0x5fcde2,0xbdf7f2,0xffffff,.028f),Lilac(0x6468c0,0x9f9ff2,0xdcdaff,0xffffff,.028f);
    // Stone does not stir.
    G.Supple=0.;
    const FShoot Mast=G.Prism(V(0,0,-40),V(8,-6,520),25.,20.,.14,6,Ice);
    if(!G.Far)
        for(int J=0;J<7;++J)
        {
            // Columns of many heights stand against the trunk like basalt,
            // with a few short shards at their feet. These are within reach, so
            // their outer edges are rubbed.
            const V Out=Ray(J*Tau/7.+.3),Aside=Ray(J*Tau/7.+.7);
            FCut Cut;
            Cut.Worn=1.1;
            Cut.Front=Out;
            G.Prism(Out*17.-Lift(26),Out*G.Dice(J+70,0.,5.)+Lift(J%2?G.Dice(J+80,96.,186.):G.Dice(J+80,246.,344.)),
                12.5,10.,.16,5,J%3==1?Lilac:Ice,.24,.12,Cut);
            if(!(J%2))continue;
            Cut.Worn=.8;
            Cut.Front=Aside;
            G.Prism(Aside*24.-Lift(16),Aside*17.+Lift(G.Dice(J+90,44.,70.)),7.5,6.,.44,4,J%3?Ice:Lilac,.24,.12,Cut);
        }
    // A branch starts mostly in the colour of the crystal it breaks from. What
    // is left of its own darker root settles into the crease.
    auto Grown=[](C Sap)
    {
        FCut Cut;
        Cut.Sap=Sap;
        Cut.Graft=.7;
        return Cut;
    };
    // Six points of salt around a clear eye, tilted to the light.
    auto Flake=[&](V At,V Way,double Size,int Key)
    {
        const V Facet=Unit(Way*.45+Lift(.8));
        const C Eye=Ice.At(.5),Rim=Key%3?Ice.At(.9):Lilac.At(.86);
        if(G.Far)G.Star(At,Facet,Size,3,.8,-.16,Eye,Rim,Key,.26);
        else G.Rosette(At,Facet,Size,6,.56,-.16,Eye,Rim,Key,.26);
    };
    for(int J=0;J<6;++J)
    {
        const double A=(J+G.Dice(J,-.2,.2))*Tau/6.;
        const V Out=Ray(A),Root=V(4,-3,302.+J*26.)+Out*6.;
        const V Arm=Unit(Out+Lift(G.Dice(J+10,.72,1.2)))*G.Dice(J+20,262.,346.);
        const FShoot Branch=G.Prism(Root,Arm,17.-J*.6,11.5,.18,6,J%2?Lilac:Ice,.24,.12,Grown(Mast.At((Root.Z+40.)/520.)));
        if(G.Far)Flake(Root+Arm*.94,Out,92.,J);
        for(int K=0;K<3;++K)
        {
            if(G.Far && K!=1)continue;
            const int Key=100+J*40+K*12;
            const V Fork=Root+Arm*(.4+.2*K);
            const V Twig=Unit(Ray(A+(K%2?.95:-.9))+Lift(G.Dice(Key,.7,1.5)))*G.Dice(Key+1,140.,216.);
            const FShoot Spray=G.Prism(Fork,Twig,10.5,7.5,.24,5,K==1?Lilac:Ice,.24,.12,Grown(Branch.At(.4+.2*K)));
            if(G.Far)continue;
            for(int L=0;L<2;++L)
            {
                const V Bud=Fork+Twig*(.46+.24*L),Way=Unit(Ray(A+(K%2?-.7:1.1)+L*2.2)+Lift(.75));
                const V Spur=Way*G.Dice(Key+L+2,56.,92.);
                G.Prism(Bud,Spur,6.4,4.8,.4,4,Ice,.24,.12,Grown(Spray.At(.46+.24*L)));
                Flake(Bud+Spur*.8,Way,G.Dice(Key+L+4,38.,56.),Key+L);
            }
            Flake(Fork+Twig*.94,Twig.GetSafeNormal(),G.Dice(Key+6,50.,68.),Key+7);
        }
    }
    // The crown points up in one tight cluster.
    for(int J=0;J<(G.Far?2:5);++J)
        G.Prism(V(7,-5,400.-J*18.),Unit(Ray(J*Golden+2.)*(.1+.12*J)+Lift(1))*(438.-J*56.),15.-J,10.5-J,.2,6,J%2?Lilac:Ice,
            .24,.12,Grown(Mast.At((440.-J*18.)/520.)));
}

// Level pans of brine step around a salt stalk. Each one holds the sky.
static void Saltpan(FGrower& G)
{
    const FBark Stalk(0x8b99cc,0xf6f3f7,0xbfe3ea);
    const C Crust=Reef::Dye(0xfffaf0,.008f),Shelf=Reef::Dye(0xd6def4,0.f),Blush=Reef::Dye(0xedbbd0,0.f),Under=Reef::Dye(0x8390cf,0.f);
    const C Brine=Reef::Dye(0x0d93a6,.02f),Shallow=Reef::Dye(0x8df5e2,.034f);
    const FTone Drip(0x9aa6dc,0xd5def6,0xfdfbff,0xffffff,.01f);
    G.Trunk({{V(0,0,-40),37},{V(0,0,4),33},{V(1,0,36),29},{V(4,0,95),27},{V(-3,4,190),25},{V(-1,1,260),25},{V(0,-2,322),24},
             {V(10,4,430),20},{V(-4,10,560),16},{V(6,0,690),12},{V(10,4,798),9}},6,Stalk,.5,2.2);
    G.Roots(6,Stalk,.92);
    struct FPan{V At;double Radius;};
    const FPan Pans[]={
        {V(120,32,388),170.},{V(-126,64,468),152.},{V(12,-136,544),140.},
        {V(90,74,626),124.},{V(-74,-32,714),114.},{V(14,6,818),106.}};
    // Pool edge, inner lip, scalloped rim, belly and foot.
    static constexpr double Shares[]={.76,.85,1.,.68,.15},Steps[]={-5.,10.,5.,-32.,-68.};
    for(int J=0;J<UE_ARRAY_COUNT(Pans);++J)
    {
        const FPan& Pan=Pans[J];
        const int N=G.Far?7:12;
        const double Turns=FMath::Max(1.,FMath::RoundToDouble(.8*Tau*Pan.Radius/BarkTile));
        auto Edge=[&](int S,double Share,double Z)
        {
            const double Wave=G.Far?0.:.09*sin(S*2.1+J*1.7)+.08*(G.Dice(J*20+S)-.5);
            return Pan.At+Ray(Tau*S/N)*(Pan.Radius*Share*(1.+Wave))+Lift(Z);
        };
        // Crust runs around the pan, over the rim and down its belly.
        static constexpr double Slopes[]={0.,.24,.5,1.15,1.95},FarSlopes[]={0.,.3,1.7};
        auto Rind=[&](int K,int S){return V(Turns*S/N,(G.Far?FarSlopes[K]:Slopes[K])*Pan.Radius/150.,0.);};
        // Still water, always level, on its own glossy vertices.
        G.Skin(1,N,true,
            [&](int K,int S){return K?Edge(S,G.Far?.9:Shares[0],Steps[0]):Pan.At+Lift(Steps[0]);},
            [&](int,int){return Lift(1);},
            [&](int K,int){return FPaint(K?Shallow:Brine,.08f,.05f);});
        if(G.Far)
        {
            G.Skin(2,N,true,
                [&](int K,int S){return K==0?Edge(S,.9,Steps[0]):K==1?Edge(S,1.,-2.):Pan.At-Lift(64);},
                [&](int K,int S){return Ray(Tau*S/N,K?-.8:.9);},
                [&](int K,int){return FPaint(K==2?Under:K?Shelf:Crust,.8f);},ECoat::Bark,Rind);
            continue;
        }
        G.Skin(4,N,true,
            [&](int K,int S){return Edge(S,Shares[K],Steps[K]-(K==2 && S%2?10.:K==3 && S%2?6.:0.));},
            [&](int K,int S){return Ray(Tau*S/N)*(K<2?0.:1.)+Lift(K<2?1.:K==2?.2:-1.5);},
            [&](int K,int S){return FPaint(K<2?Crust:K==2?Blend(Crust,Blush,S%2?.55:.1):K==3?Blend(Shelf,Under,S%2?.5:0.):Under,.8f);},
            ECoat::Bark,Rind);
        // The rim comes away in curved plates.
        for(int S=0;S<N;S+=2)
            G.Shed(Edge(S,.62,-30.),Edge(S,1.,5.),Ray(Tau*S/N,-1.),Pan.Radius*.42,Under,S%4?Blush:Crust,ECoat::Plain);
        const V Root=G.Heart(FMath::Max(302.,Pan.At.Z-116.)),Seat=Pan.At-Lift(54);
        G.Limb({Root,Root+(Seat-Root)*V(.62,.62,.3),Seat,16.,11.},Stalk,6,3);
        // Drips are smooth, and take the colour of the shelf they hang from.
        FCut Wet;
        Wet.Sap=Shelf;
        Wet.Graft=.7;
        Wet.Soft=1.;
        for(int K=0;K<5;++K)
        {
            const double A=K*Golden+J;
            G.Prism(Pan.At+Ray(A)*(Pan.Radius*.8)-Lift(12),Lift(-G.Dice(J*9+K+200,30.,60.)),6.,3.8,.6,3,Drip,.6,0.,Wet);
        }
        // Three crystals crowd one stretch of the rim and grow out of its crust.
        FCut Dry;
        Dry.Sap=Crust;
        Dry.Graft=.6;
        for(int K=0;K<3;++K)
        {
            const V Out=Ray(J*Golden+2.4+K*.26);
            G.Prism(Pan.At+Out*(Pan.Radius*(.88+.04*K))-Lift(8),Out*(16.-9.*K)+Lift(G.Dice(J*5+K+260,34.,78.)),9.-K,6.5-K,.42,4,Drip,.34,.05,Dry);
        }
    }
}

// A salt-white willow. Rime clings to its arches and cut glass drops hang
// from them, clear of every head.
static void Chandelier(FGrower& G)
{
    const FBark Salt(0x8492bf,0xf7f8fd,0xbfe3ea);
    const FTone Rime(0x7f93cc,0xb9cdee,0xf0f6ff,0xffffff,.014f);
    const FTone Glasses[]={
        {0x2b8db6,0x63d9e6,0xc5fbf5,0xffffff,.042f},{0x5c65c4,0x98a2f6,0xd9dfff,0xffffff,.042f},
        {0xa8549a,0xf2a2cd,0xffdfec,0xffffff,.042f}};
    G.Trunk({{V(0,0,-40),37},{V(0,0,4),33},{V(-1,1,36),29},{V(-3,2,95),27},{V(3,-2,175),25},{V(3,-2,250),24},{V(0,0,322),23},
             {V(-22,6,440),17},{V(-8,2,580),12},{V(10,-4,712),7}},5,Salt,.52,-1.5);
    G.Roots(5,Salt);
    G.Burl(146.,1.4,14.,Salt);
    constexpr int Ribs=8;
    TArray<FBranch,TInlineAllocator<Ribs>> Arches;
    for(int J=0;J<Ribs;++J)
    {
        const double A=(J+G.Dice(J,-.2,.2))*Tau/Ribs;
        const V Out=Ray(A),Root=G.Heart(404.+J*34.),Tip=Out*G.Dice(J+10,234.,332.)+Lift(G.Dice(J+20,590.,690.));
        Arches.Add({Root,(Root+Tip)*.5+Lift(222),Tip,12.5-J*.7,3.2,Ray(A+UE_DOUBLE_HALF_PI)*G.Dice(J+30,-20.,20.)});
        const FBranch& Arch=Arches[J];
        // A folded ribbon keeps the arch at a distance for four triangles.
        if(G.Far)
        {
            const TGuardValue<ECoat> Bare(G.Leafage,ECoat::Plain);
            G.Blade(Root,Arch.At(.5),Tip,Lift(1),28.,Salt.Dark,Salt.Light,Salt.Light);
        }
        else G.Limb(Arch,Salt,5,4);
        for(int K=0;K<2;++K)
        {
            const V Run=Arch.Run(.48+.36*K);
            G.Crown.Add({Arch.At(.48+.36*K)+Lift(8),V(1.,.8,.62)*(K?50.:68.),Pose(A,asin(-Run.Z)),Run*.6,K || J==7?2:0});
        }
    }
    G.Billow(V(10,-4,724),V(90,80,62),.6,3,700);
    G.Foliage(Rime,{20.,34.,30.,.56,.44,1.,.3,.7,Glasses[0].Lit,.18});
    // Drops chain point to point and stop before they reach a jump.
    for(int J=0;J<Ribs;++J)
    for(int K=0;K<4;++K)
    {
        if(G.Far && (K%2==0 || J+K>7))continue;
        const int Key=300+J*40+K*8;
        const FTone& Glass=Glasses[(J+K)%3];
        V Top=Arches[J].At(.4+.195*K)-Lift(4);
        for(int L=0;L<(G.Far?1:2+(J+K)%3);++L)
        {
            const double Tall=G.Far?Top.Z-G.Dice(Key,330.,430.):G.Dice(Key+L,48.,66.)*(1.+.12*L);
            const double Wide=G.Far?17.:G.Dice(Key+L+4,9.,13.)*(1.+.1*L);
            if(Top.Z-Tall<284.)break;
            if(G.Far)G.Tube({{Top,0.},{Top-Lift(Tall*.62),Wide},{Top-Lift(Tall),0.}},3,0.,
                [](int,int){return 1.;},
                [&](int M,int S){return FPaint(Glass.At(M==0?.3:M==1?.5+.2*(S%2):1.),.14f,.1f);});
            // Each hangs turned its own way, so they never all glint at once.
            else G.Drop(Top,Tall,Wide,.62,4,.9*J+.5*K+.35*L,Glass,.14,.1);
            G.Shed(Top,Top-Lift(Tall),Ray(Key),Wide*2.,Glass.At(.35),Glass.At(1.),ECoat::Plain);
            Top.Z-=Tall*.97;
        }
    }
    if(G.Far)return;
    // A nub of rime closes the end of every arch, which would be an open pipe.
    // It comes last, since a stem takes the start of its bark from what was
    // drawn before it.
    for(const FBranch& Arch:Arches)
    {
        const V End=Arch.At(1.),Run=Arch.Run(1.);
        G.Tube({{End-Run*2.,3.5},{End+Run*6.,0.}},5,0.,[](int,int){return 1.;},
            [&](int M,int){return FPaint(Blend(Salt.Dark,Salt.Light,M?.95:.5),.87f);},ECoat::Bark);
    }
}

// ---- 7 Moon Steps. Violet wetlands that keep their own light.

// At is the tip of the stem that carries the hood.
struct FHood
{
    V At;
    double Radius,Height,Yaw=0.,Dip=0.;
};
// A mushroom hood. Bell runs from a flat parasol at zero to a flared bell
// at one. Gills are pleats in the lining with light in their folds.
// Returns the centre of the brim.
static V Hood(FGrower& G,const FHood& Shape,int N,double Bell,const FTone& Hide,C Gill,C Pleat,int Key)
{
    static constexpr double FlatShare[]={0.,.38,.72,.94,1.},FlatRise[]={1.,.9,.56,.16,-.04};
    static constexpr double BellShare[]={0.,.4,.6,.73,1.},BellRise[]={1.,.84,.44,.02,-.34};
    static constexpr double LineShare[]={1.,.56,.07},LineFlat[]={-.04,.12,.2},LineBell[]={-.34,.1,.44};
    static constexpr double Values[]={.62,.5,.36,.5,.96};
    const FQuat Q=Pose(Shape.Yaw,Shape.Dip);
    // The lining closes around the stem just below its tip.
    const V Brim=Shape.At-Q.RotateVector(Lift(Shape.Height*(FMath::Lerp(LineFlat[2],LineBell[2],Bell)+.03)));
    if(G.Far)N=N>14?8:6;
    auto Place=[&](int S,double Share,double Rise,double Hem)
    {
        const double Ruffle=G.Far?0.:Hem*(G.Dice(Key+S*3)-.5);
        return Brim+Q.RotateVector(Ray(Tau*S/N)*(Shape.Radius*Share*(1.+.12*Ruffle))+Lift(Shape.Height*(Rise-.16*Ruffle)));
    };
    // Fibres run out from the crown to the hem, measured along the profile.
    const double Turns=FMath::Max(2.,FMath::RoundToDouble(.55*Tau*Shape.Radius/LeafTile));
    double Runs[5]={};
    for(int Row=1;Row<5;++Row)
    {
        const double Out=Shape.Radius*(FMath::Lerp(FlatShare[Row],BellShare[Row],Bell)-FMath::Lerp(FlatShare[Row-1],BellShare[Row-1],Bell));
        const double Fall=Shape.Height*(FMath::Lerp(FlatRise[Row],BellRise[Row],Bell)-FMath::Lerp(FlatRise[Row-1],BellRise[Row-1],Bell));
        Runs[Row]=Runs[Row-1]+sqrt(Out*Out+Fall*Fall)/LeafTile;
    }
    const int Rungs=G.Far?2:4;
    G.Skin(Rungs,N,true,
        [&](int J,int S)
        {
            const int Row=G.Far?J*2:J;
            return Place(S,FMath::Lerp(FlatShare[Row],BellShare[Row],Bell),FMath::Lerp(FlatRise[Row],BellRise[Row],Bell),Row==4?1.:Row==3?.5:0.);
        },
        [&](int J,int S){return Q.RotateVector(Ray(Tau*S/N)*(J?.6:0.)+Lift(1));},
        [&](int J,int S)
        {
            const int Row=G.Far?J*2:J;
            return FPaint(Hide.At(Values[Row]+(G.Dice(Key+S*5+Row)-.5)*.16),Row==4?.6f:.42f);
        },
        ECoat::Mass,[&](int J,int S){return V(Turns*S/N,Runs[G.Far?J*2:J],0.);});
    auto Vault=[&](int J){return FMath::Lerp(LineFlat[J],LineBell[J],Bell);};
    if(G.Far)
    {
        G.Skin(1,N,true,
            [&](int J,int S){return J?Brim+Q.RotateVector(Lift(Shape.Height*Vault(1))):Place(S,1.,Vault(0),0.);},
            [&](int,int){return Q.RotateVector(Lift(-1));},
            [&](int J,int){return FPaint(J?Blend(Pleat,Gill,.5):Hide.Lit,.7f);},
            ECoat::Blade,[](int J,int S){return V(2.*S-1.,J,0.);});
        return Brim;
    }
    // The cap bursts into wedges, half of them with the lining outward.
    for(int S=0;S<N;++S)
    {
        const V Crown=Place(S,.3,FMath::Lerp(.93,.9,Bell),0.),Hem=Place(S,1.,Vault(0),1.);
        const double Wide=1.5*Tau*Shape.Radius/N;
        if(S%2)G.Shed(Crown,Hem,Q.RotateVector(Ray(Tau*S/N,-1.)),Wide,Pleat,Gill,ECoat::Blade);
        else G.Shed(Crown,Hem,Q.RotateVector(Ray(Tau*S/N,1.)),Wide,Hide.At(.4),Hide.At(.9),ECoat::Plain);
    }
    // Two folds hang from every edge of the brim. The odd ones start halfway
    // along it, so the join stays closed. A gill crests on each odd one.
    G.Skin(2,N*2,true,
        [&](int J,int S)
        {
            const double Rise=Vault(J)-(J==1 && S%2?.1:0.),Hem=J?0.:1.;
            return (Place(S/2,LineShare[J],Rise,Hem)+Place((S+1)/2%N,LineShare[J],Rise,Hem))*.5;
        },
        [&](int,int S){return Q.RotateVector(Ray(Tau*S/(N*2))*-.3-Lift(1));},
        [&](int J,int S){return FPaint(J==0?Hide.Spark:S%2?Gill:Pleat,.7f);},
        ECoat::Blade,[](int J,int S){return V(S-1.,.5*J,0.);});
    return Brim;
}

// A grand parasol with two young hoods on its stem.
static void Moonparasol(FGrower& G)
{
    const FTone Violet(0x46358a,0x7f52cc,0xbb86f3,0xf6d2ff,.026f),Rose(0x70367e,0xc85ea8,0xf3a2cc,0xffe6f3,.026f);
    const FBark Flesh(0x9480ba,0xf3e5f5,0x7fb8a8);
    const C Gill=Reef::Dye(0x8ff0ea,.11f),Pleat=Reef::Dye(0x5a4faa,.02f),Moon=Reef::Dye(0xfff2dc,.04f);
    G.Trunk({{V(0,0,-40),37},{V(0,0,4),34},{V(-1,1,40),31},{V(-3,2,95),26},{V(-4,1,180),23},{V(-3,0,260),22},{V(0,-2,326),21},
             {V(14,-6,470),19},{V(36,-10,600),17},{V(50,-12,716),25}},5,Flesh,.44,.6);
    G.Roots(5,Flesh,.84);
    const FHood Grand{V(50,-12,716),336.,196.,.6,.09};
    const V Brim=Hood(G,Grand,22,0.,Violet,Gill,Pleat,20);
    const V Left(-158,66,478),Right(128,104,560),Low(-40,-132,424);
    G.Limb({G.Heart(328.),V(-104,38,360),Left,13.,8.5},Flesh,6,4,true);
    G.Limb({G.Heart(404.),V(92,62,440),Right,11.,6.5},Flesh,6,4,true);
    Hood(G,{Left,124.,98.,2.8,.12},14,.25,Rose,Gill,Pleat,90);
    Hood(G,{Right,86.,78.,.7,.1},12,.35,Violet,Gill,Pleat,170);
    if(G.Far)return;
    // The youngest is still a bell.
    G.Limb({G.Heart(304.),V(-18,-96,322),Low,8.,5.},Flesh,5,3);
    Hood(G,{Low,52.,62.,-1.8,.1},10,.8,Rose,Gill,Pleat,230);
    // Cream moons sit on the dome in a loose spiral, large to small.
    const TGuardValue<ECoat> Cream(G.Leafage,ECoat::Plain);
    const FQuat Q=Pose(Grand.Yaw,Grand.Dip);
    for(int J=0;J<12;++J)
    {
        const double Share=.18+.058*J,A=J*Golden+.8;
        const double Rise=Share<.38?1.-.26*Share:Share<.72?1.28-Share:.56-1.818*(Share-.72);
        const double Fall=Share<.38?.26:Share<.72?1.:1.82;
        const V Local=Ray(A)*(Grand.Radius*Share)+Lift(Grand.Height*Rise+3.);
        const V Out=Ray(A)*(Fall*Grand.Height/Grand.Radius)+Lift(1);
        G.Star(Brim+Q.RotateVector(Local),Q.RotateVector(Out),(39.-1.9*J)*G.Dice(J+40,.8,1.15),4,.93,-.16,Moon,Moon,J);
    }
    // A torn veil rings the stem.
    G.Skin(2,12,true,
        [&](int J,int S){return G.Heart(588.-J*16.)+Ray(Tau*S/12.)*(16.+J*(S%2?24.:17.))-Lift(J==2?(S%2?22.:4.):0.);},
        [&](int,int S){return Ray(Tau*S/12.,.8);},
        [&](int J,int S){return FPaint(J==2 && S%2?Violet.Lit:Moon,.7f);});
    for(int J=0;J<10;++J)
    {
        // Spore drops hang by a thread from the lining.
        const V Drop=Brim+Q.RotateVector(Ray(J*Tau/10.+.3)*(Grand.Radius*.9)+Lift(6));
        const double Tall=G.Dice(J+60,34.,82.);
        G.Tube({{Drop,1.},{Drop-Lift(Tall),4.+Tall*.06},{Drop-Lift(Tall+13.),0.}},4,0.,
            [](int,int){return 1.;},[&](int K,int){return FPaint(K?Gill:Pleat,.3f);});
    }
}

// Half-moon shelves wind up a twisted stalk like a stair for the tide.
static void Moonstair(FGrower& G)
{
    const FTone Dusk(0x40358a,0x7657c2,0x62c2cc,0xfff2d6,.034f);
    const FBark Stalk(0x4c3a74,0xa586c4,0x6fb0a4);
    const C Glow=Reef::Dye(0x79e6e6,.1f),Under=Reef::Dye(0x5448a6,.02f);
    G.Trunk({{V(0,0,-40),37},{V(0,0,4),33},{V(2,1,36),29},{V(5,2,95),27},{V(-4,-3,190),26},{V(-1,0,260),25},{V(2,2,322),24},
             {V(-14,8,440),21},{V(12,-10,560),18},{V(-8,8,690),15},{V(6,-4,810),11},{V(4,2,902),8}},5,Stalk,.52,3.4);
    G.Roots(5,Stalk,1.);
    G.Burl(148.,2.6,13.,Stalk);
    // Root, two bands, luminous brim, then back along the underside.
    static constexpr double Shares[]={.06,.46,.8,1.,.58,.06},Steps[]={.08,.13,.11,-.02,-.13,-.26},Values[]={.12,.42,.72,1.,0.,0.};
    for(int J=0;J<9;++J)
    {
        const double U=J/8.,Z=352.+57.*J,Heading=J*.92+.3;
        const double Wide=FMath::Lerp(192.,86.,U)*G.Dice(J,.92,1.1);
        const V Root=G.Heart(Z)+Ray(Heading)*6.;
        const int Cols=G.Far?6:10;
        // Top and belly thin out to nothing at both horns of the moon.
        auto Place=[&](int Row,int S)
        {
            const double Swing=3.5*(double(S)/Cols-.5),Open=cos(Swing*.9);
            const double Scallop=G.Far || Row<2 || Row>4?0.:.1*(S%2)-.05;
            return Root+Ray(Heading+Swing)*(Wide*Shares[Row]*(.7+.3*Open+Scallop))+Lift(Wide*Steps[Row]*Open);
        };
        if(G.Far)
        {
            // Top and belly close on the brim: a thin wedge of moon.
            for(const int Pole:{0,5})
                G.Skin(1,Cols,false,
                    [&](int K,int S){return K?Place(3,S):Root+Lift(Wide*Steps[Pole]);},
                    [&](int,int){return Lift(Pole?-1.:1.);},
                    [&](int K,int){return FPaint(Pole?(K?Glow:Under):Dusk.At(K?.86:.4),.6f);},
                    ECoat::Blade,[&](int K,int S){return V(6.*S/Cols-1.,K,0.);});
            continue;
        }
        // The map turns three times along the brim and its growth rings
        // follow the moon from the stalk to the light.
        static constexpr double Rows[]={0.,.42,.75,1.,.5,0.};
        G.Skin(5,Cols,false,Place,
            [&](int Row,int S)
            {
                const double Swing=3.5*(double(S)/Cols-.5);
                return Ray(Heading+Swing)*(Row==3?1.:0.)+Lift(Row<3?1.:Row==3?.4:-1.);
            },
            [&](int Row,int S)
            {
                if(Row>3)return FPaint(Row==4 && S%2?Glow:Under,.7f);
                return FPaint(Dusk.At(Values[Row]+(G.Dice(J*30+Row*7+S)-.5)*.14),Row==3?.55f:.44f);
            },
            ECoat::Blade,[&](int Row,int S){return V(6.*S/Cols-1.,Rows[Row],0.);});
        for(int S=1;S<Cols;S+=2)
            G.Shed(Place(1,S),Place(3,S),Ray(Heading,1.),Wide*.5,S%4==1?Under:Dusk.At(.4),S%4==1?Glow:Dusk.At(.9),ECoat::Blade);
        // Beads of light gather under the brim before they fall.
        for(int K=0;K<2;++K)
        {
            const V Drop=Place(3,K?7:3)*.94+Root*.06-Lift(2);
            const double Tall=G.Dice(J*3+K+300,16.,44.);
            G.Tube({{Drop,.9},{Drop-Lift(Tall),4.2},{Drop-Lift(Tall+10.),0.}},4,0.,
                [](int,int){return 1.;},[&](int M,int){return FPaint(M?Glow:Under,.3f);});
        }
    }
    Hood(G,{V(4,2,902),124.,106.,.5,.08},14,.2,Dusk,Glow,Under,400);
}

// Five fern croziers climb as one braided stem, part, and coil shut
// around a bead of light.
static void Fiddlehead(FGrower& G)
{
    const FTone Fern(0x3f3d8c,0x5a7fcb,0x7cdcca,0xecffd8,.03f);
    const FBark Scale(0x3f3d8c,0x7f92d2,0x6fb0a4);
    const C Pearl=Reef::Dye(0xe6fff0,.2f),Lilac=Reef::Dye(0xcda6ff,.08f);
    G.Low=300.;G.High=960.;
    G.Roots(5,Scale,.86);
    for(int J=0;J<5;++J)
    {
        const double A=(J+G.Dice(J,-.15,.15))*Tau/5.,Thick=J<3?13.:10.;
        const double Ring=J<3?G.Dice(J+10,88.,110.):G.Dice(J+10,62.,76.);
        const V Out=Ray(A+.7),Side=V::UpVector^Out;
        auto Braid=[&](double Z){return Ray(A+Z*.0024)*(Z<0.?17.:14.)+Lift(Z);};
        const V Knee=Braid(300.);
        const V End=Out*(J<3?58.+J*26.:104.+J*20.)+Lift(J<3?844.-J*96.:530.+(J-3)*66.);
        const V Eye=End+Out*Ring;
        // Below zero this runs up the stalk. From zero the coil turns outward
        // over the top and winds in one and a half times.
        auto Crozier=[&](double T)
        {
            if(T<0.)return Arc(Knee,End-Lift(150),End,1.+T);
            const double Turn=T*Tau*1.5,Close=Ring*(1.-.8*pow(T,.8));
            return Eye-Out*(Close*cos(Turn))+Lift(Close*sin(Turn))+Side*(9.*T);
        };
        TArray<FKnot,TInlineAllocator<20>> Path;
        Path.Add({Braid(-40.),Thick*1.45});
        if(G.Far)
        {
            Path.Add({Knee,Thick});
            for(const double T:{0.,.19,.4,.64})Path.Add({Crozier(T),Thick*(T>0.?1.7-T*1.6:.9)});
        }
        else
        {
            Path.Add({Braid(130.),Thick});
            Path.Add({Knee,Thick*.94});
            for(int K=1;K<=2;++K)Path.Add({Crozier(K/3.-1.),Thick*(.86+.04*K)});
            // A stout coil whose tip closes on the bead and holds it.
            const int Coils=J<3?13:10;
            for(int K=0;K<=Coils;++K)
            {
                const double T=double(K)/Coils;
                Path.Add({Crozier(T),Thick*FMath::Lerp(1.,.46,T)});
            }
        }
        G.Tube(Path,G.Far?3:5,0.,[](int,int S){return S%2?1.1:.92;},
            [&](int K,int S)
            {
                const double T=double(K)/Path.Num();
                return FPaint(G.Glaze(Fern,.08+.64*T+(S%2?.12:-.06)+(G.Dice(J*70+K*5+S)-.5)*.12,Path[K].At.Z),.55f);
            },ECoat::Bark);
        G.Note(Path,Fern.At(.2),Fern.At(.66),.55);
        // Slim pinnae climb the stalk in pairs, stand tallest at the crest
        // and shrink as the coil turns in.
        const int Pinnae=G.Far?4:22;
        for(int K=0;K<Pinnae;++K)
        {
            const double T=FMath::Lerp(G.Far?-.1:-.74,.6,K/(Pinnae-1.)),Hand=K%2?1.:-1.;
            const V Base=Crozier(T),Along=Unit(Crozier(T+.01)-Base);
            const V Away=T<0.?Side*Hand+Out*.3:Unit(Base-Eye)+Side*(Hand*.5);
            const double Tall=Ring*(T<0.?.6+.5*T:.6-.5*T)*(G.Far?1.3:1.),Shade=.5+.4*G.Dice(J*30+K+300);
            G.Leaf(Base,Unit(Away+Along*.7)*Tall,T<0.?Out:Side*Hand+Lift(.3),Ring*(G.Far?.34:.17),
                G.Glaze(Fern,Shade-.2,Base.Z),K%3?Fern.Spark:Lilac,.14,.4);
        }
        if(G.Far)continue;
        const double Bead=Ring*.17;
        const V Pip=Eye+Side*9.;
        G.Tube({{Pip-Lift(Bead),0.},{Pip-Lift(Bead*.45),Bead*.9},{Pip+Lift(Bead*.45),Bead*.9},{Pip+Lift(Bead),0.}},6,0.,
            [](int,int){return 1.;},[&](int,int){return FPaint(Pearl,.3f);});
    }
}

// A flock of bell caps nodding on slender stems, each with a lit hem.
static void Bellflock(FGrower& G)
{
    const FTone Plum(0x4d2f7c,0x964cb2,0xe794d4,0xfff2e2,.03f),Night(0x35327e,0x5862c4,0x99bbf4,0xf2fbff,.03f);
    const FBark Flesh(0x8070ae,0xece1f6,0x7fb8a8);
    const C Gill=Reef::Dye(0xffcf8a,.13f),Pleat=Reef::Dye(0x6a4aa4,.02f);
    G.Roots(6,Flesh,.8);
    // Every hem clears the crown of the bell beneath it.
    struct FBell{V Tip;double Radius;};
    const FBell Bells[]={
        {V(23,12,900),146.},{V(-204,51,760),132.},{V(129,-191,650),118.},
        {V(28,178,585),104.},{V(-167,-135,540),92.},{V(165,-11,500),80.}};
    for(int J=0;J<UE_ARRAY_COUNT(Bells);++J)
    {
        const V Tip=Bells[J].Tip;
        const double Radius=Bells[J].Radius,A=atan2(Tip.Y,Tip.X),Thick=J<3?13.:9.5;
        const V Foot=Ray(A+.9)*(J?14.:3.),Knee=Ray(A+.35)*(J?13.:2.)+Lift(300);
        // The stem sweeps out first and then rises through the open hem.
        const V Bend=Knee+(Tip-Knee)*V(.86,.86,.38);
        auto Sweep=[&](double T){return Arc(Knee,Bend,Tip,T);};
        if(!G.Far)
        {
            const FKnot Path[]={{Foot-Lift(40),Thick*1.6},{Foot+Lift(6),Thick*1.34},{Foot+Lift(90),Thick},{Knee,Thick*.94},
                {Sweep(.34),Thick*.86},{Sweep(.67),Thick*.78},{Tip,Thick*.72}};
            G.Stem(Path,6,Flesh,.06,.8);
        }
        // Six stems read as one stalk until they part.
        else if(J)
        {
            const TGuardValue<ECoat> Bare(G.Leafage,ECoat::Plain);
            G.Blade(Knee,Sweep(.5),Tip,Lift(1),Thick*2.2,Flesh.Light,Flesh.Light,Flesh.Light,0.);
        }
        else G.Tube({{V(0,0,-40),34.},{V(0,0,300),25.},{Tip,9.}},3,0.,
            [](int,int){return 1.;},[&](int,int){return FPaint(Flesh.Light,.7f);},ECoat::Bark);
        Hood(G,{Tip,Radius,Radius*1.24,A,.16},J<3?14:12,1.,J%2?Night:Plum,Gill,Pleat,500+J*80);
    }
}

using FSpecies=void(*)(FGrower&);
// Regions in ENightRegion order, with room for four species in each.
static constexpr FSpecies Species[][4]={
    {Cloudstep,Lanternfall,Camphor},
    {Spruce,Stormpine,Moonbirch},
    {Cherry,Weeper,Bamboo,Magnolia},
    {Maple,Ember,Ginkgo},
    {Acacia,Candelero,Centurion},
    {Poplar,Parasol,Breaker},
    {Brinecoral,Saltpan,Chandelier},
    {Moonparasol,Moonstair,Fiddlehead,Bellflock}};

// How freely each of them moves, set against an old cherry. Salt stands
// still, a cactus barely nods and bamboo never quite comes to rest.
static constexpr double Sways[][4]={
    {1.,1.1,.85},
    {.8,.75,1.1},
    {1.,1.25,1.5,.9},
    {1.,1.05,1.},
    {.8,.12,.45},
    {1.3,.9,1.1},
    {0.,0.,.5},
    {.55,.35,.7,.7}};

static void Grow(FWildMesh& M,int Region,int Variant,bool Distant,FWildBones* Bones=nullptr)
{
    const int Count=WildCount(Region);
    if(!Count)return;
    const int Kind=(Variant%Count+Count)%Count;
    // One seed for both distances, so they share every branch.
    FGrower Grower(M,Distant,0x5bd1e995u*uint32(Region*4+Kind+1),Bones);
    Species[Region][Kind](Grower);

    // The wind bends a tree from its roots. A trunk gives with a little more
    // than the square of its height, so it stays put wherever a fighter can
    // touch it. Limbs swing by their distance from the bole. Both follow
    // from the place alone, and a joint can never open.
    double Top=100.;
    for(const V& P:M.P)Top=FMath::Max(Top,P.Z);
    const double Sway=Sways[Region][Kind];
    M.Give.Reset(M.P.Num());
    for(const V& P:M.P)
    {
        const V Axis=Grower.Bole.Num()?Grower.Heart(P.Z):Lift(P.Z);
        const double Rise=FMath::Clamp((P.Z-12.)/(Top-12.),0.,1.);
        M.Give.Emplace(Sway*pow(Rise,2.1),Sway*Ease(30.,430.,(P-Axis).Size2D())*Ease(190.,420.,P.Z));
    }
    if(!Bones)return;
    Bones->Middle=Grower.Middle;
    // Pale enough to read against any bark and warm unless it is salt.
    const bool Cactus=Region==4 && Kind==1,Cane=Region==2 && Kind==2,Birch=Region==1 && Kind==2;
    Bones->Heart=Reef::Dye(Region==6?0xe8fbff:Region==7?0xf6ead8:Cactus?0xcfe6a8:Cane?0xe9dca0:Birch?0xf2d3a8:0xf0b878,0.f);
}
}

int WildCount(int Region)
{
    if(Region<0 || Region>=int(UE_ARRAY_COUNT(Wildwood::Species)))return 0;
    int Count=0;
    for(const Wildwood::FSpecies Plant:Wildwood::Species[Region])Count+=Plant?1:0;
    return Count;
}
void WildTree(FWildMesh& M,int Region,int Variant){Wildwood::Grow(M,Region,Variant,false);}
void WildTreeFar(FWildMesh& M,int Region,int Variant){Wildwood::Grow(M,Region,Variant,true);}
void WildBones(FWildBones& Out,int Region,int Variant)
{
    FWildMesh Scratch;
    Wildwood::Grow(Scratch,Region,Variant,false,&Out);
    Out.Masses.Sort([](const FWildMass& A,const FWildMass& B){return A.Size.X*A.Size.Y>B.Size.X*B.Size.Y;});
    // An even stride keeps leaves from every part of the crown.
    constexpr int Most=260;
    const int Count=Out.Leaves.Num();
    if(Count<=Most)return;
    for(int J=0;J<Most;++J)Out.Leaves[J]=Out.Leaves[J*Count/Most];
    Out.Leaves.SetNum(Most);
}
}
