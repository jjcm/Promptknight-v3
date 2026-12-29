#include "NightPrism.h"
#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace PrismArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Eighth=UE_DOUBLE_PI*.25;
// Finished walking levels above the court.
constexpr double GalleryZ=340.,RoofZ=680.;
// One arm of the tower, joint by joint: Y, Z, half width, half depth.
constexpr double Bow[5][4]={{395,790,80,112},{436,1060,74,102},{412,1360,66,92},{286,1640,58,80},{70,1880,66,66}};

const Paint Chalk(0xece7da,.9f),Carved(0xfbf7eb,.86f),Shade(0xb9cdd6,.9f),Salt(0xd7ded9,.9f);
const Paint Basalt(0x363f5a,.84f),Flint(0x66779a,.86f),Slab(0x70819d,.88f);
const Paint Wine(0x5a3846,.78f),Board(0xcdb894,.84f),Plank(0xb9a27f,.86f);
const Paint Brass(0xf0b352,.34f,.5f,.08f),Coral(0xf4704f,.72f);
const Paint Amber(0xffc066,.34f,.05f,1.25f),Ember(0xff8438,.38f,.05f,1.7f);
const Paint GlassDeep(0x17566f,.2f,.1f,.16f),GlassMid(0x2290a0,.2f,.1f,.24f);
const Paint GlassLit(0x2fc3cf,.2f,.1f,.3f),GlassPale(0xc4faf0,.2f,.1f,.32f);
const Paint Bronze(0x925336,.34f,.49f,.05f),Gilt(0xffd782,.26f,.51f,.17f);
const Paint Marine(0x13334f,.31f,.34f,.09f),Teal(0x12687c,.27f,.23f,.13f);
const Paint Azure(0x376795,.24f,.12f,.2f),Mint(0x6af7db,.19f,.06f,.65f),Pearl(0xe4fff7,.17f,.06f,.79f);
const Paint Spectrum[5]={Paint(0xf08a72,.72f),Paint(0xf3c070,.72f),Paint(0x9fdcb8,.72f),Paint(0x74c3d6,.72f),Paint(0xa79ce0,.72f)};

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static Paint Mixed(const Paint& A,const Paint& B,double T)
{
    const float U=float(T);
    return Paint(FMath::Lerp(A.Color,B.Color,U),FMath::Lerp(A.Rough,B.Rough,U),FMath::Lerp(A.Metal,B.Metal,U));
}
// Every pane uses one scale, from a dark heart (0) to a pale rim (1).
static Paint Glass(double T)
{
    if(T<.38)return Mixed(GlassDeep,GlassMid,FMath::Max(0.,T/.38));
    if(T<.72)return Mixed(GlassMid,GlassLit,(T-.38)/.34);
    return Mixed(GlassLit,GlassPale,FMath::Min(1.,(T-.72)/.28));
}
// The same paint in more or less light. Its finish and its glow stay.
static Paint Dim(Paint Tone,double Light)
{
    const float K=float(Light);
    Tone.Color=FLinearColor(Tone.Color.R*K,Tone.Color.G*K,Tone.Color.B*K,Tone.Color.A);
    return Tone;
}

// One step of a profile: how far out, how high, and its paint. A run of steps is lit as one curve. The
// same step twice is an arris, where the light and the colour may break. A turned form can draw a step
// with only one corner in Thin, and light it at an angle of its own, which Look counts from straight up.
struct FStep
{
    double Out,Up;
    Paint Tone;
    int Thin=1;
    double Look=-1.;
    bool Meets(const FStep& Other) const {return Out==Other.Out && Up==Other.Up;}
};
using FForm=std::initializer_list<FStep>;
// Which way each step of a profile looks, out and up. A profile goes from its foot to its head. On a Cast
// piece the broad faces stay flat, and the narrow ones between them take the bend. The light there runs on
// over an arris unless it is sharp, and a profile that ends where it began is lit as one closed ring.
static TArray<FVector2D,TInlineAllocator<16>> Lean(FForm Form,bool Cast=false)
{
    TArray<FVector2D,TInlineAllocator<16>> Ways;
    const FStep* Step=Form.begin();
    const int Count=int(Form.size());
    const bool Shut=Cast && Count>2 && Step[0].Meets(Step[Count-1]);
    auto Face=[&](int K)
    {
        if(Shut)K=(K+Count-1)%(Count-1);
        if(K<0 || K+1>=Count)return FVector2D(0.,0.);
        const FVector2D Broad(Step[K+1].Up-Step[K].Up,Step[K].Out-Step[K+1].Out);
        return Cast?Broad:Broad.GetSafeNormal();
    };
    for(int J=0;J<Count;++J)
    {
        FVector2D Below=Face(J-1),Above=Face(J);
        if(Cast)
        {
            // Look past a step that is given twice.
            const FVector2D Past=Below.IsZero()?Face(J-2):Below,Next=Above.IsZero()?Face(J+1):Above;
            if((Past.GetSafeNormal()|Next.GetSafeNormal())>.6)
            {
                Below=Past;
                Above=Next;
            }
        }
        Ways.Add((Below+Above).GetSafeNormal());
    }
    return Ways;
}

// One wall of the building. X points out, Y runs along the wall, Z is up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
};

struct FPrism
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;

    // Index 0 is the -Y side and 1 the +Y side. Add 2 for the rear bays and
    // 4 for the landings at the foot and the head of the inner stair.
    int Gate=INDEX_NONE,Pier=INDEX_NONE,Flue=INDEX_NONE;
    int Front[2]={},Side[4]={},Rear[2]={},Floor[6]={};
    int UpFront[2]={},UpSide[4]={},UpRear[2]={},Deck[6]={};
    int Nook[4]={},Loft[2]={};

    FPrism(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    static double Way(int K){return K?1.:-1.;}
    // Turns a lathe so it faces out of a wall. Angle zero lies along the wall.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}

    // Structure. Corners may arrive mirrored, so extents are always absolute.
    void Mass(int Id,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);
    }
    void Stone(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        Kit.Block(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),F.Turn);
        Planed(Id,F,Lo,Hi,Tone,3.);
    }
    // A solid block of cast glass. All but its lowest edges are ground off, and its top is polished.
    void Ingot(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone,const Paint& Top)
    {
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        Kit.Block(Id,F.At(Mid),Half,F.Turn);
        if(!Ornate)return;
        // Eight corners at three heights, anticlockwise. Every other side is one of the ground arrises.
        constexpr double Ground=3.4;
        static constexpr double Ring[][4]={{1,-1,0,1},{1,1,0,1},{1,1,1,0},{-1,1,1,0},{-1,1,0,1},{-1,-1,0,1},{-1,-1,1,0},{1,-1,1,0}};
        auto Rim=[&](int K,int Tier)
        {
            const double* Lie=Ring[K%8];
            const double In=Tier>1?Ground:0.,Share=Tier>1?.7*Ground:Ground;
            return F.At(Mid+V(Lie[0]*(Half.X-In-Lie[2]*Share),Lie[1]*(Half.Y-In-Lie[3]*Share),Tier>1?Half.Z:Tier?Half.Z-Ground:-Half.Z));
        };
        const Paint Pale=Mixed(Top,GlassPale,.7),Foot=Mixed(Tone,GlassPale,.35);
        for(int K=0;K<8;++K)
        {
            Pane(Id,Rim(K,0),Rim(K+1,0),Rim(K+1,1),Rim(K,1),K%2?Foot:Tone,K%2?Pale:Mixed(Tone,Top,.6));
            Pane(Id,Rim(K,1),Rim(K+1,1),Rim(K+1,2),Rim(K,2),Pale,Pale);
            Shard(Id,Rim(K,2),Rim(K+1,2),F.At(Mid+Lift(Half.Z)),Top,Mixed(Top,GlassPale,.3));
        }
    }
    void Rest(int Id,std::initializer_list<int> Supports)
    {
        for(int On:Supports)Kit.RestOn(Id,On);
    }
    // An exact octagonal body from four crossed boxes. Reach runs to a flat.
    void Eight(int Id,V Heart,double Reach,double Lo,double Hi)
    {
        for(int J=0;J<4;++J)
            Kit.Block(Id,Heart+Lift((Lo+Hi)*.5),V(Reach,Reach*.41421356,(Hi-Lo)*.5),FQuat(V::UpVector,J*Eighth));
    }
    // Eight chords follow a ring, halfway between its chord and its arc.
    void Girdle(int Id,V Heart,FQuat Pose,double R,double Thick)
    {
        for(int J=0;J<8;++J)
        {
            const double A=(J+.5)*Eighth;
            Kit.Block(Id,Heart+Pose.RotateVector(Compass(A))*(R*.962),V(Thick,R*.4,Thick),Pose*FQuat(V::UpVector,A));
        }
    }
    void Strut(int Id,V Low,V High,double Half,const Paint& Tone)
    {
        const V Mid=(Low+High)*.5,Size(Half,Half,V::Distance(Low,High)*.5);
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,(High-Low).GetSafeNormal());
        Kit.Block(Id,Mid,Size,Lie);
        Hewn(Id,Mid,Size,Tone,Lie,.3*Half);
    }
    // Solid breastwork under a rounded timber rail, which overhangs by 5 cm.
    void Breast(int Id,V Lo,V Hi)
    {
        Mass(Id,Lo,Hi,Chalk);
        if(!Ornate)return;
        const V Half=((Hi-Lo)*.5).GetAbs(),Mid=(Lo+Hi)*.5,Top(Mid.X,Mid.Y,FMath::Max(Lo.Z,Hi.Z));
        const bool Across=Half.Y>Half.X;
        const V Reach=Across?V(0.,Half.Y+5.,0.):V(Half.X+5.,0.,0.);
        Handrail(Id,Top-Reach,Top+Reach,(Across?Half.X:Half.Y)+5.);
    }
    // The rail itself, W wide to either side. The open stairs have the same one, and there Over is square to
    // the slope. It is never level on top, so two rails that cross at a corner meet in a mitre.
    void Handrail(int Id,V From,V To,double W,V Over=V::UpVector)
    {
        const V Ends[]={From,To};
        Mould(Id,Ends,false,{{W,-3.5,Dim(Wine,.75)},{W,1.4,Wine},{W-2.4,4.2,Dim(Wine,1.2)},{W-7.,5.5,Dim(Wine,1.1)},{0,6.1,Wine},
            {7.-W,5.5,Dim(Wine,1.1)},{2.4-W,4.2,Dim(Wine,1.2)},{-W,1.4,Wine},{-W,-3.5,Dim(Wine,.75)},
            {-W,-3.5,Dim(Wine,.6)},{W,-3.5,Dim(Wine,.6)}},Over);
    }

    // ---- Shared forms ------------------------------------------------------------------------------

    // Winds a triangle so that it looks the way its corners are lit.
    static void Lay(Reef::FReefMesh& Mesh,int A,int B,int D)
    {
        const V Way=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        if(Way.SizeSquared()<1.e-8)return;
        if((Way|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))>=0.)Mesh.Tri(A,B,D);
        else Mesh.Tri(A,D,B);
    }
    // Closes the cut end of a profile, so that it still looks whole once the panel beside it is gone.
    // Its back runs from the last step down to the level of the first.
    template<class FPlace>
    static void Close(Reef::FReefMesh& Mesh,FForm Form,FPlace&& Place,V Way)
    {
        const FStep* Step=Form.begin();
        const int Count=int(Form.size()),K=Mesh.P.Num();
        FVector2D Heart(0.,0.);
        for(const FStep& Each:Form)Heart+=FVector2D(Each.Out,Each.Up)/Count;
        Mesh.Vertex(Place(Heart.X,Heart.Y),Way,Step[0].Tone);
        for(const FStep& Each:Form)Mesh.Vertex(Place(Each.Out,Each.Up),Way,Each.Tone);
        Mesh.Vertex(Place(Step[Count-1].Out,Step[0].Up),Way,Step[0].Tone);
        for(int J=1;J<=Count;++J)Lay(Mesh,K,K+J,K+J+1);
        Lay(Mesh,K,K+Count+1,K+1);
    }
    // A form turned about the axis of Pose. It is lit from its own profile and not from its corners, so
    // the light runs on over the joint with another panel. One that goes only part of the way round is
    // closed at both cuts.
    void Spin(int Id,V Heart,FQuat Pose,int Steps,FForm Form,double From=0.,double To=2.*Pi,bool Cast=false,bool FlatFoot=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FStep* Step=Form.begin();
        const auto Ways=Lean(Form,Cast);
        const V Base=Kit.At(Heart);
        const FQuat R=Kit.Turn(Pose);
        const V Up=R.GetAxisZ();
        auto Ray=[&](double A){return R.RotateVector(Compass(A));};
        int Below=INDEX_NONE,Last=Steps;
        for(int J=0;J<Ways.Num();++J)
        {
            const int First=Mesh.P.Num(),Corners=Steps/Step[J].Thin;
            const FVector2D Lit=Step[J].Look<0.?Ways[J]:FVector2D(sin(Step[J].Look),cos(Step[J].Look));
            for(int K=0;K<=Corners;++K)
            {
                const V D=Ray(FMath::Lerp(From,To,double(K)/Corners));
                Mesh.Vertex(Base+D*Step[J].Out+Up*Step[J].Up,D*Lit.X+Up*Lit.Y,Step[J].Tone);
            }
            // The corners of the plainer ring are shared out over those of the finer one.
            const int Fine=FMath::Max(Corners,Last);
            if(J && !Step[J].Meets(Step[J-1]))for(int K=0;K<Fine;++K)
            {
                const int A=Below+K*Last/Fine,B=Below+(K+1)*Last/Fine,D=First+(K+1)*Corners/Fine,E=First+K*Corners/Fine;
                if(Step[J-1].Out>0. && A!=B)Mesh.Tri(A,D,B);
                if(Step[J].Out>0. && D!=E)Mesh.Tri(A,E,D);
            }
            Below=First;
            Last=Corners;
        }
        if(To-From>2.*Pi-.01)return;
        for(double A:{From,To})
        {
            const V D=Ray(A),Way=Ray(A<To?A-Pi*.5:A+Pi*.5);
            if(!FlatFoot)
            {
                Close(Mesh,Form,[&](double Out,double Rise){return Base+D*Out+Up*Rise;},Way);
                continue;
            }
            // A hub with concentric grooves needs a separate strip
            // below each groove to keep the cut face from folding over.
            for(int J=1;J<Ways.Num();++J)
            {
                if(Step[J-1].Out==Step[J].Out)continue;
                const int K=Mesh.P.Num();
                for(int I:{J-1,J})
                {
                    const V Foot=Base+D*Step[I].Out;
                    Mesh.Vertex(Foot+Up*Step[0].Up,Way,Bronze);
                    Mesh.Vertex(Foot+Up*Step[I].Up,Way,Step[I].Tone);
                }
                Lay(Mesh,K,K+1,K+3);
                Lay(Mesh,K,K+3,K+2);
            }
        }
    }
    // A moulding along a line of corners, which has the open air on its right. It is soft along its
    // profile, mitred at every corner and closed at both ends. Corners lie in pairs from end to end, so
    // the engraver wraps the grain of a timber one around it. One that climbs a slope needs to know which
    // way is Over, square to its run.
    void Mould(int Id,TConstArrayView<V> Path,bool Round,FForm Form,V Over=V::UpVector)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FStep* Step=Form.begin();
        const auto Ways=Lean(Form);
        const int Corners=Path.Num(),Runs=Round?Corners:Corners-1;
        auto Air=[&](int Run)
        {
            const V Way=(Path[(Run+1)%Corners]-Path[Run%Corners]).GetSafeNormal2D();
            return V(Way.Y,-Way.X,0.);
        };
        auto Spot=[&](int Corner,double Out,double Up)
        {
            const bool Cut=!Round && (Corner==0 || Corner==Runs);
            const V A=Air(Cut && Corner?Corner-1:Corner),B=Cut?A:Air(Corner+Corners-1);
            return Kit.At(Path[Corner%Corners]+(A+B)*(Out/(1.+(A|B)))+Over*Up);
        };
        for(int J=0;J<Runs;++J)
        {
            const V Face=Air(J);
            for(int I=0;I<Ways.Num();++I)
            {
                const int K=Mesh.P.Num();
                const V Way=Kit.Heading.RotateVector(Face*Ways[I].X+Over*Ways[I].Y);
                for(int End:{J,J+1})Mesh.Vertex(Spot(End,Step[I].Out,Step[I].Up),Way,Step[I].Tone);
                if(!I || Step[I].Meets(Step[I-1]))continue;
                Lay(Mesh,K-2,K-1,K+1);
                Lay(Mesh,K-2,K+1,K);
            }
        }
        if(Round)return;
        for(int End:{0,Runs})
        {
            const V Way=(Path[End?End:1]-Path[End?End-1:0]).GetSafeNormal()*(End?1.:-1.);
            Close(Mesh,Form,[&](double Out,double Up){return Spot(End,Out,Up);},Kit.Heading.RotateVector(Way));
        }
    }
    // The same on one wall, between two places along it.
    void Course(int Id,const FBay& F,double From,double To,FForm Form)
    {
        const V Ends[]={F.At(V(0.,FMath::Min(From,To),0.)),F.At(V(0.,FMath::Max(From,To),0.))};
        Mould(Id,Ends,false,Form);
    }
    // All the way round an upright octagon, sized to the flats like Eight.
    void Belt(int Id,V Heart,double Reach,FForm Form)
    {
        V Path[8];
        for(int J=0;J<8;++J)Path[J]=Heart+Compass((J+.5)*Eighth)*(Reach*1.0823922);
        Mould(Id,Path,true,Form);
    }
    // All the way round a box. Heights count from the ground.
    void Cornice(int Id,V Lo,V Hi,FForm Form)
    {
        const V A=Lo.ComponentMin(Hi),B=Lo.ComponentMax(Hi);
        const V Path[]={V(B.X,A.Y,0.),V(B.X,B.Y,0.),V(A.X,B.Y,0.),V(A.X,A.Y,0.)};
        Mould(Id,Path,true,Form);
    }
    // Around an outside corner of the walls, with the arris taken off. Ox and Oy point outward.
    void Elbow(int Id,V Foot,double Ox,double Oy,FForm Form)
    {
        const V Along(-Ox,0.,0.),Aside(0.,-Oy,0.);
        V Path[]={Foot+Aside*37.,Foot+Aside*5.,Foot+Along*5.,Foot+Along*44.};
        if(Ox*Oy<0.)
        {
            Swap(Path[0],Path[3]);
            Swap(Path[1],Path[2]);
        }
        Mould(Id,Path,false,Form);
    }
    // Around a box with rounded corners, in any pose. Reach is half its size along X and Y of the pose,
    // and Round is the radius of a corner, which is drawn from Each points. It is lit like Spin.
    void Hoop(int Id,V Heart,FQuat Pose,FVector2D Reach,double Round,FForm Form,int Each=4)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FStep* Step=Form.begin();
        const auto Ways=Lean(Form);
        const V Base=Kit.At(Heart);
        const FQuat R=Kit.Turn(Pose);
        const V Up=R.GetAxisZ();
        const int Around=Each*4;
        int Below=INDEX_NONE;
        for(int J=0;J<Ways.Num();++J)
        {
            const int First=Mesh.P.Num();
            for(int K=0;K<Around;++K)
            {
                const int Corner=K/Each;
                const V D=Compass((Corner+double(K%Each)/(Each-1))*Pi*.5);
                const V Seat((Corner==1 || Corner==2?-1.:1.)*(Reach.X-Round),(Corner>1?-1.:1.)*(Reach.Y-Round),0.);
                Mesh.Vertex(Base+R.RotateVector(Seat+D*(Round+Step[J].Out))+Up*Step[J].Up,R.RotateVector(D)*Ways[J].X+Up*Ways[J].Y,Step[J].Tone);
            }
            if(J && !Step[J].Meets(Step[J-1]))for(int K=0;K<Around;++K)
            {
                const int Next=(K+1)%Around;
                Mesh.Tri(Below+K,First+Next,Below+Next);
                Mesh.Tri(Below+K,First+K,First+Next);
            }
            Below=First;
        }
    }
    // One soft skin over a grid of points, lit as a whole. It looks along column x row: columns run
    // anticlockwise round a body and rows climb it. A row drawn together into a point takes one corner.
    template<class FShape,class FTone>
    void Skin(int Id,int Rows,int Cols,bool Round,FShape&& Shape,FTone&& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Around=Round?Cols:Cols+1,First=Mesh.P.Num(),Start=Mesh.I.Num();
        TArray<FIntPoint,TInlineAllocator<32>> Lines;    // the first corner of a row, and its stride
        for(int J=0;J<=Rows;++J)
        {
            const V Heart=Shape(J,0);
            const bool Drawn=Heart.Equals(Shape(J,Around/2),.001) && Heart.Equals(Shape(J,Around-1),.001);
            Lines.Emplace(Mesh.P.Num(),Drawn?0:1);
            for(int I=0;I<(Drawn?1:Around);++I)Mesh.Vertex(Kit.At(Shape(J,I)),V::ZeroVector,Tone(J,I));
        }
        auto Corner=[&](int J,int I){return Lines[J].X+Lines[J].Y*(I%Around);};
        auto Cell=[&](int A,int B,int D){if(A!=B && B!=D && D!=A)Mesh.Tri(A,B,D);};
        for(int J=0;J<Rows;++J)for(int I=0;I<Cols;++I)
        {
            const int A=Corner(J,I),B=Corner(J,I+1),D=Corner(J+1,I+1),E=Corner(J+1,I);
            Cell(A,D,B);
            Cell(A,E,D);
        }
        // A corner leans with the faces around it, and the broad ones count for most.
        for(int T=Start;T<Mesh.I.Num();T+=3)
        {
            const int A=Mesh.I[T],B=Mesh.I[T+1],D=Mesh.I[T+2];
            const V Way=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
            for(int K:{A,B,D})Mesh.N[K]+=Way;
        }
        for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=Mesh.N[K].GetSafeNormal(1.e-12,V::UpVector);
    }
    // A sheet of relief, including those on mirrored faces. Reverse
    // the columns where necessary, keeping the light and the winding
    // of the whole sheet together.
    template<class FShape,class FTone>
    void Relief(int Id,int Rows,int Cols,V Toward,FShape&& Shape,FTone&& Tone)
    {
        if(!Ornate)return;
        const int J=Rows/2,I=Cols/2;
        const V Middle=Shape(J,I);
        const bool Flip=(((Shape(J,I+1)-Middle)^(Shape(J+1,I)-Middle))|Toward)<0.;
        Skin(Id,Rows,Cols,false,[&](int Y,int X){return Shape(Y,Flip?Cols-X:X);},
            [&](int Y,int X){return Tone(Y,Flip?Cols-X:X);});
    }
    // A soft tube through a line of points. Girth is its radius at each of them.
    void Tube(int Id,TConstArrayView<V> Path,TConstArrayView<double> Girth,const Paint& Tone,int Sides)
    {
        if(!Ornate)return;
        const int Last=Path.Num()-1;
        TArray<V,TInlineAllocator<16>> Right,Over;
        V Aside=V::ZeroVector;
        for(int J=0;J<=Last;++J)
        {
            const V Way=(Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
            if(!J)Aside=(FMath::Abs(Way.Z)<.9?V::UpVector:V::ForwardVector)^Way;
            Aside=(Aside-Way*(Aside|Way)).GetSafeNormal();
            Right.Add(Aside);
            Over.Add(Way^Aside);
        }
        Skin(Id,Last,Sides,true,[&](int J,int I)
        {
            const double A=I*2.*Pi/Sides;
            return Path[J]+(Right[J]*cos(A)+Over[J]*sin(A))*Girth[J];
        },[&](int,int){return Tone;});
    }
    // A squared timber or stone. Its four long arrises are planed off, so that each catches the light. A
    // piece that hides those can name the Axis of the ones it shows instead: 0 to 2 for X to Z.
    void Hewn(int Id,V Mid,V Half,const Paint& Tone,FQuat R=FQuat::Identity,double Cut=2.2,int Axis=INDEX_NONE)
    {
        if(!Ornate)return;
        // Eight corners, anticlockwise as seen from the far end, and across which axis each is drawn in.
        static constexpr double Ring[][4]={{1,-1,0,1},{1,1,0,1},{1,1,1,0},{-1,1,1,0},{-1,1,0,1},{-1,-1,0,1},{-1,-1,1,0},{1,-1,1,0}};
        auto& Mesh=Kit.Art(Id);
        const int Longest=Half.X>=Half.Y && Half.X>=Half.Z?0:Half.Y>=Half.Z?1:2;
        const int L=Axis==INDEX_NONE?Longest:Axis,M=(L+1)%3,N=(L+2)%3;
        const double Arris=FMath::Min3(Cut,.5*Half[M],.5*Half[N]);
        const FQuat Pose=Kit.Turn(R);
        auto Spot=[&](int K,double Far)
        {
            const double* Lie=Ring[K%8];
            V P=V::ZeroVector;
            P[L]=Far*Half[L];
            P[M]=Lie[0]*(Half[M]-Lie[2]*Arris);
            P[N]=Lie[1]*(Half[N]-Lie[3]*Arris);
            return Kit.At(Mid)+Pose.RotateVector(P);
        };
        auto Long=[&](int K,const Paint& Each){Mesh.Quad(Spot(K,-1.),Spot(K+1,-1.),Spot(K+1,1.),Spot(K,1.),Each);};
        auto End=[&](double Far)
        {
            const int K=Mesh.P.Num();
            V Way=V::ZeroVector;
            Way[L]=Far;
            for(int J=0;J<8;++J)
            {
                Mesh.Vertex(Spot(J,Far),Pose.RotateVector(Way),Tone);
                if(J>1)Lay(Mesh,K,K+J-1,K+J);
            }
        };
        // The engraver looks for the rest of a timber right next to each of its faces.
        End(-1.);
        Long(0,Tone);
        Long(2,Tone);
        End(1.);
        Long(4,Tone);
        Long(6,Tone);
        for(int K:{1,3,5,7})Long(K,Dim(Tone,1.2));
    }
    // The same on a wall, between two opposite corners like Dress.
    void Planed(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone,double Cut=2.2,int Axis=INDEX_NONE)
    {
        Hewn(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn,Cut,Axis);
    }
    // A turned brass pin between two rings, with a rolled flange at either end.
    void Pin(int Id,V From,V To,double R,int Steps=8)
    {
        const double Long=V::Distance(From,To);
        const Paint Low=Dim(Brass,.7),High=Dim(Brass,1.2);
        Spin(Id,From,FQuat::FindBetweenNormals(V::UpVector,(To-From).GetSafeNormal()),Steps,
            {{1.5*R,0,Low},{1.85*R,.25*R,Brass},{1.5*R,.55*R,High},{R,.8*R,Low},{R,.8*R,Brass},
             {R,Long-.8*R,Brass},{R,Long-.8*R,Low},{1.5*R,Long-.55*R,High},{1.85*R,Long-.25*R,Brass},{1.5*R,Long,Low}});
    }
    // A cut stone in a gilded setting, which goes Deep into whatever it sits on.
    void Boss(int Id,V Heart,FQuat Pose,double R,double Deep,const Paint& Low,const Paint& High)
    {
        Spin(Id,Heart,Pose,20,{{.95*R,-Deep,Bronze},{1.05*R,-.08*R,Bronze},{1.03*R,.12*R,Brass},
            {.91*R,.26*R,Gilt},{.8*R,.26*R,Brass},{.75*R,.18*R,Marine},{.66*R,.24*R,Teal},
            {.63*R,.35*R,Gilt},{.56*R,.33*R,Bronze},{.56*R,.33*R,Low},{.49*R,.49*R,High},
            {.3*R,.6*R,Mixed(High,Mint,.4)},{0.,.64*R,Pearl,1,0.}});
    }
    // Corners of cloth that share a place also share their light. Each stripe keeps corners of its own,
    // because it has its own colour and sway.
    static void Soften(Reef::FReefMesh& Mesh,int First)
    {
        TArray<V,TInlineAllocator<96>> Lit;
        for(int J=First;J<Mesh.P.Num();++J)
        {
            V Sum=V::ZeroVector;
            for(int K=First;K<Mesh.P.Num();++K)if(Mesh.P[J].Equals(Mesh.P[K],.02))Sum+=Mesh.N[K];
            Lit.Add(Sum.GetSafeNormal(1.e-12,Mesh.N[J]));
        }
        for(int J=0;J<Lit.Num();++J)Mesh.N[First+J]=Lit[J];
    }

    // Ornament.
    void Dress(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    void Bar(int Id,V Low,V High,double R,const Paint& Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,Low,High,R,Tone,Sides);
    }
    // A flat pane fading from edge AB to edge DE. It shows along (B-A)^(D-A).
    void Pane(int Id,V A,V B,V D,V E,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Q[]={Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E)};
        const V Normal=((Q[1]-Q[0])^(Q[2]-Q[0])).GetSafeNormal();
        const int K=Mesh.P.Num();
        for(int J=0;J<4;++J)Mesh.Vertex(Q[J],Normal,J<2?Low:High);
        Mesh.Tri(K,K+2,K+1);
        Mesh.Tri(K,K+3,K+2);
    }
    // The same, turned toward Out, so mirrored halves can share one recipe.
    void Sheet(int Id,V A,V B,V D,V E,V Out,const Paint& Low,const Paint& High)
    {
        if((((B-A)^(D-A))|Out)<0.)
        {
            Swap(A,B);
            Swap(D,E);
        }
        Pane(Id,A,B,D,E,Low,High);
    }
    void Shard(int Id,V P0,V P1,V P2,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
        const int K=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,Low);
        Mesh.Vertex(P1,Normal,Low);
        Mesh.Vertex(P2,Normal,High);
        Mesh.Tri(K,K+2,K+1);
    }
    // The same, turned toward Out like Sheet.
    void Chip(int Id,V P0,V P1,V P2,V Out,const Paint& Low,const Paint& High)
    {
        if((((P1-P0)^(P2-P0))|Out)<0.)Swap(P0,P1);
        Shard(Id,P0,P1,P2,Low,High);
    }
    void Flag(int Id,double X0,double X1,double Y0,double Y1,double Z,const Paint& Tone)
    {
        Sheet(Id,V(X0,Y0,Z),V(X1,Y0,Z),V(X1,Y1,Z),V(X0,Y1,Z),V::UpVector,Tone,Tone);
    }
    // Every other tile of a floor, so distances read from the air.
    void Checker(int Id,double X0,double X1,double Y0,double Y1,double Z,int Across,int Along,const Paint& Tone)
    {
        for(int J=0;J<Across;++J)
            for(int K=J%2;K<Along;K+=2)
                Flag(Id,FMath::Lerp(X0,X1,double(J)/Across),FMath::Lerp(X0,X1,(J+1.)/Across),
                    FMath::Lerp(Y0,Y1,double(K)/Along),FMath::Lerp(Y0,Y1,(K+1.)/Along),Z+.6,Tone);
    }
    // A turned surface with one paint at each rim, so glass can fade.
    void Turned(int Id,V Heart,FQuat Pose,double Lo,double Hi,double R0,double R1,const Paint& Low,const Paint& High,
        int Steps,double From=0.,double To=2.*Pi)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Heart);
        const FQuat R=Kit.Turn(Pose);
        const V Up=R.GetAxisZ();
        const int K=Mesh.P.Num();
        for(int J=0;J<=Steps;++J)
        {
            const V D=R.RotateVector(Compass(FMath::Lerp(From,To,double(J)/Steps)));
            const V Normal=(D*(Hi-Lo)+Up*(R0-R1)).GetSafeNormal();
            Mesh.Vertex(Base+D*R0+Up*Lo,Normal,Low);
            Mesh.Vertex(Base+D*R1+Up*Hi,Normal,High);
            if(!J)continue;
            const int B=K+(J-1)*2;
            if(R0>0.)Mesh.Tri(B,B+3,B+2);
            if(R1>0.)Mesh.Tri(B,B+1,B+3);
        }
    }

    // A brass claw, like those that hold the stone of a finger ring. It is a soft petal along a radius of
    // Pose, with a point at its tail and another on the glass. Each of its four places gives the radius, the
    // height of whatever lies under it, and how far the petal stands up from that.
    void Claw(int Id,V Heart,FQuat Pose,double Angle,double Half,const double (&Line)[4][3])
    {
        const V Out=Pose.RotateVector(Compass(Angle)),Up=Pose.GetAxisZ(),Across=Up^Out;
        Skin(Id,3,2,false,[&](int J,int I)
        {
            const double* At=Line[J];
            const bool Crest=J%3==0 || I==1;
            return Heart+Out*At[0]+Across*(Crest?0.:(I-1)*Half)+Up*(At[1]+(Crest?At[2]:0.));
        },[&](int,int I){return Dim(Brass,I==1?1.3:.65);});
    }
    // The setting of a lens. The ring is square in section, but on both faces its inner edge falls into a
    // dark groove, and out of that rises a brass bead that laps the glass. Over and Under are how far the
    // glass stands from the middle of the ring where the beads touch it. Claws hold both of them down.
    void Mount(int Id,V Heart,FQuat Pose,double Inner,double Outer,double Half,double Over,double Under,const Paint& Tone,int Steps,int Claws)
    {
        const double Wide=Outer-Inner,Arris=FMath::Min3(.2*Wide,.3*Half,3.5),Lap=2.+.3*Wide;
        const double Top=Over+.75*(Half-Over),Foot=Under+.75*(Half-Under);
        const Paint Low=Dim(Brass,.55),High=Dim(Brass,1.3),Bright=Dim(Tone,1.25),Groove=Dim(Tone,.5);
        Spin(Id,Heart,Pose,Steps,{{Inner-Lap,.5-Under,Low},{Inner-.4*Lap,-Foot,High},{Inner,1.6-Foot,Low},
            {Inner,1.6-Foot,Groove},{Inner+Arris,-Half,Tone},{Outer-Arris,-Half,Tone},{Outer-Arris,-Half,Bright},{Outer,Arris-Half,Bright},
            {Outer,Arris-Half,Tone},{Outer,Half-Arris,Tone},{Outer,Half-Arris,Bright},{Outer-Arris,Half,Bright},
            {Outer-Arris,Half,Tone},{Inner+Arris,Half,Tone},{Inner,Top-1.6,Groove},
            {Inner,Top-1.6,Low},{Inner-.4*Lap,Top,High},{Inner-Lap,Over-.5,Low}},0.,2.*Pi,true);
        for(int K=0;K<2*Claws;++K)
        {
            const bool Behind=K%2==1;
            const double Bead=Behind?Foot:Top,Seat=Behind?Under:Over,Stout=1.2+.12*Wide;
            Claw(Id,Heart,Behind?Pose*FQuat(V::ForwardVector,Pi):Pose,(K/2+.5)*2.*Pi/Claws,1.2+.16*Wide,
                {{Outer-.22*Wide,Half,.1},{Inner+.3*Wide,Half-.2,Stout},{Inner-.45*Lap,Bead-.6,Stout+.2},{Inner-1.5*Lap,Seat+.32*Lap,.1}});
        }
    }
    // A lens blank, round on both faces. Its rim is ground flat, with a polished bevel to either side where
    // the light comes out. The middle of a face is as round with fewer corners. Steps go by fours.
    void Blank(int Id,V Heart,FQuat Pose,double R,double Half,const Paint& Rim,const Paint& Core,int Steps)
    {
        const double Bevel=.04*R,Near=.32*Half-.5*Bevel,Far=Near+Bevel;
        const Paint Pale=Mixed(Rim,GlassPale,.75),Frost=Mixed(Rim,GlassPale,.35),Mid=Mixed(Rim,Core,.5);
        Spin(Id,Heart,Pose,Steps,{{0,-Half,Core,4,Pi},{.62*R,-.74*Half,Mid,2},{R-Bevel,-Far,Rim},{R-Bevel,-Far,Pale},{R,-Near,Pale},{R,-Near,Frost},
            {R,Near,Frost},{R,Near,Pale},{R-Bevel,Far,Pale},{R-Bevel,Far,Rim},{.62*R,.74*Half,Mid,2},{0,Half,Core,4,0.}});
    }
    // Crisp frustum with flat facets. Radii reach the corners and R0 is never 0.
    void Cut(int Id,V Heart,FQuat Pose,int Sides,double Lo,double Hi,double R0,double R1,
        const Paint& Low,const Paint& High,double Phase=0.)
    {
        if(!Ornate)return;
        const V Up=Pose.GetAxisZ();
        for(int J=0;J<Sides;++J)
        {
            const V D0=Pose.RotateVector(Compass(Phase+J*2.*Pi/Sides)),D1=Pose.RotateVector(Compass(Phase+(J+1)*2.*Pi/Sides));
            const V A=Heart+D0*R0+Up*Lo,B=Heart+D1*R0+Up*Lo;
            if(R1>0.)Pane(Id,A,B,Heart+D1*R1+Up*Hi,Heart+D0*R1+Up*Hi,Low,High);
            else Shard(Id,A,B,Heart+Up*Hi,Low,High);
        }
    }
    // The same on an upright octagon, sized to the flats like Eight.
    void Octagon(int Id,V Heart,double Lo,double Hi,double A0,double A1,const Paint& Low,const Paint& High)
    {
        constexpr double Corner=1.0823922;
        if(Hi>Lo)Cut(Id,Heart,FQuat::Identity,8,Lo,Hi,A0*Corner,A1*Corner,Low,High,Eighth*.5);
        else Turned(Id,Heart,FQuat::Identity,Lo,Hi,A0*Corner,A1*Corner,Low,High,8,Eighth*.5,Eighth*8.5);
    }
    // Cut glass with flat facets from tier to tier. Every upright arris is ground off as wide as Ground
    // says, and the light comes out there. Tiers give the reach of a corner, a height and a paint, and
    // the last may end in a point. The same tier twice is where the paint may break.
    void Facet(int Id,V Heart,FQuat Pose,int Sides,double Ground,FForm Tiers,double Phase=0.)
    {
        if(!Ornate)return;
        const FStep* Tier=Tiers.begin();
        const int Count=int(Tiers.size());
        const V Up=Pose.GetAxisZ();
        // Each side stops short of both its corners.
        auto Spot=[&](int J,bool Late,int T)
        {
            const double R=Tier[T].Out,Share=FMath::Min(.45,.25*Ground/FMath::Max(1.,R*sin(Pi/Sides)));
            const V A=Pose.RotateVector(Compass(Phase+J*2.*Pi/Sides)),B=Pose.RotateVector(Compass(Phase+(J+1)*2.*Pi/Sides));
            return Heart+FMath::Lerp(A,B,Late?1.-Share:Share)*R+Up*Tier[T].Up;
        };
        for(int T=0;T+1<Count;++T)
        {
            if(Tier[T].Meets(Tier[T+1]))continue;
            const Paint &Low=Tier[T].Tone,&High=Tier[T+1].Tone;
            const Paint Foot=Mixed(Low,GlassPale,.7),Head=Mixed(High,GlassPale,.7);
            const V Tip=Heart+Up*Tier[T+1].Up;
            for(int J=0;J<Sides;++J)
            {
                const V A=Spot(J,false,T),B=Spot(J,true,T),D=Spot(J+1,false,T);
                if(Tier[T+1].Out>0.)
                {
                    Pane(Id,A,B,Spot(J,true,T+1),Spot(J,false,T+1),Low,High);
                    Pane(Id,B,D,Spot(J+1,false,T+1),Spot(J,true,T+1),Foot,Head);
                }
                else
                {
                    Shard(Id,A,B,Tip,Low,High);
                    Shard(Id,B,D,Tip,Foot,Head);
                }
            }
        }
    }
    // One cut crystal: a narrow root, a broad shoulder and a long tip. The big ones have ground arrises.
    void Crystal(int Id,V Foot,V Aim,double R,double Long,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Aim.GetSafeNormal());
        const Paint Mid=Mixed(Low,High,.5);
        if(R>=14.)
        {
            Facet(Id,Foot,Pose,6,.18*R,{{R*.78,0,Low},{R,Long*.34,Mid},{0,Long,High}});
            return;
        }
        Cut(Id,Foot,Pose,6,0.,Long*.34,R*.78,R,Low,Mid);
        Cut(Id,Foot,Pose,6,Long*.34,Long,R,0.,Mid,High);
    }
    // A crystal on a post, held in a turned brass cup. The cup stands on a rolled foot, which goes into
    // whatever is below it, and its lip closes about the stone.
    void Finial(int Id,V Foot,double Long)
    {
        Spin(Id,Foot,FQuat::Identity,24,{{16.6,-4,Dim(Brass,.6),2},{18.1,-2.1,Dim(Brass,.9)},{18.5,.1,Brass},{17.4,2.1,Dim(Brass,1.25)},{15.2,3.2,Brass,2},{13.3,4.3,Dim(Brass,.6),2},
            {13.7,6.4,Brass,2},{14.7,8.2,Dim(Brass,1.1)},{14.1,9.6,Dim(Brass,1.25)},{11,9.4,Dim(Brass,.65),2}});
        Crystal(Id,Foot,V::UpVector,15.,Long,Glass(.3),GlassPale);
    }
    // The moulded head of a stone newel between two corners like Mass. Its crystal ends 52 cm above. The
    // underside begins behind the planed arrises of the shaft.
    void Newel(int Id,V Lo,V Hi)
    {
        const double Z=FMath::Max(Lo.Z,Hi.Z),Half=.5*FMath::Min(FMath::Abs(Hi.X-Lo.X),FMath::Abs(Hi.Y-Lo.Y));
        Cornice(Id,Lo,Hi,{{-3,Z-10.,Dim(Carved,.7)},{1,Z-9.,Dim(Carved,.8)},{2,Z-6.6,Dim(Carved,.9)},{4.6,Z-4.6,Carved},{4.6,Z-4.6,Carved},{5.2,Z-3.,Carved},
            {5.2,Z+1.6,Carved},{5.2,Z+1.6,Carved},{3.6,Z+3.6,Carved},{3.6,Z+3.6,Carved},{-Half,Z+4.4,Carved}});
        Finial(Id,V((Lo.X+Hi.X)*.5,(Lo.Y+Hi.Y)*.5,Z+7.),45.);
    }
    // A stepped lens. Each ring climbs toward the pale eye, then drops back. They are all lit like slices
    // of one smooth dome, so the light runs on from ring to ring and only the steps between them are sharp.
    // A step leans back a little and shines at its crest, where the glass is ground. The eye is a dome of
    // its own, so small that half the corners make it just as round. Steps have to be even.
    void Fresnel(int Id,V Heart,FQuat Pose,double R,double Proud,int Rings,int Steps)
    {
        if(!Ornate)return;
        const double Eye=.34*R,Slant=.02*R,Rim=FMath::Min(Eighth,FMath::Atan(4.2*Proud/R))/R;
        for(int K=0;K<Rings;++K)
        {
            const double T0=double(K)/Rings,T1=(K+1.)/Rings,Top=Proud*(.45+.35*T1);
            const double Far=R*(1.-.66*T0),Near=R*(1.-.66*T1),Crest=Near+Slant;
            const Paint Low=Glass(.1+.45*T0),High=Glass(.45+.45*T0);
            Spin(Id,Heart,Pose,Steps,{{Far,0,Low,1,Rim*Far},{Crest,Top,High,1,Rim*Crest},{Crest,Top,GlassPale},{Near,0,Low,K+1<Rings?1:2}});
        }
        Spin(Id,Heart,Pose,Steps/2,{{Eye,0,Glass(.5)},{.76*Eye,.46*Proud,GlassLit},{.42*Eye,.84*Proud,Mixed(GlassLit,GlassPale,.7)},
            {0,Proud,GlassPale,1,0.}});
    }

    // A lens in a carved frame with a gilded roll, set into a wall.
    void Roundel(int Id,const FBay& F,V Heart,double R)
    {
        if(!Ornate)return;
        const FQuat Pose=F.Turn*Outward();
        const int Steps=R>45.?28:R>30.?24:22;
        Spin(Id,F.At(Heart),Pose,Steps,{{R+14.,-1,Dim(Carved,.8)},{R+10.8,10.2,Carved},{R+4.4,8.2,Dim(Carved,.7)},
            {R+4.4,8.2,Dim(Brass,.65)},{R+2.6,12.,Dim(Brass,1.25)},{R+.4,9.6,Brass},{R-1.,2.4,Dim(Brass,.6)}});
        Fresnel(Id,F.At(Heart+V(2,0,0)),Pose,R,13.,2,Steps);
    }
    // A carved rib between two points of a bay, half round and broader at its far end.
    void Rib(int Id,const FBay& F,V P0,V P1,double W0,double W1,double Proud,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Along=(P1-P0).GetSafeNormal(),Aside(0.,-Along.Z,Along.Y);
        for(int J=0;J<=4;++J)
        {
            const int K=Mesh.P.Num();
            const double Across=cos(J*Pi*.25),Rise=sin(J*Pi*.25);
            const V Way=(Aside*(Across*Proud)+V(Rise*(W0+W1)*.5,0.,0.)).GetSafeNormal();
            for(int End:{0,1})
                Mesh.Vertex(Kit.At(F.At((End?P1:P0)+Aside*(Across*(End?W1:W0))+V(Proud*Rise,0.,0.))),
                    Kit.Heading.RotateVector(F.Turn.RotateVector(Way)),Dim(Tone,.78+.26*Rise));
            if(!J)continue;
            Lay(Mesh,K-2,K-1,K+1);
            Lay(Mesh,K-2,K+1,K);
        }
    }
    // The signature of the works. Folded glass blades open from a low pivot,
    // dark at the heart and pale under a scalloped white rim. Angle zero lies
    // along the wall. Back is how far the rim runs behind the pivot plane, and
    // Fine is how many corners the hub has for each radian.
    void Fan(int Id,const FBay& F,V Heart,double Wide,double Tall,double From,double To,int Blades,double Back=2.,double Fine=4.6,bool Inlaid=false)
    {
        if(!Ornate)return;
        constexpr double Reach[]={.15,.5,.9},Ridge[]={4.,13.,7.};
        const int Cuts=Inlaid?12:4;
        const double Step=(To-From)/Blades,Size=FMath::Max(Wide,Tall),Nose=FMath::Min(.04,3.4/Size);
        const V Out=F.Turn.GetAxisX();
        auto& Mesh=Kit.Art(Id);
        auto Spot=[&](double A,double T,double Proud){return F.At(Heart+V(Proud,Wide*T*cos(A),Tall*T*sin(A)));};
        for(int K=0;K<Blades;++K)
        {
            const double A0=From+K*Step,A1=A0+Step,Mid=A0+Step*.5;
            if(Inlaid)
            {
                // Swept, folded panes with a bright arris. The panes
                // alternate in hue, like polished and satin glass.
                static constexpr double Arc[]={1.,.94,.76,.56,.516,.5,.484,.44,.24,.06,0.};
                Skin(Id,8,10,false,[&](int J,int I)
                {
                    const double T=J/8.,U=Arc[I],Rise=3.2+9.2*sin(T*Pi*.89);
                    const double Full=1.-FMath::Abs(2.*U-1.);
                    return Spot(A0+U*Step,.145+.75*T,1.2+Rise*Full*(1.24-.24*Full));
                },[&](int J,int I)
                {
                    const double T=J/8.,ShadeBy=.07*sin(K*1.9+T*3.)+.13*(Arc[I]-.5);
                    const Paint Dye=Glass(.06+.8*T+ShadeBy);
                    if(I==5)return Mixed(Dye,Pearl,.62);
                    if(J==7)return Mixed(Dye,Mint,.38);
                    if(J==1 || J==8)return Mixed(Dye,Teal,.34);
                    return Mixed(Dye,Azure,K%2?.045:.18);
                });
                // A little gold-edged scallop follows every lobe of
                // the white shell. Its ends sink into the carving.
                Skin(Id,5,10,false,[&](int J,int I)
                {
                    static constexpr double Height[]={10.2,12.6,14.,14.,12.6,10.2};
                    const double U=.99-.098*I,Span=.047+.022*sin(U*Pi);
                    return Spot(A0+U*Step,.897+Span*J*.2,I%10?Height[J]:10.2);
                },[](int J,int I)
                {
                    if(J==0 || J==5)return Bronze;
                    if(J==1 || J==4)return Gilt;
                    return I==5?GlassLit:Teal;
                });
                const double R=FMath::Min(Wide,Tall)*.03;
                Spin(Id,Spot(Mid,1.003,11.),F.Turn*Outward(),12,
                    {{R,-1.,Bronze},{1.04*R,1.2,Brass},{.9*R,2.6,Gilt},{.68*R,1.8,Teal},{.48*R,4.,GlassLit},{0.,4.8,Mint,1,0.}});
            }
            else for(int J=0;J<2;++J)
            {
                const double T0=Reach[J],T1=Reach[J+1],B0=1.5/(Size*T0),B1=1.5/(Size*T1);
                const Paint Low=Glass(T0),High=Glass(T1);
                Pane(Id,Spot(Mid-B0,T0,Ridge[J]),Spot(A0,T0,1.),Spot(A0,T1,1.),Spot(Mid-B1,T1,Ridge[J+1]),Low,High);
                Pane(Id,Spot(A1,T0,1.),Spot(Mid+B0,T0,Ridge[J]),Spot(Mid+B1,T1,Ridge[J+1]),Spot(A1,T1,1.),Low,High);
                // The fold is ground off and draws a bright line down the blade.
                Pane(Id,Spot(Mid+B0,T0,Ridge[J]),Spot(Mid-B0,T0,Ridge[J]),Spot(Mid-B1,T1,Ridge[J+1]),Spot(Mid+B1,T1,Ridge[J+1]),
                    Mixed(Low,GlassPale,.55),Mixed(High,GlassPale,.8));
            }
            // The rim is carved in one sweep from cusp to cusp. Five lines run along it: the foot and the
            // head of its inner edge, the start of a rolled nose, the end of it and the back.
            auto Line=[&](double U,int L)
            {
                const double A=A0+Step*U,R=1.+.055*sin(Pi*U);
                return L<2?Spot(A,.88,L?11.:0.):L==2?Spot(A,R-Nose,11.):Spot(A,R,L==3?8.:-Back);
            };
            for(int L=0;L<4;++L)
            {
                // How much the first and the second line of a strip look out from the wall.
                static constexpr double Face[][2]={{0,0},{1,1},{.9,.43},{0,0}};
                const Paint Tone=L==0?Shade:L==2?Dim(Carved,1.06):Carved;
                for(int J=0;J<=Cuts;++J)
                {
                    const double U=double(J)/Cuts;
                    const V Away=((Line(U+.01,L?4:0)-Line(U-.01,L?4:0))^Out).GetSafeNormal()*(L?1.:-1.);
                    const int M=Mesh.P.Num();
                    for(int E:{0,1})
                        Mesh.Vertex(Kit.At(Line(U,L+E)),Kit.Heading.RotateVector((Out*Face[L][E]+Away*FMath::Sqrt(1.-FMath::Square(Face[L][E]))).GetSafeNormal()),Tone);
                    if(!J)continue;
                    Lay(Mesh,M-2,M-1,M+1);
                    Lay(Mesh,M-2,M+1,M);
                }
            }
            // Both cut ends of the whole rim.
            for(int End:{0,1})
            {
                if(K!=(End?Blades-1:0))continue;
                const V Way=(Line(End,1)-Line(End?.98:.02,1)).GetSafeNormal();
                Sheet(Id,Line(End,0),Line(End,1),Line(End,2),Line(End,3),Way,Carved,Carved);
                Chip(Id,Line(End,0),Line(End,3),Line(End,4),Way,Carved,Carved);
            }
        }
        for(int K=0;K<=Blades;++K)
        {
            const double A=From+K*Step;
            const V Reached(0.,Wide*cos(A),Tall*sin(A)),Root=Heart-V(Back,0.,0.);
            Rib(Id,F,Root+Reached*.13,Root+Reached*.97,2.2,5.4,10.+Back,Carved);
        }
        // A turned hub: a rolled rim, a groove and a dome with a lit eye.
        const double Hub=.18*Size;
        if(Inlaid)
        {
            Spin(Id,F.At(Heart),F.Turn*Outward(),24,
                {{Hub,-Back,Bronze},{Hub,6.8,Brass},{.97*Hub,11.,Gilt},{.93*Hub,12.4,Brass},
                {.9*Hub,11.,Bronze},{.87*Hub,10.4,Marine},{.78*Hub,10.4,Teal},{.75*Hub,12.,Bronze},
                {.71*Hub,14.6,Gilt},{.65*Hub,15.,Brass},{.61*Hub,13.,Bronze},{.61*Hub,13.,Ember},
                {.48*Hub,16.,Amber},{.27*Hub,19.,Mixed(Amber,Pearl,.28)},{0.,20.,Mixed(Amber,Pearl,.65),1,0.}},From-.05,To+.05,false,true);
            return;
        }
        Spin(Id,F.At(Heart),F.Turn*Outward(),FMath::Max(6,FMath::RoundToInt32((To-From)*Fine)),
            {{Hub,-Back,Dim(Brass,.7)},{Hub,7,Brass},{.95*Hub,11.5,Dim(Brass,1.2)},{.84*Hub,13,Brass},{.76*Hub,11,Dim(Brass,.6)},{.66*Hub,12.5,Brass},{.55*Hub,15,Dim(Brass,1.2)},
             {.55*Hub,15,Dim(Amber,.85)},{.32*Hub,18.2,Amber},{0,19.4,Dim(Amber,1.15)}},From-.05,To+.05);
    }
    // Folded glass between two heights. Each fold is a pair of facets, and its ridge is ground off.
    void Pleats(int Id,const FBay& F,double Half,double Lo,double Hi,int Folds,const Paint& Low,const Paint& High)
    {
        const double Step=Half*2./Folds;
        const Paint Foot=Mixed(Low,GlassPale,.6),Head=Mixed(High,GlassPale,.7);
        auto Fold=[&](double X0,double Y0,double X1,double Y1,const Paint& From,const Paint& To)
        {
            Pane(Id,F.At(V(X0,Y0,Lo)),F.At(V(X1,Y1,Lo)),F.At(V(X1,Y1,Hi)),F.At(V(X0,Y0,Hi)),From,To);
        };
        for(int K=0;K<Folds;++K)
        {
            const double Y0=K*Step-Half,Mid=Y0+Step*.5;
            Fold(1,Y0,10,Mid-1.3,Low,High);
            Fold(10,Mid-1.3,10,Mid+1.3,Foot,Head);
            Fold(10,Mid+1.3,1,Y0+Step,Low,High);
        }
    }
    // A cut stone on a wall. It stands on an upright girdle, pale because the light comes out there, and
    // its flat facets meet in a point.
    void Stud(int Id,const FBay& F,V Heart,double Wide,double Tall,double Proud,int Sides,double Phase,
        const Paint& Low,const Paint& High)
    {
        const double Girdle=.3*Proud;
        const Paint Edge=Mixed(High,GlassPale,.65);
        auto Rim=[&](int J,double Rise)
        {
            const double A=Phase+J*2.*Pi/Sides;
            return F.At(Heart+V(Rise,Wide*cos(A),Tall*sin(A)));
        };
        for(int J=0;J<Sides;++J)
        {
            Pane(Id,Rim(J,-1.5),Rim(J+1,-1.5),Rim(J+1,Girdle),Rim(J,Girdle),Dim(Edge,.7),Edge);
            Shard(Id,Rim(J,Girdle),Rim(J+1,Girdle),F.At(Heart+V(Proud,0.,0.)),Low,High);
        }
    }
    // A cut stone on a small carved plate.
    void Plaque(int Id,const FBay& F,double Z)
    {
        Planed(Id,F,V(-1,-11.5,Z-19.),V(4.6,11.5,Z+19.),Carved,1.8);
        Stud(Id,F,V(4.6,0,Z),8.4,14,5.4,4,0.,Glass(.35),Glass(.9));
    }
    // A slab of glass on a wall, ground off all round its face, so that its depth shows. Lo lies on the
    // wall and Hi in front of it.
    void Slate(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone,double Cut=2.)
    {
        const double Y0=FMath::Min(Lo.Y,Hi.Y),Y1=FMath::Max(Lo.Y,Hi.Y);
        const Paint Edge=Mixed(Tone,GlassPale,.5);
        auto Rim=[&](int K,double In,double X)
        {
            return F.At(V(X,K%4==1 || K%4==2?Y1-In:Y0+In,K%4>1?Hi.Z-In:Lo.Z+In));
        };
        for(int K=0;K<4;++K)
        {
            Pane(Id,Rim(K,0.,Lo.X),Rim(K+1,0.,Lo.X),Rim(K+1,0.,Hi.X-Cut),Rim(K,0.,Hi.X-Cut),Tone,Tone);
            Pane(Id,Rim(K,0.,Hi.X-Cut),Rim(K+1,0.,Hi.X-Cut),Rim(K+1,Cut,Hi.X),Rim(K,Cut,Hi.X),Edge,Edge);
        }
        Pane(Id,Rim(0,Cut,Hi.X),Rim(1,Cut,Hi.X),Rim(2,Cut,Hi.X),Rim(3,Cut,Hi.X),Tone,Tone);
    }
    // A moulding round an upright rectangle on a wall, mitred at its four corners. Its profile counts away
    // from the edge of that rectangle and out from the wall. Each length of it is lit like Mould.
    void Surround(int Id,const FBay& F,double Half,double Lo,double Hi,FForm Form)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FStep* Step=Form.begin();
        const auto Ways=Lean(Form);
        for(int Length=0;Length<4;++Length)
        {
            // Along the bottom, up the +Y edge, back along the top and down the -Y edge.
            const double A=(Length-1)*Pi*.5;
            const V Beside(0.,cos(A),sin(A));
            for(int J=0;J<Ways.Num();++J)
            {
                const int K=Mesh.P.Num();
                const double Out=Step[J].Out;
                const V Way=Kit.Heading.RotateVector(F.Turn.RotateVector(Beside*Ways[J].X+V(Ways[J].Y,0.,0.)));
                for(int End:{Length,Length+1})
                    Mesh.Vertex(Kit.At(F.At(V(Step[J].Up,(End%4==1 || End%4==2?1.:-1.)*(Half+Out),End%4>1?Hi+Out:Lo-Out))),Way,Step[J].Tone);
                if(!J || Step[J].Meets(Step[J-1]))continue;
                Lay(Mesh,K-2,K-1,K+1);
                Lay(Mesh,K-2,K+1,K);
            }
        }
    }
    // An upright pane in a raised brass bead. The bead is one round roll, and its inner edge meets the pane.
    void Bezel(int Id,const FBay& F,double Half,double Lo,double Hi,double Wide,double Proud,const Paint& Low,const Paint& High)
    {
        const double Seat=.35*Proud,Y=Half-Wide;
        Surround(Id,F,Half,Lo,Hi,{{0,-1,Dim(Brass,.6)},{-.1*Wide,.62*Proud,Dim(Brass,.9)},{-.36*Wide,Proud,Dim(Brass,1.3)},{-.68*Wide,.86*Proud,Brass},{-Wide,Seat,Dim(Brass,.65)}});
        Pane(Id,F.At(V(Seat,-Y,Lo+Wide)),F.At(V(Seat,Y,Lo+Wide)),F.At(V(Seat,Y,Hi-Wide)),F.At(V(Seat,-Y,Hi-Wide)),Low,High);
    }
    // A row of upright glass prisms that lightens from one end to the other.
    // A folded gold bezel beds the spandrel jewels into their own
    // stones. The last return runs just under the lip of the glass.
    void SetStone(int Id,const FBay& F,V Heart,double Wide,double Tall,double Proud,int Sides,double Phase,
        const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        const Paint Edge[]={Marine,Bronze,Brass,Gilt,Bronze};
        auto Corner=[&](int J,int Row)
        {
            static constexpr double Reach[]={1.13,1.12,1.092,1.025,.98};
            const double Full=Reach[Row],A=Phase+J*2.*Pi/Sides;
            const double Seat[]={-1.6,.4,1.8,.22*Proud,.16*Proud};
            return F.At(Heart+V(Seat[Row],Full*Wide*cos(A),Full*Tall*sin(A)));
        };
        for(int J=0;J<Sides;++J)for(int R=0;R<4;++R)
            Pane(Id,Corner(J,R),Corner(J+1,R),Corner(J+1,R+1),Corner(J,R+1),Edge[R],Edge[R+1]);
        Stud(Id,F,Heart,Wide,Tall,Proud,Sides,Phase,Low,High);
    }
    void Frieze(int Id,const FBay& F,double From,double To,double Z,int Count)
    {
        for(int K=0;K<Count;++K)
        {
            const double T=(K+.5)/Count;
            SetStone(Id,F,V(1.,FMath::Lerp(From,To,T),Z),25.,42.,12.,3,Pi*.5,Glass(T*.55),Glass(.45+T*.55));
        }
    }
    // A brass aperture over the main door. Its blades close around a flame.
    void Iris(int Id,const FBay& F,double Z)
    {
        if(!Ornate)return;
        const FQuat Pose=F.Turn*Outward();
        auto Spot=[&](double R,double A,double Proud){return F.At(V(Proud,R*cos(A),Z+R*sin(A)));};
        Spin(Id,F.At(V(0,0,Z)),Pose,56,
            {{52.,-1.,Bronze},{53.2,6.,Brass},{53.,11.8,Brass},{52.,14.6,Gilt},{50.6,15.6,Brass},
             {49.2,14.8,Bronze},{48.6,14.,Marine},{45.,14.,Teal},{44.2,15.6,Brass},{43.,16.2,Gilt},
             {41.4,15.6,Brass},{40.6,13.6,Bronze},{40.6,9.4,Marine},{40.6,-1.,Marine}});
        for(int K=0;K<8;++K)
        {
            // The bright leading edge of each blade rolls down onto
            // the next. Its lap clears the cordon behind the aperture.
            const double A=K*Eighth;
            auto Arc=[&](double T){return A+Eighth*T*(1.32-.22*T);};
            Skin(Id,10,7,false,[&](int J,int I)
            {
                const double T=J*.1,U=I/7.;
                return Spot(42.6-28.6*T,Arc(T)+U*Eighth,10.2+5.*T+2.8*(1.-U)+sin(U*Pi)*1.4);
            },[&](int J,int I)
            {
                const Paint Blue=Glass(.18+.053*J+.11*(K%2)-I*.027);
                if(!I)return Mixed(Blue,GlassPale,.55);
                if(I==7)return Mixed(Blue,Marine,.5);
                return J==7?Mixed(Blue,Mint,.25):Blue;
            });
            Skin(Id,10,1,false,[&](int J,int I)
            {
                const double T=J*.1;
                return Spot(42.6-28.6*T,Arc(T),10.2+5.*T+I*2.8);
            },[](int,int I){return I?Gilt:Bronze;});
            Spin(Id,Spot(46.8,A,13.5),Pose,10,
                {{2.7,0.,Bronze},{2.8,1.6,Brass},{2.,2.6,Gilt},{0.,2.9,Brass,1,0.}});
        }
        Spin(Id,F.At(V(0,0,Z)),Pose,28,{{17.6,12.,Bronze},{18.6,17.6,Brass},{17.4,19.6,Gilt},
            {16.,20.4,Brass},{14.4,20.,Bronze},{13.4,18.4,Marine},{13.4,18.4,Ember},{11.6,20.,Amber},
            {8.4,21.6,Amber},{4.6,22.6,Mixed(Amber,Pearl,.26)},{0.,23.,Mixed(Amber,Pearl,.52),1,0.}});
    }

    // Breeze reads the sway of each corner from UV0.X, zero at the knot.
    void Sail(int Id,V A,V B,V D,V E,const Paint& Tone,double Near,double Far)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Ribbon(Id);
        const int K=Mesh.P.Num();
        Mesh.Quad(Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E),Tone);
        for(int J=0;J<4;++J)Mesh.UV[K+J].X=J<2?Near:Far;
    }
    // Swallow-tailed cloth on a brass batten that holds it clear of the wall.
    void Banner(int Id,const FBay& F,double Top,double Half,double Drop,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Rows=5;
        constexpr double Lanes[]={-1.,-.82,0.,.82,1.};
        auto Hem=[&](int Row,double Lane)
        {
            const double T=double(Row)/Rows,Fall=Drop*T*(1.-.16*T*(1.-FMath::Abs(Lane)));
            return F.At(V(14.+3.*sin(4.4*T+1.1*Lane),Lane*Half,Top-Fall));
        };
        auto Sway=[&](double Row){return .0034*Drop*Row/Rows;};
        // The batten is a turned rod with a knob at either end, on two brackets.
        const double Reach=Half+5.;
        Spin(Id,F.At(V(14,0,Top)),F.Turn*FQuat(V::ForwardVector,-Pi*.5),8,{{0,-Reach-6.,Brass},{4.2,-Reach-3.6,Dim(Brass,1.2)},{4.4,-Reach,Brass},{2.7,-Reach+2.6,Dim(Brass,.8)},
            {2.7,Reach-2.6,Dim(Brass,.8)},{4.4,Reach,Brass},{4.2,Reach+3.6,Dim(Brass,1.2)},{0,Reach+6.,Brass}});
        for(double S:{-1.,1.})Dress(Id,F,V(-2,S*(Half+1.)-2.,Top-2.),V(13,S*(Half+1.)+2.,Top+2.),Brass);
        auto& Cloth=Kit.Ribbon(Id);
        const int First=Cloth.P.Num();
        for(int Row=0;Row<Rows;++Row)
            for(int K=0;K<4;++K)
                Sail(Id,Hem(Row,Lanes[K+1]),Hem(Row,Lanes[K]),Hem(Row+1,Lanes[K]),Hem(Row+1,Lanes[K+1]),
                    K%3?Tone:Carved,Sway(Row),Sway(Row+1.));
        Soften(Cloth,First);
        // One white prism is the mark of the works.
        Sail(Id,F.At(V(19.5,1.5,Top-Drop*.24)),F.At(V(19.5,-1.5,Top-Drop*.24)),
            F.At(V(19.5,-Half*.5,Top-Drop*.52)),F.At(V(19.5,Half*.5,Top-Drop*.52)),Carved,Sway(1.2),Sway(2.6));
    }
    // A long streamer on the trade wind.
    void Streamer(int Id,V Knot,V Wind,double Long,double Half,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Parts=6;
        auto Spot=[&](int J,double Edge)
        {
            const double T=double(J)/Parts;
            return Knot+Wind*(Long*T)+Lift(Edge*Half*(1.-.8*T)-46.*T*T+9.*T*sin(6.*T));
        };
        auto& Cloth=Kit.Ribbon(Id);
        const int First=Cloth.P.Num();
        for(int J=0;J<Parts;++J)
            Sail(Id,Spot(J,-1.),Spot(J,1.),Spot(J+1,1.),Spot(J+1,-1.),Tone,2.2*J/Parts,2.2*(J+1)/Parts);
        Soften(Cloth,First);
    }
    // A glass drop on a thread. Its three narrow faces swing in the wind.
    void Chime(int Id,V Hook,double Drop,const Paint& Tone)
    {
        const V Knot=Hook-Lift(Drop),Tip=Knot-Lift(24.),Thread(0.,.6,0.);
        Sail(Id,Hook+Thread,Hook-Thread,Knot-Thread,Knot+Thread,Brass,0.,.12);
        for(int J=0;J<3;++J)
        {
            const V D0=Compass(J*2.*Pi/3.)*5.5,D1=Compass((J+1)*2.*Pi/3.)*5.5;
            Sail(Id,Knot+D1,Knot+D0,Tip+D0*.4,Tip+D1*.4,Tone,.12,.22);
        }
    }

    // A paper lantern on its own cord, between two gilded collars, with a cut drop below. Hook is the
    // fixing point above it, and the lowest point is Cord+3.1*R below that.
    void Lantern(int Id,V Hook,double Cord,double R)
    {
        if(!Ornate)return;
        const V Heart=Hook-Lift(Cord+R*1.23);
        const FQuat Level=FQuat::Identity,Upended(V::ForwardVector,Pi);
        // A long cord leaves the slab through a turned rose. A short one begins inside the crook that
        // carries it.
        if(Cord>5.)
            Spin(Id,Hook,Upended,12,{{5.4,-.6,Dim(Brass,.6)},{5.9,1.,Brass},{4.6,2.4,Dim(Brass,1.25)},{2.2,3.3,Dim(Brass,.7),2},{1.4,4.6,Brass,2},
                {1.4,4.6,Basalt,2},{1.4,Cord+2.,Basalt,2}});
        else Spin(Id,Hook,Upended,6,{{1.4,-1.5,Basalt},{1.4,Cord+2.,Basalt}});
        // The lamp itself is the one that every lantern on the island lends its room.
        Kit.Kindle(Id,Kit.At(Heart),R,0xff8a3c);
        // The paper is stretched over two hoops, which show as soft dim lines. It glows brightest round its
        // heart, and deepens to either end.
        const Reef::C Warm=Reef::Dye(0xff8a3c,.62f),Bright=Reef::Dye(0xffb840,1.f);
        auto Lit=[&](double T,double Light=1.){return Dim(Paint(FMath::Lerp(Warm,Bright,float(T))),Light);};
        Spin(Id,Heart,Level,24,{{.48*R,-1.08*R,Lit(0.,.9),2},{.73*R,-.93*R,Lit(.3),2},{.9*R,-.7*R,Lit(.55)},{.958*R,-.42*R,Lit(.55,.86)},{R,-.04*R,Lit(.8)},
            {.94*R,.36*R,Lit(.55,.86)},{.86*R,.69*R,Lit(.5)},{.7*R,.93*R,Lit(.28),2},{.48*R,1.08*R,Lit(0.,.9),2}});
        // Either collar has a rolled rim, and inside a groove its crown closes about the cord or the drop.
        // People look up at the lower one from close by, so that is the rounder of the two.
        for(double S:{-1.,1.})
            Spin(Id,Heart,S<0.?Upended:Level,S<0.?24:16,{{.46*R,1.045*R,Dim(Brass,.55),2},{.6*R,1.045*R,Dim(Brass,.7)},{.66*R,1.085*R,Brass},{.66*R,1.135*R,Dim(Brass,1.25)},
                {.61*R,1.175*R,Brass},{.55*R,1.168*R,Dim(Brass,.6)},{.34*R,1.235*R,Dim(Brass,1.1),2},{.06*R,1.29*R,Dim(Brass,.85),4}});
        Cut(Id,Heart,Level,6,-1.42*R,-1.24*R,.17*R,.07*R,GlassLit,GlassPale);
        Cut(Id,Heart,Upended,6,1.42*R,1.86*R,.17*R,0.,GlassLit,GlassPale);
    }
    // A lantern on a gilded crook, which springs from a rosette, bows over and winds into a scroll with a
    // bud at its heart. The lantern hangs from the lowest turn of it.
    void Sconce(int Id,const FBay& F,double Z)
    {
        if(!Ornate)return;
        // How far out, how high and how thick. No knot bends it by much more than the next one does.
        constexpr double Crook[][3]={{-1,-5,3.2},{3.3,-3.8,3.1},{7.3,-.7,2.9},{11.4,3.4,2.7},{20.4,11.8,2.45},{25.6,14.2,2.35},{30,14.9,2.25},{32.5,14.2,2.2},{34.2,12.4,2.15},{34.7,10,2.05},
            {33.9,7.9,1.95},{32.2,6.6,1.85},{30.3,6.45,1.7},{28.85,7.2,1.55},{28.15,8.6,1.4},{28.3,9.7,1.3},{28.7,10.5,1.6},{29.25,11.05,1.25},{29.7,11.45,0}};
        TArray<V,TInlineAllocator<20>> Path;
        TArray<double,TInlineAllocator<20>> Girth;
        for(const auto& Knot:Crook)
        {
            Path.Add(F.At(V(Knot[0],0.,Z+Knot[1])));
            Girth.Add(Knot[2]);
        }
        Tube(Id,Path,Girth,Brass,8);
        // The rosette is closed, so the crook comes out of solid brass from wherever it is seen.
        Spin(Id,F.At(V(0,0,Z-5.)),F.Turn*Outward(),16,{{8.2,-1,Dim(Brass,.6)},{8.8,.8,Brass},{8.2,2.4,Dim(Brass,1.25)},{6.7,2.7,Dim(Brass,.65),2},{4.4,4.4,Dim(Brass,1.1),2},{0,5.3,Brass,4,0.}});
        Lantern(Id,F.At(V(33,0,Z+6.)),3.,15.);
    }

    // The dark foot of a wall, and the timber cordon under the next floor. Both line up all the way
    // round, and their profiles run on from one panel to the next.
    void Footing(int Id,const FBay& F,double From,double To)
    {
        const Paint Low=Dim(Basalt,1.15),High=Dim(Basalt,1.5);
        Course(Id,F,From,To,{{10,-30,Basalt},{10,28,Basalt},{10,28,Low},{9.2,33,Low},{6.4,36.8,High},{2.4,38.8,High},{-2,39.6,Low}});
    }
    void Cordon(int Id,const FBay& F,double From,double To,double Base=292.,double Tall=22.)
    {
        auto Z=[=](double Up){return Base+Up*Tall/22.;};
        Course(Id,F,From,To,{{-2,Z(0.),Dim(Wine,.6)},{6,Z(1.4),Dim(Wine,.7)},{6,Z(1.4),Dim(Wine,.85)},{9,Z(5.4),Wine},{8.4,Z(10.),Dim(Wine,1.2)},{5.4,Z(13.),Dim(Wine,.7)},
            {5.4,Z(13.),Dim(Wine,.85)},{9,Z(15.4),Dim(Wine,1.1)},{9,Z(15.4),Wine},{9,Z(21.),Dim(Wine,1.1)},{9,Z(21.),Dim(Wine,1.3)},{-2,Z(22.),Dim(Wine,1.1)}});
    }
    void Courses(int Id,const FBay& F,double From,double To)
    {
        Footing(Id,F,From,To);
        Cordon(Id,F,From,To);
    }
    // A pale post wrapped around an outside corner, and its timber cap. Ox and Oy point outward.
    void Quoin(int Id,V Foot,double Ox,double Oy,double Lo,double Hi)
    {
        const Paint Under=Dim(Carved,.7);
        Elbow(Id,Foot,Ox,Oy,{{-2,Lo,Under},{12,Lo,Under},{12,Lo,Carved},{12,Hi,Carved},{12,Hi,Carved},{-2,Hi,Carved}});
    }
    void Capital(int Id,V Foot,double Ox,double Oy,double Base,double Tall)
    {
        auto Z=[=](double Up){return Base+Up*Tall/26.;};
        Elbow(Id,Foot,Ox,Oy,{{-2,Z(0.),Dim(Wine,.6)},{12.4,Z(1.6),Dim(Wine,.7)},{12.4,Z(1.6),Dim(Wine,.85)},{16,Z(6.6),Wine},{15.2,Z(12.4),Dim(Wine,1.2)},{12.2,Z(16.),Dim(Wine,.7)},
            {12.2,Z(16.),Dim(Wine,.85)},{16,Z(18.4),Dim(Wine,1.1)},{16,Z(18.4),Wine},{16,Z(24.8),Dim(Wine,1.1)},{16,Z(24.8),Dim(Wine,1.3)},{-2,Z(26.),Dim(Wine,1.1)}});
    }
    void Post(int Id,V Foot,double Ox,double Oy)
    {
        const Paint Low=Dim(Basalt,1.15),High=Dim(Basalt,1.5);
        Quoin(Id,Foot,Ox,Oy,38,292);
        Elbow(Id,Foot,Ox,Oy,{{16,-30,Basalt},{16,28,Basalt},{16,28,Low},{15.2,33.4,Low},{12.4,37.6,High},{8.4,39.8,High},{-2,40.6,Low}});
        Capital(Id,Foot,Ox,Oy,290,26);
    }
    // Frame of a real opening in one 36 cm wall. It laps 1 cm into the gap, so
    // no trim ever shares a plane with the stone.
    void Casing(int Id,const FBay& F,double From,double To,double Sill,double Head)
    {
        const double Lo=FMath::Min(From,To),Hi=FMath::Max(From,To);
        Planed(Id,F,V(-44,Lo-13.,Sill-9.),V(10,Hi+13.,Sill+1.),Wine,2.6);
        Planed(Id,F,V(-41,Lo-11.,Head-1.),V(7,Hi+11.,Head+11.),Carved,2.6);
        Planed(Id,F,V(-41,Lo-11.,Sill+1.),V(7,Lo+1.,Head-1.),Carved,2.6);
        Planed(Id,F,V(-41,Hi-1.,Sill+1.),V(7,Hi+11.,Head-1.),Carved,2.6);
    }
    // Frame of a doorway. Each jamb belongs to its own wall and the head to the
    // lintel. Left is toward -Y of the bay.
    void Portal(int Left,int Right,int Head,const FBay& F,double Half,double Base,double Top)
    {
        Planed(Left,F,V(-41,-Half-13.,Base),V(13,-Half+1.,Top-1.),Carved,3.);
        Planed(Right,F,V(-41,Half-1.,Base),V(13,Half+13.,Top-1.),Carved,3.);
        Planed(Head,F,V(-41,-Half-13.,Top-1.),V(13,Half+13.,Top+13.),Carved,3.);
    }
    void Wainscot(int Id,const FBay& F,double From,double To,double Base)
    {
        Dress(Id,F,V(-2,From,Base),V(4,To,Base+68.),Flint);
        Course(Id,F,From,To,{{-2,Base+66.8,Dim(Wine,.6)},{4.4,Base+67.6,Dim(Wine,.7)},{4.4,Base+67.6,Wine},{6.4,Base+70.2,Dim(Wine,1.1)},{5.4,Base+73.4,Dim(Wine,1.3)},{-2,Base+75,Dim(Wine,1.1)}});
    }

    // White light walks up the path to the kiln. Five colours leave it, cross
    // the hall and open into the drying beds behind the works. All of it lies
    // flat on the terrain and has no body.
    void Grounds()
    {
        const int Court=Kit.Paving();
        if(!Ornate)return;
        const Paint Path(0x93a1b8,.9f);
        const FQuat Level=FQuat::Identity;
        Flag(Court,-484,452,-464,464,1.,Slab);
        Flag(Court,-404,44,956,1404,1.,Slab);
        Flag(Court,-640,54,-709,-500,1.,Slab);
        Flag(Court,452,1640,-118,118,1.,Path);
        Flag(Court,-460,460,610,790,1.,Path);
        Flag(Court,44,460,1084,1276,1.,Path);
        Flag(Court,560,780,-714,-506,1.,Path);
        for(double S:{-1.,1.})Flag(Court,452,1640,S*107,S*118,1.6,Basalt);
        // A flat lens in the paving marks the middle of the forecourt.
        const V Rose(760,0,0);
        Turned(Court,Rose,Level,2.1,2.1,234,220,Basalt,Basalt,36);
        Turned(Court,Rose,Level,2.1,2.1,220,0,Slab,Path,36);
        for(double R:{182.,112.})Turned(Court,Rose,Level,2.6,2.6,R,R-13.,Shade,Shade,36);
        Sheet(Court,V(1640,-9,3.1),V(1640,9,3.1),V(157,32,3.1),V(157,-32,3.1),V::UpVector,Carved,Carved);

        constexpr double Far[]={-1330,-1420,-1470,-1420,-1330};
        for(int K=0;K<5;++K)
        {
            const Paint& Tone=Spectrum[K];
            const double Y0=(K-2)*24.,Y1=(K-2)*230.,X1=Far[K];
            Sheet(Court,V(-36,Y0*.6-6.,2),V(-36,Y0*.6+6.,2),V(-484,Y0+10.,2),V(-484,Y0-10.,2),V::UpVector,Tone,Tone);
            Sheet(Court,V(-531,Y0-11.5,1),V(-531,Y0+11.5,1),V(X1-14.,Y1+101.,1),V(X1-14.,Y1-101.,1),V::UpVector,Basalt,Flint);
            Sheet(Court,V(-531,Y0-8.,1.7),V(-531,Y0+8.,1.7),V(X1,Y1+88.,1.7),V(X1,Y1-88.,1.7),V::UpVector,Tone,Mixed(Tone,Carved,.5));
            // Raked ridges of dry salt.
            for(double T:{.46,.62,.78,.93})
            {
                const double X=FMath::Lerp(-531.,X1,T),Y=FMath::Lerp(Y0,Y1,T),Half=FMath::Lerp(8.,88.,T)*.84;
                Flag(Court,X-5.,X+5.,Y-Half,Y+Half,2.4,Carved);
            }
        }
    }

    // One broad side of the kiln, with a mouth in it. The wall is cut away around the opening, and soot has
    // darkened it there. Behind it lies a hollow of hot brick, which glows more the deeper it goes, with the
    // fire at its back. The hollow is as deep as a mark from a shot can follow. Broad is half of the side.
    void Mouth(int Id,const FBay& F,double Broad)
    {
        if(!Ornate)return;
        constexpr double Half=24.,Sill=58.,Spring=104.,Deep=15.;
        constexpr int Bend=12,Last=Bend+2;
        // From one foot of the opening over its arch to the other, or so far Beside that line.
        auto Rim=[&](int K,double Beside,double X)
        {
            const double R=Half+Beside,A=(K-1)*Pi/Bend;
            return F.At(K==0 || K==Last?V(X,K?-R:R,Sill):V(X,R*cos(A),Spring+R*sin(A)));
        };
        auto& Mesh=Kit.Art(Id);
        const V Out=Kit.Heading.RotateVector(F.Turn.GetAxisX());
        auto Put=[&](V At,const Paint& Tone){Mesh.Vertex(Kit.At(At),Out,Tone);};
        // Two fans, one from either upper corner, meet over the arch. No corner of theirs lies on an edge of
        // the side, so the sides next to it fit without a gap.
        const int Wall=Mesh.P.Num(),Arch=Wall+4;
        for(int K=0;K<4;++K)Put(F.At(V(0.,K<2?Broad:-Broad,K%3?268.:38.)),K%3?Flint:Basalt);
        for(int K=0;K<=Last;++K)Put(Rim(K,0.,0.),Dim(Basalt,.6));
        Lay(Mesh,Wall+1,Wall,Arch);
        for(int K=0;K<Last;++K)Lay(Mesh,Wall+(K<Last/2?1:2),Arch+K,Arch+K+1);
        Lay(Mesh,Wall+2,Arch+Last,Wall+3);
        Lay(Mesh,Wall+1,Wall+2,Arch+Last/2);
        Lay(Mesh,Wall,Wall+3,Arch);
        Lay(Mesh,Wall+3,Arch+Last,Arch);

        const Paint Brick=Mixed(Dim(Basalt,.75),Ember,.3),Hot=Dim(Ember,.9);
        Skin(Id,1,Last,false,[&](int J,int K){return Rim(K,0.,J?-Deep:0.);},[&](int J,int){return J?Hot:Brick;});
        Sheet(Id,Rim(Last,0.,0.),Rim(0,0.,0.),Rim(0,0.,-Deep),Rim(Last,0.,-Deep),V::UpVector,Brick,Hot);
        const int Fire=Mesh.P.Num();
        Put(F.At(V(-Deep,0.,88.)),Dim(Amber,1.2));
        for(int K=0;K<=Last;++K)Put(Rim(K,0.,-Deep),Ember);
        for(int K=0;K<=Last;++K)Lay(Mesh,Fire,Fire+1+K,Fire+1+(K+1)%(Last+1));

        // Three pools of light rising out of the kiln. Their thin
        // edges die back into the hot plate behind the sill.
        for(int L=0;L<3;++L)
        {
            const double Sideways=L-1.,Height=L==0?44.:L==1?64.:39.;
            Skin(Id,9,6,false,[&](int J,int I)
            {
                const double T=J/9.,U=(I-3)/3.,Arc=sin(T*Pi);
                const double Width=(L==1?10.6:8.4)*(1.-T)*(1.+.54*Arc);
                const double Centre=Sideways*(12.-4.*T)+3.2*sin(2.*Pi*T+.6*L)*Arc;
                const double Full=(L==1?4.6:2.8)*(1.-U*U)*(1.-T*T);
                return F.At(V(-Deep-.14+Full,Centre+U*Width,Sill-.8+T*Height));
            },[&](int J,int I)
            {
                const double White=(1.-FMath::Abs(I-3)/3.)*(1.-J/9.);
                return Mixed(Amber,Pearl,White*(L==1?.93:.52));
            });
        }
        Pin(Id,F.At(V(-5,-25,66)),F.At(V(-5,25,66)),1.8,10);
        SetStone(Id,F,V(1.,0.,191.),11.,19.,6.8,4,0.,Bronze,Amber);

        // A brass hood runs round it from foot to foot in one roll: how far beside the opening each line of
        // it lies, how far out from the wall, and how much light it gets.
        static constexpr double Hood[][3]={{-.8,-2.,.45},{-.5,7.2,.9},{2.8,10.2,1.3},{7.,7.4,1.},{8.,-.6,.6}};
        Skin(Id,Last,4,false,[&](int K,int I){return Rim(K,Hood[I][0],Hood[I][1]);},[&](int,int I){return Dim(Brass,Hood[I][2]);});
        Planed(Id,F,V(-1,-36,48),V(14,36,58),Flint);
    }

    // The kiln props the middle of the gallery, and its flue the middle of the
    // roof. The slabs also bear on the outer walls, so they outlast both.
    void Furnace()
    {
        const V Heart(60,0,0);
        Pier=Kit.Panel(Part::Masonry,420);
        Eight(Pier,Heart,95,-30,316);
        Flue=Kit.Panel(Part::Masonry);
        Eight(Flue,Heart,50,GalleryZ,656);
        Rest(Flue,{Pier});
        if(!Ornate)return;
        // Every hoop and moulding turns back into the stone, so none of them shows a slit from above or
        // below. Both shafts swell into a carved head under the next slab, and each is closed at the
        // ends, because a slab may break before they do.
        const Paint Low=Dim(Brass,.65),High=Dim(Brass,1.25);
        Belt(Pier,Heart,95,{{7,-30,Basalt},{7,30,Basalt},{7,30,Dim(Basalt,1.2)},{6,35,Dim(Basalt,1.4)},{2.6,39.4,Dim(Basalt,1.6)},{-2,41,Dim(Basalt,1.3)}});
        for(double Z:{146.,226.})Belt(Pier,Heart,95,{{-1,Z-1.6,Low},{2.8,Z-.4,Brass},{4.6,Z+4.5,High},{2.8,Z+9.4,Brass},{-1,Z+10.6,Low}});
        Belt(Pier,Heart,95,{{-1,255.6,Low},{3.2,256.8,Brass},{5,261,High},{3.2,265.2,Brass},{-1,266.6,Low}});
        Belt(Pier,Heart,95,{{0,265,Dim(Carved,.7)},{1.4,274,Dim(Carved,.86)},{5.6,285,Carved},{12.6,295,Carved},{21,302,Carved},
            {21,302,Dim(Carved,.8)},{23,304,Dim(Carved,.88)},{23,304,Carved},{23,317,Carved},{23,317,Carved},{-95,317,Carved}});
        Belt(Flue,Heart,50,{{-50,339,Low},{12,339,Low},{12,339,Low},{12,345,Brass},{12,345,High},{10.2,350.4,Brass},{5,356,High},{-1,359.6,Low}});
        Octagon(Flue,Heart,354,610,50,50,Flint,Shade);
        Belt(Flue,Heart,50,{{-1,595.8,Low},{2.6,597,Brass},{4,601,High},{2.6,605,Brass},{-1,606.2,Low}});
        Belt(Flue,Heart,50,{{0,605,Dim(Carved,.75)},{1.6,615,Dim(Carved,.88)},{6,628,Carved},{13,640,Carved},{20,646,Carved},
            {20,646,Dim(Carved,.8)},{22,648,Dim(Carved,.88)},{22,648,Carved},{22,657,Carved},{22,657,Carved},{-50,657,Carved}});
        constexpr double Broad=95.*.41421356;
        for(int J=0;J<4;++J)
        {
            // Four mouths glow through the hall, with a whole side between each two, and slots climb the flue.
            const double A=J*Pi*.5;
            const FBay Open(Heart+Compass(A)*95.,A),Whole(Heart+Compass(A+Eighth)*95.,A+Eighth),Slot(Heart+Compass(A)*50.,A);
            Mouth(Pier,Open,Broad);
            Pane(Pier,Whole.At(V(0,-Broad,38)),Whole.At(V(0,Broad,38)),Whole.At(V(0,Broad,268)),Whole.At(V(0,-Broad,268)),Basalt,Flint);
            Bezel(Flue,Slot,11,389,547,5,4.4,Amber,Amber);
        }
    }

    void Hall()
    {
        Side[0]=Kit.Panel(Part::Masonry);
        Mass(Side[0],V(-65,-500,-30),V(450,-464,316),Chalk);
        // The lane side has one real window, above the lens rack.
        Side[1]=Kit.Panel(Part::Masonry);
        Mass(Side[1],V(-35,464,-30),V(450,500,118),Chalk);
        Mass(Side[1],V(-35,464,118),V(110,500,250),Chalk);
        Mass(Side[1],V(330,464,118),V(450,500,250),Chalk);
        Mass(Side[1],V(-35,464,250),V(450,500,316),Chalk);
        Side[2]=Kit.Panel(Part::Masonry);
        Mass(Side[2],V(-520,-500,-30),V(-275,-464,316),Chalk);
        Side[3]=Kit.Panel(Part::Masonry);
        Mass(Side[3],V(-520,464,-30),V(-35,500,316),Chalk);
        Rear[0]=Kit.Panel(Part::Masonry);
        Mass(Rear[0],V(-520,-464,-30),V(-484,-97,316),Chalk);
        Rear[1]=Kit.Panel(Part::Masonry);
        Mass(Rear[1],V(-520,-97,-30),V(-484,258,316),Chalk);
        for(int K:{0,1})
        {
            Front[K]=Kit.Panel(Part::Masonry);
            Mass(Front[K],V(414,Way(K)*115,-30),V(450,Way(K)*464,316),Chalk);
        }
        // Three ways in: the main gate, the undercroft and the postern.
        Gate=Kit.Panel(Part::Masonry);
        Mass(Gate,V(414,-115,262),V(450,115,316),Chalk);
        Rest(Gate,{Front[0],Front[1]});
        const int Croft=Kit.Panel(Part::Masonry);
        Mass(Croft,V(-275,-500,262),V(-65,-464,316),Chalk);
        Rest(Croft,{Side[0],Side[2]});
        const int Postern=Kit.Panel(Part::Masonry);
        Mass(Postern,V(-520,258,262),V(-484,464,316),Chalk);
        Rest(Postern,{Rear[1],Side[3]});
        Kit.Stairs(V(-380,-235,0),Pi*.5,470,GalleryZ,190,Carved,Wine);
        if(!Ornate)return;

        const FBay Brow(V(450,0,0),0.),Lane(V(0,500,0),Pi*.5),Back(V(-520,0,0),Pi),Within(V(-484,0,0),0.);
        Portal(Front[0],Front[1],Gate,Brow,115,-30,262);
        auto Bead=[&](int Id,V A,V B)
        {
            const V Along=(B-A).GetSafeNormal(),Across=Along^V::ForwardVector;
            Skin(Id,4,6,false,[&](int J,int I)
            {
                const V Station[]={A,A+Along*4.,(A+B)*.5,B-Along*4.,B};
                const double U=(I-3)/3.,Proud=J%4?3.4:0.;
                return Brow.At(Station[J]+Across*(3.2*U)+V(Proud*(1.-U*U),0.,0.));
            },[](int,int I){return I==3?Gilt:I==0 || I==6?Bronze:Brass;});
        };
        Bead(Gate,V(12,-121,268),V(12,121,268));
        Cordon(Gate,Brow,-115,115);
        Iris(Gate,Brow,330);
        for(int K:{0,1})
        {
            // Two great quarter shells open away from the door. People brush past their hubs, so those are
            // the roundest.
            const double S=Way(K);
            Bead(Front[K],V(12,S*121,-2),V(12,S*121,256));
            Courses(Front[K],Brow,S*128,S*464);
            Fan(Front[K],Brow,V(0,S*131,47),302,229,K?0.:Pi*.5,K?Pi*.5:Pi,6,2.,7.6,true);
            Post(Side[K],V(450,S*500,0),1.,S);
            Post(Side[K+2],V(-520,S*500,0),-1.,S);
            Sconce(Side[K],FBay(V(462,S*488,0),0.),284);
        }
        Courses(Side[1],Lane,35,-450);
        Courses(Side[3],Lane,520,35);
        Casing(Side[1],Lane,-110,-330,118,250);
        Fan(Side[3],Lane,V(0,280,47),186,226,0.,Pi,8);

        Portal(Side[2],Side[0],Croft,FBay(V(-170,-500,0),-Pi*.5),105,-30,262);
        Portal(Side[3],Rear[1],Postern,FBay(V(-520,361,0),Pi),103,-30,262);
        Courses(Rear[0],Back,97,464);
        Courses(Rear[1],Back,97,-245);
        Cordon(Postern,Back,-464,-245);
        Fan(Rear[0],Back,V(0,280,47),150,226,0.,Pi,6);
        // The five colours leave through opaque glass set in both faces.
        for(int K=0;K<5;++K)
        {
            Paint Tone=Spectrum[K];
            Tone.Color.A=.12f;
            const double Y=(K-2)*24.,Top=280.-13.*(K-2)*(K-2);
            Slate(Rear[1],Back,V(-1,-Y-10.5,62),V(4.6,-Y+10.5,Top),Tone);
            Slate(Rear[1],Within,V(-1,Y-10.5,62),V(4.6,Y+10.5,Top),Tone);
        }
        for(const FBay* F:{&Back,&Within})
        {
            Planed(Rear[1],*F,V(-1,-72,50),V(12,72,62),Carved);
            for(double S:{-1.,1.})Planed(Rear[1],*F,V(-1,S*62,62),V(8,S*72,240),Carved);
        }

        const FBay Left(V(0,-464,0),Pi*.5),Right(V(0,464,0),-Pi*.5);
        Wainscot(Side[0],Left,52,-414,0);
        Wainscot(Side[2],Left,484,288,0);
        Wainscot(Side[1],Right,-35,414,0);
        Wainscot(Side[3],Right,-484,-35,0);
        for(int K:{0,1})Wainscot(Front[K],FBay(V(414,0,0),Pi),-Way(K)*128,-Way(K)*464,0);
        // Cast rods hang on the blank wall by the gate, from deep to clear. Both their ends were melted round
        // in the fire, and on either rail one long brass strap holds them all.
        for(double Z:{112.,206.})
        {
            Planed(Side[0],Left,V(-1,-398,Z),V(5,-232,Z+8.),Wine);
            // It touches the rail between two rods and runs over the next: how far out, how far along, and the
            // light. The strap is half round, and its two edges lie against the glass and the wood.
            static constexpr double Wave[][3]={{5.6,0,.6},{11.6,4.2,.95},{14.6,7,1.2},{14.6,11,1.2},{11.6,13.8,.95}};
            Skin(Side[0],2,45,false,[&](int J,int I)
            {
                const double* At=Wave[I%5];
                return Left.At(V(At[0]+(J==1?.5:-1.),-396.+18.*(I/5)+At[1],Z+2.+2.*J));
            },[&](int J,int I){return Dim(Brass,Wave[I%5][2]*(J==1?1.1:.7));});
        }
        for(int J=0;J<9;++J)
        {
            const double Long=134.-J%3*9.;
            const Paint Tone=Glass(J/8.),Tip=Mixed(Tone,GlassPale,.6);
            Spin(Side[0],Left.At(V(9.5,-243.-J*18.,98)),FQuat::Identity,12,
                {{0,0,Tip,4,Pi},{3.1,1,Tip,2},{4.6,3.7,Tone},{4.6,Long-3.7,Tone},{3.1,Long-1.,Tip,2},{0,Long,Tip,4,0.}},0.,2.*Pi,true);
        }
    }

    // Joists run the length of the building under a slab.
    void Joists(int Id,double X0,double X1,double Z,std::initializer_list<double> Rows)
    {
        for(double Y:Rows)Planed(Id,FBay(V(0,Y,Z),0.),V(X0,-7,-19),V(X1,7,1),Wine);
    }

    // The testing gallery. Broad unglazed openings on every side keep it a
    // fighting floor, and each sill is chest-high cover.
    void Gallery()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            Floor[K]=Kit.Panel(Part::Floor);
            Mass(Floor[K],V(60,0,316),V(448,S*498,GalleryZ),Board);
            Rest(Floor[K],{Front[K],Side[K],Pier});
            Floor[K+2]=Kit.Panel(Part::Floor);
            Mass(Floor[K+2],V(-285,0,316),V(60,S*498,GalleryZ),Board);
            Rest(Floor[K+2],{Side[K],Side[K+2],Pier});
            // The stair well lies between these two landings.
            Floor[K+4]=Kit.Panel(Part::Floor);
            Mass(Floor[K+4],V(-518,S*498,316),V(-285,K?235:-232,GalleryZ),Board);
            Rest(Floor[K+4],{Side[K+2],Rear[K]});
        }
        const int Flight=Kit.Stairs(V(-380,-235,GalleryZ),Pi*.5,470,RoofZ-GalleryZ,190,Carved,Wine);
        Kit.RestOn(Flight,Floor[4]);
        const int Guard=Kit.Panel(Part::Masonry);
        Breast(Guard,V(-285,-240,GalleryZ),V(-269,235,435));
        Rest(Guard,{Floor[2],Floor[3]});
        for(int K:{0,1})
        {
            const double S=Way(K);
            UpFront[K]=Kit.Panel(Part::Masonry);
            Mass(UpFront[K],V(414,S*330,316),V(450,S*464,656),Chalk);
            Mass(UpFront[K],V(414,0,316),V(450,S*330,440),Chalk);
            Mass(UpFront[K],V(414,S*85,440),V(450,S*135,600),Chalk);
            Rest(UpFront[K],{Front[K],Floor[K]});
            UpSide[K]=Kit.Panel(Part::Masonry);
            Mass(UpSide[K],V(-85,S*464,316),V(450,S*500,440),Chalk);
            Mass(UpSide[K],V(-85,S*464,440),V(90,S*500,600),Chalk);
            Mass(UpSide[K],V(330,S*464,440),V(450,S*500,600),Chalk);
            Mass(UpSide[K],V(-85,S*464,600),V(450,S*500,656),Chalk);
            Rest(UpSide[K],{Side[K],Floor[K]});
            // One wall and the lintel of the door out to a landing.
            UpSide[K+2]=Kit.Panel(Part::Masonry);
            Mass(UpSide[K+2],V(-520,S*464,316),V(-275,S*500,656),Chalk);
            Mass(UpSide[K+2],V(-275,S*464,600),V(-85,S*500,656),Chalk);
            Rest(UpSide[K+2],{Side[K+2],Floor[K+2]});
            UpRear[K]=Kit.Panel(Part::Masonry);
            Mass(UpRear[K],V(-520,0,316),V(-484,S*464,440),Chalk);
            Mass(UpRear[K],V(-520,0,440),V(-484,S*110,600),Chalk);
            Mass(UpRear[K],V(-520,S*330,440),V(-484,S*464,600),Chalk);
            Mass(UpRear[K],V(-520,0,600),V(-484,S*464,656),Chalk);
            Rest(UpRear[K],{Rear[K],Floor[K+4]});
        }
        const int Lintel=Kit.Panel(Part::Masonry);
        Mass(Lintel,V(414,-330,600),V(450,330,656),Chalk);
        Rest(Lintel,{UpFront[0],UpFront[1]});
        if(!Ornate)return;

        const FBay Brow(V(450,0,0),0.),Back(V(-520,0,0),Pi);
        const Paint Low=Dim(Brass,.65),High=Dim(Brass,1.25),Hollow=Dim(Carved,.72);
        // The second cordon runs all the way round the building, under the deck.
        constexpr double Cord=636,Slim=19;
        Planed(Lintel,Brow,V(-41,-341,599),V(7,341,611),Carved,2.6);
        Cordon(Lintel,Brow,-330,330,Cord,Slim);
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Flank(V(0,S*500,0),S*Pi*.5),Inner(V(0,S*464,0),-S*Pi*.5);
            Planed(UpFront[K],Brow,V(-44,0,431),V(10,S*331,441),Wine,2.6);
            Planed(UpFront[K],Brow,V(-41,S*329,441),V(7,S*341,599),Carved,2.6);
            // The pier between the openings has a rolled foot, a gilded neck, a hollow head and one long
            // gilded reed.
            const V Shaft[]={V(414,S*85,0),V(450,S*135,0)};
            Cornice(UpFront[K],Shaft[0],Shaft[1],{{4.6,439,Carved},{4.6,446,Carved},{4.6,446,Hollow},{5.2,449,Carved},{4,452,Carved},{1.2,454,Carved},{-1,454.6,Hollow}});
            Cornice(UpFront[K],Shaft[0],Shaft[1],{{-1,573.4,Low},{1.8,574.4,Brass},{2.8,577,High},{1.8,579.6,Brass},{-1,580.6,Low}});
            Cornice(UpFront[K],Shaft[0],Shaft[1],{{0,579,Hollow},{1,584,Dim(Carved,.86)},{3.6,588.4,Carved},{5.4,590,Carved},{5.4,590,Carved},{5.4,599.6,Carved},{5.4,599.6,Carved},{-2,599.6,Carved}});
            Rib(UpFront[K],Brow,V(0,S*110,450),V(0,S*110,577),4.4,4.4,2.6,Brass);
            Cordon(UpFront[K],Brow,S*330,S*464,Cord,Slim);
            Frieze(UpFront[K],Brow,S*62,S*322,372,5);
            Banner(UpFront[K],FBay(V(450,S*400,0),0.),622,37,204,Coral);

            // Each upper post stands 2 cm deep in the cap of the one below.
            Quoin(UpSide[K],V(450,S*500,0),1.,S,314,636);
            Capital(UpSide[K],V(450,S*500,0),1.,S,634,21);
            Quoin(UpSide[K+2],V(-520,S*500,0),-1.,S,314,636);
            Capital(UpSide[K+2],V(-520,S*500,0),-1.,S,634,21);
            // Along the flank Y of the bay is -S*X.
            Casing(UpSide[K],Flank,-S*90,-S*330,440,600);
            Frieze(UpSide[K],Flank,-S*85,-S*335,372,5);
            Cordon(UpSide[K],Flank,S*85,-S*408,Cord,Slim);
            Cordon(UpSide[K+2],Flank,S*478,S*85,Cord,Slim);
            Portal(K?UpSide[1]:UpSide[2],K?UpSide[3]:UpSide[0],UpSide[K+2],FBay(V(-180,S*500,0),S*Pi*.5),95,GalleryZ,600);
            InspectionGlass(UpSide[K+2],Flank,V(0,S*404,506),54);
            Wainscot(UpSide[K],Inner,-S*72,S*414,GalleryZ);

            Casing(UpRear[K],Back,-S*110,-S*330,440,600);
            Frieze(UpRear[K],Back,-S*110,-S*330,372,4);
            Cordon(UpRear[K],Back,0,-S*464,Cord,Slim);
            // Half of a shell on each side of the joint.
            Fan(UpRear[K],Back,V(0,0,452),84,132,K?Pi*.5:0.,K?Pi:Pi*.5,3);

            // Five glass drops hang in the head of each front opening.
            for(int J=0;J<5;++J)
                Chime(Lintel,V(432,S*(162+J*35),600),18.+8.*(2-FMath::Abs(J-2)),Spectrum[K?J:4-J]);
            Checker(Floor[K],60,414,0,S*464,GalleryZ,4,5,Plank);
            Checker(Floor[K+2],-285,60,0,S*464,GalleryZ,4,5,Plank);
            Checker(Floor[K+4],-484,-285,S*464,K?235:-232,GalleryZ,2,2,Plank);
            Joists(Floor[K],62,413,316,{S*165,S*335});
            Joists(Floor[K+2],-284,58,316,{S*165,S*335});
            Lantern(Floor[K+2],V(-140,S*250,316),8,16);
        }
    }

    // Long and short compass points folded into a single vitreous
    // pavement. One quarter belongs to each of the four roof slabs.
    void CompassQuarter(int Id,V Axle,double From)
    {
        Skin(Id,13,32,false,[&](int J,int I)
        {
            const double Full=FMath::Abs(I%8-4)*.25;
            const double Tip=120.+Full*(((I+4)/8)%2?24.:42.);
            const double R[]={184.,183.2,180.,178.,172.,169.,168.,Tip+3.4,Tip+1.,Tip-1.,Tip-4.,102.,98.5,96.};
            static constexpr double H[]={-.2,1.15,1.8,1.55,1.45,1.82,1.2,1.13,1.62,1.76,1.38,1.15,1.4,-.1};
            return Axle+Compass(From+I*Pi/64.)*R[J]+Lift(RoofZ+H[J]);
        },[](int J,int I)
        {
            const double Full=FMath::Abs(I%8-4)*.25;
            if(J==7)return Mixed(Teal,Marine,Full);
            if(J==10)return Mixed(GlassMid,GlassPale,Full);
            if(J==11)return Mixed(GlassLit,GlassDeep,1.-Full);
            const Paint Edge[]={Bronze,Brass,Gilt,Bronze,Brass,Gilt,Teal,Marine,Brass,Gilt,Mint,GlassLit,Gilt,Bronze};
            return Edge[J];
        });
    }

    // One small pierced-looking brass spear is let into each
    // sloping face of the beacon above the kiln.
    void PrismClasp(int Id,V Heart,double A)
    {
        const V Out=Compass(A),Across=V::UpVector^Out;
        Skin(Id,7,6,false,[&](int J,int I)
        {
            static constexpr double Height[]={694.8,697.,701.,708.,716.,723.,729.,735.};
            static constexpr double Wide[]={9.,8.,6.,3.8,5.4,3.,1.6,.8};
            const double U=(I-3)/3.,Z=Height[J],Edge=59.96-.1116*(Z-694.);
            const double High=!J?2.8:J==7?.2:J==4?5.2:3.8;
            return Heart+Out*(Edge-.8+High*(1.-U*U))+Across*(U*Wide[J])+Lift(Z);
        },[](int J,int I)
        {
            if(I==0 || I==6 || J==7)return Bronze;
            if(I==1 || I==5)return Gilt;
            if(J==4)return I==3?Mint:Teal;
            return I==3?Bronze:Brass;
        });
    }

    // A walled fighting deck under the tower. The flue ends in a deck prism
    // that throws the light of the kiln up into the great lens.
    void Roof()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            Deck[K]=Kit.Panel(Part::Floor);
            Mass(Deck[K],V(60,0,656),V(456,S*506,RoofZ),Salt);
            Rest(Deck[K],{UpFront[K],UpSide[K],Flue});
            Deck[K+2]=Kit.Panel(Part::Floor);
            Mass(Deck[K+2],V(-285,0,656),V(60,S*506,RoofZ),Salt);
            Rest(Deck[K+2],{UpSide[K],UpSide[K+2],Flue});
            Deck[K+4]=Kit.Panel(Part::Floor);
            Mass(Deck[K+4],V(-526,S*506,656),V(-285,K?235:-240,RoofZ),Salt);
            Rest(Deck[K+4],{UpSide[K+2],UpRear[K]});

            // The tower plinth closes the gap between these two lengths.
            const int Fore=Kit.Panel(Part::Masonry);
            Breast(Fore,V(428,0,RoofZ),V(456,S*506,775));
            Breast(Fore,V(205,S*478,RoofZ),V(428,S*506,775));
            Kit.RestOn(Fore,Deck[K]);
            const int Flank=Kit.Panel(Part::Masonry);
            Breast(Flank,V(-526,S*478,RoofZ),V(-85,S*506,775));
            Rest(Flank,{Deck[K+2],Deck[K+4]});
            // This one also closes the open side of the stair well.
            const int Aft=Kit.Panel(Part::Masonry);
            Breast(Aft,V(-524,0,656),V(-498,S*478,775));
            Kit.RestOn(Aft,UpRear[K]);
            if(!Ornate)continue;

            const Paint Tile(0xc3cfce,.9f);
            const V Axle(60,0,0);
            Checker(Deck[K],60,428,0,S*478,RoofZ,4,5,Tile);
            Checker(Deck[K+2],-285,60,0,S*478,RoofZ,4,5,Tile);
            Checker(Deck[K+4],-498,-285,S*478,K?235:-240,RoofZ,2,2,Tile);
            Joists(Deck[K],62,413,656,{S*165,S*335});
            Joists(Deck[K+2],-284,58,656,{S*165,S*335});
            // One inlaid compass ring, shared by the four middle slabs.
            CompassQuarter(Deck[K],Axle,K?0.:-Pi*.5);
            CompassQuarter(Deck[K+2],Axle,K?Pi*.5:-Pi);
            Lantern(Deck[K],V(250,S*250,656),20,16);

            const FBay Brow(V(456,0,0),0.),Beside(V(0,S*506,0),S*Pi*.5),Back(V(-526,0,0),Pi);
            for(int J=0;J<4;++J)
                SetStone(Fore,Brow,V(1,S*(75+J*118),722),26,30,9,4,0.,Glass(.2+J*.12),Glass(.7+J*.1));
            for(int J=0;J<3;++J)
            {
                SetStone(Flank,Beside,V(1,S*(165+J*125),722),26,30,9,4,0.,Glass(.2+J*.12),Glass(.7+J*.1));
                SetStone(Aft,Back,V(-1,-S*(85+J*140),722),26,30,9,4,0.,Glass(.2+J*.12),Glass(.7+J*.1));
            }
            // Each corner of the parapet carries a crystal, where two rails meet.
            Finial(Fore,V(442,S*492,781),63);
            Finial(Flank,V(-511,S*492,781),63);
        }
        const int Guard=Kit.Panel(Part::Masonry);
        Breast(Guard,V(-285,-240,RoofZ),V(-269,235,775));
        Breast(Guard,V(-498,-256,RoofZ),V(-285,-240,775));
        Rest(Guard,{Deck[2],Deck[3],Deck[4]});

        const int Cap=Kit.Panel(Part::Glass,150);
        const V Heart(60,0,0);
        Eight(Cap,Heart,60,RoofZ,742);
        Kit.RestOn(Cap,Flue);
        if(!Ornate)return;
        // The deck prism sits in a gilded curb, and every arris of the glass is ground off.
        const Paint Low=Dim(Brass,.65),High=Dim(Brass,1.25);
        Belt(Cap,Heart,60,{{5.4,679,Low},{5.4,689.4,Brass},{5.4,689.4,Brass},{4.8,692.6,High},{2.6,695.2,High},{.4,696,Brass},{-1.4,694.6,Low}});
        Facet(Cap,Heart,FQuat::Identity,8,3.6,{{64.9,694,Amber},{59.9,735.4,Mixed(Amber,GlassPale,.9)},{56.6,738.4,GlassPale},{0,738.4,GlassLit}},Eighth*.5);
        // A brass bead holds the lens on top of it, inside the flats of the prism.
        for(int J=0;J<8;++J)PrismClasp(Cap,Heart,J*Eighth);
        Objective(Cap,V(60,0,738.5),FQuat::Identity,50,6,2,48);
        Spin(Cap,V(60,0,738.5),FQuat::Identity,48,{{51.8,-.5,Bronze},{51.9,1.1,Brass},
            {51.2,2.4,Gilt},{49.8,2.9,Brass},{48.6,2.3,Bronze},{48.,.4,Marine}});
    }

    // Lengths From to To of one tower arm. The joints are mitred under collars, and both broad faces hold
    // a sunken strip of cut glass. S mirrors the arm.
    void Arm(int Id,double S,int From,int To)
    {
        for(int J=From;J<To;++J)
        {
            const V Low(60.,S*Bow[J][0],Bow[J][1]),High(60.,S*Bow[J+1][0],Bow[J+1][1]);
            const V Half((Bow[J][3]+Bow[J+1][3])*.5,(Bow[J][2]+Bow[J+1][2])*.5,V::Distance(Low,High)*.5+8.);
            Kit.Block(Id,(Low+High)*.5,Half,FQuat(V::ForwardVector,-atan2(High.Y-Low.Y,High.Z-Low.Z)));
        }
        if(!Ornate)return;
        auto Rise=[](int J){return V(0.,Bow[J+1][0]-Bow[J][0],Bow[J+1][1]-Bow[J][1]).GetSafeNormal();};
        // The way up through a joint. Foot and top are cut level.
        auto Through=[&](int J){return J%4?(Rise(J-1)+Rise(J)).GetSafeNormal():V(0.,0.,1.);};
        // Follow the mitre through every joint. Hermite segments give
        // the stone, the bead and the cut glass a single continuous bow.
        // Exact stations keep the separate breakable lengths together.
        auto Width=[](int J,double T){return FMath::Lerp(Bow[J][2],Bow[J+1][2],T);};
        auto Depth=[](int J,double T){return FMath::Lerp(Bow[J][3],Bow[J+1][3],T);};
        auto Spot=[&](int J,double T,double Aside,double Ahead)
        {
            const V Low(0.,Bow[J][0],Bow[J][1]),High(0.,Bow[J+1][0],Bow[J+1][1]);
            const V A=Through(J),B=Through(J+1),Up=FMath::Lerp(A,B,T).GetSafeNormal();
            const double Long=(High-Low).Size();
            const V Bend=FMath::CubicInterp(Low,(J?A:Rise(J))*Long,High,(J<3?B:Rise(J))*Long,T);
            return V(60.+Ahead,S*(Bend.Y+Up.Z*Aside),Bend.Z-Up.Y*Aside);
        };
        // The planed arris, the carved surround and the rolled brass
        // wire that turns into the rebate.
        auto Line=[&](int J,double T,int L,double Edge,double Fore)
        {
            const double W=Width(J,T),D=Depth(J,T),Lip=.5*W;
            const double Lines[][2]={{W,D-7.},{W-7.,D},{Lip+9.,D},{Lip+6.,D+2.1},{Lip+3.,D+3.1},{Lip,D-.8},{Lip,D-14.}};
            return Spot(J,T,Edge*Lines[L][0],Fore*Lines[L][1]);
        };
        const Paint Low=Dim(Brass,.65),High=Dim(Brass,1.25),Soot=Dim(Basalt,.75),Edging=Dim(Basalt,1.5);
        const Paint Tones[]={Carved,Carved,Brass,Gilt,Bronze,Shade};
        constexpr int Runs=6;
        for(int J=From;J<To;++J)
        {
            const V Along=Rise(J),Out(0.,S*Along.Z,-Along.Y);
            const double Long=FMath::Sqrt(FMath::Square(Bow[J+1][0]-Bow[J][0])+FMath::Square(Bow[J+1][1]-Bow[J][1]));
            for(double Edge:{-1.,1.})
            {
                // Paired flutes on the long sides pick up a thin line of
                // gold. The wide centre stays limestone.
                Relief(Id,Runs,12,Out*Edge,[&](int K,int I)
                {
                    static constexpr double X[]={-1.,-.88,-.8,-.72,-.66,-.52,0.,.52,.66,.72,.8,.88,1.};
                    static constexpr double RiseBy[]={0.,0.,2.6,1.,2.6,.8,0.,.8,2.6,1.,2.6,0.,0.};
                    const double T=double(K)/Runs;
                    return Spot(J,T,(Width(J,T)+RiseBy[I])*Edge,X[I]*(Depth(J,T)-7.));
                },[&](int,int I)
                {
                    const int Lane=FMath::Min(I,12-I);
                    return Lane==2?Carved:Lane==3?Brass:Lane==4?Shade:Chalk;
                });
                for(double Fore:{-1.,1.})for(int L=0;L<6;++L)
                {
                    static constexpr double Looks[][2]={{1,1},{0,1},{1,1},{1,1},{-1,1},{-1,0}};
                    const V Toward=Out*(Edge*Looks[L][0])+V(Fore*Looks[L][1],0,0);
                    Relief(Id,Runs,1,Toward,[&](int K,int I){return Line(J,double(K)/Runs,L+I,Edge,Fore);},
                        [&](int,int){return Tones[L];});
                }
            }
            for(double Fore:{-1.,1.})
            {
                const V Ahead(Fore,0.,0.);
                auto Pit=[&](double T,double Edge,double Sink)
                {
                    return Spot(J,T,Edge*.5*Width(J,T),Fore*(Depth(J,T)-Sink));
                };
                for(int K=0;K<3;++K)
                {
                    // Each pane is highest on a narrow, polished ridge
                    // and gathers into a hip at either end.
                    const double T0=K?K/3.:J?.021:.065,T1=K<2?(K+1)/3.:J+1<To?.979:1.;
                    static constexpr double Row[]={0.,.09,.28,.5,.72,.91,1.};
                    static constexpr double Reach[]={-1.,-.86,-.44,-.08,0.,.08,.44,.86,1.};
                    Relief(Id,6,8,Ahead,[&](int Y,int I)
                    {
                        const double Full=FMath::Min(1.,4.8*FMath::Min(Row[Y],1.-Row[Y]));
                        const double Ridge=Full*(1.-FMath::Abs(Reach[I]));
                        // Run under the lip. The stone and glass take
                        // their samples in different places on the bow.
                        return Pit(FMath::Lerp(T0,T1,Row[Y]),1.04*Reach[I],13.4-10.6*Ridge);
                    },[&](int Y,int I)
                    {
                        const double Shine=J*.19+.17*FMath::Lerp(T0,T1,Row[Y]);
                        const Paint PaneTone=Glass(Shine+.06*sin(K*2.1+J)+.12*Reach[I]*Fore);
                        if(I==4)return Mixed(PaneTone,Pearl,.42);
                        if(!Y || Y==6)return Mixed(PaneTone,Marine,.48);
                        return Mixed(PaneTone,Y==5?Mint:GlassLit,(Y==1 || Y==5)?.26:.04);
                    });
                }
                for(double T:{1./3.,2./3.})
                {
                    static constexpr double LiftBy[]={-6.6,-3.6,-1.8,1.8,3.6,6.6};
                    static constexpr double Sink[]={14.2,2.8,1.1,1.1,2.8,14.2};
                    Relief(Id,5,4,Ahead,[&](int Y,int I)
                    {
                        return Pit(T+LiftBy[Y]/Long,.522*(I-2),Sink[Y]);
                    },[](int Y,int){return Y%5==0?Shade:Y==2?Gilt:Carved;});
                }
            }

            // Every joint sits in a turned collar, which also closes both ends of the glass.
            const V Up=Through(J),Heart(60.,S*Bow[J][0],Bow[J][1]);
            const FQuat Lie(V::ForwardVector,-atan2(S*Up.Y,Up.Z));
            const FVector2D Reach(Bow[J][3],Bow[J][2]);
            if(!J)
            {
                // This one lies on its plinth, within reach of anybody on the deck. Its two rolls are fully
                // round, and it turns every corner in one soft bend.
                Hoop(Id,Heart,Lie,Reach,16.,{{12.4,.5,Soot},{13.9,2.8,Basalt},{14.4,5.6,Basalt},{13.8,8.4,Edging},{12,10.7,Edging},{8.4,12.2,Soot},
                    {8.4,12.2,Low},{9.8,13.4,Brass},{10.2,15.2,High},{9.7,17,Brass},{8.2,18.2,Low},
                    {8.2,18.2,Soot},{5.4,22,Basalt},{4.4,28,Edging},{4.4,28,Basalt},{-15,29,Basalt}},7);
                continue;
            }
            Hoop(Id,Heart,Lie,Reach,16.,{{-15,-11.5,Low},{3.4,-11.5,Low},{3.4,-11.5,Brass},{3.4,-8.4,Brass},{3.4,-8.4,Low},
                {7.8,-6.2,Brass},{9.8,-3.8,Gilt},{9.6,-2.,Brass},{8.6,0.,Bronze},{9.6,2.,Brass},{9.8,3.8,Gilt},
                {7.8,6.2,Brass},{3.4,8.4,Low},{3.4,8.4,Brass},{3.4,11.5,Brass},{3.4,11.5,High},{-15,11.5,High}},6);
            // A cut stone marks the joint on either face.
            for(double Fore:{-1.,1.})
                Boss(Id,Heart+V(Fore*(Reach.X+8.4),0.,0.),Fore>0.?Outward():FQuat(V::UpVector,Pi)*Outward(),17.,24.,Glass(J*.24),Glass(.35+J*.22));
        }
        // The upper end is closed, because whatever stands on it may break first.
        for(double Edge:{-1.,1.})
        {
            const V Up=Through(To)*V(0.,S,1.),Middle=Spot(To-1,1.,0.,0.);
            Chip(Id,Line(To-1,1.,0,Edge,-1.),Line(To-1,1.,0,Edge,1.),Middle,Up,Shade,Shade);
            Chip(Id,Line(To-1,1.,1,-1.,Edge),Line(To-1,1.,1,1.,Edge),Middle,Up,Shade,Shade);
            for(double Fore:{-1.,1.})Chip(Id,Line(To-1,1.,0,Edge,Fore),Line(To-1,1.,1,Edge,Fore),Middle,Up,Shade,Shade);
        }
    }

    // The instrument ------------------------------------------------------
    // A stepped optic with a solid web between its two faces. In each
    // annulus the convex face rounds over into a narrow, ground step.
    // The two skins share the arris exactly, but light turns sharply
    // there. The tints suggest a pair of curved reflections of the sky.
    void Objective(int Id,V Heart,FQuat Pose,double R,double Proud,int Rings,int Steps)
    {
        if(!Ornate)return;
        auto On=[&](int I,double Radius,double Height)
        {
            return Heart+Pose.RotateVector(Compass(I*2.*Pi/Steps)*(Radius*R)+Lift(Height*Proud));
        };
        auto Gleam=[&](int I,double Radius,Paint Dye)
        {
            const double A=I*2.*Pi/Steps,Turn=A+.66*Radius;
            const double Day=FMath::Pow(FMath::Max(0.,cos(Turn-2.4)),18.);
            const double Light=FMath::Pow(FMath::Max(0.,cos(Turn+.42)),38.);
            const double Flash=FMath::SmoothStep(.03,.45,Radius);
            Paint Sky=Mixed(Dye,Azure,.24*(.5+.5*cos(Turn*2.+.32)));
            Sky=Mixed(Sky,Mint,Flash*Day*.36);
            Sky=Mixed(Sky,GlassPale,Flash*Light*.52);
            return Mixed(Dye,Sky,FMath::Clamp(Radius*6.,0.,1.));
        };
        for(int K=0;K<Rings;++K)
        {
            const double T0=double(K)/Rings,T1=double(K+1)/Rings;
            const double Far=1.-.66*T0,Near=1.-.66*T1,Over=Near+.024;
            const double Foot=K?.16:.12,High=.5+.32*T1;
            auto Curve=[](int J)
            {
                static constexpr double Point[]={0.,.16,.4,.64,.84,.945,1.};
                return Point[J];
            };
            Skin(Id,6,Steps,true,[&](int J,int I)
            {
                const double T=Curve(J);
                return On(I,FMath::Lerp(Far,Over,T),FMath::Lerp(Foot,High,T+.34*T*(1.-T)));
            },[&](int J,int I)
            {
                const double T=Curve(J);
                const Paint Deep=Mixed(Marine,GlassMid,.38+.49*T0);
                const Paint Rim=Mixed(GlassLit,Mint,.1+.48*T0);
                const Paint Dye=Mixed(Deep,Rim,.12+.88*T);
                return Gleam(I,FMath::Lerp(Far,Over,T),J==6?Mixed(Dye,GlassPale,.36):Dye);
            });
            Skin(Id,4,Steps,true,[&](int J,int I)
            {
                static constexpr double In[]={0.,.27,.5,.83,1.},Fall[]={0.,.03,.16,.9,1.};
                return On(I,FMath::Lerp(Over,Near,In[J]),FMath::Lerp(High,.16,Fall[J]));
            },[&](int J,int I)
            {
                const Paint Polish[]={Pearl,GlassPale,Mixed(GlassLit,GlassPale,.48),Teal,Marine};
                return Gleam(I,Near,Polish[J]);
            });
        }
        // The focus is round to the very centre, with a single pole.
        Skin(Id,9,Steps,true,[&](int J,int I)
        {
            const double A=J*Pi/18.;
            return On(I,.34*cos(A),.16+.84*sin(A));
        },[&](int J,int I)
        {
            const double T=J/9.,U=cos(J*Pi/18.);
            const Paint Blue=Mixed(GlassMid,GlassLit,FMath::SmoothStep(0.,.42,T));
            return Gleam(I,.34*U,Mixed(Blue,Pearl,FMath::SmoothStep(.32,1.,T)));
        });
    }

    // Smaller optics in the plinths and the gallery use the same
    // grinding pattern, held under a narrow gilt bead.
    void InspectionGlass(int Id,const FBay& F,V Heart,double R)
    {
        const bool Small=R<40.;
        const int Steps=Small?32:40;
        const FQuat Pose=F.Turn*Outward();
        Spin(Id,F.At(Heart),Pose,Steps,{{R+14.,-1.,Shade},{R+13.6,5.6,Chalk},{R+12.6,8.6,Carved},
            {R+10.6,10.,Carved},{R+8.6,10.4,Chalk},{R+7.8,9.6,Shade},{R+7.2,9.,Marine},
            {R+4.6,9.,Teal},{R+3.8,11.,Brass},{R+2.6,12.,Gilt},{R+1.,11.,Brass},
            {R-.2,8.2,Bronze},{R-1.4,2.,Marine}});
        Objective(Id,F.At(Heart+V(2,0,0)),Pose,R,Small?9.:13.,Small?1:2,Steps);
    }

    // Laid over the bead like the claws of a jeweller's setting.
    // Their feet are screwed into brass and their toes lap the glass.
    void LensSeat(int Id,V Heart,FQuat Pose)
    {
        Spin(Id,Heart,Pose,96,{{161.,-5.4,Bronze},{164.,-10.,Brass},{166.4,-11.2,Gilt},{169.,-10.,Brass},
            {170.4,-8.6,Bronze},{172.,-9.4,Marine},{174.4,-12.4,Brass},{176.,-13.,Gilt},
            {178.,-12.,Bronze},{182.,-12.,Teal},{184.,-13.,Gilt},{187.,-12.4,Brass},{189.,-9.,Bronze},
            {189.,-5.,Brass},{188.2,0.,Gilt},{189.,5.,Brass},{189.,9.,Bronze},{187.,12.4,Brass},
            {184.,13.,Gilt},{182.,12.,Teal},{178.,12.,Bronze},{176.,13.,Gilt},{174.4,12.4,Brass},
            {172.,9.4,Marine},{170.4,8.6,Bronze},{169.,10.,Brass},{166.4,11.2,Gilt},{164.,10.,Brass},{161.,5.4,Bronze}});
        for(double S:{-1.,1.})for(int K=0;K<8;++K)
        {
            const V D=Pose.RotateVector(Compass((K+.5)*Eighth)),Up=Pose.GetAxisZ()*S,Across=Up^D;
            Relief(Id,6,4,Up,[&](int J,int I)
            {
                static constexpr double Reach[]={186.6,184.,180.,174.,168.,161.,156.};
                static constexpr double Wide[]={4.,6.,7.2,5.8,5.,4.1,2.8};
                static constexpr double Rise[]={9.,12.4,14.4,13.,12.4,10.,8.6};
                const double U=.5*I-1.;
                return Heart+D*Reach[J]+Across*(U*Wide[J])+Up*(Rise[J]+2.8-6.2*U*U);
            },[](int,int I){return I==2?Gilt:I%2?Brass:Bronze;});
            Spin(Id,Heart+D*180.,S>0.?Pose:Pose*FQuat(V::ForwardVector,Pi),10,
                {{3.6,14.6,Bronze},{4.,17.4,Gilt},{3.,18.4,Bronze},{2.6,18.4,Teal},{0.,19.4,Mint,1,0.}});
        }
    }

    // The fixed circle is divided in forty-eight, with jewel bearings
    // at the eighth turns. Both scales are legible from the terrace.
    void OuterCircle(int Id,V Axle)
    {
        const FQuat Pose=Outward();
        Spin(Id,Axle,Pose,96,{{300.,0.,Brass},{300.,10.,Brass},{299.,14.6,Gilt},{296.6,17.,Gilt},
            {293.,17.4,Brass},{291.8,16.8,Bronze},{291.,15.6,Marine},{279.,15.6,Teal},{278.,17.,Bronze},
            {275.6,17.8,Gilt},{272.6,17.,Gilt},{270.,13.4,Brass},{270.,8.,Bronze},{270.,-8.,Bronze},
            {270.,-13.4,Brass},{272.6,-17.,Gilt},{275.6,-17.8,Gilt},{278.,-17.,Bronze},{279.,-15.6,Teal},
            {291.,-15.6,Marine},{291.8,-16.8,Bronze},{293.,-17.4,Brass},{296.6,-17.,Gilt},
            {299.,-14.6,Gilt},{300.,-10.,Brass},{300.,0.,Brass}});
        for(int K=0;K<48;++K)
        {
            const V D=Pose.RotateVector(Compass(K*Pi/24.)),Seat=Axle+D*285.;
            for(double S:{-1.,1.})
            {
                const V N=Pose.GetAxisZ()*S,Across=N^D;
                if(K%6==0)
                {
                    const Paint Jewel=K%12?GlassLit:Amber;
                    Spin(Id,Seat,S>0.?Pose:Pose*FQuat(V::ForwardVector,Pi),14,
                        {{10.2,14.4,Bronze},{10.,17.6,Brass},{8.4,19.8,Gilt},{6.6,18.8,Bronze},{6.6,18.8,Teal},
                        {5.2,21.,Jewel},{2.6,22.4,Mixed(Jewel,Pearl,.44)},{0.,22.6,Pearl,1,0.}});
                    continue;
                }
                const bool Long=K%3==0;
                const double Half=Long?5.7:3.8,Wide=Long?2.6:1.65;
                const Paint Dye=Long?Mint:Gilt;
                auto Tick=[&](int I,bool High)
                {
                    const int J=I%4;
                    return Seat+D*((Half+(High?0.:.64))*(J<2?1.:-1.))+
                        Across*((Wide+(High?0.:.64))*(J==0 || J==3?-1.:1.))+N*(High?17.4:15.2);
                };
                Pane(Id,Tick(0,true),Tick(1,true),Tick(2,true),Tick(3,true),Dye,Long?GlassLit:Brass);
                for(int J=0;J<4;++J)
                    Pane(Id,Tick(J,false),Tick(J+1,false),Tick(J+1,true),Tick(J,true),Bronze,Dye);
            }
        }
    }

    // A porcelain gimbal with a gilt wire inside each lip and a row of
    // flush-set lapis studs. The darker inner wall sets off the glass.
    void InnerCircle(int Id,V Axle,FQuat Pose)
    {
        Spin(Id,Axle,Pose,80,{{243.,0.,Shade},{243.,9.,Carved},{242.,12.6,Carved},{239.6,14.6,Carved},
            {237.,15.,Gilt},{236.,14.2,Bronze},{234.,14.,Carved},{229.,14.,Carved},{227.,14.6,Brass},
            {225.,15.,Gilt},{222.6,13.,Carved},{221.,9.,Shade},{221.,7.,Teal},{221.,-7.,Teal},
            {221.,-9.,Shade},{222.6,-13.,Carved},{225.,-15.,Gilt},{227.,-14.6,Brass},
            {229.,-14.,Carved},{234.,-14.,Carved},{236.,-14.2,Bronze},{237.,-15.,Gilt},
            {239.6,-14.6,Carved},{242.,-12.6,Carved},{243.,-9.,Carved},{243.,0.,Shade}});
        for(int K=0;K<16;++K)
        {
            const V Seat=Axle+Pose.RotateVector(Compass(K*Pi/8.))*231.6;
            for(double S:{-1.,1.})
                Spin(Id,Seat,S>0.?Pose:Pose*FQuat(V::ForwardVector,Pi),10,
                    {{4.8,13.3,Bronze},{5.2,15.3,Gilt},{3.7,16.4,Marine},{2.8,17.2,Azure},{0.,17.6,Mint,1,0.}});
        }
    }

    // The central sleeves of the two horizontal pivots are wider
    // than the upright pins and have an enamel sight band.
    void Pivot(int Id,V Axle,V Aim,double Lo,double Hi,bool Main)
    {
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Aim);
        const Paint Steel=Dim(Basalt,1.4);
        const double R=Main?11.:8.;
        Spin(Id,Axle,Pose,Main?20:14,{{0.,Lo,Bronze,1,Pi},{1.6*R,Lo,Bronze},{1.6*R,Lo,Bronze},{1.8*R,Lo+2.,Brass},{1.85*R,Lo+4.,Gilt},
            {1.66*R,Lo+6.,Brass},{1.14*R,Lo+7.6,Bronze},{R,Lo+9.,Brass},{R,Hi-9.,Brass},
            {1.14*R,Hi-7.6,Bronze},{1.66*R,Hi-6.,Brass},{1.85*R,Hi-4.,Gilt},{1.8*R,Hi-2.,Brass},
            {1.6*R,Hi,Bronze},{1.6*R,Hi,Bronze},{0.,Hi,Bronze,1,0.}});
        const double Mid=(Lo+Hi)*.5;
        if(Main)
            Spin(Id,Axle,Pose,24,{{10.,Mid-14.,Bronze},{17.6,Mid-12.,Gilt},{20.,Mid-9.,Steel},
                {21.,Mid-6.,Marine},{20.6,Mid-3.,Teal},{20.6,Mid+3.,Teal},{21.,Mid+6.,Marine},
                {20.,Mid+9.,Steel},{17.6,Mid+12.,Gilt},{10.,Mid+14.,Bronze}});
        else
            Spin(Id,Axle,Pose,14,{{7.6,Mid-4.,Bronze},{10.,Mid-2.4,Marine},{10.,Mid+2.4,Teal},{7.6,Mid+4.,Gilt}});
    }

    // Six long faces and six narrow arrises. A paler reflection
    // travels obliquely up each face and breaks at the girdles.
    void Beacon(int Id,V Stem)
    {
        static constexpr double Tier[][3]={
            {78.,1946.,.08},{81.,1966.,.14},{87.,2002.,.32},{94.,2044.,.46},
            {99.6,2082.,.64},{100.8,2093.,.85},{101.,2101.,.97},{100.5,2109.,.84},
            {98.,2124.,.53},{91.6,2160.,.64},{81.,2218.,.78},{70.,2274.,.61},
            {61.2,2314.,.76},{59.6,2322.,.93},{58.8,2331.,1.},{57.2,2340.,.94},
            {55.,2351.,.71},{49.,2380.,.75},{38.,2430.,.89},{24.,2494.,.94},
            {9.,2560.,.98},{0.,2600.,1.}};
        constexpr int Last=UE_ARRAY_COUNT(Tier)-1;
        auto Point=[&](int K,int J,int I)
        {
            const double A=K*Pi/3.,U=I*.125,Reach=Tier[J][0];
            const V End=FMath::Lerp(Compass(A),Compass(A+Pi/3.),.057+.886*U);
            const double Full=1.-FMath::Abs(2.*U-1.);
            return Stem+Lift(Tier[J][1])+(End+Compass(A+Pi/6.)*(Full*.042))*Reach;
        };
        for(int K=0;K<6;++K)
        {
            Skin(Id,Last,8,false,[&](int J,int I){return Point(K,J,I);},[&](int J,int I)
            {
                if(J==Last)return Pearl;
                const double U=I*.125,Light=Tier[J][2];
                const double Glint=FMath::Max(0.,1.-FMath::Abs(U-.52-.41*sin(.62*J+K))/.21);
                const Paint Dye=Glass(Light+.06*cos(K*Pi/3.)+.18*(U-.5));
                if(J==6 || J==14)return Mixed(Mint,Pearl,.74);
                const Paint Sky=Mixed(Dye,Azure,(1.-Light)*.42);
                return Mixed(Sky,Pearl,.24*Glint+(I==4?.18:0.));
            });
            Skin(Id,Last,2,false,[&](int J,int I)
            {
                const V A=Point(K,J,8),B=Point((K+1)%6,J,0);
                if(I!=1)return I?B:A;
                return (A+B)*.5+Compass((K+1)*Pi/3.)*(Tier[J][0]*.006);
            },[](int J,int I)
            {
                if(J==Last)return Pearl;
                return Mixed(Glass(Tier[J][2]),I==1?Pearl:Mint,I==1?.82:.46);
            });
        }
        Spin(Id,Stem,FQuat::Identity,48,{{86.,1948.,Bronze},{86.6,1952.,Brass},{85.,1956.,Gilt},
            {82.,1958.,Brass},{81.,1961.,Marine},{80.,1965.,Teal},{80.4,1967.,Bronze},{79.,1970.,Gilt},
            {75.,1971.,Brass},{65.,1968.,Bronze}});
    }

    // Two arms meet in a pointed eye and hold a turning lens over the deck.
    // Either arm alone still carries the crown, the crystal and the rings.
    void Tower()
    {
        constexpr double From=.07,To=1.4,Wide=420.,Tall=440.;
        constexpr int Blades=6;
        int Foot[2]={},Head[2]={};
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Plinth=Kit.Panel(Part::Masonry);
            Mass(Plinth,V(-85,S*300,RoofZ),V(205,S*506,790),Chalk);
            Rest(Plinth,{Deck[K],Deck[K+2]});
            Foot[K]=Kit.Panel(Part::Masonry);
            Arm(Foot[K],S,0,2);
            Kit.RestOn(Foot[K],Plinth);
            Head[K]=Kit.Panel(Part::Masonry);
            Arm(Head[K],S,2,4);
            Kit.RestOn(Head[K],Foot[K]);

            // A free-standing glass wing is two carved faces, back to back.
            const int Wing=Kit.Panel(Part::Glass);
            const V Root(60,S*470,800);
            for(int J=0;J<Blades;++J)
            {
                const double A=From+(J+.5)*(To-From)/Blades;
                const V Aim(0.,S*Wide*cos(A),Tall*sin(A));
                Kit.Block(Wing,Root+Aim*.565,V(12.,Aim.Size()*.44,36.),FQuat(V::ForwardVector,atan2(Aim.Z,Aim.Y)));
            }
            Kit.RestOn(Wing,Foot[K]);
            Fan(Wing,FBay(Root,0.),V(0),Wide,Tall,K?From:Pi-To,K?To:Pi-From,Blades,0.,4.6,true);
            Fan(Wing,FBay(Root,Pi),V(0),Wide,Tall,K?Pi-To:From,K?Pi-From:To,Blades,0.,4.6,true);

            if(!Ornate)continue;
            // The outer bearing belongs to the arm, so it stays with
            // its stone when the instrument is shot away.
            const FQuat Bearing(V::ForwardVector,-S*Pi*.5);
            const V Hub(60,S*497,1270);
            Spin(Foot[K],Hub,Bearing,32,{{34.,-14.,Marine},{36.,3.,Teal},{35.6,7.,Bronze},{33.,10.,Brass},
                {31.,10.6,Gilt},{28.,8.2,Bronze},{26.,8.,Marine},{23.,9.6,Teal},{21.,11.,Gilt},{0.,11.,Bronze,1,0.}});
            Boss(Foot[K],Hub+V(0,S*10.,0),Bearing,17.4,8.,Teal,GlassLit);
            // A dark foot and a moulded head go all the way round the plinth. The head is one slab.
            const V Block[]={V(-85,S*300,0),V(205,S*506,0)};
            const Paint Edge=Dim(Basalt,1.5),Hollow=Dim(Carved,.72);
            Cornice(Plinth,Block[0],Block[1],{{-1,679.4,Basalt},{4.6,679.4,Basalt},{4.6,679.4,Basalt},{4.6,688,Basalt},{4.6,688,Edge},{3.6,692.4,Edge},{1.4,695.4,Edge},{-1,696.4,Basalt}});
            Cornice(Plinth,Block[0],Block[1],{{-1,776.6,Hollow},{1.8,777.4,Dim(Carved,.8)},{2.6,780,Dim(Carved,.9)},{5.4,782.4,Carved},{5.4,782.4,Carved},{6,784,Carved},
                {6,790,Carved},{6,790,Carved},{4.2,792,Carved},{4.2,792,Carved},{-103,792,Carved}});
            InspectionGlass(Plinth,FBay(V(60,S*300,0),-S*Pi*.5),V(0,0,737),26);
        }

        const V Stem(60,0,0),Axle(60,0,1270);
        const int Crown=Kit.Panel(Part::Masonry);
        Mass(Crown,V(-30,-150,1866),V(150,150,1904),Carved);
        Eight(Crown,Stem,98,1904,1948);
        Rest(Crown,{Head[0],Head[1]});
        const int Gem=Kit.Panel(Part::Glass,220);
        Kit.Block(Gem,V(60,0,2028),V(72,72,82));
        Kit.Block(Gem,V(60,0,2200),V(56,56,90));
        Kit.Block(Gem,V(60,0,2380),V(33,33,90));
        Kit.RestOn(Gem,Crown);

        // The great ring is pinned between the arms. The two inside it turn on
        // pins of their own, so the lens looks up and a little to one side.
        const FQuat Yawed(V::UpVector,.55);
        const FQuat Swing=Yawed*Outward(),Tilt=Yawed*FQuat(V::RightVector,-.42)*Outward();
        const int Yoke=Kit.Panel(Part::Timber,200);
        Girdle(Yoke,Axle,Outward(),285,14);
        Rest(Yoke,{Foot[0],Foot[1]});
        const int Lens=Kit.Panel(Part::Glass,150);
        Girdle(Lens,Axle,Swing,232,10);
        for(int J=0;J<4;++J)Kit.Block(Lens,Axle,V(160,66.3,14),Tilt*FQuat(V::UpVector,J*Eighth));
        Kit.RestOn(Lens,Yoke);
        if(!Ornate)return;

        OuterCircle(Yoke,Axle);
        InnerCircle(Lens,Axle,Swing);
        LensSeat(Lens,Axle,Tilt);
        const V Trunnion=Yawed.GetAxisY();
        for(double S:{-1.,1.})
        {
            Pivot(Yoke,Axle,V(0,S,0),296.,364.,true);
            Pivot(Lens,Axle,Lift(S),240.,274.,false);
            Pivot(Lens,Axle,Trunnion*S,186.,224.,false);
        }
        Objective(Lens,Axle,Tilt,171,36,3,96);
        Objective(Lens,Axle,Tilt*FQuat(V::ForwardVector,Pi),171,36,3,96);

        const Paint Low=Dim(Brass,.65),High=Dim(Brass,1.25);
        // A gilded roll runs round the block, and a brass coronet flares out of it to hold the crystal.
        Cornice(Crown,V(-30,-150,0),V(150,150,0),{{-1,1878.4,Low},{3.2,1879.6,Brass},{5.4,1883.4,High},{5.4,1888.6,High},{3.2,1892.4,Brass},{-1,1893.6,Low}});
        Belt(Crown,Stem,90,{{-14,1903.4,Low},{2,1903.4,Low},{2,1903.4,Brass},{3.6,1907,High},{2.2,1910.6,Low},{2.2,1910.6,Low},{3.4,1919,Brass},{7,1929,Brass},{12,1937.6,High},
            {12,1937.6,Carved},{12.8,1941,Carved},{12,1946.4,Carved},{8.4,1950,Carved},{8.4,1950,Carved},{-90,1950,Carved}});
        // A pendant hangs straight over the great lens. Its turned collar sits just below the place where
        // the arms part.
        Spin(Crown,V(60,0,1867),FQuat(V::ForwardVector,Pi),14,{{17,13.6,Low},{26,15,Brass},{31.4,20,High},{30,24.6,Brass},{26.2,27,Low},{28,31,Brass},{28.4,35,High},{26.4,38,Brass},{20,38.6,Low}});
        Crystal(Crown,V(60,0,1868),V(0,0,-1),25,140,Glass(.2),GlassPale);
        Beacon(Gem,Stem);
        for(int J=0;J<4;++J)
        {
            const V D=Compass((J+.5)*Pi*.5);
            Crystal(Gem,Stem+D*66.+Lift(1946),D*.45+Lift(1),J%2?22:28,J%2?150:215,Glass(.15),GlassPale);
        }
        // The five colours once more, streaming from the crown downwind.
        const V Wind=Kit.Heading.UnrotateVector(V(.86,.51,0));
        const double Lee=atan2(Wind.Y,Wind.X);
        for(int K=0;K<5;++K)
        {
            const V D=Compass(Lee+(K-2)*.42),Knot=Stem+D*114.+Lift(1931);
            Bar(Crown,Knot-D*22.,Knot,2.6,Brass);
            Streamer(Crown,Knot,Wind,430.-36.*FMath::Abs(K-2),13,Spectrum[K]);
        }
    }

    // Carved rim, folded glass sides and a crust of salt just under the brim.
    // Its body is one box whose top is the brim. Order 0 is the driest vat.
    void Basin(int Id,V Foot,double Brim,double Below,int Order)
    {
        if(!Ornate)return;
        const FBay F(Foot,0.);
        const FQuat Level=FQuat::Identity;
        const Paint Low=Glass(.42-.2*Order),High=Glass(1.-.16*Order),Crust=Mixed(Carved,GlassLit,.42*Order);
        const Paint Hollow=Dim(Carved,.7),Edge=Dim(Basalt,1.5);
        Dress(Id,F,V(-107,-109,-20),V(107,109,Brim-6.),Flint);
        Cornice(Id,F.At(V(-118.4,-124,0)),F.At(V(118.4,119,0)),{{0,-20,Basalt},{0,18.6,Basalt},{0,18.6,Edge},{-2.6,22,Edge},{-2.6,22,Basalt},{-15.5,22,Basalt}});
        // The brim is one ring of stone. Its outer edge is worn round, and its top is the top of the body.
        Cornice(Id,F.At(V(-118,-120,0)),F.At(V(118,120,0)),{{-13,Brim-19.,Hollow},{-1,Brim-20.,Hollow},{-1,Brim-20.,Carved},{0,Brim-18.4,Carved},{0,Brim-4.,Carved},{-1,Brim-1.2,Carved},{-3.6,Brim,Carved},
            {-3.6,Brim,Carved},{-15,Brim,Carved},{-15,Brim,Hollow},{-15,Brim-4.,Hollow}});
        for(double S:{-1.,1.})for(double T:{-1.,1.})Planed(Id,F,V(S*104,T*106,18),V(S*118,T*120,Brim-18.5),Carved,2.4);
        // The risers between steps show their glass as well.
        Pleats(Id,FBay(Foot-V(0,109.5,0),-Pi*.5),104,19.6,Brim-18.5,7,Low,High);
        Pleats(Id,FBay(Foot+V(107.5,0,0),0.),104,FMath::Max(19.6,Below),Brim-18.5,7,Low,High);
        if(Order==2)Pleats(Id,FBay(Foot-V(107.5,0,0),Pi),104,19.6,Brim-18.5,7,Low,High);
        Sheet(Id,F.At(V(-103,-105,Brim-2.)),F.At(V(-103,105,Brim-2.)),F.At(V(103,105,Brim-2.)),F.At(V(103,-105,Brim-2.)),
            V::UpVector,Crust,Mixed(Crust,Carved,.5));
        // The salt dries into six-sided plates with raised rims.
        constexpr double Plates[][4]={{-52,-48,30,.1},{40,30,36,.4},{62,-62,20,.8}};
        for(const auto& P:Plates)
        {
            const V Seat=F.At(V(P[0],P[1],Brim-2.2));
            Cut(Id,Seat,Level,6,0.,1.9,P[2],P[2]-2.4,Crust,Carved,P[3]);
            Cut(Id,Seat,Level,6,1.9,.7,P[2]-2.4,P[2]-6.8,Carved,Mixed(Carved,Shade,.6),P[3]);
            Turned(Id,Seat,Level,.7,.7,P[2]-6.8,0.,Mixed(Carved,Shade,.6),Carved,6,P[3],P[3]+2.*Pi);
        }
        for(double S:{-1.,1.})
            Crystal(Id,F.At(V(S*88,90,Brim-3.)),V(-S*.2,-.15,1),11,34,High,Carved);
    }

    // Sea water rises behind the works and dries its way down three vats. They
    // climb in steps of 80 cm, so the salt route is a quiet way up to the
    // terrace beside the open stair.
    void Saltworks()
    {
        Kit.Stairs(V(560,-610,0),Pi,470,GalleryZ,220,Carved,Flint);
        // The balustrade stands on the ground. It closes the wedge below the
        // stair and stands 95 cm over the treads.
        const FQuat Rake=FQuat(V::UpVector,Pi)*FQuat(V::RightVector,-atan2(GalleryZ,470.));
        const V Over=Rake.GetAxisZ(),Middle(325,-731.5,170);
        const int Rail=Kit.Panel(Part::Masonry);
        Kit.Solid(Rail,Middle-Over*99.,V(290,11.5,176),Chalk,Rake);
        const FBay Plumb(V::ZeroVector,0.);
        Stone(Rail,Plumb,V(566,-744,-30),V(606,-715,110),Carved);
        Stone(Rail,Plumb,V(92,-746,-30),V(128,-717,452),Carved);

        const int Wall=Kit.Panel(Part::Masonry);
        Mass(Wall,V(-330,-745,-30),V(92,-709,316),Chalk);
        const int Hearth=Kit.Panel(Part::Masonry);
        Mass(Hearth,V(54,-709,-30),V(90,-500,316),Chalk);
        const int Terrace=Kit.Panel(Part::Floor);
        Mass(Terrace,V(-332,-747,316),V(90,-499,GalleryZ),Salt);
        Rest(Terrace,{Wall,Hearth,Side[0],Side[2]});
        // The gap beside this parapet is the last step of the salt route.
        const int Ledge=Kit.Panel(Part::Masonry);
        Breast(Ledge,V(-306,-745,GalleryZ),V(-130,-720,435));
        Kit.RestOn(Ledge,Terrace);
        // A glass shell closes the far end of the terrace. It is full cover in
        // the middle and lower at the wings, like the shell itself.
        const int Screen=Kit.Panel(Part::Glass,120);
        Kit.Block(Screen,V(-319,-622,428),V(12,60,88));
        for(double S:{-1.,1.})Kit.Block(Screen,V(-319,-622+S*87,397.5),V(12,27,57.5));
        Kit.RestOn(Screen,Terrace);

        constexpr double Centre[]={445,208,-29},Brim[]={100,180,260};
        int Vat[3]={};
        for(int K=0;K<3;++K)
        {
            const V Foot(Centre[K],-865,0);
            Vat[K]=Kit.Panel(Part::Masonry,200);
            Kit.Block(Vat[K],Foot+Lift(Brim[K]*.5-10.),V(118,120,Brim[K]*.5+10.));
            Basin(Vat[K],Foot,Brim[K],K?Brim[K-1]:0.,K);
        }
        const int Step=Kit.Panel(Part::Prop,150);
        Mass(Step,V(595,-925,-20),V(705,-805,40),Carved);
        for(int K:{0,1})
        {
            // Brine slips from lip to vat. It stops when either one breaks.
            const int Spill=Kit.Tether(Vat[K+1],Vat[K]);
            if(!Ornate)continue;
            const FBay Lip(V(Centre[K+1]+118.,-865,0),0.);
            const double Top=Brim[K+1]-1.,Fall=Top-Brim[K]-1.;
            const Paint Low=Dim(Brass,.65),High=Dim(Brass,1.25);
            Course(Spill,Lip,-36,36,{{-17,Top-6.,Low},{5,Top-6.,Low},{8,Top-8.4,Low},{10,Top-7.6,Brass},{10.8,Top-3.6,Brass},{9,Top+.2,High},{4,Top+2.,High},{-17,Top+2.,Brass},
                {-17,Top+2.,Low},{-17,Top-6.,Low}});
            // The brine runs over a rolled lip and falls clear of the lower brim, in one soft sheet.
            const double Run[][3]={{-15,Top+2.4,0},{4,Top+2.6,0},{10,Top+.6,0},{12.4,Top-6.,.02},{15.2,Top-.45*Fall,.12},{18.6,Top-Fall-2.,.27}};
            auto& Brine=Kit.Ribbon(Spill);
            const int First=Brine.P.Num();
            for(int J=0;J<5;++J)
                Sail(Spill,Lip.At(V(Run[J][0],31,Run[J][1])),Lip.At(V(Run[J][0],-31,Run[J][1])),Lip.At(V(Run[J+1][0],-31,Run[J+1][1])),Lip.At(V(Run[J+1][0],31,Run[J+1][1])),
                    Paint(0x8fe9de,.3f),Run[J][2],Run[J+1][2]);
            Soften(Brine,First);
        }
        if(!Ornate)return;

        // The handrail runs from newel to newel. It is no wider than they are, and ends inside both of them,
        // deeper than their planed arrises go.
        const V Seat=Middle+Over*78.6,Uphill=Rake.GetAxisX();
        Handrail(Rail,Seat-Uphill*247.,Seat+Uphill*309.,14.2,Over);
        for(int J=0;J<5;++J)
        {
            // Both faces step up with the stair, darkest at the foot. The first
            // vat covers the lowest place on the outer face.
            const V Mark=Middle+Rake.GetAxisX()*(J*100-200.)+Over*36.;
            for(double S:{-1.,1.})
                if(J || S>0.)
                    Stud(Rail,FBay(V(Mark.X,-731.5+S*11.5,Mark.Z),S*Pi*.5),V(1,0,0),22,27,9,4,0.,Glass(.15+J*.12),Glass(.6+J*.1));
        }
        Newel(Rail,V(566,-744,-30),V(606,-715,110));
        Newel(Rail,V(92,-746,-30),V(128,-717,452));
        Plaque(Rail,FBay(V(606,-729.5,0),0.),58);
        const FBay Sea(V(0,-745,0),-Pi*.5),Vault(V(54,-604.5,0),Pi),Aisle(V(0,-709,0),Pi*.5);
        Courses(Wall,Sea,-330,92);
        Quoin(Wall,V(-330,-745,0),-1.,-1.,-30,316);
        Roundel(Wall,Sea,V(0,-220,170),48);
        // Three fires boil the last brine at the blind end of the undercroft.
        const Paint Soot=Dim(Basalt,.75),Edge=Dim(Basalt,1.5);
        Planed(Hearth,Vault,V(-2,-102,-30),V(14,102,34),Basalt,2.8);
        Course(Hearth,Vault,-102,102,{{-2,107,Soot},{24,108,Soot},{24,108,Edge},{26,110.6,Edge},{26,110.6,Basalt},{26,124,Basalt},{26,124,Edge},{23.6,126.8,Edge},
            {23.6,126.8,Basalt},{14,129.6,Basalt},{6,135.6,Basalt},{-2,146,Basalt}});
        for(double Y:{-64.,0.,64.})Bezel(Hearth,FBay(Vault.At(V(0,Y,0)),Pi),25,33,108.6,6.5,6.4,Ember,Dim(Ember,.7));
        // The brine pipe runs out of the hearth. It lies in turned clamps, each on a plate of its own, and a
        // domed cap on a flange closes its free end.
        const FQuat Lengthwise=Aisle.Turn*FQuat(V::ForwardVector,-Pi*.5);
        const Paint Low=Dim(Brass,.65),High=Dim(Brass,1.25);
        Spin(Wall,Aisle.At(V(11,0,282)),Lengthwise,16,{{8,-60,Brass},{8,318,Brass},{8,318,Low},{12.2,319,Brass},{12.6,322,High},{9.6,324.2,Low},{6.4,327,Brass},
            {0,328.4,High,4,0.}},0.,2.*Pi,true);
        for(double Y:{290.,120.,-20.})
        {
            Planed(Wall,Aisle,V(-2,Y-6,267),V(3,Y+6,297),Basalt,1.4);
            Spin(Wall,Aisle.At(V(11,Y,282)),Lengthwise,16,{{7.4,-5,Soot},{10.6,-4.2,Basalt},{11.8,0,Edge},{10.6,4.2,Basalt},{7.4,5,Soot}});
        }
        Lantern(Terrace,V(-215,-604,316),9,16);
        Joists(Terrace,-326,52,316,{-540.,-672.});

        Checker(Terrace,-306,90,-720,-500,GalleryZ,4,3,Paint(0xc3cfce,.9f));
        const V Spread(-319,-622,352);
        Planed(Screen,FBay(Spread,0.),V(-15,-116,-13),V(15,116,-1),Wine,2.6);
        Fan(Screen,FBay(Spread,0.),V(0),108,170,0.,Pi,7,0.);
        Fan(Screen,FBay(Spread,Pi),V(0),108,170,0.,Pi,7,0.);
        Cornice(Step,V(595,-925,0),V(705,-805,0),{{-1,23,Dim(Wine,.7)},{2.2,24,Wine},{2.8,27.5,Dim(Wine,1.2)},{2.2,31,Wine},{-1,32,Dim(Wine,.7)}});
    }

    // The grinding shop. A lens six metres across shades its loft, and leans on
    // short front legs so the path can see its face.
    void Pavilion()
    {
        for(int& Id:Nook)Id=Kit.Panel(Part::Masonry);
        Mass(Nook[0],V(44,920,-30),V(80,1075,316),Chalk);
        Mass(Nook[0],V(-75,920,-30),V(44,956,316),Chalk);
        Mass(Nook[1],V(44,1285,-30),V(80,1440,316),Chalk);
        Mass(Nook[1],V(-180,1404,-30),V(44,1440,118),Chalk);
        Mass(Nook[1],V(-180,1404,118),V(-150,1440,250),Chalk);
        Mass(Nook[1],V(30,1404,118),V(44,1440,250),Chalk);
        Mass(Nook[1],V(-180,1404,250),V(44,1440,316),Chalk);
        Mass(Nook[2],V(-440,1404,-30),V(-180,1440,316),Chalk);
        Mass(Nook[2],V(-440,1180,-30),V(-404,1404,316),Chalk);
        Mass(Nook[3],V(-440,956,-30),V(-404,1180,316),Chalk);
        Mass(Nook[3],V(-440,920,-30),V(-285,956,316),Chalk);
        const int Door=Kit.Panel(Part::Masonry);
        Mass(Door,V(44,1075,262),V(80,1285,316),Chalk);
        Rest(Door,{Nook[0],Nook[1]});
        const int Alley=Kit.Panel(Part::Masonry);
        Mass(Alley,V(-285,920,262),V(-75,956,316),Chalk);
        Rest(Alley,{Nook[0],Nook[3]});

        Loft[0]=Kit.Panel(Part::Floor);
        Mass(Loft[0],V(-446,921,316),V(86,1180,GalleryZ),Salt);
        Rest(Loft[0],{Nook[0],Nook[3]});
        Loft[1]=Kit.Panel(Part::Floor);
        Mass(Loft[1],V(-446,1180,316),V(86,1446,GalleryZ),Salt);
        Rest(Loft[1],{Nook[1],Nook[2]});
        const int Fore=Kit.Panel(Part::Masonry);
        Breast(Fore,V(60,921,GalleryZ),V(86,1446,435));
        Breast(Fore,V(-60,921,GalleryZ),V(60,947,435));
        Rest(Fore,{Loft[0],Loft[1]});
        const int Aft=Kit.Panel(Part::Masonry);
        Breast(Aft,V(-446,921,GalleryZ),V(-420,1446,435));
        Breast(Aft,V(-420,921,GalleryZ),V(-300,947,435));
        Rest(Aft,{Loft[0],Loft[1]});
        const int Beyond=Kit.Panel(Part::Masonry);
        Breast(Beyond,V(-420,1420,GalleryZ),V(60,1446,435));
        Kit.RestOn(Beyond,Loft[1]);

        // Each pair of legs stands across both slabs.
        const V Crest(-180,1180,775);
        const FQuat Cant(V::RightVector,.5);
        const V Over=Cant.GetAxisZ();
        int Legs[2]={};
        for(int K:{0,1})
        {
            Legs[K]=Kit.Panel(Part::Timber);
            for(double S:{-1.,1.})
                Strut(Legs[K],V(K?-408:48,1180+S*222,334),V(K?-330:-20,1180+S*(K?135:140),K?848:678),11,Carved);
            Rest(Legs[K],{Loft[0],Loft[1]});
        }
        const int Canopy=Kit.Panel(Part::Roof);
        for(int J=0;J<4;++J)Kit.Block(Canopy,Crest+Over*2.,V(290,120,14),Cant*FQuat(V::UpVector,J*Eighth));
        Rest(Canopy,{Legs[0],Legs[1]});
        if(!Ornate)return;

        const FBay Path(V(80,1180,0),0.),Back(V(-440,1180,0),Pi),Far(V(-180,1440,0),Pi*.5),Lane(V(-180,920,0),-Pi*.5);
        Portal(Nook[0],Nook[1],Door,Path,105,-30,262);
        Portal(Nook[3],Nook[0],Alley,Lane,105,-30,262);
        Cordon(Door,Path,-118,118);
        Cordon(Alley,Lane,-118,118);
        Courses(Nook[0],Path,-260,-118);
        Courses(Nook[1],Path,118,260);
        Courses(Nook[0],Lane,118,260);
        Courses(Nook[3],Lane,-260,-118);
        Courses(Nook[3],Back,0,260);
        Courses(Nook[2],Back,-260,0);
        Courses(Nook[2],Far,0,260);
        Courses(Nook[1],Far,-260,0);
        Post(Nook[0],V(80,920,0),1.,-1.);
        Post(Nook[1],V(80,1440,0),1.,1.);
        Post(Nook[2],V(-440,1440,0),-1.,1.);
        Post(Nook[3],V(-440,920,0),-1.,-1.);
        for(int K:{0,1})Roundel(Nook[K],Path,V(0,Way(K)*175,172),34);
        Fan(Nook[3],Back,V(0,0,47),196,226,0.,Pi*.5,4);
        Fan(Nook[2],Back,V(0,0,47),196,226,Pi*.5,Pi,4);
        Casing(Nook[1],Far,-210,-30,118,250);
        Roundel(Nook[2],Far,V(0,124,172),40);
        const FBay Bench(V(-180,1404,0),-Pi*.5),Shelf(V(-404,1180,0),0.);
        Wainscot(Nook[2],Bench,-224,0,0);
        Wainscot(Nook[1],Bench,0,224,0);
        Wainscot(Nook[3],Shelf,-224,0,0);
        Wainscot(Nook[2],Shelf,0,224,0);
        Joists(Loft[0],-402,42,316,{1060.});
        Joists(Loft[1],-402,42,316,{1300.});
        Lantern(Loft[0],V(-60,1110,316),8,16);

        const Paint Tile(0xc3cfce,.9f);
        Checker(Loft[0],-420,60,947,1180,GalleryZ,5,2,Tile);
        Checker(Loft[1],-420,60,1180,1420,GalleryZ,5,2,Tile);
        const Paint Edge=Dim(Basalt,1.5);
        for(int K:{0,1})for(double S:{-1.,1.})
        {
            const V Seat(K?-406:46,1180+S*221,0),Half(17,17,0);
            Cornice(Legs[K],Seat-Half,Seat+Half,{{0,339,Basalt},{0,348.6,Basalt},{0,348.6,Edge},{-3,352,Edge},{-3,352,Basalt},{-17,352,Basalt}});
            // No leg bears on bare glass. A brass dish spreads its load on the underside of the lens. The ones
            // at the back are smaller, to stay clear of the ribs.
            const V Head=Cant.UnrotateVector(V(K?-330:-20,1180+S*(K?135:140),K?848:678)-Crest);
            const double Dish=K?17.2:21.6;
            Spin(Legs[K],Crest+Cant.RotateVector(V(Head.X,Head.Y,-8.)),Cant*FQuat(V::ForwardVector,Pi),16,
                {{Dish-1.2,-.6,Dim(Brass,.6)},{Dish,2.4,Dim(Brass,1.25)},{8,8.4,Dim(Brass,.8)}});
        }
        // The lens is flat below and lies in a carved ring, under a brass bead on either side.
        Mount(Canopy,Crest,Cant,284,305,16,8.7,8,Carved,40,0);
        Fresnel(Canopy,Crest+Over*6.,Cant,285,22,4,40);
        Turned(Canopy,Crest,Cant,-8.,-8.,0.,285.,GlassPale,GlassMid,40);
        // Eight ribs run from the ring to a turned boss with a lit eye. It is seen from the loft below.
        Spin(Canopy,Crest,Cant*FQuat(V::ForwardVector,Pi),16,{{32,7,Dim(Brass,.6)},{32,16,Brass},{29.6,19.4,Dim(Brass,1.25)},{25,20.4,Brass},{21.6,18,Dim(Brass,.6)},
            {21.6,18,Dim(Amber,.85)},{13,21.6,Amber},{0,23,Dim(Amber,1.15)}});
        for(int J=0;J<8;++J)
        {
            const double A=J*Eighth;
            Hewn(Canopy,Crest+Cant.RotateVector(Compass(A)*156.-Lift(11.5)),V(130,5,4.5),Carved,Cant*FQuat(V::UpVector,A),2.);
        }
    }

    // The gallery crosses the lane inside two brass lens rings. Bridge, ring and
    // rear stair are separate, so the lane can be opened or closed in play.
    void Crossing()
    {
        const int Bridge=Kit.Panel(Part::Floor);
        Mass(Bridge,V(-300,499,316),V(-60,920,GalleryZ),Board);
        Rest(Bridge,{Side[3],Nook[0],Nook[3]});
        const int Fore=Kit.Panel(Part::Masonry,160);
        Breast(Fore,V(-80,500,GalleryZ),V(-60,920,430));
        Kit.RestOn(Fore,Bridge);
        // The gap on this side is the head of the rear stair.
        const int Aft=Kit.Panel(Part::Masonry,160);
        Breast(Aft,V(-300,500,GalleryZ),V(-280,606,430));
        Breast(Aft,V(-300,794,GalleryZ),V(-280,920,430));
        Kit.RestOn(Aft,Bridge);

        // The rings pass 50 cm below the slab and three metres above it.
        const FQuat Across(V::ForwardVector,-Pi*.5);
        int Halo[2]={};
        for(int K:{0,1})
        {
            const V Heart(-180,K?860:560,462);
            Halo[K]=Kit.Panel(Part::Timber,130);
            Girdle(Halo[K],Heart,Across,187,10);
            Kit.RestOn(Halo[K],Bridge);
            if(!Ornate)continue;
            // The brass falls away to a liner of glass, whose two inner edges are left sharp. Six claws a side
            // reach over the joint.
            const Paint Low=Dim(Brass,.55),High=Dim(Brass,1.25),Deep=Glass(.35);
            Spin(Halo[K],Heart,Across,44,{{180.2,-7.2,Low},{182.8,-13,Brass},{195.3,-13,Brass},{195.3,-13,High},{198,-10.3,High},{198,-10.3,Brass},
                {198,10.3,Brass},{198,10.3,High},{195.3,13,High},{195.3,13,Brass},{182.8,13,Brass},{180.2,7.2,Low}},0.,2.*Pi,true);
            Spin(Halo[K],Heart,Across,44,{{180.6,7.6,Deep},{172.6,5.4,GlassPale},{172.6,5.4,GlassLit},{172.6,-5.4,GlassLit},{172.6,-5.4,GlassPale},{180.6,-7.6,Deep}});
            for(int J=0;J<12;++J)
                Claw(Halo[K],Heart,J%2?Across*FQuat(V::ForwardVector,Pi):Across,J/2*Pi/3.,3.,{{189.6,13,.1},{184.6,12.8,2.2},{179.8,7.2,3.2},{175.4,6.2,.3}});
            for(double S:{-1.,1.})Planed(Halo[K],FBay(V(-180,Heart.Y,328),0.),V(S*116,-8,-10),V(S*150,8,10),Wine,2.8);
        }
        // Each tie is a turned rod, and its flanges sit against both rings.
        const int Ties=Kit.Tether(Halo[0],Halo[1]);
        for(double S:{-1.,1.})Pin(Ties,V(-180+S*133.6,572,595.6),V(-180+S*133.6,848,595.6),4.4);

        const int Climb=Kit.Stairs(V(-770,700,0),0.,470,GalleryZ,188,Carved,Flint);
        const FQuat Rake(V::RightVector,-atan2(GalleryZ,470.));
        const V Over=Rake.GetAxisZ(),Middle(-535,805,170);
        const int Rail=Kit.Panel(Part::Masonry);
        Kit.Solid(Rail,Middle+Over*28.,V(290,10,50),Chalk,Rake);
        Stone(Rail,FBay(V::ZeroVector,0.),V(-812,791,-30),V(-772,819,104),Carved);
        Kit.RestOn(Rail,Climb);
        if(!Ornate)return;
        // The handrail begins inside the newel, and its upper end reaches a little past the wall below it. The
        // plate covers the corner of that wall behind the newel.
        const V Seat=Middle+Over*79.6,Uphill=Rake.GetAxisX();
        Handrail(Rail,Seat-Uphill*242.,Seat+Uphill*294.,13.7,Over);
        Newel(Rail,V(-812,791,-30),V(-772,819,104));
        Plaque(Rail,FBay(V(-812,805,0),Pi),61);
        for(int J=0;J<7;++J)Flag(Bridge,-280,-80,500+J*60,530+J*60,GalleryZ+.6,Plank);
        for(double X:{-276.,-84.})Planed(Bridge,FBay(V(X,0,316),0.),V(-8,500,-17),V(8,919,1),Wine,2.8);
    }

    // A swept pile of raked salt, about waist high.
    void Heap(V Foot,double Turn)
    {
        const int Id=Kit.Panel(Part::Prop,110);
        Eight(Id,Foot,66,-8,46);
        Kit.Block(Id,Foot+Lift(66),V(33,33,20),FQuat(V::UpVector,Turn));
        if(!Ornate)return;
        // It has slumped a little at the foot. The rake leaves soft furrows, deepest halfway up, and they
        // wind around the pile.
        constexpr double Slope[][2]={{90,-6},{83,7},{72,27},{58,47},{41,66},{23,83},{9,91.6},{0,94}};
        Skin(Id,7,18,true,[&](int J,int I)
        {
            const double Furrow=(I%2?1.:-1.)*.05*sin(J*Pi/7.);
            return Foot+Compass(Turn+(I+.22*J)*Pi/9.)*(Slope[J][0]*(1.+Furrow))+Lift(Slope[J][1]);
        },[&](int J,int I){return Mixed(Shade,Carved,FMath::Min(1.,.1+.2*J+(I%2?.24:0.)));});
        for(int J=0;J<3;++J)
        {
            const V D=Compass(Turn+J*2.1);
            Crystal(Id,Foot+D*66.+Lift(4),D*.5+Lift(1),12,46,GlassLit,GlassPale);
        }
        // The rake stands in the pile it was made with.
        const V Aside=Compass(Turn+2.6),Grip=Foot+Aside*74.+Lift(142);
        Bar(Id,Foot+Aside*22.+Lift(52),Grip,2.2,Wine);
        const V Along=Compass(Turn+2.6+Pi*.5);
        Hewn(Id,Grip,V(24,2.8,2.4),Board,FQuat(V::UpVector,Turn+2.6+Pi*.5),1.);
        const FQuat Teeth=FQuat::FindBetweenNormals(V::UpVector,(Aside*90.-Lift(52)).GetSafeNormal());
        for(int J=0;J<6;++J)Cut(Id,Grip+Along*(J*8.4-21.),Teeth,4,0.,10.,1.6,0.,Board,Board);
    }

    // The trade told in props. Every one that looks solid is solid.
    void Furnishings()
    {
        const FQuat Level=FQuat::Identity,Outdoors=Outward();
        // Hall: lens blanks wait on edge, sorted from dark melt to clear glass.
        const int Rack=Kit.Panel(Part::Prop);
        Kit.Block(Rack,V(285,330,38),V(100,30,42));
        // Gallery: the bench where finished lenses are tested.
        const int Bench=Kit.Panel(Part::Prop);
        Kit.Block(Bench,V(270,230,382),V(45,100,42));
        Kit.RestOn(Bench,Floor[1]);
        // Pavilion: the grindstone, and a finished lens crated for the harbour.
        const int Grinder=Kit.Panel(Part::Prop,120);
        Kit.Block(Grinder,V(-60,1330,43),V(55,50,47));
        const int Crate=Kit.Panel(Part::Prop);
        Kit.Block(Crate,V(-330,1060,378),V(50,50,38));
        Kit.RestOn(Crate,Loft[0]);

        // Forecourt: a great lens on its cradle, and cast glass on a pallet.
        // They stagger the open ground on either side of the path.
        const FBay Cradle(V(880,370,0),-.45),Pallet(V(850,-330,0),.3);
        const int Giant=Kit.Panel(Part::Glass,150);
        for(int J=0;J<4;++J)
            Kit.Block(Giant,Cradle.At(V(0,0,104)),V(12,88,36.4),Cradle.Turn*FQuat(V::ForwardVector,J*Eighth));
        Stone(Giant,Cradle,V(-34,-62,-14),V(34,62,24),Wine);
        const int Ingots=Kit.Panel(Part::Glass,150);
        Ingot(Ingots,Pallet,V(-62,-50,8),V(62,-3,52),GlassMid,GlassLit);
        Ingot(Ingots,Pallet,V(-57,3,8),V(57,50,52),GlassLit,GlassPale);
        Ingot(Ingots,Pallet,V(-45,-29,52),V(41,24,98),GlassDeep,GlassMid);
        Stone(Ingots,Pallet,V(-66,-55,-14),V(66,55,8),Wine);
        Heap(V(-1000,-240,0),.4);
        Heap(V(-900,120,0),1.7);
        if(!Ornate)return;

        const FBay Tray(V(285,330,0),0.),Table(V(270,230,GalleryZ),0.),Trestle(V(-60,1330,0),0.),Packed(V(-330,1060,GalleryZ),0.);
        Planed(Rack,Tray,V(-100,-30,-4),V(100,30,18),Wine,2.8);
        for(double S:{-1.,1.})
        {
            Planed(Rack,Tray,V(S*92,-29,17),V(S*100,29,80),Wine,2.);
            Planed(Rack,Tray,V(-93,S*22,64),V(93,S*29,72),Board,1.8);
        }
        for(int J=0;J<6;++J)
            Blank(Rack,Tray.At(V(-72+J*29,0,47)),Outdoors,29,6.2,Glass(J*.16),Glass(.2+J*.16),24);

        Planed(Bench,Table,V(-46,-101,72),V(46,101,84.6),Board,2.6);
        for(double S:{-1.,1.})Planed(Bench,Table,V(-40,S*78,0),V(40,S*90,73),Wine);
        Planed(Bench,Table,V(-7,-79,14),V(7,79,73),Flint);
        Planed(Bench,Table,V(-4,-90,83),V(4,90,89),Brass,1.6);
        const FQuat Lengthwise(V::ForwardVector,-Pi*.5);
        const Paint Low=Dim(Brass,.6),High=Dim(Brass,1.25);
        for(int J=0;J<3;++J)
        {
            // Each stands on a turned post, in a rolled ring. The glass is lit as if it bulged out on both sides.
            // The foot of a post closes on the brass rail, and its cup is filled up to the ring.
            constexpr double Size[]={13,19,15};
            const double R=Size[J],Bore=.86*R;
            const V Seat=Table.At(V(0,-58+J*50,89));
            Spin(Bench,Seat,Level,12,{{3.6,-1.3,Low},{3.1,1.6,High},{1.9,3.2,Brass},{3.4,7.2,Brass},{3,8.4,High},{0,8.6,Low,4,0.}});
            Spin(Bench,Seat+Lift(7.+R),Lengthwise,24,{{0,-3.4,GlassPale,4,Pi},{Bore,-1.2,GlassLit,1,Pi-.45},{Bore,-1.2,Low},{R,-2.8,High},
                {R,2.8,High},{Bore,1.2,Low},{Bore,1.2,GlassLit,1,.45},{0,3.4,GlassPale,4,0.}});
        }
        // A spirit lamp and its flame.
        Spin(Bench,Table.At(V(0,82,84)),Level,16,{{9,0,Dim(Basalt,.8)},{9.8,2.6,Basalt},{8.6,8,Dim(Basalt,1.4)},{5,12.4,Basalt},{5,12.4,Dim(Brass,.7)},{5.8,14.6,Dim(Brass,1.2)},{3.4,17,Brass},
            {3.4,17,Ember},{0,17.6,Ember}});
        Kit.Ignite(Bench,Kit.At(Table.At(V(0,82,100.3))),6.,24.);

        // The grindstone runs in a trough. That has a rim worn round by wet sleeves, and the water in it is
        // darkest beside the wood.
        Planed(Grinder,Trestle,V(-52,-26,-4),V(52,26,30),Wine,2.8);
        Cornice(Grinder,Trestle.At(V(-52,-26,0)),Trestle.At(V(52,26,0)),{{-1,27,Dim(Wine,.6)},{1.1,27.8,Dim(Wine,.75)},{1.7,30,Wine},{1.5,33.6,Dim(Wine,1.15)},{-.4,35,Dim(Wine,1.3)},
            {-3,35,Dim(Wine,1.2)},{-4.6,33.6,Wine},{-5,30,Dim(Wine,.5)}});
        for(double S:{-1.,1.})
        {
            Sheet(Grinder,Trestle.At(V(-48,S*22,32)),Trestle.At(V(48,S*22,32)),Trestle.At(V(48,0,32)),Trestle.At(V(-48,0,32)),V::UpVector,GlassDeep,GlassLit);
            Planed(Grinder,Trestle,V(-10,S*28,-4),V(10,S*38,62),Wine,2.4);
            Planed(Grinder,Trestle,V(-52,S*28.4,-4),V(52,S*37.6,10),Wine);
        }
        // The stone is worn a little hollow, and dark and shining with water where the glass is held to it.
        const V Hub=Trestle.At(V(0,0,52));
        const FQuat Aback=Lengthwise*FQuat(V::ForwardVector,Pi);
        Paint Wet=Dim(Flint,.8);
        Wet.Rough=.36f;
        Spin(Grinder,Hub,Lengthwise,36,{{10,-13,Flint,2},{36.4,-13,Shade},{36.4,-13,Shade},{39,-10.4,Shade},{38.1,0,Wet},{39,10.4,Shade},
            {36.4,13,Shade},{36.4,13,Shade},{10,13,Flint,2}},0.,2.*Pi,true);
        for(double S:{-1.,1.})
        {
            // A turned washer clamps it on either side. The axle leaves that by a hub, goes into the upright and
            // comes out of a bush on the far face, where it ends in a dome.
            const FQuat Away=S<0.?Aback:Lengthwise;
            const double Stop=S<0.?45.4:48.4;
            Spin(Grinder,Hub,Away,24,{{13.2,12.2,Low},{13.8,14,Brass},{12.6,15.6,High},{7.8,16.8,Dim(Brass,.8),2},{7.2,19.2,High,2},{4.5,20.4,Low,2},
                {4.5,20.4,Brass,2},{4.5,30,Dim(Brass,.7),2}});
            Spin(Grinder,Hub,Away,16,{{7.2,37.2,Low},{7.6,38.6,Brass},{6.9,39.8,High},{4.5,40.1,Low},{4.5,40.1,Brass},{4.5,Stop,Brass,1,Pi*.5},{0,Stop+1.6,High,4,0.}});
        }
        // The crank is forged in one piece: an eye on the axle, a flat arm with an easy double bend that is
        // slimmest in the middle, and a second eye. The arm is thinner than both, so it ends inside them. A
        // wooden knob is riveted into the second one, which is closed at the back.
        const V Handle(16,0,22),Askew(-.809,0,.588);
        Skin(Grinder,6,8,true,[&](int J,int I)
        {
            const double T=J/6.,A=I*Eighth,Stout=1.+.25*FMath::Square(2.*T-1.);
            return Hub+Handle*T+Askew*(1.8*sin(2.*Pi*T)+2.7*Stout*cos(A))-V(0.,42.5+1.9*Stout*sin(A),0.);
        },[](int,int){return Brass;});
        Spin(Grinder,Hub,Aback,16,{{6.1,39.7,Low},{7,40.8,Brass},{7,44.2,Brass},{6.1,45.1,High},{4,45.3,Low}});
        Spin(Grinder,Hub+Handle,Aback,12,{{0,39.9,Low,4,Pi},{4,40,Low},{5,40.9,Brass},{5,44.1,Brass},{4,45,High},{2.4,45.2,Low},
            {2.4,45.2,Dim(Wine,.6)},{3.4,45.8,Dim(Wine,.8)},{4.7,47.7,Wine},{4.6,49.3,Dim(Wine,1.15)},{2.9,50.7,Dim(Wine,1.3)},{0,51.2,Dim(Wine,1.3),4,0.}});

        // The frame on top hides the upper edges of the crate, so its corners and its battens are planed
        // upright.
        Planed(Crate,Packed,V(-48,-48,-1),V(48,48,62),Board,2.2,2);
        for(double S:{-1.,1.})
        {
            Planed(Crate,Packed,V(-50,S*24,-1),V(50,S*34,62.3),Wine,1.2,2);
            Planed(Crate,Packed,V(-50,S*42,60),V(50,S*50,74),Wine,2.);
            Planed(Crate,Packed,V(S*42,-43,60),V(S*50,43,74),Wine,2.);
        }
        // The finished lens travels in a brass rim, with a wedge in every corner of the crate to keep it still.
        const V Bed=Packed.At(V(0,0,62.5));
        Fresnel(Crate,Bed,Level,40,12,2,32);
        Spin(Crate,Bed,Level,32,{{41.8,-1,Low},{41.8,2.4,Brass},{40.1,4.7,High},{37.3,1.1,Low}});
        for(double S:{-1.,1.})for(double T:{-1.,1.})
        {
            auto Wedge=[&](double X,double Y,double Z){return Packed.At(V(S*X,T*Y,Z));};
            Chip(Crate,Wedge(42,25,71),Wedge(25,42,71),Wedge(42.2,42.2,71),V::UpVector,Dim(Board,1.2),Board);
            Sheet(Crate,Wedge(42,20,61.8),Wedge(20,42,61.8),Wedge(25,42,71),Wedge(42,25,71),V(-S,-T,.5),Dim(Board,.7),Board);
        }

        const V Eye=Cradle.At(V(0,0,104));
        const FQuat Facing=Cradle.Turn*Outdoors,Behind=Facing*FQuat(V::ForwardVector,Pi);
        Mount(Giant,Eye,Facing,84,93,12,3.2,3.2,Brass,36,8);
        Fresnel(Giant,Eye,Facing,85,17,3,36);
        Fresnel(Giant,Eye,Behind,85,17,3,36);
        // Two carved cheeks hold the lens upright, and a brass bolt goes through each.
        for(double S:{-1.,1.})
        {
            const V Ends[]={Cradle.At(V(S*22,0,0)),Cradle.At(V(S*-22,0,0))};
            Mould(Giant,Ends,false,{{61,23,Dim(Board,.7)},{61,32,Board},{58,42,Board},{52.6,48.6,Dim(Board,1.2)},{48,50,Dim(Board,1.2)},{44,47,Board},{43,38,Board},{43,23,Dim(Board,.7)}});
            for(double T:{-1.,1.})
                Spin(Giant,Cradle.At(V(T*22,S*52,35)),T<0.?Behind:Facing,12,{{4.4,-.5,Low},{4.2,1.2,High},{0,2.6,Brass,3,0.}});
        }
    }

    // One walk per chest in the same order, then the other ways in. Together
    // they cross every door, every flight and the bridge.
    void Sockets()
    {
        constexpr double L=GalleryZ,T=RoofZ;
        // Kiln hall, by the main gate.
        Kit.Chest(V(160,-398,0),Pi*.5,INDEX_NONE,TEXT("Observatory"));
        Kit.Walk({V(1650,0,0),V(700,0,0),V(432,0,0),V(290,-40,0),V(160,-262,0)});
        // Grinding shop, by its own door.
        Kit.Chest(V(-340,1180,0),0.,INDEX_NONE,TEXT("Grinding shop"));
        Kit.Walk({V(1250,1080,0),V(620,1180,0),V(62,1180,0),V(-204,1180,0)});
        // Testing gallery, by the salt stair and the terrace door.
        Kit.Chest(V(300,-398,L),Pi*.5,Floor[0],TEXT("Observatory"));
        Kit.Walk({V(1300,-700,0),V(760,-610,0),V(560,-610,0),V(90,-610,L),V(-180,-610,L),V(-180,-482,L),V(-180,-300,L),
            V(300,-262,L)});
        // Loft under the canopy, by the rear stair and the bridge.
        Kit.Chest(V(-180,1345,L),-Pi*.5,Loft[1],TEXT("Grinding shop"));
        Kit.Walk({V(-1400,700,0),V(-770,700,0),V(-300,700,L),V(-180,700,L),V(-180,920,L),V(-180,1209,L)});
        // Tower deck, by the main gate and both inner flights.
        Kit.Chest(V(330,-330,T),Pi*.5,Deck[0],TEXT("Observatory"));
        Kit.Walk({V(1650,0,0),V(700,0,0),V(432,0,0),V(300,-20,0),V(150,-225,0),V(-200,-225,0),V(-200,-345,0),
            V(-380,-345,0),V(-380,-235,0),V(-380,235,L),V(-380,345,L),V(-180,345,L),V(-180,-345,L),V(-380,-345,L),
            V(-380,-235,L),V(-380,235,T),V(-380,345,T),V(-180,345,T),V(-180,170,T),V(330,170,T),V(330,-194,T)});

        // Hall by the postern, then by the undercroft.
        Kit.Walk({V(-1200,361,0),V(-502,361,0),V(-160,361,0),V(-160,-200,0),V(100,-225,0),V(160,-262,0)});
        Kit.Walk({V(-1100,-605,0),V(-330,-605,0),V(-170,-605,0),V(-170,-482,0),V(-170,-300,0),V(60,-225,0),V(160,-262,0)});
        // Gallery over the bridge.
        Kit.Walk({V(-1400,700,0),V(-770,700,0),V(-300,700,L),V(-180,700,L),V(-180,482,L),V(-180,330,L),V(-180,-230,L),
            V(300,-262,L)});
        // Grinding shop from the lane, under the bridge.
        Kit.Walk({V(900,700,0),V(300,700,0),V(-180,700,0),V(-180,938,0),V(-180,1080,0),V(-204,1180,0)});
    }

    // Supports always come before the panels that rest on them.
    void Build()
    {
        Grounds();
        Furnace();
        Hall();
        Gallery();
        Roof();
        Tower();
        Saltworks();
        Pavilion();
        Crossing();
        Furnishings();
        Sockets();
    }
};
}

void Prism(FNightLandscape& Site,FVector Origin,double Yaw)
{
    PrismArt::FPrism(Site,Origin,Yaw).Build();
}
}
