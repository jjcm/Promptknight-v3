#include "NightChalet.h"
#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace ChaletArt
{
using Reef::V;
using Reef::FPaint;
using EPiece=ENightPart;

const FPaint Iron(0x3a3450,.42f,.58f),Soot(0x2a2136,.9f),Beam(0x6f3a38,.8f);
const FPaint Amber(0xffb148,.31f,.2f,.72f),Ember(0xff7a2c,.6f,0.f,2.f),Flame(0xffb83e,.6f,0.f,2.8f);
const FPaint Snow(0xf0f6ff,.88f),Lilac(0xb4c8ef,.86f),Ice(0xa5e6ff,.14f,.05f,.34f);
// The dark behind stacked wood. It is soot with the finish of timber, or the engraver would lay
// courses of stone in it.
const FPaint Dusk(0x2a2136,.85f);

static FPaint Tint(FPaint Paint,double Value)
{
    const float K=float(Value);
    Paint.Color=FLinearColor(Paint.Color.R*K,Paint.Color.G*K,Paint.Color.B*K,Paint.Color.A);
    return Paint;
}
// Part of the way from one paint to another, with its finish and its glow.
static FPaint Blend(const FPaint& From,const FPaint& To,double T)
{
    const float K=float(FMath::Clamp(T,0.,1.));
    return FPaint(FMath::Lerp(From.Color,To.Color,K),FMath::Lerp(From.Rough,To.Rough,K),FMath::Lerp(From.Metal,To.Metal,K));
}
// The same colour in wool. Its faint glow tells the engraver that a rug is neither brick nor flagstones.
static FPaint Woven(FPaint Dye)
{
    Dye.Color.A=.025f;
    Dye.Rough=.88f;
    return Dye;
}

// One ring of a turned form: its radius, its place on the axis and its paint. The same ring twice is
// a seam, where the light and the colour may break.
struct FRing{double R,Z;FPaint Paint;};

// A plan is drawn once in centimetres and then handed. Mirroring Y reverses
// each turn about X or Z, so the left-handed house is a proper building too.
// Structure goes through Solid, Strut, Wall, Block and Body on every host. Whatever
// else is here only paints, and is skipped where nothing can be rendered.
struct FJoinery
{
    FNightBuild Kit;
    const double Hand,Shift;
    const bool Draw;
    FJoinery(FNightLandscape& Site,V Base,double Yaw,double Side,double Setback)
        :Kit(Site,Base,Yaw),Hand(Side),Shift(Setback),Draw(FApp::CanEverRender()){}

    V Plan(V Spot) const {return V(Spot.X+Shift,Spot.Y*Hand,Spot.Z);}
    V At(V Spot) const {return Kit.At(Plan(Spot));}
    V Toward(V Way) const {return Kit.Turn().RotateVector(V(Way.X,Way.Y*Hand,Way.Z));}
    FQuat Roll(double A) const {return FQuat(V::ForwardVector,A*Hand);}
    FQuat Swing(double A) const {return FQuat(V::UpVector,A*Hand);}
    static FQuat Tilt(double A){return FQuat(V::RightVector,A);}

    int Panel(EPiece Type,std::initializer_list<int> Below={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(int Support:Below)Kit.RestOn(Id,Support);
        return Id;
    }
    void Solid(int Id,V Mid,V Half,FPaint Paint,FQuat R=FQuat::Identity){Kit.Solid(Id,Plan(Mid),Half,Paint,R);}
    void Block(int Id,V Mid,V Half,FQuat R=FQuat::Identity){Kit.Block(Id,Plan(Mid),Half,R);}
    void Box(int Id,V Mid,V Half,FPaint Paint,FQuat R=FQuat::Identity){if(Draw)Kit.Box(Id,Plan(Mid),Half,Paint,R);}
    // Any two opposite corners, the way the plans are dimensioned.
    void Wall(int Id,V Lo,V Hi,FPaint Paint){Solid(Id,(Lo+Hi)*.5,(Hi-Lo).GetAbs()*.5,Paint);}
    void Slab(int Id,V Lo,V Hi,FPaint Paint){Box(Id,(Lo+Hi)*.5,(Hi-Lo).GetAbs()*.5,Paint);}
    // The collider of a wall that is drawn in some other way.
    void Body(int Id,V Lo,V Hi){Block(Id,(Lo+Hi)*.5,(Hi-Lo).GetAbs()*.5);}
    void Rod(int Id,V From,V To,double Radius,FPaint Paint,int Sides=6)
    {
        const double Long=V::Dist(From,To);
        const V Axis=(To-From)/Long;
        Turned(Id,From,Axis,0.,Long,Radius,Radius,Paint,Sides);
        Spin(Id,From,Axis,Sides,{{0,0,Paint},{Radius,0,Paint}});
        Spin(Id,From,Axis,Sides,{{Radius,Long,Paint},{0,Long,Paint}});
    }
    void Climb(V Foot,double Yaw,double Run,double Rise,double Width,FPaint Treads,FPaint Stringer)
    {
        Kit.Stairs(Plan(Foot),Yaw*Hand,Run,Rise,Width,Treads,Stringer);
    }
    void Chest(V Foot,double Yaw,int Floor=INDEX_NONE){Kit.Chest(Plan(Foot),Yaw*Hand,Floor);}
    void Walk(std::initializer_list<V> Feet)
    {
        TArray<V> Route;
        for(const V& Foot:Feet)Route.Add(Plan(Foot));
        Kit.Walk(MoveTemp(Route));
    }

    // Planar quad facing Way, whichever hand the plan has.
    void Face(int Id,V P0,V P1,V P2,V P3,V Way,FPaint Paint)
    {
        if(!Draw)return;
        const V A=At(P0),B=At(P1),D=At(P2),E=At(P3);
        if((((B-A)^(D-A))|Toward(Way))>=0.)Kit.Art(Id).Quad(A,B,D,E,Paint);
        else Kit.Art(Id).Quad(E,D,B,A,Paint);
    }
    // Upright paint on a wall whose normal is Out (X or Y). Two triangles.
    void Patch(int Id,V Lo,V Hi,V Out,FPaint Paint)
    {
        const V Foot=FMath::Abs(Out.X)>.5?V(Lo.X,Hi.Y,Lo.Z):V(Hi.X,Lo.Y,Lo.Z);
        Face(Id,Lo,Foot,Hi,V(Lo.X,Lo.Y,Hi.Z),Out,Paint);
    }
    // A planar quad lit along Ways, one for each corner. It is a straight step of something round, and
    // the engraver still takes it for a flat board.
    void Bent(int Id,const V (&Spots)[4],const V (&Ways)[4],FPaint Paint)
    {
        if(!Draw)return;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        for(int I=0;I<4;++I)Mesh.Vertex(At(Spots[I]),Toward(Ways[I]),Paint);
        Wind(Mesh,K,K+1,K+2);
        Wind(Mesh,K,K+2,K+3);
    }
    // One straight band about Axis: cones, disks and cask staves. Its corners come in pairs that run
    // from end to end, so the engraver lays grain along them. It turns with the house as Spin does, and
    // the two meet corner to corner. Fade tints the end at Hi.
    void Turned(int Id,V Foot,V Axis,double Lo,double Hi,double R0,double R1,FPaint Paint,int Sides=8,double Fade=1.)
    {
        if(!Draw)return;
        auto& Mesh=Kit.Art(Id);
        const FPaint Far=Tint(Paint,Fade);
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Axis);
        for(int I=0;I<=Sides;++I)
        {
            const double A=I*UE_DOUBLE_TWO_PI/Sides;
            const V Out=Lie.RotateVector(V(cos(A),sin(A),0)),Way=Toward(Out*(Hi-Lo)+Axis*(R0-R1)).GetSafeNormal();
            Mesh.Vertex(At(Foot+Out*R0+Axis*Lo),Way,Paint);
            Mesh.Vertex(At(Foot+Out*R1+Axis*Hi),Way,Far);
            if(!I)continue;
            const int K=Mesh.P.Num()-4;
            Wind(Mesh,K,K+1,K+3);
            Wind(Mesh,K,K+3,K+2);
        }
    }

    // ---- Carving. Shapes and directions are those of the plan, whichever hand it has. --------------

    // Winds a triangle so that it looks the way its corners are lit.
    static void Wind(Reef::FReefMesh& Mesh,int A,int B,int D)
    {
        const V Way=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        if(Way.SizeSquared()<1.e-8)return;
        if((Way|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))>=0.)Mesh.Tri(A,B,D);
        else Mesh.Tri(A,D,B);
    }
    // A raised field inside four bevels. Rim goes round the foot of it, on any flat face.
    void Tablet(int Id,const V (&Rim)[4],V Out,double Cut,double High,FPaint Paint)
    {
        if(!Draw)return;
        const V Mid=(Rim[0]+Rim[1]+Rim[2]+Rim[3])*.25;
        V Inner[4];
        for(int K=0;K<4;++K)
        {
            const V A=(Rim[(K+1)%4]-Rim[K]).GetSafeNormal(),B=(Rim[(K+3)%4]-Rim[K]).GetSafeNormal();
            Inner[K]=Rim[K]+(A+B)*(Cut/FMath::Max(.2,(A^B).Size()))+Out*High;
        }
        for(int K=0;K<4;++K)
        {
            // The bevels that look up are bright, and those that look down lie in shade.
            const int Next=(K+1)%4;
            const double Rise=((Rim[K]+Rim[Next])*.5-Mid).GetSafeNormal().Z;
            Face(Id,Rim[K],Rim[Next],Inner[Next],Inner[K],Out,Tint(Paint,1.+.2*Rise));
        }
        Face(Id,Inner[0],Inner[1],Inner[2],Inner[3],Out,Paint);
    }
    // The same on a rectangle, between two opposite corners like Patch.
    void Panelled(int Id,V Lo,V Hi,V Out,FPaint Paint,double Cut=3.,double High=1.8)
    {
        const V Foot=FMath::Abs(Out.X)>.5?V(Lo.X,Hi.Y,Lo.Z):V(Hi.X,Lo.Y,Lo.Z);
        Tablet(Id,{Lo,Foot,Hi,Lo+Hi-Foot},Out,Cut,High,Paint);
    }
    void Lozenge(int Id,V Mid,V Out,double Wide,double High,FPaint Paint)
    {
        const V Along=FMath::Abs(Out.X)>.5?V(0,Wide,0):V(Wide,0,0),Rise(0,0,High);
        const double Small=FMath::Min(Wide,High);
        Tablet(Id,{Mid-Along,Mid-Rise,Mid+Along,Mid+Rise},Out,.17*Small,.5+.07*Small,Paint);
    }
    // One soft skin over a grid of points, lit as a whole. Form gives a corner by row and column, and
    // Tone its paint. It looks along column x row: columns run anticlockwise round a body and rows
    // climb it. A row drawn together into a point takes a single corner.
    template<class FForm,class FTone>
    void Skin(int Id,int Rows,int Cols,bool Closed,FForm&& Form,FTone&& Tone)
    {
        if(!Draw)return;
        auto& Mesh=Kit.Art(Id);
        const int Around=Closed?Cols:Cols+1,First=Mesh.P.Num(),Start=Mesh.I.Num();
        TArray<FIntPoint,TInlineAllocator<32>> Lines;    // the first corner of a row, and its stride
        for(int J=0;J<=Rows;++J)
        {
            const V Heart=Form(J,0);
            const bool Drawn=Heart.Equals(Form(J,Around/2),.001) && Heart.Equals(Form(J,Around-1),.001);
            Lines.Emplace(Mesh.P.Num(),Drawn?0:1);
            for(int I=0;I<(Drawn?1:Around);++I)Mesh.Vertex(At(Form(J,I)),V::ZeroVector,Tone(J,I));
        }
        auto Corner=[&](int J,int I){return Lines[J].X+Lines[J].Y*(I%Around);};
        auto Cell=[&](int A,int B,int D)
        {
            if(A==B || B==D || D==A)return;
            if(Hand>0.)Mesh.Tri(A,B,D);
            else Mesh.Tri(A,D,B);
        };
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
    // A form turned about Axis, with its rings listed from the foot to the head.
    void Spin(int Id,V Foot,V Axis,int Sides,std::initializer_list<FRing> Rings)
    {
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Axis);
        const FRing* Cut=Rings.begin();
        const int Count=int(Rings.size());
        for(int Low=0;Low+1<Count;)
        {
            // Each run between two seams is a skin of its own.
            int High=Low+1;
            while(High+1<Count && (Cut[High].R!=Cut[High+1].R || Cut[High].Z!=Cut[High+1].Z))++High;
            Skin(Id,High-Low,Sides,true,[&](int J,int I)
            {
                const FRing& Here=Cut[Low+J];
                const double A=I*UE_DOUBLE_TWO_PI/Sides;
                return Foot+Lie.RotateVector(V(Here.R*cos(A),Here.R*sin(A),Here.Z));
            },[&](int J,int){return Cut[Low+J].Paint;});
            Low=High+1;
        }
    }
    // What is worked on a sawn board besides its front: either edge, the back and the two ends.
    enum {Under=1,Over=2,Behind=4,Butt=8};
    // A board sawn to shape between two edges that run side by side, and seen along Out. Its edges are
    // planed off and lit along the curve, so that a scroll looks round. Deep is its thickness. The
    // bevel of a thin one goes right through.
    void Fret(int Id,TConstArrayView<V> Top,TConstArrayView<V> Low,V Out,double Deep,FPaint Paint,int Work=Under)
    {
        if(!Draw)return;
        auto& Mesh=Kit.Art(Id);
        const int Count=Top.Num();
        check(Count>1 && Count==Low.Num());
        const bool Thin=Deep<4.5;
        const double Bevel=Thin?Deep:2.;
        const TConstArrayView<V> Edges[]={Low,Top};
        // Square to an edge in the plane of the board, and away from the other edge.
        auto Side=[&](int E,int I)
        {
            return (Edges[E][FMath::Min(I+1,Count-1)]-Edges[E][FMath::Max(I-1,0)])^Out;
        };
        double Turn[2];
        for(int E:{0,1})Turn[E]=(Side(E,Count/2)|(Edges[E][Count/2]-Edges[1-E][Count/2]))<0.?-1.:1.;
        auto Away=[&](int E,int I){return (Side(E,I)*Turn[E]).GetSafeNormal();};
        // The front is drawn in by a bevel wherever an edge is worked.
        auto Rim=[&](int E,int I)
        {
            const double In=(Work&(E?Over:Under))?FMath::Min(Bevel,.4*V::Dist(Top[I],Low[I])):0.;
            return Edges[E][I]-Away(E,I)*In;
        };
        // Two rows of corners with a spare one between them. An odd number tells the engraver that a
        // bent edge is not the ring of a turned stone.
        // Lit gives the light of a corner in row One (0) or in row Two (1).
        auto Strip=[&](auto&& One,auto&& Two,auto&& Lit,FPaint Coat)
        {
            const int K=Mesh.P.Num();
            for(int I=0;I<=Count;++I)Mesh.Vertex(At(One(FMath::Min(I,Count-1))),Toward(Lit(FMath::Min(I,Count-1),0)),Coat);
            for(int I=0;I<Count;++I)Mesh.Vertex(At(Two(I)),Toward(Lit(I,1)),Coat);
            for(int I=1;I<Count;++I)
            {
                Wind(Mesh,K+I-1,K+Count+I,K+Count+I+1);
                Wind(Mesh,K+I-1,K+Count+I+1,K+I);
            }
        };
        Strip([&](int I){return Rim(1,I);},[&](int I){return Rim(0,I);},[&](int,int){return Out;},Paint);
        for(int E:{0,1})
        {
            if(!(Work&(E?Over:Under)))continue;
            // Light rolls over the bevel as it does over the arris of a squared timber, since a bracket
            // stands right beside its post.
            Strip([&](int I){return Rim(E,I);},[&](int I){return Edges[E][I]-Out*Bevel;},
                [&](int I,int Row){return (Out*(Row?.466:1.)+Away(E,I)*(Row?1.:.466)).GetSafeNormal();},Tint(Paint,1.2));
            if(!Thin)Strip([&](int I){return Edges[E][I]-Out*Bevel;},[&](int I){return Edges[E][I]-Out*Deep;},
                [&](int I,int){return Away(E,I);},Tint(Paint,E?1.:.8));
        }
        if(Work&Behind)Strip([&](int I){return Top[I]-Out*Deep;},[&](int I){return Low[I]-Out*Deep;},[&](int,int){return -Out;},Tint(Paint,.86));
        if(Work&Butt)for(int I:{0,Count-1})
            Face(Id,Top[I],Low[I],Low[I]-Out*Deep,Top[I]-Out*Deep,Top[I]-Top[I?I-1:1],Paint);
    }
    // A squared timber. Its four long arrises are planed off, so that each of them catches the light.
    void Hewn(int Id,V Mid,V Half,FPaint Paint,FQuat R=FQuat::Identity,double Cut=2.2)
    {
        if(!Draw)return;
        // Eight corners, anticlockwise as seen from the far end, and across which axis each is drawn in.
        static constexpr double Round[][4]={{1,-1,0,1},{1,1,0,1},{1,1,1,0},{-1,1,1,0},{-1,1,0,1},{-1,-1,0,1},{-1,-1,1,0},{1,-1,1,0}};
        auto& Mesh=Kit.Art(Id);
        const int L=Half.X>=Half.Y && Half.X>=Half.Z?0:Half.Y>=Half.Z?1:2,M=(L+1)%3,N=(L+2)%3;
        const double Arris=FMath::Min3(Cut,.5*Half[M],.5*Half[N]);
        const V Root=Plan(Mid);
        auto Spot=[&](int K,double Far)
        {
            const double* Lie=Round[K%8];
            V P=V::ZeroVector;
            P[L]=Far*Half[L];
            P[M]=Lie[0]*(Half[M]-Lie[2]*Arris);
            P[N]=Lie[1]*(Half[N]-Lie[3]*Arris);
            return Kit.At(Root+R.RotateVector(P));
        };
        auto Side=[&](int K,FPaint Coat){Mesh.Quad(Spot(K,-1.),Spot(K+1,-1.),Spot(K+1,1.),Spot(K,1.),Coat);};
        auto End=[&](double Far)
        {
            const int K=Mesh.P.Num();
            V Way=V::ZeroVector;
            Way[L]=Far;
            for(int J=0;J<8;++J)
            {
                Mesh.Vertex(Spot(J,Far),Kit.Turn(R).RotateVector(Way),Paint);
                if(J>1)Wind(Mesh,K,K+J-1,K+J);
            }
        };
        // The engraver looks for the rest of a timber right next to each of its faces.
        End(-1.);
        Side(0,Paint);
        Side(2,Paint);
        End(1.);
        Side(4,Paint);
        Side(6,Paint);
        // A planed arris keeps a crease along either side, but the light rolls over it in between. Its
        // corners lean by 20 degrees. The engraver would not take a face for a board beyond 21.
        for(int K:{1,3,5,7})
        {
            const int First=Mesh.P.Num();
            const V Lean=(Spot(K,0.)-Spot(K+1,0.)).GetSafeNormal()*.36;
            Side(K,Tint(Paint,1.24));
            for(int J=0;J<4;++J)Mesh.N[First+J]=(Mesh.N[First+J]+Lean*(J%3?-1.:1.)).GetSafeNormal();
        }
    }
    void Hew(int Id,V Lo,V Hi,FPaint Paint,double Cut=2.2){Hewn(Id,(Lo+Hi)*.5,(Hi-Lo).GetAbs()*.5,Paint,FQuat::Identity,Cut);}
    // A bar between two panes. It lies on the glass with Half to either side and is not half as broad in
    // front, High above that. The light rolls over it. Its ends belong inside the frame.
    void Rib(int Id,V From,V To,V Out,double Half,double High,FPaint Paint)
    {
        if(!Draw)return;
        auto& Mesh=Kit.Art(Id);
        const V Side=((To-From)^Out).GetSafeNormal();
        const int K=Mesh.P.Num();
        for(int J=0;J<8;++J)
        {
            const bool Front=J%4==1 || J%4==2;
            const double S=J%4<2?-1.:1.;
            Mesh.Vertex(At((J<4?From:To)+Side*(S*Half*(Front?.45:1.))+Out*(Front?High:0.)),Toward(Front?Out:Side*S),Tint(Paint,Front?1.06:.8));
        }
        for(int J=0;J<3;++J)
        {
            Wind(Mesh,K+J,K+J+1,K+J+5);
            Wind(Mesh,K+J,K+J+5,K+J+4);
        }
    }
    // A moulding that juts out of a wall, such as a sill. Along reaches from its middle to one end.
    // Section starts and stops inside the wall, over the top, down the front and back below: how proud
    // each corner is and how high. Every edge in the open is eased by Cut, round both ends as well. The
    // three long faces are flat and take their grain, and the light turns on the arris between them.
    void Nosing(int Id,V Mid,V Along,V Out,const FVector2D (&Section)[4],double Cut,FPaint Paint)
    {
        if(!Draw)return;
        auto& Mesh=Kit.Art(Id);
        const V Way=Along.GetSafeNormal();
        const double Long=Along.Size();
        const int First=Mesh.P.Num();
        auto Aim=[&](int K){return (Section[K+1]-Section[K]).GetSafeNormal();};
        auto Look=[&](int K){return V(0,0,Aim(K).X)-Out*Aim(K).Y;};
        // Where face K starts (0) or stops (1), short of the next one but not of the wall.
        auto Line=[&](int K,int E){return Section[K+E]+Aim(K)*(E?(K<2?-Cut:0.):(K?Cut:0.));};
        // A corner of the end, drawn in from both faces that meet there.
        auto Cheek=[&](int K)
        {
            const FVector2D A=(Section[(K+3)%4]-Section[K]).GetSafeNormal(),B=(Section[(K+1)%4]-Section[K]).GetSafeNormal();
            if(K==0 || K==3)return Section[K]+(K?B:A)*Cut;
            return Section[K]+(A+B)*(Cut/FMath::Max(.2,FMath::Abs(A.X*B.Y-A.Y*B.X)));
        };
        auto Spot=[&](FVector2D P,double Far){return Mid+Way*Far+Out*P.X+V(0,0,P.Y);};
        // Ten corners at each end: one of the end itself, then the two of a face, and so on in turn.
        for(double S:{-1.,1.})for(int J=0;J<10;++J)
        {
            const int K=J/3;
            if(J%3)Mesh.Vertex(At(Spot(Line(K,J%3-1),S*(Long-Cut))),Toward(Look(K)),Tint(Paint,1.16));
            else Mesh.Vertex(At(Spot(Cheek(K),S*Long)),Toward(Way*S),Paint);
        }
        auto Cell=[&](int A,int B,int D,int E)
        {
            Wind(Mesh,First+A,First+B,First+D);
            Wind(Mesh,First+A,First+D,First+E);
        };
        for(int S:{0,10})
        {
            Cell(S,S+3,S+6,S+9);
            for(int K=0;K<3;++K)Cell(S+3*K,S+3*K+1,S+3*K+2,S+3*K+3);
            for(int K:{3,6})Wind(Mesh,First+S+K-1,First+S+K,First+S+K+1);
        }
        for(int K:{2,5})Cell(K,K+10,K+12,K+2);
        for(int K=0;K<3;++K)
            Face(Id,Spot(Line(K,0),Cut-Long),Spot(Line(K,0),Long-Cut),Spot(Line(K,1),Long-Cut),Spot(Line(K,1),Cut-Long),Look(K),
                Tint(Paint,1.+.12*Look(K).Z));
    }
    // A hand rail. Everyone who ever leaned on it has worn its two upper edges round. They turn over in
    // two steps with the light running on across them, and each step still takes its grain.
    void Worn(int Id,V Lo,V Hi,FPaint Paint)
    {
        if(!Draw)return;
        const V Mid=(Lo+Hi)*.5,Half=(Hi-Lo).GetAbs()*.5,Rise=V::UpVector;
        const bool Crosswise=Half.Y>Half.X;
        const V Along=Crosswise?V(0,Half.Y,0):V(Half.X,0,0),Aside=Crosswise?V::ForwardVector:V::RightVector;
        const double Wide=Crosswise?Half.X:Half.Y,High=Half.Z;
        // Half of its section from the underside to the top. Then the angle at which each face of that is
        // lit, along its lower side and along its upper one.
        const FVector2D Section[]={{Wide-2.6,-High},{Wide,2.6-High},{Wide,High-3.6},{Wide-1.05,High-1.05},{Wide-3.6,High}};
        static constexpr double Look[][2]={{-65,-25},{0,0},{2.5,42.5},{47.5,87.5}};
        constexpr int Corners=UE_ARRAY_COUNT(Section);
        auto Spot=[&](double S,int I,double Far){return Mid+Aside*(S*Section[I].X)+Along*Far+Rise*Section[I].Y;};
        auto Ray=[&](double S,double Steep)
        {
            const double A=FMath::DegreesToRadians(Steep);
            return Aside*(S*cos(A))+Rise*sin(A);
        };
        for(double S:{-1.,1.})for(int I=0;I+1<Corners;++I)
        {
            const V Lower=Ray(S,Look[I][0]),Upper=Ray(S,Look[I][1]);
            Bent(Id,{Spot(S,I,-1.),Spot(S,I,1.),Spot(S,I+1,1.),Spot(S,I+1,-1.)},{Lower,Lower,Upper,Upper},I==1?Paint:Tint(Paint,1.24));
        }
        for(int I:{0,Corners-1})
        {
            const V Way=Rise*(I?1.:-1.);
            Bent(Id,{Spot(-1.,I,-1.),Spot(-1.,I,1.),Spot(1.,I,1.),Spot(1.,I,-1.)},{Way,Way,Way,Way},Paint);
        }
        // Each end is a fan, up one side of the section and down the other.
        auto& Mesh=Kit.Art(Id);
        for(double Far:{-1.,1.})
        {
            const int K=Mesh.P.Num();
            for(int J=0;J<2*Corners;++J)
            {
                Mesh.Vertex(At(J<Corners?Spot(1.,J,Far):Spot(-1.,2*Corners-1-J,Far)),Toward(Along.GetSafeNormal()*Far),Paint);
                if(J>1)Wind(Mesh,K,K+J-1,K+J);
            }
        }
    }
    // The same timber, and the body of the box it was cut from.
    void Strut(int Id,V Mid,V Half,FPaint Paint,FQuat R=FQuat::Identity,double Cut=2.2)
    {
        Block(Id,Mid,Half,R);
        Hewn(Id,Mid,Half,Paint,R,Cut);
    }
    // A square one from point to point, Half as thick to either side. Both ends belong inside the
    // timbers that it joins.
    void Brace(int Id,V From,V To,double Half,FPaint Paint)
    {
        const V Way=To-From;
        Hewn(Id,(From+To)*.5,V(.5*Way.Size(),Half,Half),Paint,FRotationMatrix::MakeFromXZ(V(Way.X,Way.Y*Hand,Way.Z),V::UpVector).ToQuat());
    }
    // A bar of iron drawn out along a line in one plane, which Side is square to. It thins from Root to
    // Tip and ends blunt. The other end is open and belongs inside something.
    void Forged(int Id,TConstArrayView<V> Line,V Side,double Root,double Tip,FPaint Paint,int Sides=5)
    {
        const int Last=Line.Num()-1;
        Skin(Id,Last+1,Sides,true,[&](int J,int I)
        {
            if(J>Last)return Line[Last]+(Line[Last]-Line[Last-1]).GetSafeNormal()*(.7*Tip);
            const V Way=(Line[FMath::Min(J+1,Last)]-Line[FMath::Max(J-1,0)]).GetSafeNormal();
            const double A=I*UE_DOUBLE_TWO_PI/Sides;
            return Line[J]+(Side*cos(A)+(Way^Side)*sin(A))*FMath::Lerp(Root,Tip,double(J)/Last);
        },[&](int J,int){return Tint(Paint,.85+.5*J/Last);});
    }
    // A strap hinge beaten out of one bar. It is broadest at its Heel, which turns on the pin, and drawn
    // out to a round tip. The edges are hammered over, so light rolls off the flat of it on every side.
    void Strap(int Id,V Heel,V Tip,V Out,double Half=8.5)
    {
        // Once round it from the heel: a share of its length, how much less that is in half breadths, and
        // how far across.
        static constexpr double Outline[][3]={{0,0,-1},{.5,0,-.9},{1,1.1,-.78},{1,.32,-.48},{1,0,0},{1,.32,.48},{1,1.1,.78},{.5,0,.9},{0,0,1}};
        // Each round of corners lies further in, by a share of the way to the middle. Then how proud it is
        // of the door, and its light. The first is let into the wood and the last is a single point.
        static constexpr double Beat[][3]={{0,-.3,.8},{.09,1.1,1.3},{.3,1.9,1.06},{1,2.1,1}};
        const V Way=Tip-Heel,Aside=(Out^Way).GetSafeNormal()*Half;
        const double End=Half/Way.Size();
        Skin(Id,3,int(UE_ARRAY_COUNT(Outline)),true,[&](int J,int I)
        {
            if(J==3)return Heel+Way*.45+Out*Beat[J][1];
            const double U=Outline[I][0]-Outline[I][1]*End;
            const V Edge=Heel+Way*U+Aside*Outline[I][2],Heart=Heel+Way*FMath::Clamp(U,.8*End,1.-.8*End);
            return FMath::Lerp(Edge,Heart,Beat[J][0])+Out*Beat[J][1];
        },[&](int J,int){return Tint(Iron,Beat[J][2]);});
    }
    // A forged plate on a wall, half round at both ends, with a bolt in each of them.
    void Plate(int Id,V Mid,V Out,double Half,double High,double Proud)
    {
        // No corner lies level with the middle, so both flanks of it are straight. Its rim is worn bright.
        constexpr int Round=12;
        const V Aside=V::UpVector^Out;
        Skin(Id,3,Round,true,[&](int J,int I)
        {
            if(J==3)return Mid+Out*Proud;
            const double A=(I+.5)*UE_DOUBLE_TWO_PI/Round,R=J<2?Half:Half-1.3;
            return Mid+Aside*(R*cos(A))+V(0,0,R*sin(A)+(2*I<Round?1.:-1.)*(High-Half))+Out*(J==0?0.:J==1?Proud-1.3:Proud);
        },[&](int J,int){return Tint(Iron,J==0?.6:J==1?1.5:1.);});
        for(double S:{-1.,1.})
            Spin(Id,Mid+Out*Proud+V(0,0,S*(High-3.)),Out,6,{{1.5,0,Iron},{1.1,.9,Tint(Iron,1.5)},{0,1.2,Tint(Iron,1.5)}});
    }
    // A wrought arm that holds a lantern off a wall. It springs from below, bows over and curls up
    // again. A cord hangs in the dip between, Reach away from Wall and level with it. The foot of the arm
    // comes through a plate that is Proud of the wall and has its middle at Heart.
    void Crook(int Id,V Wall,V Out,double Reach,double Proud=5.2,double Heart=-11.5)
    {
        if(!Draw)return;
        // How far out in shares of the reach and in centimetres, and how high. The scroll turns by much
        // the same from each of its places to the next.
        static constexpr double Bends[][3]={{0,-3,-15},{0,1.3,-13.3},{.168,0,-10.3},{.357,0,-2.7},{.49,0,.4},{.65,0,1.8},{.82,0,1.35},{.96,0,.35},{1,3.1,-.1},
            {1,5.3,.65},{1,6.9,2.5},{1,7.35,4.7},{1,6.6,6.9},{1,4.8,8.2},{1,2.7,8.25},{1,1.1,7.2},{1,.45,5.4},{1,.9,3.8}};
        TArray<V,TInlineAllocator<20>> Line;
        for(const auto& Bend:Bends)Line.Add(Wall+Out*(Bend[0]*Reach+Bend[1])+V(0,0,Bend[2]));
        Forged(Id,Line,Out^V::UpVector,3.,1.3,Iron,6);
        // The cord goes into a bead on it.
        Spin(Id,Wall+Out*Reach+V(0,0,.1),(Out-V(0,0,.09)).GetSafeNormal(),8,{{1.9,-2.4,Iron},{3.3,0,Tint(Iron,1.5)},{1.9,2.4,Iron}});
        Plate(Id,Wall+V(0,0,Heart),Out,4.6,11.,Proud);
    }
    // A block of stone or ice with the edge of its top struck off. One that juts out shows its
    // underside too. Any other rests on something.
    void Ashlar(int Id,V Lo,V Hi,FPaint Paint,double Cut=2.4,bool Juts=false)
    {
        if(!Draw)return;
        auto& Mesh=Kit.Art(Id);
        const V Root=Plan((Lo+Hi)*.5),Half=(Hi-Lo).GetAbs()*.5;
        auto Spot=[&](int K,double In,double Z)
        {
            return Kit.At(Root+V((K%4<2?1.:-1.)*(Half.X-In),(K%4==1 || K%4==2?1.:-1.)*(Half.Y-In),Z));
        };
        for(int K=0;K<4;++K)
        {
            Mesh.Quad(Spot(K,0,-Half.Z),Spot(K+1,0,-Half.Z),Spot(K+1,0,Half.Z-Cut),Spot(K,0,Half.Z-Cut),Paint);
            Mesh.Quad(Spot(K,0,Half.Z-Cut),Spot(K+1,0,Half.Z-Cut),Spot(K+1,Cut,Half.Z),Spot(K,Cut,Half.Z),Tint(Paint,1.2));
        }
        Mesh.Quad(Spot(0,Cut,Half.Z),Spot(1,Cut,Half.Z),Spot(2,Cut,Half.Z),Spot(3,Cut,Half.Z),Paint);
        if(Juts)Mesh.Quad(Spot(3,0,-Half.Z),Spot(2,0,-Half.Z),Spot(1,0,-Half.Z),Spot(0,0,-Half.Z),Paint);
    }
    // Corners around a log. The engraver only draws the rings of a tree on a cut with more than eight.
    static constexpr int Bole=11;
    // No tree is quite round. This is how much of its radius a log along Axis fills towards Way. It is
    // the same from one end of the log to the other.
    static double Burl(V Mid,V Axis,V Way)
    {
        const V Heart=Mid-Axis*(Mid|Axis);
        const double Seed=.37*Heart.X+.61*Heart.Y+.29*Heart.Z,A=atan2(Way.Z,Way.X+Way.Y);
        return .96+.025*sin(2.*A+Seed)+.015*sin(3.*A-1.7*Seed);
    }
    // The sawn end of a round log, which stands Long out of whatever holds it. R is the furthest that
    // any side of it reaches, so two that touch never run into each other.
    void LogEnd(int Id,V Mid,V Axis,double R,double Long,FPaint Wood)
    {
        // A cut with rings has to be less than 46 cm across.
        const double Cut=FMath::Min(.9*R,22.6);
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Axis);
        auto Spot=[&](int I,double Reach,double Far)
        {
            const double A=I*UE_DOUBLE_TWO_PI/Bole;
            const V Way=Lie.RotateVector(V(cos(A),sin(A),0));
            return Mid+Way*(Reach*Burl(Mid,Axis,Way))+Axis*Far;
        };
        // A long one shows its bark before the edge is struck off.
        const int Bends=Long>8.?2:1;
        Skin(Id,Bends,Bole,true,[&](int J,int I){return J==Bends?Spot(I,Cut,Long):Spot(I,R,J?Long-3.:0.);},
            [&](int J,int){return Tint(Wood,Bends==1?.9:J==0?.62:J==1?.82:1.1);});
        Skin(Id,1,Bole,true,[&](int J,int I){return J?Mid+Axis*Long:Spot(I,Cut,Long);},[&](int,int){return Tint(Wood,1.06);});
    }
    // The bark of a log between two such ends, which it meets corner to corner. Mid is its middle, and
    // Half reaches from there to one end. From and To count corners, seen from the other end, for as far
    // round as it shows. They come in pairs from end to end, so it takes the grain of one long timber.
    void Bark(int Id,V Mid,V Half,double R,int From,int To,FPaint Wood)
    {
        const V Axis=-Half.GetSafeNormal();
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Axis);
        auto Aim=[&](double K)
        {
            const double A=K*UE_DOUBLE_TWO_PI/Bole;
            return Lie.RotateVector(V(cos(A),sin(A),0));
        };
        Drape(Id,To-From,1,Aim(.5*(From+To)),[&](int J,int I)
        {
            const V Way=Aim(From+J);
            return Mid+Half*(2.*I-1.)+Way*(R*Burl(Mid,Axis,Way));
        },[&](int J,int){return Tint(Wood,J%(To-From)?.96+.08*Aim(From+J).Z:.6);},true);
    }
    // A tongue of fire. It bellies low down, sways back and licks over by Lean at its tip. In a shallow
    // hearth it is only Deep times as thick as it is wide.
    void Blaze(int Id,V Foot,double Tall,double R,V Lean,double Deep=1.)
    {
        // How high each ring stands, how broad it is, and its share of the lean.
        static constexpr double Tongue[][3]={{0,.5,0},{.17,1,-.1},{.4,.8,-.3},{.7,.38,.1},{1,0,1}};
        const FPaint Dyes[]={Ember,Blend(Ember,Flame,.6),Flame,Flame,Tint(Flame,1.1)};
        Skin(Id,4,6,true,[&](int J,int I)
        {
            const double A=I*UE_DOUBLE_PI/3.,Girth=Tongue[J][1]*R;
            return Foot+V(cos(A)*Girth*Deep,sin(A)*Girth,Tongue[J][0]*Tall)+Lean*Tongue[J][2];
        },[&](int J,int){return Dyes[J];});
    }
    // A stud with four soft facets on a lozenge, which reaches Along and Rise from its middle.
    void Stud(int Id,V Mid,V Along,V Rise,V Out,double High,FPaint Paint)
    {
        const double Turn=((Along^Rise)|Out)<0.?-1.:1.;
        Skin(Id,1,4,true,[&](int J,int I)
        {
            return J?Mid+Out*High:Mid+(I%2?Rise*(I==1?Turn:-Turn):Along*(I?-1.:1.));
        },[&](int J,int){return Tint(Paint,J?1.1:.86);});
    }
    // An edelweiss in low relief: a star of soft petals, a smaller one turned half a step, and a heart.
    // A small flower does with one star.
    void Edelweiss(int Id,V Mid,V Out,double R,FPaint Petal,FPaint Heart)
    {
        const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Out);
        const int Stars=R<15.?1:2;
        for(int Star=0;Star<Stars;++Star)
        {
            const double Reach=Star?.6*R:R,Base=Star?.09*R:0.;
            Skin(Id,2,14,true,[&](int J,int I)
            {
                const bool Notch=I%2>0;
                const double A=(I+Star)*UE_DOUBLE_PI/7.,Far=Reach*(J==0?(Notch?.44:1.):J==1?(Notch?.3:.55):0.);
                return Mid+Lie.RotateVector(V(cos(A)*Far,sin(A)*Far,Base+R*(J==0?0.:J==1?(Notch?.04:.12):.1)));
            },[&](int J,int I){return Tint(Petal,(I%2?.74:J?1.:1.05)*(Star?1.05:.94));});
        }
        Spin(Id,Mid+Out*((.09*Stars-.01)*R),Out,7,{{.2*R,0,Tint(Heart,.7)},{.15*R,.08*R,Heart},{0,.11*R,Tint(Heart,1.15)}});
    }

    // ---- Snow and ice -----------------------------------------------------------------------------

    // A bank of snow on the ground. It is never quite round.
    void Mound(int Id,V Mid,V Size,FPaint Paint)
    {
        static constexpr double Fall[][2]={{1.,-.14},{.85,.38},{.54,.81},{0.,1.}};
        Skin(Id,3,18,true,[&](int J,int I)
        {
            const double A=I*UE_DOUBLE_PI/9.,Reach=Fall[J][0]*(1.+.09*sin(2.*A+.01*Mid.X)+.05*sin(3.*A+1.));
            return Mid+Size*V(cos(A)*Reach,sin(A)*Reach,Fall[J][1]);
        },[&](int J,int){return J?Paint:Blend(Paint,Lilac,.8);});
    }
    // Snow that settled on something flat. Long and Wide reach from its middle to the rims, which are
    // rounded and hang over by Droop. It is High in the middle and never quite even.
    void Drift(int Id,V Mid,V Long,V Wide,double High,double Droop,int Rows,int Cols,double Seed)
    {
        const double Soft=FMath::Min(High+Droop,.45*FMath::Min(Long.Size(),Wide.Size()));
        // Two rows lie close to each rim and the others share what is between them.
        auto Place=[Soft](int K,int Count,double Reach)
        {
            const int Near=FMath::Min(K,Count-K);
            if(2*K==Count)return 0.;
            if(Near<2)return (K<Near+1?-1.:1.)*(1.-(Near?.28*Soft/Reach:0.));
            return (1.-1.1*Soft/Reach)*(2.*(K-2.)/(Count-4.)-1.);
        };
        auto Lift=[](int K,int Count)
        {
            const int Near=FMath::Min(K,Count-K);
            return Near==0?0.:Near==1?.78:Near==2 && Count>4?.95:1.;
        };
        Drape(Id,Rows,Cols,V::UpVector,[&](int J,int I)
        {
            const double U=Place(J,Rows,Long.Size()),W=Place(I,Cols,Wide.Size()),Full=Lift(J,Rows)*Lift(I,Cols);
            const double Swell=Full>0.?(High+Droop)*Full*(1.+.12*sin(Seed+2.6*J+1.7*I)):-.35*Droop*(1.+sin(1.7*Seed+2.1*J-1.3*I));
            return Mid+Long*(U*(1.-.04*W*W))+Wide*(W*(1.-.04*U*U))+V(0,0,Swell-Droop);
        },[&](int J,int I)
        {
            // What a boot can reach stays white, because a footstep reads it.
            const int Near=FMath::Min3(J,Rows-J,FMath::Min(I,Cols-I));
            return Near==0?Lilac:Near==1?Blend(Snow,Lilac,.2):Snow;
        });
    }
    // Snow caught on the plinth of a wall. From and To lie on the outer rim, and Out leaves the wall.
    void Ledge(int Id,V From,V To,V Out)
    {
        static constexpr double Lie[][2]={{.7,-1.8},{-2.8,2.9},{-4.6,7.}};
        const int Rows=FMath::Max(2,FMath::RoundToInt32(V::Dist(From,To)/68.));
        Drape(Id,Rows,2,Out+V::UpVector,[&](int J,int I)
        {
            const double Full=(J==0 || J==Rows?.4:1.)*(1.+.35*sin(1.9*J+.013*(From.X+From.Y)));
            return FMath::Lerp(From,To,double(J)/Rows)+Out*Lie[I][0]+V(0,0,Lie[I][1]*(I?Full:1.));
        },[](int,int I){return I?Snow:Lilac;});
    }
    // Its root is open and belongs inside the snow.
    void Icicle(int Id,V Root,double Long,double R)
    {
        Spin(Id,Root,V::UpVector,5,{{0,-Long,Tint(Ice,1.2)},{.46*R,-.52*Long,Ice},{R,0,Blend(Ice,Snow,.55)}});
    }
    // Soft surface with shared normals. Way leaves the front of its middle cell. One that goes on
    // Beyond its rows gives their shape too, so the light runs on into the panel next to it. From column
    // Pole on, the last row is a single corner, and what lies above that closes round it in a fan.
    // Returns the first corner. The others follow row by row.
    template<class FShape,class FShade>
    int Drape(int Id,int Rows,int Cols,V Way,FShape&& Shape,FShade&& Shade,bool Beyond=false,int Pole=INDEX_NONE)
    {
        if(!Draw)return INDEX_NONE;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Row=Cols+1;
        TArray<V,TInlineAllocator<64>> Grid;
        for(int J=-1;J<=Rows+1;++J)for(int I=0;I<=Cols;++I)Grid.Add(At(Shape(Beyond?J:FMath::Clamp(J,0,Rows),I)));
        auto Node=[&](int J,int I){return Grid[(J+1)*Row+FMath::Clamp(I,0,Cols)];};
        auto Normal=[&](int J,int I){return ((Node(J+1,I)-Node(J-1,I))^(Node(J,I+1)-Node(J,I-1))).GetSafeNormal();};
        const bool Flip=(Normal(Rows/2,Cols/2)|Toward(Way))<0.;
        const int Last=Pole==INDEX_NONE?Cols:Pole,Tip=First+Rows*Row+Last;
        for(int J=0;J<=Rows;++J)for(int I=0;I<=(J<Rows?Cols:Last);++I)
        {
            // Where the corners of a rim run together there is nothing to tell its slope.
            const V Lean=Normal(J,I)*(Flip?-1.:1.);
            Mesh.Vertex(Node(J,I),Lean.IsZero()?Toward(Way).GetSafeNormal():Lean,Shade(J,I));
            if(J==Rows || I==Cols)continue;
            const int A=First+J*Row+I,B=A+Row,D=B+1,E=A+1;
            if(J==Rows-1 && I>=Last)
            {
                if(Flip)Mesh.Tri(A,Tip,E);
                else Mesh.Tri(A,E,Tip);
                continue;
            }
            if(Flip){Mesh.Tri(A,B,D);Mesh.Tri(A,D,E);}
            else{Mesh.Tri(A,D,B);Mesh.Tri(A,E,D);}
        }
        return First;
    }

    // Round log courses on the weather side, with a dark joint between any two. A log is laid as pairs
    // of corners from end to end, so the engraver wraps the grain of one long timber around it.
    void Logs(int Id,V From,V To,double Lo,double Hi,int Count,V Out,FPaint Paint)
    {
        if(!Draw)return;
        // Height within the course, how far that stands out of the wall, and its light.
        static constexpr double Belly[][3]={{0,1,.68},{.08,4.8,.9},{.26,7.4,1.},{.52,8,1.06},{.77,7.2,1.1},{.93,4.6,.98},{1,1,.7}};
        constexpr int Steps=UE_ARRAY_COUNT(Belly);
        auto& Mesh=Kit.Art(Id);
        const double High=(Hi-Lo)/Count;
        for(int K=0;K<Count;++K)
        {
            const int First=Mesh.P.Num();
            for(int I=0;I<Steps;++I)
            {
                const double* Above=Belly[FMath::Min(I+1,Steps-1)];
                const double* Below=Belly[FMath::Max(I-1,0)];
                const V Way=(Out*((Above[0]-Below[0])*High)-V::UpVector*(Above[1]-Below[1])).GetSafeNormal();
                for(const V& End:{From,To})
                    Mesh.Vertex(At(V(End.X,End.Y,Lo+(K+Belly[I][0])*High)+Out*Belly[I][1]),Toward(Way),Tint(Paint,Belly[I][2]*(K%2?.95:1.04)));
                if(!I)continue;
                const int A=First+2*I-2;
                Wind(Mesh,A,A+1,A+3);
                Wind(Mesh,A,A+3,A+2);
            }
        }
    }
    // Paper lantern on a cord. Hook is a point on the part that carries it. Eye is the iron cup that the
    // cord comes out of, for one that hangs from timber.
    void Lantern(int Id,V Hook,double Cord,double R,uint32 Hue,bool Eye=true)
    {
        if(!Draw)return;
        const V Core=Hook-V(0,0,Cord+R*1.25),Up=V::UpVector;
        // Its light stands where the paper is drawn, whichever hand the house has.
        Kit.Kindle(Id,At(Core),R,Hue);
        const FPaint Paper(Hue,.52f,0.f,1.5f),Heart(0xffc45e,.46f,0.f,2.5f);
        const FPaint Edge=Tint(Iron,1.6),Dark=Tint(Iron,.6);
        Turned(Id,Hook,Up,.06*R-Cord,0.,1.7,1.7,Iron,6);
        if(Eye)Spin(Id,Hook,Up,8,{{1.6,-3.6,Dark},{3.2,-3.,Edge},{3.9,.6,Iron}});
        // The paper glows from its middle and dims towards both ends. The two hoops that hold it out
        // show as thin dark lines, and it is drawn in a little there.
        const int Round=R<20.?16:24;
        auto Lit=[&](double Warm,double Light){return Tint(Blend(Paper,Heart,Warm),Light);};
        Spin(Id,Core,Up,Round,{{.5*R,-1.02*R,Lit(0,.7)},{.76*R,-.78*R,Lit(.3,.94)},{.915*R,-.47*R,Lit(.45,.96)},{.922*R,-.415*R,Lit(.45,.56)},
            {.95*R,-.36*R,Lit(.55,.96)},{R,0,Lit(1,1.02)},{.945*R,.36*R,Lit(.55,.95)},{.916*R,.415*R,Lit(.45,.55)},{.905*R,.47*R,Lit(.45,.94)},
            {.745*R,.79*R,Lit(.3,.9)},{.5*R,1.02*R,Lit(0,.64)}});
        // People look up at a lantern, so its foot is an iron ring round a floor that is lit as well. A
        // drop of iron hangs from the middle of that.
        Spin(Id,Core,Up,Round,{{0,-1.1*R,Lit(.6,.95)},{.44*R,-1.055*R,Lit(.15,.8)}});
        Spin(Id,Core,Up,Round,{{.4*R,-1.06*R,Dark},{.47*R,-1.135*R,Iron},{.64*R,-1.05*R,Edge},{.52*R,-.95*R,Dark}});
        Spin(Id,Core,Up,6,{{0,-1.34*R,Iron},{.08*R,-1.27*R,Edge},{.035*R,-1.18*R,Iron},{.11*R,-1.06*R,Iron}});
        // The cap is dark below, rolls over its brim and runs up to the cord in one curve.
        Spin(Id,Core,Up,Round,{{.5*R,.97*R,Dark},{.73*R,.985*R,Iron},{.7*R,1.07*R,Edge},{.31*R,1.2*R,Iron},{1.5,1.37*R,Iron}});
    }
    // An amber light sits through the wall, so one set of joinery serves the
    // street and the room. T is half the wall. Motif<0 leaves shutters off.
    void Window(int Id,V Mid,V Out,double Wide,double High,double T,FPaint Frame,FPaint Leaf,int Motif)
    {
        if(!Draw)return;
        // The section of the casing, from the wall in to the pane: how far each line of it lies outside
        // the pane, how proud it is of the wall, and the light of the face that starts there. Every
        // second face is an arris. It goes back far enough to close the joints between round logs, and
        // the pane stands clear of the rough stones in some of the other walls.
        static constexpr double Mould[][3]={{11.6,-8.5,.88},{10.2,3.7,1.2},{8.35,6.25,1.04},{4.4,8,1.2},{1.9,7.55,.9},{-1.5,4.2,0}};
        const bool Gable=FMath::Abs(Out.X)>.5;
        auto Size=[Gable](double Along,double Depth,double Up){return Gable?V(Depth,Along,Up):V(Along,Depth,Up);};
        // The way out of the pane on each side of it: below, then round by the right.
        const V Beyond[]={-V::UpVector,Size(1,0,0),V::UpVector,Size(-1,0,0)};
        const double Reach=Wide-1.5,Tall=High-1.5,Bar=High*.2;
        auto& Mesh=Kit.Art(Id);
        for(double Side:{1.,-1.})
        {
            const V Way=Out*Side;
            auto Spot=[&](double Along,double Rise,double Proud){return Mid+Size(Along,0,Rise)+Way*(T+Proud);};
            auto Corner=[&](int I,int K)
            {
                const double Past=Mould[I][0];
                return Spot((K%4==1 || K%4==2?1.:-1.)*(Wide+Past),(K%4>1?1.:-1.)*(High+Past),Mould[I][1]);
            };
            // Square to face I on side K of the pane.
            auto Look=[&](int I,int K)
            {
                return (Beyond[K]*(Mould[I+1][1]-Mould[I][1])+Way*(Mould[I][0]-Mould[I+1][0])).GetSafeNormal();
            };
            // It is mitred at the corners. The three broad faces are flat, and the light turns from one to
            // the next on the arris between them. The outer ones are bright above and the inner one below.
            for(int I=0;I<5;++I)for(int K=0;K<4;++K)
            {
                const V Near=Look(I%2?I-1:I,K),Far=Look(I%2?I+1:I,K);
                Bent(Id,{Corner(I,K),Corner(I,K+1),Corner(I+1,K+1),Corner(I+1,K)},{Near,Near,Far,Far},
                    Tint(Frame,Mould[I][2]+(I==4?-.08:.08)*(K==2?1.:K==0?-1.:0.)));
            }
            // The pane is brightest where its two glazing bars cross. Light falls off from there at one
            // even rate, so the only folds in it lie behind the bars.
            const int First=Mesh.P.Num();
            for(int Row=0;Row<3;++Row)for(int Col=0;Col<3;++Col)
            {
                const double Near=(Row==1?.5:0.)+(Col==1?.5:0.);
                FPaint Light=Tint(Amber,.86+.14*Near);
                Light.Color.A*=float(.92+.24*Near);
                Mesh.Vertex(At(Spot((Col-1)*Reach,Row==1?Bar:(Row-1)*Tall,4.2)),Toward(Way),Light);
                if(!Row || !Col)continue;
                const int K=First+3*Row+Col;
                Wind(Mesh,K-4,K-3,K);
                Wind(Mesh,K-4,K,K-1);
            }
            // They run on into the casing, which slopes back from the pane.
            Rib(Id,Spot(-Reach-5.,Bar,4.),Spot(Reach+5.,Bar,4.),Way,3.,3.1,Frame);
            Rib(Id,Spot(0,-Tall-5.,4.),Spot(0,Tall+5.,4.),Way,3.5,3.7,Frame);
            Nosing(Id,Spot(0,-High,0),Size(Wide+16.,0,0),Way,{{-8.5,-7},{11.5,-10},{12.5,-14},{-8.5,-19.8}},1.5,Frame);
        }
        if(Motif<0)return;
        // A carved brow over the window. It covers the top of the casing.
        TArray<V,TInlineAllocator<12>> Brow,Lintel;
        for(int K=-4;K<=4;++K)
        {
            const double A=K/4.;
            Lintel.Add(Mid+Size(A*(Wide+12.),0,High+4.5)+Out*(T+9.));
            Brow.Add(Mid+Size(A*(Wide+12.),0,High+14.+12.*(1.-A*A))+Out*(T+9.));
        }
        Fret(Id,Brow,Lintel,Out,17.5,Leaf,Over|Butt);
        // Shutters are boards with a raised field, folded back against the wall.
        for(int S:{-1,1})
        {
            const V Hinge=Mid+Size(S*(Wide*1.5+11.),0.,0.)+Out*(T+7.),Half=Size(Wide*.5,0.,High+6.),Slant=Size(Wide*.5,0.,-High-6.);
            const V Rim[]={Hinge-Half,Hinge+Slant,Hinge+Half,Hinge-Slant};
            for(int K=0;K<4;++K)
                Face(Id,Rim[K],Rim[(K+1)%4],Rim[(K+1)%4]-Out*7.,Rim[K]-Out*7.,(Rim[K]+Rim[(K+1)%4])*.5-Hinge,Tint(Leaf,K==2?1.1:.88));
            Tablet(Id,Rim,Out,3.2,1.6,Leaf);
            const V Front=Hinge+Out*1.7;
            if(Motif==0)Lozenge(Id,Front,Out,Wide*.24,High*.36,Frame);
            else if(Motif==1)for(int K:{-1,1})Lozenge(Id,Front+V(0,0,K*High*.5),Out,Wide*.25,Wide*.25,Frame);
            else for(int K:{-1,1})Panelled(Id,Front-Size(Wide*.34,0,4.4-K*High*.55),Front+Size(Wide*.34,0,4.4+K*High*.55),Out,Frame,1.8,1.4);
        }
    }
    // Foot is the centre of the end that stands on something. The staves bend twice, and a round hoop
    // lies over either bend. At the chime they show how thick they are, and the head is let in behind it.
    void Cask(int Id,V Foot,V Axis,double Length,double R,FPaint Stave,int Sides=13)
    {
        if(!Draw)return;
        const double Bend=.27*Length,Full=.96*R,Chime=.83*R,In=.77*R,Lid=.965*Length,Wide=.09*R;
        const FPaint Edge=Tint(Stave,1.26),Head=Tint(Stave,1.16);
        // It is darkest where it stands. The grain breaks where two bands meet, so a hoop hides either
        // joint.
        Turned(Id,Foot,Axis,0.,Bend,Chime,Full,Tint(Stave,.76),Sides,1./.76);
        Turned(Id,Foot,Axis,Bend,Length-Bend,Full,Full,Stave,Sides);
        Turned(Id,Foot,Axis,Length-Bend,Length,Full,Chime,Stave,Sides,1.08);
        for(double Z:{Bend,Length-Bend})
            Spin(Id,Foot,Axis,Sides,{{Full-.03*R,Z-Wide,Tint(Iron,.8)},{Full+.035*R,Z,Tint(Iron,1.3)},{Full-.03*R,Z+Wide,Tint(Iron,.9)}});
        Spin(Id,Foot,Axis,Sides,{{Chime,Length,Edge},{In,Length,Edge},{In,Lid,Tint(Stave,.5)},{In,Lid,Head},{0,Lid,Head}});
    }
};

const V Fore(1,0,0),Aft(-1,0,0),West(0,-1,0),East(0,1,0),Up(0,0,1);
const FPaint Cream(0xffe6bd,.8f),Pine(0xd9924a,.78f),Board(0xb8733c,.8f),Deck(0x9c5c3a,.84f);
const FPaint Granite(0x76759b,.86f),Gneiss(0x57557e,.88f),Gold(0xf0ae42,.5f,.12f);

struct FLivery {uint32 Leaf,Door,Cloth,Lamp;};
constexpr FLivery Winter[]={
    {0xc8405a,0x8f3048,0x2f8f8c,0xff7a45},
    {0x208b80,0x17625f,0xd0566a,0xff8c3c},
    {0x4c60cc,0x353f92,0xf0b04a,0xff7550},
    {0xf0a13c,0xb4602e,0x5166c4,0xff6b4a}};

const FPaint Pewter(0x6a769a,.36f,.46f),Brass(0xffc261,.27f,.6f,.09f),Bronze(0xa95232,.41f,.48f);
const FPaint Hoar(0xe6fcff,.19f,.04f,.42f),Lake(0x468bc4,.21f,.06f,.16f),Honey(0xffda86,.28f,.08f,1.4f);
const FPaint Spruce(0x164c50,.92f),Fir(0x258472,.86f),Berry(0xcd2848,.32f);

// All the extra work on the winter house stays in the same handed plan as
// the carpentry. These shapes have no bodies or sections of their own.
struct FCarver : FJoinery
{
    using FJoinery::FJoinery;

    // An ellipsoid, with the first of its three axes pointing out of the wall.
    void Oval(int Id,V Mid,V Out,V Size,FPaint Paint,int Round=10)
    {
        if(!Draw)return;
        const int Rings=Round/2;
        const V Across=Up^Out;
        Skin(Id,Rings,Round,true,[&](int J,int I)
        {
            const double U=UE_DOUBLE_PI*(double(J)/Rings-.5),A=UE_DOUBLE_TWO_PI*I/Round;
            return Mid+(Out*(cos(A)*Size.X)+Across*(sin(A)*Size.Y))*cos(U)+Up*(sin(U)*Size.Z);
        },[&](int J,int){return Tint(Paint,.68+.42*J/Rings);});
    }
    // Carved leaves. The ridge curves up and away from the surface while
    // the two sharp edges stay down against the carving underneath.
    void Blade(int Id,V Root,V Reach,V Out,double Broad,double Lift,FPaint Paint)
    {
        const V Across=(Reach^Out).GetSafeNormal();
        Skin(Id,4,2,false,[&](int J,int I)
        {
            const double T=J*.25,Hump=sin(T*UE_DOUBLE_PI);
            return Root+Reach*T+Across*(Hump*(I-1)*Broad)+Out*(Lift*(.28*T+.16*Hump+(I==1?.56*Hump:0.)));
        },[&](int J,int I){return Tint(Paint,(.7+.1*J)*(I==1?1.24:I?.94:.82));});
    }
    // A little spray of spruce. Buds and snow are on the upper side only.
    void Bough(int Id,V Root,V Reach,V Out,double Width,int Bud)
    {
        if(!Draw)return;
        const V Side=(Reach^Out).GetSafeNormal();
        for(int J=0;J<6;++J)for(double S:{-1.,1.})
        {
            const double T=J*.13,W=Width*(1.-.56*T);
            const V Stem=Root+Reach*T+Out*(Width*.13*T);
            const V Tip=Reach*(.23+.03*sin(2.44*J+Bud))+Side*(S*W)+Out*(W*.24);
            Blade(Id,Stem,Tip,Out,W*.37,W*.26,J%2?Spruce:Fir);
            if(Tip.Z>0. && (J+Bud)%3==0)
                Blade(Id,Stem+Out*(.14*W),Tip*.91,Out,W*.29,W*.27,Blend(Lilac,Snow,.82));
        }
        Blade(Id,Root+Out*(.09*Width),Reach+Out*(.34*Width),Out,.24*Width,.12*Width,Fir);
        if(Bud%2)for(int J=-1;J<=1;++J)
        {
            const V Here=Root+Reach*(J?.28:.38)+Side*(J*Width*.26)+Out*(.4*Width);
            Oval(Id,Here,Out,V(.22*Width),J?Berry:Brass,8);
        }
    }
    // A sixfold pattern repeated on the front of the lanterns and the rail.
    // The forks and the pointed tips are separate facets of the same inlay.
    void Star(int Id,V Mid,V Out,double R,FPaint Branch,FPaint Gem)
    {
        if(!Draw)return;
        const V Across=Up^Out;
        for(int K=0;K<6;++K)
        {
            const double A=K*UE_DOUBLE_PI/3.;
            const V Ray=Up*cos(A)+Across*sin(A),Side=Ray^Out;
            Rib(Id,Mid,Mid+Ray*(.87*R),Out,.071*R,.078*R,Branch);
            Stud(Id,Mid+Ray*(.81*R),Side*(.12*R),Ray*(.19*R),Out,.11*R,Gem);
            for(int S:{-1,1})Rib(Id,Mid+Ray*(.36*R),Mid+(Ray*.64+Side*(S*.225))*R,Out,.055*R,.061*R,Branch);
        }
        Spin(Id,Mid,Out,12,{{.27*R,0,Bronze},{.235*R,.093*R,Brass},{.155*R,.126*R,Gem},{0,.19*R,Gem}});
    }
    // Clear ice, streaked blue down one facet. Roots disappear into the lip
    // of the eave. Short neighbours share the drip that fed the longest one.
    void Crystals(int Id,V Root,double Long,double R,int Seed)
    {
        if(!Draw)return;
        const int Knots=Long<25.?1:2+Seed%2;
        for(int K=0;K<Knots;++K)
        {
            const double D=K==0?0.:K==1?1.:-1.;
            const double A=K?.53+.15*cos(Seed+K):1.,Tall=Long*A,W=R*(K?.62:1.);
            const V Base=Root+Fore*(D*R*1.33);
            static constexpr double Cut[][2]={{1.,0.},{.82,.22},{.44,.42},{.31,.56},{.18,.81},{.04,1.12},{0,1.21}};
            Skin(Id,6,9,true,[&](int J,int I)
            {
                const double T=Cut[J][0],Turn=I*UE_DOUBLE_TWO_PI/9.+Seed;
                const double Wide=W*Cut[J][1]*(1.+.13*sin(3.*Turn+K));
                return Base+V(cos(Turn)*Wide+T*T*D*.6*R,sin(Turn)*Wide,-T*Tall+.93*R*(1.-T));
            },[&](int J,int I)
            {
                if(J==6)return Lilac;
                if(J==0 || I==(Seed+4)%9)return Hoar;
                return Blend(Ice,I%3?Lake:Hoar,.22+.4*sin(J*.6));
            });
        }
    }
    // A wire over a bay, between two points on the same timber. All the
    // little glass lights are painted into the timber's existing section.
    void Garland(int Id,V A,V B,V Out,double Sag,bool Green,int Seed)
    {
        if(!Draw)return;
        const int Lamps=Green?5:4;
        auto Here=[&](double T){return FMath::Lerp(A,B,T)-Up*(4.*Sag*T*(1.-T));};
        TArray<V,TInlineAllocator<16>> Wire;
        for(int J=0;J<=2*Lamps;++J)Wire.Add(Here(double(J)/(2*Lamps)));
        Forged(Id,Wire,Out,Green?1.9:1.5,Green?1.7:1.4,Iron,6);
        if(Green)for(int J=0;J<8;++J)
        {
            const double T=(J+(J>=4?1:0))/8.;
            const V Start=Here(T),End=Here(T+(J>=4?-1.:1.)*.156);
            Bough(Id,Start,End-Start,Out,10.7,Seed+J);
        }
        for(int J=0;J<Lamps;++J)
        {
            const V Root=Here((J+.5)/Lamps)+Out*(Green?1.6:0.);
            const double D=Green?8.:4.;
            const FPaint& Glow=(J+Seed)%3?Honey:Hoar;
            Spin(Id,Root,Up,9,{{0,-D-12.,Tint(Glow,.89)},{4.6,-D-10.,Glow},{6.2,-D-6.,Glow},{4.,-D-1.,Tint(Glow,.92)},
                {3.1,-D,Glow},{3.1,-D,Bronze},{3.9,1.6-D,Brass},{1.2,3.-D,Bronze},{1.2,0,Bronze}});
        }
    }
    void Wreath(int Id,V Mid,V Out,double R,FPaint Felt)
    {
        if(!Draw)return;
        const V Across=Up^Out;
        Spin(Id,Mid,Out,32,{{.91*R,-1.,Spruce},{.97*R,.076*R,Fir},{.85*R,.12*R,Spruce},
            {.85*R,.12*R,Brass},{.71*R,.14*R,Bronze},{.71*R,.14*R,Felt},{0,.14*R,Tint(Felt,1.4)}});
        Star(Id,Mid+Out*(.145*R),Out,R*.67,Cream,Brass);
        for(int K=0;K<12;++K)
        {
            auto Tip=[&](double J)
            {
                const double A=J*UE_DOUBLE_PI/6.;
                return Mid+(Across*cos(A)+Up*sin(A))*(.924*R)+Out*(.102*R);
            };
            Bough(Id,Tip(K),Tip(K+1.42)-Tip(K),Out,R*.224,K);
        }
    }
    // On the glazed lights only. Four convex pieces of amber glass are set
    // just in front of the flat backing, but still behind the glazing bars.
    void WinterWindow(int Id,V Mid,V Out,double Wide,double High,FPaint Leaf,int Motif)
    {
        if(!Draw)return;
        constexpr double T=18.;
        Window(Id,Mid,Out,Wide,High,T,Cream,Leaf,Motif);
        const double Rail=High*.2;
        const FPaint Sunset(0xe77737,.28f,.03f,.64f);
        for(double S:{-1.,1.})
        {
            const V Way=Out*S,Aside=Up^Way;
            auto Spot=[&](double X,double Y,double Z){return Mid+Way*(T+X)+Aside*Y+Up*Z;};
            for(double End:{-1.,1.})for(int Top:{0,1})
            {
                const double Low=Top?Rail+1.85:2.1-High,Head=Top?High-2.1:Rail-1.85;
                auto Glass=[&](double U,double H,double Extra=0.)
                {
                    const double Round=1.25*sin(UE_DOUBLE_PI*U)*sin(UE_DOUBLE_PI*H);
                    return Spot(4.74+Round+Extra,End*FMath::Lerp(2.,Wide-2.,U),FMath::Lerp(Low,Head,H));
                };
                Drape(Id,5,6,Way,[&](int J,int I){return Glass(I/6.,J/5.);},[&](int J,int I)
                {
                    const double L=.15+.87*sin(UE_DOUBLE_PI*(J+.3)/5.6);
                    return Blend(Sunset,Honey,L*(.74+.24*sin(UE_DOUBLE_PI*(I+1.)/8.))*(Top?.78:1.));
                });
                if(Top)
                {
                    Rib(Id,Glass(.06,.01,.1),Glass(.52,1.,.1),Way,1.45,1.9,Beam);
                    Rib(Id,Glass(.94,.01,.1),Glass(.52,1.,.1),Way,1.45,1.9,Beam);
                }
                else
                {
                    // Frost gathers at the corners and thins toward the centre.
                    Drape(Id,3,12,Way,[&](int J,int I)
                    {
                        const double U=I/12.,Tip=.055+.22*FMath::Square(2.*U-1.)+.062*sin(4.7*I+Motif);
                        return Glass(U,J*FMath::Max(.025,Tip)/3.,.47);
                    },[&](int J,int){return Blend(Hoar,Amber,.28*J);});
                    const double U=End>0.?.25:.65;
                    Face(Id,Glass(U,.43,.68),Glass(U-.085,.5,.68),Glass(U+.13,.86,.68),Glass(U+.21,.8,.68),Way,Blend(Hoar,Honey,.45));
                }
            }
            Spin(Id,Spot(7.,0.,Rail),Way,12,{{5.7,0.,Bronze},{6.1,1.,Brass},{4.7,2.8,Gold},{0.,3.4,Bronze}});
        }
        // A little cap of snow follows the arch rather than bridging its ends.
        const V Along=Up^Out;
        if(Motif<0)
        {
            Drift(Id,Mid+Out*(T+6.5)-Up*(High+9.6),Along*(Wide+13.),Out*5.,5.,3.,8,4,3.);
            return;
        }
        static constexpr double Cap[][2]={{-8.,-1.},{-6.,5.},{0.,8.},{7.,7.},{11.,4.},{11.,-1.},{8.,-3.}};
        Drape(Id,18,6,Up+Out,[&](int J,int I)
        {
            const double A=J/9.-1.,Mantle=(1.-.75*pow(A,6))*(1.+.18*cos(1.37*J+Motif));
            const double Z=High+14.+12.*(1.-A*A)+Cap[I][1]*Mantle;
            return Mid+Along*(A*(Wide+11.))+Out*(T+Cap[I][0])+Up*Z;
        },[](int,int I){return I<4?Snow:I==4?Blend(Snow,Lilac,.3):Lilac;});
        for(double Sign:{-1.,1.})for(double H:{-1.,1.})
        {
            const V Heel=Mid+Out*(T+8.6)+Along*(Sign*(Wide+13.))+Up*(H*High*.83);
            Strap(Id,Heel,Heel+Along*(Sign*Wide*.73),Out,3.6);
            Oval(Id,Heel+Along*(Sign*Wide*.53)+Out*2.,Out,V(1.4,2.3,2.3),Brass,8);
        }
    }

    // Two courses of granite bedded in the dark plinth, beneath the snow.
    void Rubble(int Id,V Start,V End,V Out)
    {
        if(!Draw)return;
        const int Count=FMath::Max(2,FMath::RoundToInt32(V::Dist(Start,End)/79.));
        const V Along=(End-Start).GetSafeNormal();
        for(int J:{0,1})
        {
            auto Place=[&](int I)
            {
                const double T=(I-(J?.5:0.))/Count;
                return FMath::Lerp(Start,End,FMath::Clamp(T,0.,1.));
            };
            for(int K=0;K<Count+J;++K)
            {
                const double Tone=.5+.38*cos(K*2.1+J*1.7+Start.X+.17*Start.Y);
                const V From=Place(K)+Along*.9-Out*2.+Up*(J?45.:-3.);
                const V To=Place(K+1)-Along*.9+Out*(2.6+Tone*2.6)+Up*(J?91.:43.6);
                Ashlar(Id,From,To,Blend(Granite,Gneiss,Tone),2.22);
            }
        }
    }
    // The maker's mark. A pine in a moonlit glade, cut in relief and pinned
    // to an enamelled plate. Snow overhangs each bough.
    void PineSign(int Id,V Mid,FPaint Enamel)
    {
        if(!Draw)return;
        Spin(Id,Mid,Fore,48,{{68.,-7.,Beam},{73.,2.,Tint(Board,.73)},{74.,7.,Board},{71.,10.,Pine},
            {68.,11.,Pine},{68.,11.,Bronze},{66.,13.,Brass},{62.,12.,Gold},{60.,7.,Bronze},
            {60.,7.,Spruce},{48.,8.,Blend(Spruce,Enamel,.36)},{0.,8.,Spruce}});
        Spin(Id,Mid+V(8.,27.,26.),Fore,20,{{12.,-.3,Amber},{13.,1.5,Honey},{11.,3.,Honey},{0.,4.,Honey}});
        for(int K=-2;K<=2;++K)
            Stud(Id,Mid+V(8.2,K*19.,K>0?8.:31.+12.*cos(K*2.3)),East*2.,Up*3.7,Fore,1.6,Hoar);
        Hew(Id,Mid+V(5.,-13.,-48.),Mid+V(13.,-3.,3.),Pine,1.6);
        for(int K=0;K<3;++K)
        {
            const double Z=-33.+23.*K,W=36.-8.6*K,X=10.+K*3.8;
            Skin(Id,4,12,false,[&](int J,int I)
            {
                const double U=I/6.-1.,T=J*.25,H=1.-T;
                const double Rise=Z+T*32.+H*(5.*cos(U*2.9)+2.*cos(U*8.6));
                return Mid+V(X+2.2*sin(T*UE_DOUBLE_PI)+H*(1.-U*U)*2.,-8.+W*U*H,Rise);
            },[&](int J,int){return J<2?Tint(Fir,J?1.08:.64):J==2?Lilac:Snow;});
        }
        Drape(Id,2,16,Fore,[&](int J,int I)
        {
            const double T=(I-8.)/8.,W=(36.+3.*J)*T;
            const double Z=FMath::Lerp(-54.+13.*T*T,-39.+6.*sin(T*2.9),J*.5);
            return Mid+V(12.2+J,W,Z);
        },[&](int J,int){return J?Snow:Lilac;});
        for(int J=0;J<12;++J)
        {
            const double A=J*UE_DOUBLE_PI/6.;
            Oval(Id,Mid+V(11.4,69.*cos(A),69.*sin(A)),Fore,V(2.4),Brass,8);
        }
    }
    void Latch(int Id,V Mid,V Out)
    {
        if(!Draw)return;
        const V Side=Up^Out;
        for(double S:{-1.,1.})
        {
            const V Hinge=Mid+Side*83.+Up*(S*74.);
            Strap(Id,Hinge,Hinge-Side*49.,Out,6.);
            for(double T:{9.,33.})Oval(Id,Hinge-Side*T+Out*1.7,Out,V(2.1),Brass,8);
        }
        const V Handle=Mid-Side*56.;
        Plate(Id,Handle,Out,8.,22.,4.2);
        const V Loop[]={Handle+Out*3.+Up*14.,Handle+Out*8.4+Up*12.,Handle+Out*10.-Up*8.,
            Handle+Out*7.4-Up*13.,Handle+Out*3.-Up*14.};
        Forged(Id,Loop,Side,2.3,2.3,Brass,8);
    }
    // The carver's great owl is an illuminated paper sphere inside an icy
    // carving. Small examples in the yard and on the bench are carved solid.
    // Core is the centre of the glowing belly, not the centre of the head.
    void Owl(int Id,V Core,V Out,double R,FPaint Scarf,bool Hanging=false)
    {
        if(!Draw)return;
        const V Side=Up^Out;
        auto Point=[&](double X,double Y,double Z){return Core+(Out*X+Side*Y+Up*Z)*R;};
        auto Round=[&](V P,double X,double Y,double Z,FPaint Paint,int Steps=12)
        {
            Oval(Id,P,Out,V(X,Y,Z)*R,Paint,Steps);
        };
        if(!Hanging)
        {
            Spin(Id,Core,Up,20,{{.47*R,-1.09*R,Lake},{.8*R,-.77*R,Ice},{.96*R,-.3*R,Blend(Ice,Honey,.72)},
                {R,.06*R,Honey},{.96*R,.35*R,Blend(Honey,Hoar,.48)},{.75*R,.78*R,Ice},{0,R,Lake}});
        }
        // Frosted hood and scarf. The face is set forward on the hood so
        // that the little copper brows cast shadows into the eye sockets.
        Round(Point(.04,0.,1.04),.84,1.04,.77,Blend(Ice,Snow,.72),20);
        Spin(Id,Point(0.,0.,.5),Up,20,{{.75*R,-.17*R,Tint(Scarf,.62)},{.97*R,-.064*R,Scarf},
            {1.01*R,.02*R,Tint(Scarf,1.24)},{.95*R,.19*R,Scarf},{.73*R,.24*R,Tint(Scarf,.71)}});
        for(double S:{-1.,1.})
        {
            // Feather tufts lean out from the crown.
            Skin(Id,4,10,true,[&](int J,int I)
            {
                const double T=J*.25,A=I*UE_DOUBLE_PI/5.;
                const double Girth=.34*(1.-T*T);
                return Point(.08+Girth*cos(A),S*(.62+.3*T)+Girth*sin(A),1.28+.89*T);
            },[&](int J,int){return Blend(Lake,Hoar,.23+.17*J);});
            Round(Point(.616,S*.414,1.056),.345,.522,.53,Hoar,16);
            const V Eye=Point(.903,S*.414,1.09);
            Spin(Id,Eye,Out,16,{{.296*R,0,Lake},{.295*R,.048*R,Iron},{.257*R,.091*R,Bronze},
                {.222*R,.127*R,Brass},{.212*R,.133*R,Honey},{0,.138*R,Amber}});
            Round(Point(1.03,S*.405,1.088),.073,.136,.168,Iron);
            Round(Point(1.097,S*.405-.038,1.153),.026,.045,.045,Hoar,8);
            Blade(Id,Point(.958,S*.1,1.25),(Side*(.62*S)+Up*.24-Out*.18)*R,Out,.088*R,.066*R,Blend(Ice,Snow,.42));
            // Each wing has a dark blue underside and three overlapping pinions.
            Round(Point(.02,S*.901,-.035),.59,.34,.87,Blend(Ice,Lake,.61),14);
            for(int J=0;J<3;++J)
            {
                const V Root=Point(.47,S*(.735+.126*J),.42-.033*J);
                Blade(Id,Root,(Side*(.072*S)+Up*(-1.01+.12*J)-Out*.07)*R,Out,.178*R,.24*R,J%2?Hoar:Ice);
            }
            // Talons curl over the hanging perch or rest on the block below.
            for(int J=-1;J<=1;++J)
                Round(Point(.37,S*.42+.13*J,-.96),.25,.088,.145,J?Gold:Brass,10);
        }
        // The beak is cut like a jewel, with a distinctly longer lower face.
        const V Beak=Point(.963,0.,.94);
        Skin(Id,1,4,true,[&](int J,int I)
        {
            if(J)return Beak+Out*(.31*R);
            return Beak+(I%2?Up*(I==1?.15:-.39):Side*(I?-.159:.159))*R;
        },[&](int J,int I){return J?Brass:I==3?Bronze:Gold;});
        const V Medallion=Point(.812,0.,-.095);
        Spin(Id,Medallion,Out,20,{{.37*R,0,Bronze},{.411*R,.154*R,Brass},{.382*R,.206*R,Gold},
            {.353*R,.206*R,Honey},{0,.207*R,Honey}});
        Star(Id,Medallion+Out*(.21*R),Out,.36*R,Iron,Hoar);
        if(Hanging)
        {
            const V Seat=Point(.18,0.,-1.095);
            Turned(Id,Seat,Side,-1.46*R,1.46*R,.132*R,.132*R,Beam,10);
            for(double S:{-1.,1.})
            {
                Round(Seat+Side*(1.45*R*S),.18,.18,.18,Brass);
                const V Trim[]={Seat+Side*(1.35*R*S),Point(.17,1.44*S,.33),Point(.13,1.28*S,1.15),Point(.06,.69*S,1.7),Point(0.,0.,1.89)};
                Forged(Id,Trim,Out,.058*R,.051*R,Brass,7);
            }
        }
    }
};

// The snow-lantern carver's house. Its roof is too steep to stand on, a wind
// cornice curls off the ridge like a breaking wave, and the balcony makes a
// second way in to the sleeping loft. Doors lie on the street and the yard.
static void Lodge(FNightLandscape& Site,V Base,double Yaw,uint32 N)
{
    FCarver Hut(Site,Base,Yaw,((N^(N>>2))&1u)?1.:-1.,-100.);
    const FLivery& Tone=Winter[N%4u];
    const FPaint Leaf(Tone.Leaf,.56f),Door(Tone.Door,.64f),Cloth(Tone.Cloth,.88f);
    const int Motif=int(N%3u);
    const bool Stoop=Motif!=0;          // an outside stair, or a stepped log stack
    const double Lee=((N>>1)&1u)?1.:-1.;
    FRandomStream Frost(int32(N%8191u)*7+311);  // ornament only

    // The roof's underside meets the outer wall face at the eave height.
    constexpr double Eave=430.,Wide=430.,Loft=312.;
    const double Slope=FMath::DegreesToRadians(48.+2.*double((N/2u)%3u));
    const double Grade=tan(Slope),Cs=cos(Slope),Sn=sin(Slope);
    auto Under=[&](double Y){return Eave+(Wide-FMath::Abs(Y))*Grade;};
    const double Ridge=Under(0.);
    // A lantern hollowed out of ice. It is warm where the flame stands in it.
    auto IceLamp=[&](int Id,V Foot,double R)
    {
        // The flame shines through the thin wall of the lamp. Cold, thick
        // feet are blue and the scalloped lip has partly melted into the bowl.
        if(!Hut.Draw)return;
        static constexpr double Bowl[][2]={{.75,0},{.87,.09},{.92,.34},{.95,.99},{1.,1.52},{1.04,1.91},
            {1.01,2.06},{.93,2.13},{.85,2.03},{.78,1.74},{.56,1.68},{0.,1.7}};
        const FPaint Colours[]={Lake,Ice,Blend(Lake,Ice,.38),Ice,Blend(Ice,Honey,.43),Blend(Hoar,Honey,.28),
            Hoar,Hoar,Blend(Ice,Amber,.63),Amber,Honey,Flame};
        const int Round=R<14.?18:24;
        Hut.Skin(Id,11,Round,true,[&](int J,int I)
        {
            const double A=I*UE_DOUBLE_TWO_PI/Round;
            const double Ripple=.07*sin(A*4.+Foot.Y)+.045*cos(A*7.+Foot.X);
            const double W=Bowl[J][0]*(J>0 && J<7 && I%2?.957:1.);
            return Foot+V(W*cos(A),W*sin(A),Bowl[J][1]+(J>=5 && J<=8?Ripple:0.))*R;
        },[&](int J,int I){return Tint(Colours[J],I%2 && J<7?.85:1.07);});
        Hut.Blaze(Id,Foot+Up*(1.67*R),R*1.27,R*.29,East*(.18*R));
        Hut.Blaze(Id,Foot+(Up*1.69-East*.21)*R,R*.82,R*.18,-East*(.17*R));
    };
    // A curved bracket in the corner between an upright and what lies on it. Heel is the corner itself
    // and Way leads out along the beam. It bows into the corner, so it takes no room from anyone.
    auto Bracket=[&](int Id,V Heel,V Way,double Reach,double Rise)
    {
        TArray<V,TInlineAllocator<12>> Outer,Inner;
        const V Face=Way^Up;
        for(int K=0;K<=10;++K)
        {
            const double A=K*UE_DOUBLE_HALF_PI/10.,Thick=13.-3.*sin(2.*A);
            const V Hub=Heel+Way*Reach-Up*Rise+Face*6.;
            Outer.Add(Hub-Way*(Reach*cos(A))+Up*(Rise*sin(A)));
            Inner.Add(Hub-Way*((Reach-Thick)*cos(A))+Up*((Rise-Thick)*sin(A)));
        }
        Hut.Fret(Id,Outer,Inner,Face,12.,Beam,FJoinery::Under|FJoinery::Over|FJoinery::Behind|FJoinery::Butt);
    };

    // The pine floor, hearthstone, rug, doorsteps and garden path lie flush on
    // the terrain and outlast whatever stands on them. The panel exists on every
    // host. Only its paint is skipped where nothing can be rendered.
    const int Ground=Hut.Kit.Paving();

    // Ground storey. Every wall is a root, so a breach stays a local breach.
    const int FrontW=Hut.Panel(EPiece::Timber),FrontE=Hut.Panel(EPiece::Timber);
    const int SideW=Hut.Panel(EPiece::Timber),YardW=Hut.Panel(EPiece::Timber);
    const int SideE=Hut.Panel(EPiece::Timber),StoreE=Hut.Panel(EPiece::Timber);
    const int Back=Hut.Panel(EPiece::Timber);
    const int Stack=Hut.Panel(EPiece::Masonry,{},430);
    const int Post=Hut.Panel(EPiece::Timber);
    const int PorchW=Hut.Panel(EPiece::Timber),PorchE=Hut.Panel(EPiece::Timber);

    // Street front. The door is 200 wide and its axis runs to the hearth.
    // Trim stands a centimetre proud of every opening, never flush with it.
    Hut.Wall(FrontW,V(472,-402,0),V(500,-200,Loft),Pine);
    Hut.Slab(FrontW,V(498,-402,-6),V(509,-214,92),Granite);
    Hut.Slab(SideW,V(498,-428,-6),V(509,-402,92),Granite);
    Hut.Logs(FrontW,V(500,-402,0),V(500,-214,0),92.,Loft,4,Fore,Pine);
    Hut.Hew(FrontW,V(468,-214,0),V(513,-199,256),Beam,3.);
    Hut.Hew(FrontW,V(463,-397,4),V(471,-216,246),Door,1.8);
    Hut.Panelled(FrontW,V(462.7,-386,80),V(462.7,-227,182),Aft,Door);
    for(double Z:{52.,190.})Hut.Panelled(FrontW,V(462.6,-392,Z),V(462.6,-221,Z+18.),Aft,Cream,2.2,1.4);
    Hut.Wall(FrontE,V(472,0,0),V(500,402,Loft),Pine);
    Hut.Wall(FrontE,V(472,-200,255),V(500,0,Loft),Pine);
    Hut.Slab(FrontE,V(498,14,-6),V(509,402,92),Granite);
    Hut.Slab(SideE,V(498,402,-6),V(509,428,92),Granite);
    Hut.Logs(FrontE,V(500,14,0),V(500,402,0),92.,Loft,4,Fore,Pine);
    Hut.Hew(FrontE,V(468,-1,0),V(513,14,256),Beam,3.);
    Hut.Hew(FrontE,V(465,-224,254),V(518,24,282),Beam,3.);
    // The lintel carries the carver's mark.
    Hut.Edelweiss(FrontE,V(518.2,-100,268),Fore,12.4,Cream,Gold);
    for(int S:{-1,1})Hut.Lozenge(FrontE,V(518.3,-100+S*58,268),Fore,30.,8.,Cream);
    // Log courses swell 8 cm, so windows in them sit 4 cm out and 4 deeper.
    Hut.WinterWindow(FrontE,V(490,206,184),Fore,54.,48.,Leaf,Motif);
    Hut.Drift(FrontE,V(516.8,206,126.5),V(0,67,0),V(4.6,0,0),4.5,3.,6,4,1.);
    Hut.Ledge(FrontW,V(509,-392,92),V(509,-215,92),Fore);
    Hut.Ledge(FrontE,V(509,15,92),V(509,392,92),Fore);
    Hut.Rubble(FrontW,V(509,-402,0),V(509,-214,0),Fore);
    Hut.Rubble(FrontE,V(509,14,0),V(509,402,0),Fore);
    Hut.PineSign(FrontW,V(507.,-302.,190.),Door);
    Hut.Latch(FrontW,V(461.9,-306.,130.),Aft);

    // West side. One unglazed casement to shoot through, then the yard door.
    Hut.Wall(SideW,V(120,-430,0),V(500,-402,104),Pine);
    Hut.Wall(SideW,V(120,-430,234),V(500,-402,440),Pine);
    Hut.Wall(SideW,V(120,-430,104),V(235,-402,234),Pine);
    Hut.Wall(SideW,V(395,-430,104),V(500,-402,234),Pine);
    Hut.Slab(SideW,V(118,-439,-6),V(509,-428,92),Granite);
    constexpr double Course=348./7.;    // seven log courses from plinth to eave
    Hut.Logs(SideW,V(120,-430,0),V(500,-430,0),92.+3.*Course,440.,4,West,Pine);
    // The lower courses show on either side of the shutters.
    Hut.Logs(SideW,V(120,-430,0),V(144,-430,0),92.,92.+3.*Course,3,West,Pine);
    Hut.Logs(SideW,V(486,-430,0),V(500,-430,0),92.,92.+3.*Course,3,West,Pine);
    Hut.Hew(SideW,V(222,-447,93),V(408,-396,105),Cream);
    Hut.Drift(SideW,V(315,-443.4,105),V(88,0,0),V(0,3.8,0),3.4,3.,6,4,2.);
    Hut.Hew(SideW,V(222,-440,233),V(408,-396,246),Beam);
    for(double X:{228.5,401.5})Hut.Hew(SideW,V(X-7.5,-440,104),V(X+7.5,-396,234),Beam);
    for(double X:{182.,448.})
    {
        Hut.Hew(SideW,V(X-37.,-442,106),V(X+37.,-431,236),Leaf,1.8);
        Hut.Panelled(SideW,V(X-33.,-442.2,110),V(X+33.,-442.2,232),West,Leaf,3.2,1.6);
        Hut.Lozenge(SideW,V(X,-444.,171),West,17.,44.,Cream);
        Hut.Edelweiss(SideW,V(X,-446.2,171),West,14.,Leaf,Gold);
        for(double Z:{117.,224.})
        {
            const V Hinge(X+(X<300.?32.:-32.),-444.1,Z);
            Hut.Strap(SideW,Hinge,Hinge+Fore*(X<300.?-42.:42.),West,4.8);
            Hut.Oval(SideW,Hinge+West*2.,West,V(3.),Brass,8);
        }
    }
    Hut.Ledge(SideW,V(121,-439,92),V(484,-439,92),West);
    Hut.Wall(YardW,V(-140,-430,0),V(120,-402,440),Pine);
    Hut.Wall(YardW,V(-500,-430,0),V(-330,-402,440),Pine);
    Hut.Wall(YardW,V(-330,-430,255),V(-140,-402,440),Pine);
    Hut.Slab(YardW,V(-126,-439,-6),V(118,-428,92),Granite);
    Hut.Slab(YardW,V(-509,-439,-6),V(-344,-428,92),Granite);
    Hut.Logs(YardW,V(-126,-430,0),V(120,-430,0),92.,440.,7,West,Pine);
    Hut.Logs(YardW,V(-500,-430,0),V(-344,-430,0),92.,440.,7,West,Pine);
    Hut.Logs(YardW,V(-344,-430,0),V(-126,-430,0),92.+4.*Course,440.,3,West,Pine);
    for(double X:{-337.,-133.})Hut.Hew(YardW,V(X-8.,-443,0),V(X+8.,-398,256),Beam,3.);
    Hut.Hew(YardW,V(-354,-447,254),V(-116,-395,281),Beam,3.);
    Hut.Ledge(YardW,V(65,-439,92),V(119,-439,92),West);
    Hut.Ledge(YardW,V(-492,-439,92),V(-347,-439,92),West);
    Hut.Slab(Ground,V(-338,-462,-6),V(-132,-400,1.7),Gneiss);
    Hut.Hew(YardW,V(-118,-448,6),V(64,-440,246),Door,1.8);
    Hut.Panelled(YardW,V(-108,-448.3,72),V(54,-448.3,180),West,Door);
    for(double Z:{44.,190.})Hut.Panelled(YardW,V(-112,-448.4,Z),V(58,-448.4,Z+18.),West,Cream,2.2,1.4);
    // A block let into the logs gives the lamp something flat to be bolted to.
    Hut.Hew(YardW,V(-98,-439.8,281),V(-78,-428,313),Beam,2.);
    Hut.Crook(YardW,V(-88,-430,304),West,48.,11.8,-7.);
    Hut.Lantern(YardW,V(-88,-478,304),7.,14.,Tone.Lamp,false);
    Hut.Latch(YardW,V(-27.,-448.8,128.),West);
    Hut.Rubble(SideW,V(118.,-439.,0.),V(509.,-439.,0.),West);
    Hut.Rubble(YardW,V(-126.,-439.,0.),V(118.,-439.,0.),West);
    Hut.Rubble(YardW,V(-509.,-439.,0.),V(-344.,-439.,0.),West);
    Hut.Star(YardW,V(-27.,-450.5,132.),West,43.,Cream,Brass);
    for(int S:{-1,1})Hut.Bough(YardW,V(-235.+S*12.,-447.3,268.),Fore*(S*96.),West,10.6,Motif+1);
    Hut.Edelweiss(YardW,V(-235.,-450.,268.),West,13.,Cream,Gold);

    // East and back walls carry the painted lights.
    Hut.Wall(SideE,V(0,402,0),V(500,430,440),Pine);
    Hut.Slab(SideE,V(0,428,-6),V(509,439,92),Granite);
    Hut.Logs(SideE,V(0,430,0),V(500,430,0),92.,440.,7,East,Pine);
    Hut.WinterWindow(SideE,V(300,420,186),East,58.,50.,Leaf,Motif);
    Hut.Wall(StoreE,V(-500,402,0),V(0,430,440),Pine);
    Hut.Slab(StoreE,V(-509,428,-6),V(0,439,92),Granite);
    Hut.Logs(StoreE,V(-500,430,0),V(0,430,0),92.,440.,7,East,Pine);
    Hut.WinterWindow(StoreE,V(-205,420,256),East,46.,44.,Leaf,-1);
    // A pair of skis stands crosswise in the snow bank, with the tips turned up.
    for(int S:{-1,1})
    {
        static constexpr double Ski[][3]={{-112,5.6,0},{-30,4.6,0},{50,5.4,0},{84,6.3,2},{100,5.2,7},{108,2.6,12},{112,.2,15}};
        const V Rise(sin(S*.19),0,cos(S*.19)),Broad(Rise.Z,0,-Rise.X);
        TArray<V,TInlineAllocator<8>> Left,Right;
        for(const auto& Row:Ski)
        {
            const V Heart=V(-388,445+S*2,128)+Rise*Row[0]+East*Row[2];
            Left.Add(Heart-Broad*Row[1]);
            Right.Add(Heart+Broad*Row[1]);
        }
        Hut.Fret(StoreE,Left,Right,East,4.,S<0?Leaf:Cloth,FJoinery::Under|FJoinery::Over);
        // Two leather loops, little heel plates and a contrasting stripe
        // below the curled tips. They follow each ski's actual lean.
        const V Mid(-388.,445.+S*2.,128.);
        for(double D:{-29.,3.})
        {
            const V Buckle=Mid+Rise*D;
            Hut.Hewn(StoreE,Buckle+East*1.7,V(5.,2.1,6.3),Iron,Hut.Tilt(S*.19),1.);
            Hut.Skin(StoreE,2,10,false,[&](int J,int I)
            {
                const double A=I*UE_DOUBLE_PI/10.;
                return Buckle+Broad*(4.8*cos(A))+Rise*(J*3.6-3.6)+East*(2.1+11.*sin(A));
            },[&](int J,int I){return I==5?Brass:J==1?Board:Beam;});
        }
        Hut.Rib(StoreE,Mid+Rise*68.-Broad*5.2+East*1.26,Mid+Rise*68.+Broad*5.2+East*1.26,East,2.4,.74,Cream);
    }
    Hut.Mound(StoreE,V(-420,470,0),V(132,58,27),Snow);
    Hut.Mound(SideE,V(468,466,0),V(104,50,22),Snow);
    Hut.Drift(SideE,V(300,446.8,126.5),V(71,0,0),V(0,4.6,0),4.5,3.,6,4,3.);
    Hut.Ledge(SideE,V(4,439,92),V(484,439,92),East);
    Hut.Ledge(StoreE,V(-492,439,92),V(-4,439,92),East);
    Hut.Wall(Back,V(-500,-402,0),V(-472,402,Loft),Pine);
    Hut.Slab(Back,V(-509,-402,-6),V(-498,-212,92),Granite);
    Hut.Slab(YardW,V(-509,-428,-6),V(-498,-402,92),Granite);
    Hut.Slab(Back,V(-509,12,-6),V(-498,402,92),Granite);
    Hut.Slab(StoreE,V(-509,402,-6),V(-498,428,92),Granite);
    Hut.Logs(Back,V(-500,-402,0),V(-500,-212,0),92.,Loft,4,Aft,Pine);
    Hut.Logs(Back,V(-500,12,0),V(-500,402,0),92.,Loft,4,Aft,Pine);
    Hut.WinterWindow(Back,V(-490,210,186),Aft,50.,48.,Leaf,-1);
    Hut.Ledge(Back,V(-509,-392,92),V(-509,-215,92),Aft);
    Hut.Ledge(Back,V(-509,15,92),V(-509,392,92),Aft);
    Hut.Rubble(Back,V(-509.,-402.,0.),V(-509.,-212.,0.),Aft);
    Hut.Rubble(Back,V(-509.,12.,0.),V(-509.,402.,0.),Aft);
    Hut.Rubble(StoreE,V(-509.,439.,0.),V(0.,439.,0.),East);
    Hut.Rubble(SideE,V(0.,439.,0.),V(509.,439.,0.),East);
    // Towards the street the side courses run on past the corner as round ends. A post closes them at
    // the back.
    for(int S:{-1,1})
    {
        for(int K=0;K<7;++K)
            Hut.LogEnd(S<0?SideW:SideE,V(499,S*413.6,92.+(K+.5)*Course),Fore,24.4,15.,Tint(Pine,K%2?.92:1.04));
        Hut.Hew(S<0?YardW:StoreE,V(-511,S*400,91),V(-487,S*441,428),Beam,3.);
    }

    // The stack stands clear of the ridge.
    const double Top=Ridge+152.;
    Hut.Wall(Stack,V(-618,-188,0),V(-502,-12,Top),Granite);
    Hut.Slab(Stack,V(-636,-212,-8),V(-500,12,188),Gneiss);
    for(int K=0;K<4;++K)
    {
        const double Z=262.+K*178.+Frost.FRandRange(-22.,22.),Y=(K%2?-148.:-56.)+Frost.FRandRange(-9.,9.);
        Hut.Slab(Stack,V(-624,Y-32.,Z-18.),V(-560,Y+32.,Z+18.),K%2?Gneiss:Tint(Granite,1.24));
    }
    Hut.Ashlar(Stack,V(-633,-204,Top),V(-487,4,Top+20.),Gneiss,4.,true);
    Hut.Drift(Stack,V(-560,-100,Top+20.),V(76,0,0),V(0,107,0),15.,8.,6,6,3.);
    Hut.Hew(Stack,V(-622.,-192.,Top-22.),V(-498.,-8.,Top-11.),Beam,2.9);
    Hut.Hew(Stack,V(-624.,-194.,Top-14.),V(-496.,-6.,Top-9.),Bronze,2.);
    for(double Y:{-142.,-58.})
    {
        const V Pot(-560.,Y,Top+30.);
        Hut.Spin(Stack,Pot,Up,20,{{23,-9,Tint(Door,.64)},{22,4,Door},{18,16,Tint(Leaf,.78)},{15.6,37,Leaf},
            {15.6,37,Bronze},{21,41,Brass},{21,45,Bronze},{17,48,Iron},{14,48,Pewter},{13,45,Soot},{13,31,Soot},{0,30,Soot}});
        for(double H:{10.,31.})
            Hut.Spin(Stack,Pot+Up*H,Up,16,{{15,0,Bronze},{20,1,Gold},{20.4,3,Brass},{15,4,Bronze}});
        Hut.Drape(Stack,12,4,Up,[&](int J,int I)
        {
            const double A=J*UE_DOUBLE_PI/12.+Lee,Far=13.+2.*I;
            return Pot+V(cos(A)*Far,sin(A)*Far,46.+(3.8+3.6*sin(A*2.6))*sin(I*UE_DOUBLE_PI*.25));
        },[](int,int I){return I==2?Snow:Lilac;});
    }
    Hut.Block(Stack,V(-424,-100,132),V(48,98,132));
    Hut.Slab(Stack,V(-472,-198,0),V(-402,-2,264),Granite);
    Hut.Ashlar(Stack,V(-474,-206,264),V(-392,6,280),Gneiss,3.,true);
    for(double Y:{-184.,-16.})Hut.Hew(Stack,V(-404,Y-15.,0),V(-376,Y+15.,140),Gneiss,3.);
    Hut.Hew(Stack,V(-404,-214,140),V(-368,14,156),Beam,3.);
    Hut.Patch(Stack,V(-401,-170,2),V(-401,-30,140),Fore,Soot);
    Hut.Drape(Stack,8,10,Fore,[](int J,int I)
    {
        return V(-400.45,-169.+13.8*I,3.+J*16.6);
    },[](int J,int I)
    {
        const double Firelight=FMath::Clamp(1.-FMath::Square((J-2.)/5.5)-FMath::Square((I-5.)/5.),0.,1.);
        return Blend(Soot,Tint(Ember,.49),.68*Firelight*Firelight);
    });
    // The hearth opens under a low arch.
    TArray<V,TInlineAllocator<12>> Spandrel,Vault;
    for(int K=0;K<=10;++K)
    {
        const double A=K*UE_DOUBLE_PI/10.,Y=-100.-69.*cos(A);
        Spandrel.Add(V(-380,Y,141));
        Vault.Add(V(-380,Y,100.+33.*sin(A)));
    }
    Hut.Fret(Stack,Spandrel,Vault,Fore,20.,Tint(Gneiss,1.12));
    // A bed of coals, some of them burnt out, and three flames that lean together over it.
    Hut.Drape(Stack,6,3,Fore+Up,[&](int J,int I)
    {
        static constexpr double Lie[][2]={{-382,0},{-385,11},{-391,16},{-400.6,12}};
        return V(Lie[I][0],-151.+J*17.,2.+(J%6?Lie[I][1]*(1.+.24*sin(2.3*J+1.9*I)):0.));
    },[&](int J,int I){return (I+J)%2?Blend(Soot,Ember,.5):Ember;});
    for(int K=-1;K<=1;++K)
        Hut.Blaze(Stack,V(-391,-100+K*29,9),K?61.:91.,K?13.:16.,East*(K?-K*7.:8.),.55);
    // Blackened split logs and a fire dog on either side of the coals.
    for(int K=0;K<7;++K)
    {
        const V Foot(-388.,-152.+17.*K,10.);
        Hut.Blaze(Stack,Foot,19.+15.*cos(K*1.3)*cos(K*1.3),5.8,East*(K%2?6.:-6.),.81);
    }
    for(double S:{-1.,1.})
    {
        const V Dog(-378.,-100.+S*53.,2.);
        Hut.Spin(Stack,Dog,Up,10,{{8,0,Iron},{7,3,Tint(Iron,1.3)},{3,9,Iron},{2.5,29,Iron},
            {5,31,Bronze},{6,36,Brass},{4,39,Gold},{0,41,Bronze}});
        const V Foot[]={Dog+Up*8.,Dog+Fore*7.+Up*6.,Dog+Fore*11.};
        Hut.Forged(Stack,Foot,East,2.4,1.8,Iron);
    }
    Hut.Hew(Stack,V(-383.,-159.,11.),V(-378.,-41.,16.),Iron,1.5);
    for(int K=-2;K<=2;++K)
        Hut.Hew(Stack,V(-393.,-101.8+K*19.,6.),V(-379.,-98.2+K*19.,17.),Tint(Iron,.85+.07*K),1.4);
    Hut.Wreath(Stack,V(-401.6,-100.,212.),Fore,44.,Door);
    IceLamp(Stack,V(-388,-186,156),11.);
    IceLamp(Stack,V(-388,-14,156),11.);
    Hut.Slab(Ground,V(-376,-208,-6),V(-316,8,2.4),Gneiss);
    for(int K=0;K<5;++K)
        Hut.Slab(Ground,V(-472,-402.+K*160.8,-6),V(472,-241.2+K*160.8,1.1),Tint(Board,K%2?.86:.98));
    Hut.Slab(Ground,V(-184,-196,0),V(76,28,2.),Woven(Cloth));
    Hut.Face(Ground,V(-166,-178,2.5),V(58,-178,2.5),V(58,10,2.5),V(-166,10,2.5),Up,Woven(Cream));
    Hut.Face(Ground,V(-154,-166,3),V(46,-166,3),V(46,-2,3),V(-154,-2,3),Up,Leaf);
    if(Hut.Draw)
    {
        const V Weft(-54.,-84.,3.42);
        for(int K=0;K<8;++K)
        {
            const double A=K*UE_DOUBLE_PI*.25;
            const V Ray(cos(A),sin(A),0.),Side=Up^Ray;
            const double Long=K%2?54.:69.;
            Hut.Face(Ground,Weft+Ray*7.,Weft+Ray*38.+Side*14.,Weft+Ray*Long,Weft+Ray*38.-Side*14.,Up,Woven(K%2?Cloth:Cream));
        }
        for(int I=-4;I<=4;++I)for(double S:{-1.,1.})
            Hut.Stud(Ground,Weft+V(I*22.,S*95.,0.),Fore*8.,East*5.,Up,.19,Woven(Door));
    }

    // A single log post shares the load of both loft floors.
    Hut.Strut(Post,V(134,100,134),V(13,13,134),Beam,FQuat::Identity,4.);
    Hut.Ashlar(Post,V(115,81,-4),V(153,119,20),Granite,4.);
    for(int S:{-1,1})
    {
        Bracket(Post,V(134,100+S*13,266),East*S,58.,72.);
        const int Id=S<0?PorchW:PorchE;
        Hut.Strut(Id,V(662,S*282,145),V(13,13,145),Beam,FQuat::Identity,4.);
        Hut.Ashlar(Id,V(642,S*282-20,-6),V(682,S*282+20,26),Granite,4.);
        Bracket(Id,V(662,S*269,290),West*S,74.,92.);
        // Painted joinery wraps the two uprights, including the faces
        // seen through the open front door from the hearth.
        for(double Z:{34.,201.,259.})
        {
            const V Collar(662.,S*282.,Z);
            Hut.Hewn(Id,Collar,V(15.4,15.4,7.3),Door,FQuat::Identity,2.7);
            Hut.Hewn(Id,Collar+Up*4.,V(16.,16.,2.),Gold,FQuat::Identity,1.2);
        }
        for(const V& Out:{Fore,Aft})
        {
            const V Field=V(662.,S*282.,120.)+Out*13.4;
            Hut.Lozenge(Id,Field,Out,10.6,66.,Leaf);
            Hut.Edelweiss(Id,Field+Out*1.4,Out,10.4,Cream,Gold);
            for(double End:{-1.,1.})Hut.Stud(Id,Field+Out*1.3+Up*(39.*End),East*3.5,Up*12.,Out,1.7,Cream);
        }
    }
    Hut.Slab(Ground,V(470,-226,-6),V(704,26,1.7),Granite);     // runs in under the door
    for(int K=0;K<3;++K)
        Hut.Slab(Ground,V(742+K*128,-158-K%2*16,-6),V(836+K*128,-50+K%2*18,1.),Tint(Granite,K%2?1.12:.94));

    const int LoftW=Hut.Panel(EPiece::Floor,{SideW,FrontW,FrontE,Post});
    const int LoftE=Hut.Panel(EPiece::Floor,{SideE,FrontE,Post});
    Hut.Wall(LoftW,V(120,-402,290),V(472,100,Loft),Board);
    Hut.Wall(LoftE,V(120,100,290),V(472,402,Loft),Board);
    Hut.Hew(LoftW,V(120,-402,266),V(146,100,290),Beam,3.);
    Hut.Hew(LoftE,V(120,100,266),V(146,402,290),Beam,3.);
    for(double Y:{-290.,-160.,-30.})Hut.Hew(LoftW,V(146,Y-8.,273),V(472,Y+8.,290),Beam,2.6);
    Hut.Hew(LoftE,V(146,232,273),V(472,248,290),Beam,2.6);
    Hut.Lantern(LoftW,V(262,-290,274),6.,14.,Tone.Lamp);
    Hut.Climb(V(-304,225,0),0.,424.,Loft,176.,Board,Beam);

    // Solid carved boards. They stop shots, as they look like they should.
    const int LoftRail=Hut.Panel(EPiece::Timber,{LoftW},100);
    Hut.Wall(LoftRail,V(122,-402,Loft),V(134,118,404),Pine);
    Hut.Worn(LoftRail,V(117,-402,404),V(139,122,413),Beam);
    for(int K=0;K<5;++K)for(int S:{-1,1})
    {
        const V Faceward=S<0?Aft:Fore,Mark(128+S*6.5,-350+K*104,360);
        Hut.Panelled(LoftRail,Mark-East*47.-Up*36.,Mark+East*47.+Up*36.,Faceward,Door,3.5,1.8);
        Hut.Lozenge(LoftRail,Mark+Faceward*2.2,Faceward,34.,29.,Leaf);
        Hut.Edelweiss(LoftRail,Mark+Faceward*4.9,Faceward,17.,Cream,Gold);
        for(double E:{-1.,1.})
            Hut.Stud(LoftRail,Mark+East*(37.*E)+Faceward*2.3,East*3.5,Up*10.,Faceward,2.,Gold);
    }

    const int Balcony=Hut.Panel(EPiece::Floor,{FrontW,FrontE,PorchW,PorchE});
    Hut.Wall(Balcony,V(500,-300,290),V(680,300,Loft),Board);
    Hut.Hew(Balcony,V(677,-306,280),V(690,306,Loft+1.),Beam);
    // Nine lobes hang below its edge, like the barge boards above.
    TArray<V> Fringe,Hem;
    for(int K=0;K<=54;++K)
    {
        const double Y=-304.+K*608./54.;
        Fringe.Add(V(693.4,Y,292));
        Hem.Add(V(693.4,Y,279.-13.*pow(sin(UE_DOUBLE_PI*(K%6)/6.),.7)));
    }
    Hut.Fret(Balcony,Fringe,Hem,Fore,4.,Cream);
    // The staircase reaches the far bay. Its landing stays free of greenery.
    for(int K=0;K<2;++K)
    {
        const V Start(694.,-286.+K*193.,283.);
        Hut.Garland(Balcony,Start,Start+East*193.,Fore,26.,true,K+Motif);
    }
    for(double Y:{-226.,26.})
    {
        Hut.Hew(Balcony,V(500,Y-8.,274),V(677,Y+8.,290),Beam,2.6);
        Hut.Lantern(Balcony,V(622,Y,275),9.,15.,Tone.Lamp);
    }
    const int BalconyRail=Hut.Panel(EPiece::Timber,{Balcony},110);
    Hut.Wall(BalconyRail,V(668,-300,Loft),V(680,112,404),Leaf);
    Hut.Wall(BalconyRail,V(500,-300,Loft),V(668,-288,404),Leaf);
    Hut.Wall(BalconyRail,V(500,288,Loft),V(680,300,404),Leaf);
    // Snow lies on the one in front, so only the other two are worn.
    Hut.Hew(BalconyRail,V(662,-306,404),V(686,118,414),Beam,2.6);
    Hut.Worn(BalconyRail,V(500,-306,404),V(662,-282,414),Beam);
    Hut.Worn(BalconyRail,V(500,282,404),V(686,306,414),Beam);
    Hut.Drift(BalconyRail,V(674,-94,414),V(0,213,0),V(13.2,0,0),5.,4.,12,4,6.);
    for(double Z:{319.,398.})Hut.Hew(BalconyRail,V(679.6,-299.,Z-3.5),V(684.,112.,Z+3.5),Door,1.2);
    Hut.Wreath(BalconyRail,V(680.4,-94.,358.),Fore,42.5,Door);
    for(int K=0;K<6;++K)
    {
        const V Mark(667.6,-265.+K*68.,358.);
        Hut.Panelled(BalconyRail,Mark-East*30.-Up*41.,Mark+East*30.+Up*41.,Aft,Door,2.4,1.3);
        Hut.Lozenge(BalconyRail,Mark+Aft*1.7,Aft,17.,30.,Cream);
        Hut.Stud(BalconyRail,Mark+Aft*3.4,East*11.,Up*20.,Aft,2.,Leaf);
    }
    for(int S:{-1,1})
    {
        for(int K:{0,1})
        {
            const double Y=-94.+S*(92.+K*68.);
            Hut.Panelled(BalconyRail,V(680.3,Y-32.,325.),V(680.3,Y+32.,392.),Fore,Door,3.,2.);
            if((K+Motif)%2)Hut.Edelweiss(BalconyRail,V(682.6,Y,358.),Fore,24.,Cream,Gold);
            else Hut.Star(BalconyRail,V(682.7,Y,358.),Fore,23.,Cream,Brass);
            for(double Sign:{-1.,1.})
                Hut.Stud(BalconyRail,V(682.7,Y+Sign*23.,358.),East*3.,Up*5.,Fore,2.2,Brass);
        }
        const V Outside=S<0?West:East;
        for(double X:{552.,624.})
        {
            Hut.Lozenge(BalconyRail,V(X,S*300.6,360),Outside,26.,35.,Door);
            Hut.Edelweiss(BalconyRail,V(X,S*303.2,360),Outside,20.,Cream,Gold);
        }
    }

    // Gables step up as plain panels. The heavy A-frame laps over the steps,
    // so what is painted and what stops a shot agree right up to the rafters.
    const double Knee=Under(402.)-1.,Brow=Under(240.)-1.;
    const int GableW=Hut.Panel(EPiece::Timber,{FrontW,SideW});
    const int GableE=Hut.Panel(EPiece::Timber,{FrontE,SideE});
    for(int S:{-1,1})
    {
        const int Id=S<0?GableW:GableE;
        Hut.Wall(Id,V(472,S<0?-402:90,Loft),V(500,S<0?-90:402,Knee),Board);
        Hut.Wall(Id,V(472,S<0?-240:90,Knee),V(500,S<0?-90:240,Brow),Board);
        Hut.Hew(Id,V(468,S*96-7,Loft),V(514,S*96+7,555),Beam,3.);
        Hut.Hew(Id,V(500,S*152-44,Loft+6.),V(508,S*152+44,490),Door,1.8);  // tucked under the rafter
        Hut.Panelled(Id,V(508.2,S*152-38,Loft+14.),V(508.2,S*152+38,482),Fore,Door,4.,1.8);
        Hut.Lozenge(Id,V(510.2,S*152,404),Fore,22.,56.,Cream);
        Hut.Star(Id,V(512.8,S*152,404),Fore,20.,Leaf,Gold);
        for(double Z:{341.,469.})
        {
            const V Hinge(510.2,S*115.,Z);
            Hut.Strap(Id,Hinge,Hinge+East*(S*48.),Fore,5.2);
            Hut.Oval(Id,Hinge+East*(S*35.)+Fore*1.9,Fore,V(2.8),Brass,8);
        }
    }
    constexpr double Tie=129.;
    const int Truss=Hut.Panel(EPiece::Timber,{GableW,GableE,SideW,SideE},220);
    const int BackGable=Hut.Panel(EPiece::Timber,{Back,YardW,StoreE});
    Hut.Wall(Truss,V(471,-90,554),V(501,90,Ridge-Tie/Cs+8.),Board);
    Hut.Hew(Truss,V(465,-114,553),V(517,114,575),Beam,3.);
    Hut.Wall(BackGable,V(-500,-402,Loft),V(-472,402,Knee),Board);
    Hut.Wall(BackGable,V(-500,-200,Knee),V(-472,200,Under(200.)-1.),Board);
    Hut.Hew(BackGable,V(-508,-404,304),V(-499,404,325),Beam);
    // A carved leaf, folded along its rib and pointed at both ends.
    auto Sprig=[&](int Id,V Root,V Way,V Out,double Long,double Broad,double Bend,FPaint Paint)
    {
        const V Side=Way^Out;
        Hut.Skin(Id,3,2,false,[&](int J,int I)
        {
            const double T=J/3.,K=I-1.;
            return Root+Way*(Long*T)+Side*(K*Broad*sin(UE_DOUBLE_PI*pow(T,.75))+Bend*T*T)+Out*(J%3 && I==1?3.4:.3);
        },[&](int,int I){return Tint(Paint,I==1?1.15:I?.8:.98);});
    };
    for(int S:{-1,1})
    {
        const FQuat Lie=Hut.Roll(-S*Slope);
        auto Raker=[&](double X,double Drop){return V(X,S*(201.-Sn*Drop),Under(201.)-Cs*Drop);};
        Hut.Solid(Truss,Raker(486.,Tie*.5),V(17,201./Cs,Tie*.5),Deck,Lie);
        Hut.Hewn(Truss,Raker(486.,Tie-13.),V(20,201./Cs-36.,6),Cream,Lie,2.6);
        // On either rafter an edelweiss is carved between two pairs of leaves.
        const V Heart=Raker(503.2,52.),Down(0,S*Cs,-Sn),Square(0,S*Sn,Cs);
        for(int T:{-1,1})for(int K:{-1,1})
        {
            const V Way=(Down*(T*.94)+Square*(K*.34)).GetSafeNormal();
            Sprig(Truss,Heart+Way*17.,Way,Fore,46.,8.5,(S*T*K>0?-1.:1.)*9.,Leaf);
        }
        Hut.Edelweiss(Truss,Heart,Fore,27.,Cream,Gold);
        // Any deeper and the upper corner breaks through the snow at 52 degrees.
        Hut.Solid(BackGable,Raker(-486.,81.),V(16,201./Cs,81),Deck,Lie);
    }
    // The rose touches the tie beam and both rafters, whatever their pitch. It is a snow crystal in a
    // moulded ring, and shows on the street and in the loft.
    const double Bloom=(Ridge-Tie/Cs-575.)*Cs/(1.+Cs);
    const V Rose(486,0,575.+Bloom);
    // It is more than a metre across, and people come close to it on the balcony and in the loft, so it
    // is properly round. The rim of the glass lies behind the ring.
    Hut.Spin(Truss,Rose,Fore,36,{{Bloom+2.,3,Tint(Cream,.78)},{Bloom+2.,21.5,Tint(Cream,.96)},{Bloom+.8,26,Tint(Cream,1.04)},{Bloom-2.6,29.2,Tint(Cream,1.1)},
        {Bloom-7.,29.2,Cream},{Bloom-10.6,26.6,Tint(Cream,.9)},{Bloom-12.4,23.4,Tint(Cream,.7)}});
    Hut.Spin(Truss,Rose,Fore,48,{{Bloom-11.6,24,Amber},{.72*Bloom,24.35,Honey},{.36*Bloom,24.5,Amber},{0,24.6,Honey}});
    Hut.Spin(Truss,Rose,Aft,28,{{Bloom,14,Tint(Cream,.8)},{Bloom-.6,22,Tint(Cream,.94)},{Bloom-3.2,25.8,Tint(Cream,1.06)},{Bloom-7.4,25.4,Cream},{Bloom-10.4,23,Tint(Cream,.74)}});
    Hut.Spin(Truss,Rose,Aft,48,{{Bloom-9.2,23.5,Amber},{.72*Bloom,23.9,Honey},{.36*Bloom,24.,Amber},{0,24.2,Honey}});
    for(int J=0;J<12;++J)
    {
        const double A=J*UE_DOUBLE_PI/6.;
        const V Frame=Rose+(East*cos(A)+Up*sin(A))*(Bloom-5.);
        Hut.Oval(Truss,Frame+Fore*29.,Fore,V(2.8,3.1,3.1),J%2?Brass:Bronze,8);
        Hut.Oval(Truss,Frame+Aft*25.3,Aft,V(2.3),Gold,8);
    }
    // One pointed crystal with four facets. It lies on the glass that Way leaves.
    auto Crystal=[&](V Foot,V Way,V Along,double Long,double Broad,double High)
    {
        const V Side=Way^Along,Belly=Foot+Along*(Long*.56);
        Hut.Skin(Truss,1,4,true,[&](int J,int I)
        {
            return J?Belly+Way*High:I==0?Foot+Along*Long:I==1?Belly+Side*Broad:I==2?Foot:Belly-Side*Broad;
        },[&](int J,int I){return Tint(Cream,J?1.06:I==3?.74:.9);});
    };
    for(const V& Way:{Fore,Aft})
    {
        const double Arm=Bloom-(Way.X>0.?11.:9.);
        const V Pane=Rose+Way*(Way.X>0.?24.25:23.9);
        for(int K=0;K<6;++K)
        {
            const double A=(K+1.5)*UE_DOUBLE_PI/3.;
            auto Ray=[&](double Turn){return V(0,Way.X*cos(A+Turn),sin(A+Turn));};
            Crystal(Pane+Ray(0.)*3.,Way,Ray(0.),Arm-3.,4.6,6.4);
            if(Way.X<0.)continue;       // plain on the inside
            for(int T:{-1,1})Crystal(Pane+Ray(0.)*(.42*Arm),Way,Ray(T*1.05),.36*Arm,3.4,4.8);
        }
        Hut.Spin(Truss,Pane,Way,6,{{8.5,0,Tint(Cream,.8)},{6.5,6.4,Cream},{0,8.4,Tint(Cream,1.1)}});
    }

    // Roof. One block spans the boards and the packed snow above them. Run is
    // measured down the slope from the ridge, Lift square to its underside.
    constexpr double Split=80.,Rear=-585.;
    const double Prow=716.+7.*double((N/5u)%3u),Tail=(Wide+105.)/Cs,Apex=Ridge+52./Cs;
    auto OnSlope=[&](double X,int S,double Run,double Lift)
    {
        return V(X,S*(Run*Cs+Lift*Sn),Ridge-Run*Sn+Lift*Cs);
    };
    const int Roofs[2][2]={
        {Hut.Panel(EPiece::Roof,{YardW,BackGable}),Hut.Panel(EPiece::Roof,{StoreE,BackGable})},
        {Hut.Panel(EPiece::Roof,{SideW,GableW,Truss}),Hut.Panel(EPiece::Roof,{SideE,GableE,Truss})}};
    for(int Front:{0,1})for(int S:{-1,1})
    {
        const int Id=Roofs[Front][S>0?1:0];
        const double X0=Front?Split:Rear,X1=Front?Prow:Split;
        const double Mid=(Tail-30.)*.5,Reach=(Tail+30.)*.5;
        const FQuat Lie=Hut.Roll(-S*Slope);
        Hut.Block(Id,OnSlope((X0+X1)*.5,S,Mid,26.),V((X1-X0)*.5,Reach,26),Lie);
        Hut.Box(Id,OnSlope((X0+X1)*.5,S,Mid,8.),V((X1-X0)*.5,Reach,8),Deck,Lie);
        for(double U:{.26,.93})
        {
            const V Rafter=OnSlope(FMath::Lerp(X0,X1,Front?U:1.-U),S,Tail*.5-8.,-8.),Half(7,Tail*.5-8.,8);
            if(U>.5)Hut.Hewn(Id,Rafter,Half,Beam,Lie);      // these show under the verge
            else Hut.Box(Id,Rafter,Half,Beam,Lie);
        }

        // Powder drapes over the ridge and collects again at the toe of the slope.
        // Coordinates and colour are a function of the house, independent of which
        // roof panel owns them. Equal spacing on both sides of Split also matches
        // the central differences used for the shading normals there.
        constexpr int Level=20;
        auto AlongRoof=[&](double End,int J)
        {
            const double D=End-Split,T=double(J)/Level;
            const double Step=Front?32.:-32.;
            if(J<0)return Split+J*Step;
            return Split+J*Step+(D-Level*Step)*(T*(J-1.)/(Level-1.));
        };
        static constexpr double Fall[][4]={
            {0,0,48.4,0},{0,0,52,.01},{0,-5,52,0},{.045,0,51,.02},
            {.12,0,49,0},{.2,0,48,.06},{.28,0,49,.1},{.36,0,50,.05},
            {.44,0,52,0},{.52,0,50,.01},{.6,0,47,.08},{.68,0,47,.13},
            {.76,0,49,.07},{.84,0,54,.01},{.935,0,58,0},{1,3,55,.03},
            {1,12,51,.06},{1,19,44,.17},{1,23,35,.31},{1,24,26,.46},
            {1,21,19,.68},{1,15,13,.86},{1,8,9,.94},{1,-1,6,1}};
        constexpr int Cols=UE_ARRAY_COUNT(Fall)-1,Brim=15,Rows=Level+7;
        const double Verge=Front?Prow-14.:Rear+14.;
        auto Lip=[&](double X)
        {
            return 6.7+4.6*sin(X*.023+S*1.3+N%7u)+1.4*cos(X*.071+Lee);
        };
        auto Layer=[&](double X,int Col)
        {
            double Run=Fall[Col][0]*Tail+Fall[Col][1],Lift=Fall[Col][2];
            const double Wave=sin(X*.013+N%7u),Push=sin(X*.023+S*.71);
            if(Col<3)
            {
                Lift+=1.55*Wave;
                Run=(Col==0?0.:Col==1?13.:32.)/Cs-Lift*Grade;
            }
            else if(Col<Brim)
            {
                Lift+=3.8*sin(X*.0117+Run*.012+S)+2.3*cos(X*.018-Run*.023+Lee);
                Lift+=3.5*Push*FMath::SmoothStep(.64,1.,Run/Tail);
            }
            else
            {
                const double W=FMath::Clamp((Col-Brim)*.25,0.,1.);
                if(Col<Cols)Run+=(4.4*sin(X*.018+S*2.)+2.2*Push)*(1.+.38*W);
                Lift+=FMath::Lerp(3.5*Push,Lip(X)-6.,W);
            }
            return FVector2D(Run,Lift);
        };
        auto Blanket=[&](int Row,int Col)
        {
            const double Turn=FMath::Clamp(double(Row-Level)/(Rows-Level),0.,1.)*UE_DOUBLE_HALF_PI;
            const double Left=cos(Turn);
            const bool Carved=Front && Col>=3;
            // Roll back into the timber at the last cut. In particular the snow
            // comes *behind* the painted face, instead of ending just beyond it.
            const double Nose=Carved?20.:11.;
            const double X=AlongRoof(Verge,FMath::Min(Row,Level))+(Front?1.:-1.)*(Nose*sin(Turn)+6.*sin(2.*Turn));
            FVector2D Spot=Layer(X,Col);
            if(Row>Level)
            {
                if(Col>=Brim)Spot.X=FMath::Lerp(Tail-16.,Spot.X,Left);
                Spot.Y=FMath::Lerp(Carved?25.:14.,Spot.Y,Left);
            }
            if(Col<3)Spot.X=(Col==0?0.:Col==1?13.:32.)/Cs-Spot.Y*Grade;
            return OnSlope(X,S,Spot.X,Spot.Y);
        };
        // At the corner of the eave the whole lip runs together into one point of the verge.
        const int First=Hut.Drape(Id,Rows,Cols,V(0,S*Sn,Cs),Blanket,[&](int Row,int Col)
        {
            const double Depth=FMath::Max(Fall[Col][3],(Row-Level)*.108);
            const double Chute=Col>2 && Col<Brim?.037*(1.+sin(.82*Col+Row*.76*(Front?1.:-1.))):0.;
            return Blend(Snow,Blend(Lilac,Ice,.13),Depth+Chute);
        },true,Brim);
        // Along the ridge both halves of the roof are lit straight from above, so that their snow meets
        // in a soft back and not in a crease.
        if(Hut.Draw)for(int Row=0;Row<=Rows;++Row)
        {
            V& Lit=Hut.Kit.Art(Id).N[First+Row*(Cols+1)];
            Lit=V::VectorPlaneProject(Lit,Hut.Toward(East)).GetSafeNormal();
        }
        // The cut through the snow. It shows once the other half of the roof is gone.
        const V Cut=Front?Aft:Fore,Edge=OnSlope(Split,S,Tail,16.);
        auto Sole=[&](int Col)
        {
            if(Col>=Brim)return Edge;
            const double Run=Col<3?(Col==0?0.:Col==1?13.:32.)/Cs-16.*Grade:Layer(Split,Col).X;
            return OnSlope(Split,S,Run,16.);
        };
        for(int Col=0;Col<Brim;++Col)Hut.Face(Id,Sole(Col),Sole(Col+1),Blanket(0,Col+1),Blanket(0,Col),Cut,Lilac);
        for(int Col=Brim;Col<Cols;Col+=2)Hut.Face(Id,Edge,Blanket(0,Col),Blanket(0,Col+1),Blanket(0,Col+2),Cut,Lilac);
        for(int K=0;K<6;++K)
        {
            const double X=FMath::Lerp(X0,X1,(K+Frost.FRandRange(.2,.8))/6.);
            const double Long=Frost.FRandRange(25.,66.);
            const bool Doorway=S<0 && X>-370. && X<-100.;
            Hut.Crystals(Id,OnSlope(X,S,Tail+5.,Lip(X)+10.),Doorway?21.:Long+3.,Doorway?3.8:2.4+Long*.05,2*K+Front+Motif);
        }
        if(Front)
        {
            // Carved barge boards hide the edge of the roof. Seven lobes hang along each, it ends in a
            // scroll at the eave, and above the ridge it crosses the other and curls outwards as a horn.
            const double Deep=S<0?12.:15.2;
            auto Mark=[&](double Run,double Lift){return OnSlope(Prow+Deep,S,Run,Lift);};
            TArray<V> Upper,Lower;
            for(int K=0;K<=70;++K)
            {
                const double Run=FMath::Lerp(34.,Tail-26.,K/70.);
                Upper.Add(Mark(Run,28));
                Lower.Add(Mark(Run,-5.-17.*pow(sin(UE_DOUBLE_PI*(K%10)/10.),.7)));
            }
            Hut.Fret(Id,Upper,Lower,Fore,Deep,Leaf,FJoinery::Under|FJoinery::Behind);
            constexpr int Worked=FJoinery::Under|FJoinery::Over|FJoinery::Behind|FJoinery::Butt;
            Upper={Mark(Tail-26.,28)};
            Lower={Mark(Tail-26.,-5)};
            for(int K=0;K<=20;++K)
            {
                const double T=K/20.,A=UE_DOUBLE_HALF_PI-4.36*T,Far=29.-13.*T,Near=6.+7.*T;
                Upper.Add(Mark(Tail-4.+Far*cos(A),-1.+Far*sin(A)));
                Lower.Add(Mark(Tail-4.+Near*cos(A),-1.+Near*sin(A)));
            }
            Hut.Fret(Id,Upper,Lower,Fore,Deep,Leaf,Worked);
            Upper={Mark(34,28),Mark(-2,28),Mark(-40,26.5)};
            Lower={Mark(34,-5),Mark(-2,-9),Mark(-40,-8)};
            FVector2D Heart(-76,9);
            double Last=0.;
            TArray<V,TInlineAllocator<24>> Inlay;
            for(int K=0;K<=20;++K)
            {
                // Step along the middle of the horn, which bends towards the ground and tapers.
                const double T=K/20.,A=3.75*pow(T,1.25),Half=FMath::Lerp(15.,1.8,pow(T,.8));
                if(K)Heart-=FVector2D(cos((A+Last)*.5),sin((A+Last)*.5))*(7.1-3.6*T);
                Last=A;
                Upper.Add(Mark(Heart.X-sin(A)*Half,Heart.Y+cos(A)*Half));
                Lower.Add(Mark(Heart.X+sin(A)*Half,Heart.Y-cos(A)*Half));
                Inlay.Add(Mark(Heart.X,Heart.Y)+Fore*.58);
            }
            Hut.Fret(Id,Upper,Lower,Fore,Deep,Leaf,Worked);
            Hut.Forged(Id,Inlay,Fore,3.1,.98,Brass,7);
            Hut.Oval(Id,Inlay[0],Fore,V(4.5,8.5,8.5),Brass);
            // The horns meet above the ridge pole. Gold follows the grain and
            // the same leaf-and-diamond cut repeats down each side of the roof.
            Hut.Hewn(Id,OnSlope(Prow+Deep-1.,S,(Tail-4.)*.5,24.),V(4,(Tail-16.)*.5,4.5),Cream,Lie);
            const V Along=Mark(17,0)-Mark(0,0),Rise=Mark(0,10)-Mark(0,0);
            for(int K=0;K<7;++K)
            {
                const double At=FMath::Lerp(34.,Tail-26.,(K+.5)/7.);
                const V Hub=Mark(At,1.)+Fore*.24;
                Hut.Stud(Id,Hub,Along*1.24,Rise*1.32,Fore,4.6,Cream);
                Hut.Stud(Id,Hub+Fore*3.8,Along*.56,Rise*.64,Fore,3.8,Brass);
                for(double Sign:{-1.,1.})
                {
                    const V Root=Mark(At+Sign*17.,1.)+Fore*.4;
                    Hut.Blade(Id,Root,Along*(1.82*Sign)+Rise*.98,Fore,5.8,3.6,Door);
                    Hut.Blade(Id,Root+Rise*.42,Along*(1.07*Sign)+Rise*1.03,Fore,3.2,3.2,Gold);
                }
            }
            // Lights hang under, never over, the painted board. Their top
            // corners tuck into its deep lobes, clear of the opening below.
            auto Tack=[&](double U){return Mark(FMath::Lerp(34.,Tail-26.,U),-1.)-Fore*(Deep*.5);};
            for(int K=0;K<3;++K)
                Hut.Garland(Id,Tack((.5+K*2.)/7.),Tack((2.5+K*2.)/7.),Fore,51.,false,K+Motif);
            Hut.Rod(Id,V(478,S*250,Under(250.)-14.),V(Prow-4.,S*250,Under(250.)-14.),12.,Pine,9);
        }
        if((S>0)!=(Lee>0.))continue;

        // The cornice tapers to nothing at both verges and curls over to leeward like a wave. Its
        // columns are how far out and how high they lie over the ridge, and their shade.
        static constexpr double Curl[][3]={{-66,-9,.1},{-28,-3,0},{12,25,0},{52,39,0},{85,35,0},{107,19,.1},{118,-3,.35},
            {114,-25,.65},{101,-34,.9},{88,-18,1},{69,-8,1},{51,-24,1},{44,-9,.9}};
        constexpr int Hook=UE_ARRAY_COUNT(Curl)-1;
        auto Roll=[&](int Col,int Axis)
        {
            const int K=Col/2;
            if(!(Col%2))return Curl[K][Axis];
            return .5625*(Curl[K][Axis]+Curl[K+1][Axis])-.0625*(Curl[FMath::Max(K-1,0)][Axis]+Curl[FMath::Min(K+2,Hook)][Axis]);
        };
        auto Crest=[&](int Row,int Col)
        {
            const double X=AlongRoof(Front?Prow-18.:Rear+18.,Row),T=FMath::Clamp((X-Rear)/(Prow-Rear),0.,1.);
            const double Taper=FMath::SmoothStep(.015,.086,FMath::Min(T,1.-T));
            const double Size=(.15+.92*sin(UE_DOUBLE_PI*T)*(1.+.13*sin(X*.0121+double(N%5u))))*Taper;
            const double Seat=Col==0 || Col==2*Hook?-FMath::Abs(Roll(Col,0))*Grade-9.:0.;
            const double Peak=Ridge+Layer(X,0).Y/Cs;
            return V(X,Lee*Roll(Col,0)*Size,Peak+(Seat+Roll(Col,1))*Size);
        };
        Hut.Drape(Id,Level,2*Hook,V(0,Lee*.6,.8),Crest,[&](int,int Col){return Blend(Snow,Lilac,Roll(Col,2));},true,0);
        const double End=FMath::Lerp(Split,Front?Prow:Rear,.7);
        Hut.Block(Id,V((Split+End)*.5,Lee*34.,Apex+3.),V(FMath::Abs(End-Split)*.5,55,29));
        if(Front)
        {
            // The turned end covers the front of the ridge pole. The back shows if the truss is shot away.
            Hut.Turned(Id,V(478,0,Ridge-30.),Fore,0.,Prow-460.,15.,15.,Beam,10);
            Hut.Spin(Id,V(478,0,Ridge-30.),Fore,10,{{0,0,Beam},{15,0,Beam}});
            Hut.Spin(Id,V(Prow+18.,0,Ridge-30.),Fore,10,{{15,-.2,Tint(Beam,.7)},{17,4,Tint(Beam,1.25)},{11,10.5,Beam},{0,13,Tint(Beam,1.15)}});
            Hut.Lantern(Id,V(Prow-12.,0,Ridge-43.),18.,30.,Tone.Lamp);
            Hut.Owl(Id,V(Prow-12.,0,Ridge-98.5),Fore,30.,Leaf,true);
        }
    }

    // Stacked logs, seen end on. Dark core behind, snow on the top course. No two neighbours stand out
    // equally far.
    auto Butts=[&](int Id,V Corner,V Along,V Out,int Across,int High,double R)
    {
        for(int J=0;J<High;++J)for(int I=0;I<Across;++I)
            Hut.LogEnd(Id,Corner+Along*(R*(2*I+1))+Up*(R*(2*J+1)),Out,R*.99,2.4+(2*I+J)%3*1.5,Tint(Pine,(I+J)%2?.82:1.02));
    };
    // The bark of one such log, Long from the west side to the east. Corner is where its stack begins on
    // the west side. From and To count elevenths of a turn, from the street upwards.
    auto Rind=[&](int Id,V Corner,int I,int J,double R,double Long,int From,int To)
    {
        Hut.Bark(Id,Corner+V(R*(2*I+1),.5*Long,R*(2*J+1)),East*(.5*Long),R*.99,From,To,Tint(Pine,(I+J)%2?.82:1.02));
    };
    if(Stoop)
    {
        Hut.Climb(V(1104,205,0),UE_DOUBLE_PI,424.,Loft,180.,Snow,Beam);
        const int Pile=Hut.Panel(EPiece::Prop);
        Hut.Body(Pile,V(684,130,0),V(806,280,123));
        // The core lies 11 cm inside, and covers the edges of the bark. Seven of the nine logs lie on the
        // outside. Each has a column, a row and as much of a turn as can be seen.
        Hut.Slab(Pile,V(696,130,0),V(794.8,280,110.4),Dusk);
        static constexpr int Outer[][4]={{2,0,-2,2},{2,1,-2,2},{2,2,-2,5},{1,2,0,5},{0,2,0,8},{0,1,3,8},{0,0,3,8}};
        for(const auto& Log:Outer)Rind(Pile,V(684,130,0),Log[0],Log[1],20.4,150.,Log[2],Log[3]);
        Butts(Pile,V(684,130,0),Fore,West,3,3,20.4);
        Butts(Pile,V(684,280,0),Fore,East,3,3,20.4);
    }
    else
    {
        // Climbs of 111, 110 and 91 cm end at the gap in the balcony rail.
        const int Low=Hut.Panel(EPiece::Prop,{},130),High=Hut.Panel(EPiece::Prop,{Low});
        Hut.Body(Low,V(684,116,0),V(862,294,111));
        Hut.Body(High,V(684,116,111),V(768,294,221));
        // Whole logs lie along the back, where the porch looks at it.
        Hut.Slab(Low,V(709,116,0),V(862,294,111),Dusk);
        Hut.Slab(High,V(700.5,116,111),V(768,294,221),Dusk);
        for(int J=0;J<2;++J)Rind(Low,V(691,116,0),0,J,27.3,178.,3,8);
        for(int J=0;J<3;++J)Rind(High,V(689,116,111),0,J,18.3,178.,3,8);
        Hut.Drift(Low,V(816,205,111),V(51.5,0,0),V(0,92.5,0),2.6,7.,6,6,7.);
        Hut.Drift(High,V(727,205,221),V(46.5,0,0),V(0,92.5,0),2.6,7.,6,6,8.);
        Butts(Low,V(862,123,0),East,Fore,3,2,27.3);
        Butts(High,V(768,123,111),East,Fore,3,2,27.3);
        for(int S:{-1,1})
        {
            const double Y=S<0?116.:294.;
            Butts(Low,V(691,Y,0),Fore,S<0?West:East,3,2,27.3);
            Butts(High,V(689,Y,111),Fore,S<0?West:East,2,3,18.3);
        }
    }

    // The carver's bench, a sleeping shelf, the wood store and the yard.
    const int Bench=Hut.Panel(EPiece::Prop,{},120);
    Hut.Wall(Bench,V(-118,-399,0),V(118,-306,86),Board);
    Hut.Hew(Bench,V(-124,-400,84),V(124,-300,92),Beam,2.6);
    for(int K=-1;K<=1;++K)
    {
        Hut.Panelled(Bench,V(K*76-32,-305.6,14),V(K*76+32,-305.6,70),East,Leaf);
        Hut.Spin(Bench,V(K*76.,-304.,59.),East,10,{{5.,0.,Bronze},{4.2,2.,Brass},{2.4,3.,Gold},{3.8,5.,Brass},{0.,7.,Bronze}});
        Hut.Stud(Bench,V(K*76.,-303.6,33.),Fore*9.,Up*12.,East,2.,Cream);
    }
    Hut.Ashlar(Bench,V(-94,-388,92),V(-30,-330,103),Ice,3.);
    Hut.Owl(Bench,V(-62,-359,115.),East,11.2,Leaf);
    IceLamp(Bench,V(22,-350,92),15.);
    IceLamp(Bench,V(78,-360,92),20.);
    Hut.Slab(YardW,V(-104,-403,188),V(108,-393,197),Beam);
    for(int K=0;K<5;++K)
    {
        // Turned handles sit in individual hooks. The cutting edges are
        // different widths, from the scoring tool to a broad ice chisel.
        const V Peg(-79.+K*42.,-388.,191.);
        const V Loop[]={Peg+East,Peg+East*5.-Up*4.,Peg+East*3.-Up*8.,Peg-Up*9.+West*7.};
        Hut.Forged(YardW,Loop,Fore,1.7,1.4,Bronze,7);
        Hut.Spin(YardW,Peg,Up,12,{{2.1,-17.,Iron},{4.5,-15.,Brass},{4.3,-12.,Gold},
            {3.3,-11.,Beam},{5.5,1.,K%2?Door:Board},{4.7,9.,Pine},{0.,10.,Beam}});
        const double Length=30.+(K%3)*5.;
        Hut.Turned(YardW,Peg,Up,-Length,-16.,2.1,1.9,Iron,8);
        const double Cut=2.1+1.45*K;
        const V Left[]={Peg+V(-Cut,0.,-Length-13.),Peg+V(-Cut*.83,0.,-Length-7.),Peg+V(-2.1,0.,-Length+.6)};
        const V Right[]={Peg+V(Cut,0.,-Length-13.),Peg+V(Cut*.83,0.,-Length-7.),Peg+V(2.1,0.,-Length+.6)};
        Hut.Fret(YardW,Left,Right,East,2.2,Pewter,FJoinery::Under|FJoinery::Over|FJoinery::Butt);
        Hut.Rib(YardW,Left[0],Right[0],East,1.,.85,Ice);
    }
    if(Hut.Draw)
    {
        // A boxwood mallet left at a slant, and translucent flakes knocked
        // off the little owl. Their scattering needs no new random rolls.
        const V Head(-94.,-315.,100.),Along=V(.98,.16,0.).GetSafeNormal(),Across=Up^Along;
        Hut.Spin(Bench,Head,Across,12,{{0.,-12.,Beam},{6.8,-12.,Pine},{8.,-10.,Board},{7.,-6.,Beam},
            {7.,6.,Board},{8.,10.,Pine},{6.8,12.,Pine},{0.,12.,Board}});
        Hut.Spin(Bench,Head,Along,10,{{2.,5.,Beam},{2.8,10.,Board},{2.1,30.,Pine},{3.7,45.,Board},{3.,49.,Beam},{0.,50.,Beam}});
        for(int K=0;K<14;++K)
        {
            const double A=2.3*K;
            const V Chip(-16.+10.*cos(A),-357.+32.*sin(1.74*K),92.05);
            const double R=2.4+K%3;
            Hut.Stud(Bench,Chip,V(cos(A),sin(A),0.)*R,V(sin(A),-cos(A),0.)*(.59*R),Up,1.6+.8*(K%3),K%2?Ice:Hoar);
        }
    }

    const int Bed=Hut.Panel(EPiece::Prop,{LoftE});
    Hut.Wall(Bed,V(270,290,Loft),V(470,394,Loft+42.),Board);
    for(int K=0;K<3;++K)
    {
        const V Mark(305.+K*65.,289.6,Loft+20.);
        Hut.Panelled(Bed,Mark-Fore*30.-Up*15.,Mark+Fore*30.+Up*15.,West,Door,2.4,1.4);
        Hut.Oval(Bed,Mark+West*2.,West,V(3.),Brass,8);
    }
    // Bedding whose rims roll off over a share of its size. A quilt is also drawn in at every other
    // corner of its grid.
    auto Bedding=[&](V Foot,V Half,double Roll,double Tuft,int Rows,FPaint Paint)
    {
        auto Place=[=](int K)
        {
            const int Near=FMath::Min(K,Rows-K);
            return (2*K<Rows?-1.:1.)*(2*K==Rows?0.:Near==0?1.:Near==1?1.-Roll:.5);
        };
        Hut.Drape(Bed,Rows,Rows,Up,[&](int J,int I)
        {
            const int Near=FMath::Min3(J,Rows-J,FMath::Min(I,Rows-I));
            return Foot+Half*V(Place(J),Place(I),Near==0?0.:Near==1?.76:1.-((J+I)%2?Tuft:0.));
        },[&](int J,int I)
        {
            if(Tuft>0. && I>0 && I<Rows && J>0 && J<Rows)
            {
                const int D=FMath::Abs(I-Rows/2)+FMath::Abs(J-Rows/2);
                return Woven(D==0?Cream:D==1?Door:D==2?Paint:D==3?Blend(Paint,Cream,.48):Door);
            }
            return Tint(Paint,J%Rows==0 || I%Rows==0?.8:1.04);
        });
    };
    Bedding(V(392,341,Loft+30.),V(80,55,23),.07,.24,6,Cloth);
    Bedding(V(291,343,Loft+40.),V(17.5,43.5,18),.24,0.,4,Cream);
    const int Store=Hut.Panel(EPiece::Prop,{},120);
    Hut.Wall(Store,V(-300,318,0),V(100,400,128),Dusk);
    Hut.Slab(Store,V(-303,316,121),V(103,401,130),Board);
    // Five stacks of logs where it shows beneath the stair. The last one turns its side to the door.
    for(int K=0;K<15;++K)
        Hut.LogEnd(Store,V(-81+K%5*41,318,20.2+K/5*40.2),West,20.,2.2+(2*(K%5)+K/5)%3*1.3,Tint(Pine,(K%5+K/5)%2?.82:1.02));
    Hut.Logs(Store,V(96,318,0),V(96,400,0),0.,121.,3,Fore,Pine);

    const int Yard=Hut.Panel(EPiece::Prop,{},130);
    Hut.Block(Yard,V(786,-346,61),V(98,50,61));
    if((N/3u)%2u)
    {
        for(int S:{-1,1})
        {
            // Each runner sweeps up in front and curls back. The last number is half its thickness.
            static constexpr double Sweep[][3]={{690,6.5,4.5},{858,6.5,4.5},{869,7.6,4.5},{878.5,11.6,4.4},{885,18.6,4.3},{888,27.4,4.1},{887,36.2,3.8},
                {881.8,43,3.3},{874,46,2.7},{866.6,44.4,2.},{863.6,39.6,1.2}};
            constexpr int Bends=UE_ARRAY_COUNT(Sweep);
            TArray<V,TInlineAllocator<12>> Upper,Lower;
            for(int K=0;K<Bends;++K)
            {
                const double* Next=Sweep[FMath::Min(K+1,Bends-1)];
                const double* Last=Sweep[FMath::Max(K-1,0)];
                const V Heart(Sweep[K][0],-341+S*40,Sweep[K][1]),Square=V(Last[1]-Next[1],0,Next[0]-Last[0]).GetSafeNormal()*Sweep[K][2];
                Upper.Add(Heart+Square);
                Lower.Add(Heart-Square);
            }
            Hut.Fret(Yard,Upper,Lower,East,10.,Leaf,FJoinery::Under|FJoinery::Over|FJoinery::Behind|FJoinery::Butt);
            Hut.Slab(Yard,V(784+S*56-7,-392,11),V(784+S*56+7,-300,36),Beam);
        }
        Hut.Hew(Yard,V(690,-395,34),V(882,-297,46),Board,2.6);
        Hut.Ashlar(Yard,V(700,-386,46),V(790,-308,122),Ice,4.5);
        Hut.Ashlar(Yard,V(800,-380,46),V(872,-314,63),Tint(Ice,.86),4.5);
        Hut.Owl(Yard,V(836,-347,82.3),V(.93,.367,0.).GetSafeNormal(),17.8,Cloth);
        Hut.Slab(Yard,V(738,-389,46),V(750,-305,125),Cloth);
    }
    else
    {
        Hut.Slab(Yard,V(690,-394,-4),V(882,-298,38),Board);
        Hut.Drift(Yard,V(786,-346,38),V(101,0,0),V(0,53,0),3.,8.,6,6,9.);
        for(int K:{-1,1})IceLamp(Yard,V(786+K*62,-346,39),25.);
        Hut.Owl(Yard,V(786,-346,66.),V(.76,.65,0.).GetSafeNormal(),23.2,Leaf);
    }

    // Chests face the room with 150 cm to stand in. The routes stay a capsule
    // and a hand's breadth from the hearth, newel, bench and carved boards.
    Hut.Chest(V(392,270,0),UE_DOUBLE_PI);
    Hut.Chest(V(296,-285,Loft),UE_DOUBLE_HALF_PI,LoftW);
    Hut.Walk({V(1290,-100,0),V(330,-100,0),V(228,126,0),V(240,270,0)});
    Hut.Walk({V(-235,-1230,0),V(-235,-330,0),V(-225,-20,0),V(-380,95,0),V(-380,225,0),V(-304,225,0),
              V(120,225,Loft),V(205,225,Loft),V(296,60,Loft),V(296,-135,Loft)});
    if(Stoop)Hut.Walk({V(1330,205,0),V(1104,205,0),V(680,205,Loft),V(592,205,Loft),V(592,0,Loft),
                       V(396,0,Loft),V(296,-135,Loft)});
}

const FPaint Stone(0x968590,.9f),Basalt(0x665870,.9f),Quoin(0xc4a98f,.88f),Lime(0xf0d3a2,.92f);
const FPaint Oak(0x7f4238,.8f),Stave(0xe3a24b,.7f),Copper(0x42b398,.44f,.5f,.08f),Hemp(0xd9b27c,.9f);

constexpr FLivery Autumn[]={
    {0xcb8437,0x2c7f78,0xb8452f,0xff6a3a},
    {0xab5331,0x3b4c88,0xe2a03c,0xffa03c},
    {0x82506a,0xd08a34,0x2f7d78,0xff5f44},
    {0xbd9049,0x8c2f3b,0x40588f,0xff8a34}};

// The cooperage is half a cask itself. Wide staves and iron hoops span a
// stone workshop with a side gallery. Its crown can be walked on and the
// lower staves cannot. The hoist hatch opens above a climbable barrel stack.
static void Cooperage(FNightLandscape& Site,V Base,double Yaw,uint32 N)
{
    FJoinery Hut(Site,Base,Yaw,((N^(N>>2))&1u)?-1.:1.,-40.);
    const FLivery& Tone=Autumn[N%4u];
    const FPaint Stain(Tone.Leaf,.68f),Door(Tone.Door,.62f),Cloth(Tone.Cloth,.8f);
    const int Motif=int((N+1u)%3u);
    FRandomStream Chisel(int32(N%8191u)*11+907);    // ornament only
    constexpr double Loft=312.;

    // Flagstones and both door sills lie flush on the terrain and outlast the
    // walls and the cresset. The panel exists on every host, drawn or not.
    const int Ground=Hut.Kit.Paving();

    // Each stone wall is a root. Dress takes its outer face, a flat rectangle.
    const int FrontW=Hut.Panel(EPiece::Masonry),FrontE=Hut.Panel(EPiece::Masonry);
    const int SideW=Hut.Panel(EPiece::Masonry),YardW=Hut.Panel(EPiece::Masonry);
    const int SideE=Hut.Panel(EPiece::Masonry),StoreE=Hut.Panel(EPiece::Masonry);
    const int Back=Hut.Panel(EPiece::Masonry);
    Hut.Wall(FrontW,V(448,-438,0),V(480,-215,Loft),Stone);
    Hut.Wall(FrontE,V(448,15,0),V(480,438,Loft),Stone);
    Hut.Wall(FrontE,V(448,-215,262),V(480,15,Loft),Stone);
    Hut.Wall(SideW,V(-45,-470,0),V(480,-438,Loft),Stone);
    Hut.Wall(YardW,V(-480,-470,0),V(-235,-438,Loft),Stone);
    Hut.Wall(YardW,V(-235,-470,255),V(-45,-438,Loft),Stone);
    Hut.Wall(SideE,V(0,438,0),V(480,470,Loft),Stone);
    Hut.Wall(StoreE,V(-480,438,0),V(0,470,Loft),Stone);
    Hut.Wall(Back,V(-480,-438,0),V(-448,438,Loft),Stone);
    auto Dress=[&](int Id,V Lo,V Hi,V Out,int Count)
    {
        const V Along=FMath::Abs(Out.X)>.5?East:Fore;
        const double Span=(Hi-Lo)|Along;
        Hut.Slab(Id,Lo-Up*6.,V(Hi.X,Hi.Y,42)+Out*6.,Basalt);
        for(int K=0;K<Count;++K)
        {
            const double Run=Span*(K+Chisel.FRandRange(.3,.7))/Count,High=Chisel.FRandRange(82.,264.);
            const double Wide=Chisel.FRandRange(19.,31.),Tall=Chisel.FRandRange(11.,16.);
            // Each stone stands proud of the wall, and its edges are struck off.
            const V Mid=Lo+Along*Run+Up*High,Size=Along*Wide+Up*Tall;
            Hut.Panelled(Id,Mid-Size,Mid+Size,Out,K%2?Quoin:Tint(Stone,.78),2.8,3.5);
        }
        // Lime wash keeps the room bright and a player's outline clear.
        const V In=Out*-32.7;
        Hut.Patch(Id,Lo+In,V(Hi.X,Hi.Y,290)+In,-Out,Lime);
        Hut.Patch(Id,Lo+In*1.02,V(Hi.X,Hi.Y,76)+In*1.02,-Out,Tint(Lime,.6));
    };
    Dress(FrontW,V(480,-438,0),V(480,-215,Loft),Fore,2);
    Dress(FrontE,V(480,15,0),V(480,438,Loft),Fore,3);
    Dress(SideW,V(-45,-470,0),V(480,-470,Loft),West,3);
    Dress(YardW,V(-480,-470,0),V(-235,-470,Loft),West,2);
    Dress(SideE,V(0,470,0),V(480,470,Loft),East,3);
    Dress(StoreE,V(-480,470,0),V(0,470,Loft),East,3);
    Dress(Back,V(-480,-438,0),V(-480,438,Loft),Aft,4);
    auto Corner=[&](int Id,int EndX,int EndY)
    {
        Hut.Slab(Id,V(EndX*478.,EndY*430.,-6),V(EndX*486.,EndY*476.,42),Basalt);
        for(int K=0;K<3;++K)
        {
            const double Long=K%2?30.:54.,Deep=K%2?54.:30.,Z=44.+K*90.;
            Hut.Slab(Id,V(EndX*(480.-Long),EndY*(470.-Deep),Z),V(EndX*485.,EndY*475.,Z+60.),Quoin);
        }
    };
    Corner(SideW,1,-1);Corner(SideE,1,1);Corner(YardW,-1,-1);Corner(StoreE,-1,1);

    // Cart door, 230 by 262 under a shallow arch, leaves folded back. The stones of the arch are cut as
    // wedges with a finger's breadth between them, and the keystone is the longest.
    for(int K=-2;K<=2;++K)
    {
        // A corner of the stone, Side of a breadth from the middle of the arch. Joints lean outwards.
        auto Wedge=[&](double Side,double High,double X)
        {
            return V(X,-100.+49.*Side+High*sin(.1*Side),289.-2.6*Side*Side+High*cos(.1*Side));
        };
        const double Tall=K?22.:28.;
        const FPaint Rock=K%2?Basalt:Quoin;
        const V Rim[]={Wedge(K-.49,-Tall,486.6),Wedge(K+.49,-Tall,486.6),Wedge(K+.49,Tall,486.6),Wedge(K-.49,Tall,486.6)},Deep(-11.6,0,0);
        for(int I=0;I<4;++I)
        {
            const V Next=Rim[(I+1)%4];
            Hut.Face(FrontE,Rim[I],Next,Next+Deep,Rim[I]+Deep,Rim[I]+Next-Rim[(I+2)%4]-Rim[(I+3)%4],Tint(Rock,I?.92:.8));
        }
        Hut.Tablet(FrontE,Rim,Fore,2.8,2.4,Rock);
        // The outer two hang into the doorway, where they are seen from the room as well.
        if(K*K==4)Hut.Face(FrontE,Rim[0]+Deep,Rim[1]+Deep,Rim[2]+Deep,Rim[3]+Deep,Aft,Rock);
    }
    Hut.Slab(Ground,V(446,-220,-6),V(516,20,1.7),Quoin);
    Hut.Hew(FrontW,V(481,-332,6),V(489.5,-219,254),Door,1.8);
    Hut.Hew(FrontE,V(481,19,6),V(489.5,132,254),Door,1.8);
    // Two strap hinges to a leaf. It is folded back, so their heels are next to the doorway.
    for(double Z:{48.5,212.5})
    {
        Hut.Strap(FrontW,V(489.5,-223,Z),V(489.5,-328,Z),Fore);
        Hut.Strap(FrontE,V(489.5,23,Z),V(489.5,128,Z),Fore);
    }
    for(int Id:{FrontW,FrontE})
    {
        const double Y=Id==FrontW?-240.:40.;
        Hut.Crook(Id,V(480,Y,290),Fore,51.);
        Hut.Lantern(Id,V(531,Y,290),7.,16.,Tone.Lamp,false);
    }
    Hut.Window(FrontE,V(464,332,182),Fore,42.,48.,16.,Oak,Door,Motif);
    Hut.Window(SideW,V(322,-454,182),West,56.,48.,16.,Oak,Door,Motif);
    Hut.Window(SideE,V(290,454,182),East,56.,48.,16.,Oak,Door,Motif);
    Hut.Window(StoreE,V(-232,454,182),East,56.,48.,16.,Oak,Door,Motif);
    Hut.Window(Back,V(-464,214,182),Aft,52.,48.,16.,Oak,Door,-1);

    // Yard door beside the stair, 190 by 255.
    Hut.Hew(YardW,V(-249,-477,0),V(-234,-433,256),Oak,3.);
    Hut.Hew(SideW,V(-46,-477,0),V(-31,-433,256),Oak,3.);
    Hut.Hew(YardW,V(-260,-479,254),V(-20,-429,281),Oak,3.);
    Hut.Slab(Ground,V(-242,-504,-6),V(-38,-436,1.7),Quoin);
    Hut.Hew(SideW,V(-27,-480,6),V(160,-471,246),Door,1.8);
    for(double Z:{48.5,204.5})Hut.Strap(SideW,V(-22,-480,Z),V(155,-480,Z),West);
    Hut.Crook(SideW,V(6,-470,290),West,47.);
    Hut.Lantern(SideW,V(6,-517,290),7.,14.,Tone.Lamp,false);

    // The driving wheel of the lathe hangs on the wall behind the bench.
    const V Hub(108,433,158);
    constexpr int Felloes=18;
    Hut.Turned(SideE,Hub,West,-6.,7.,58.,58.,Oak,Felloes);
    Hut.Turned(SideE,Hub,West,7.,7.,58.,47.,Stain,Felloes);
    Hut.Spin(SideE,Hub,West,Felloes,{{47,7,Tint(Stain,.8)},{47,-6,Tint(Stain,.5)}});
    for(int K=0;K<3;++K)Hut.Box(SideE,Hub,V(51,4,3.6),Stain,FJoinery::Tilt(K*UE_DOUBLE_PI/3.+.2));
    Hut.Spin(SideE,Hub,West,9,{{12,3,Tint(Iron,.8)},{11,8.4,Tint(Iron,1.3)},{0,11,Iron}});

    // Loft floors make an L, and share the inner post.
    const int PostA=Hut.Panel(EPiece::Timber),PostB=Hut.Panel(EPiece::Timber);
    for(int Id:{PostA,PostB})
    {
        const V Foot=Id==PostA?V(180,164,0):V(194,-236,0);
        const double Side=Id==PostA?-1.:1.,Under=Id==PostA?12.:0.;
        Hut.Strut(Id,Foot+Up*134.,V(13,13,134),Oak,FQuat::Identity,4.);
        Hut.Ashlar(Id,Foot-V(20,20,4),Foot+V(20,20,20),Basalt,4.);
        Hut.Brace(Id,Foot+V(Side*9.,0,196),Foot+V(Side*69.,0,271.8),5.,Oak);
        Hut.Brace(Id,Foot+V(Under,Side*9.,196),Foot+V(Under,Side*69.,271.8),5.,Oak);
    }
    const int Gallery=Hut.Panel(EPiece::Floor,{StoreE,SideE,Back,PostA});
    const int Landing=Hut.Panel(EPiece::Floor,{FrontE,FrontW,SideE,PostA,PostB});
    Hut.Wall(Gallery,V(-448,150,290),V(180,438,Loft),Board);
    Hut.Wall(Landing,V(180,-250,290),V(448,438,Loft),Board);
    Hut.Hew(Gallery,V(-448,150,267),V(180,175,290),Oak,3.);
    Hut.Hew(Landing,V(180,-250,267),V(206,438,290),Oak,3.);
    Hut.Hew(Landing,V(206,-250,267),V(448,-225,290),Oak,3.);
    for(double X:{-300.,-140.,20.})Hut.Slab(Gallery,V(X-8.,175,274),V(X+8.,438,290),Oak);
    for(double Y:{-90.,60.,300.})Hut.Slab(Landing,V(206,Y-8.,274),V(448,Y+8.,290),Oak);
    Hut.Lantern(Gallery,V(-222,192,290),12.,14.,Tone.Lamp);
    Hut.Climb(V(-353,-260,0),UE_DOUBLE_HALF_PI,410.,Loft,180.,Stave,Oak);

    const int RailA=Hut.Panel(EPiece::Timber,{Gallery},100);
    const int RailB=Hut.Panel(EPiece::Timber,{Landing},100);
    Hut.Wall(RailA,V(-262,150,Loft),V(180,162,402),Stain);
    Hut.Worn(RailA,V(-266,146,402),V(180,166,411),Oak);
    Hut.Wall(RailB,V(180,-250,Loft),V(192,162,402),Stain);
    Hut.Wall(RailB,V(192,-250,Loft),V(448,-238,402),Stain);
    Hut.Worn(RailB,V(176,-254,402),V(196,166,411),Oak);
    Hut.Worn(RailB,V(196,-254,402),V(448,-234,411),Oak);
    for(int K=0;K<4;++K)
    {
        Hut.Patch(RailA,V(-240+K*108,149.5,322),V(-188+K*108,149.5,394),West,Door);
        Hut.Patch(RailB,V(179.5,-232+K*96,322),V(179.5,-184+K*96,394),Aft,Door);
    }

    // The vault is a half ring of seven flat facets, two staves to a facet. It
    // swells 11 cm at mid length, as a cask does. The blocks lean along that
    // belly, so feet on the crown stay within 3 cm of the boards.
    constexpr int Facets=7;
    constexpr double Spring=300.,Inner=444.,Outer=471.,Arc=UE_DOUBLE_PI/Facets;
    const double Flat=cos(Arc*.5);
    auto Ring=[&](double X,double A,double R){return V(X,R*cos(A),Spring+R*sin(A));};

    // Cask heads. The stepped boards run on into the thickness of the staves,
    // and a painted rim closes the corner notches, 35 cm deep at the most.
    const int HeadE=Hut.Panel(EPiece::Timber,{FrontE,SideE});
    const int HeadW=Hut.Panel(EPiece::Timber,{FrontW,FrontE});
    const int HeadTop=Hut.Panel(EPiece::Timber,{HeadE,HeadW});
    const int BackHead=Hut.Panel(EPiece::Timber,{Back,YardW,StoreE});
    Hut.Wall(HeadE,V(450,240,Loft),V(478,422,492),Pine);
    Hut.Wall(HeadE,V(450,240,492),V(478,358,580),Pine);
    Hut.Wall(HeadW,V(450,-422,Loft),V(478,60,492),Pine);
    Hut.Wall(HeadW,V(450,-358,492),V(478,60,580),Pine);
    Hut.Wall(HeadTop,V(450,-305,580),V(478,305,647),Pine);
    Hut.Wall(HeadTop,V(450,-196,647),V(478,196,710),Pine);
    Hut.Wall(BackHead,V(-478,-422,Loft),V(-450,422,492),Pine);
    Hut.Wall(BackHead,V(-478,-358,492),V(-450,358,580),Pine);
    Hut.Wall(BackHead,V(-478,-305,580),V(-450,305,647),Pine);
    Hut.Wall(BackHead,V(-478,-196,647),V(-450,196,710),Pine);
    for(int End:{-1,1})for(int K=0;K<Facets;++K)
    {
        const int Id=End<0?BackHead:K<2?HeadE:K<5?HeadTop:HeadW;
        const double A=K*Arc,B=A+Arc;
        for(int S:{-1,1})
        {
            const double X=End*464.+S*10.;
            Hut.Face(Id,Ring(X,A,376.),Ring(X,B,376.),Ring(X,B,Inner+2.),Ring(X,A,Inner+2.),S<0?Aft:Fore,Board);
        }
    }
    for(int K=0;K<2;++K)
    {
        Hut.Patch(HeadW,V(478.7,-308+K*184,Loft),V(478.7,-216+K*184,580),Fore,Board);
        Hut.Patch(BackHead,V(-478.7,-216+K*276,Loft),V(-478.7,-60+K*276,580),Aft,Board);
    }
    Hut.Slab(HeadW,V(477,-394,344),V(487,-52,366),Oak);
    const V Bung(464,-186,452);
    // Its glass is brightest in the middle, like that of every other window here. The ends of the two
    // crossed bars lie under the ring.
    constexpr int Panes=32;
    for(const V& Way:{Fore,Aft})
    {
        Hut.Spin(HeadW,Bung,Way,Panes,{{55,21,Tint(Amber,.85)},{0,21.4,Tint(Amber,1.15)}});
        for(int S:{-1,1})
        {
            const V Arm=(Up+East*S)*39.;
            Hut.Rib(HeadW,Bung+Way*20.8-Arm,Bung+Way*20.8+Arm,Way,3.2,3.8,Oak);
        }
    }
    // Outside a hoop of iron holds a turned ring of wood. The room has a ring as well, which goes back to
    // the boards.
    Hut.Spin(HeadW,Bung,Fore,Panes,{{69,6,Tint(Iron,.8)},{68.6,22.5,Iron},{66.8,27.4,Tint(Iron,1.4)},{64,26.8,Tint(Iron,1.1)}});
    Hut.Spin(HeadW,Bung,Fore,Panes,{{64.6,26.4,Tint(Stain,.8)},{62.4,28.2,Tint(Stain,1.08)},{56.2,27.8,Stain},{53,20.6,Tint(Stain,.7)}});
    Hut.Spin(HeadW,Bung,Aft,Panes,{{64,13,Tint(Stain,.8)},{63.4,22.6,Stain},{61,25.8,Tint(Stain,1.08)},{56.2,25.4,Stain},{53,20.6,Tint(Stain,.7)}});

    // Hoist hatch, 180 by 268, with its leaves open and the tackle run out.
    Hut.Hew(HeadW,V(446,46,Loft),V(493,61,580),Oak,3.);
    Hut.Hew(HeadE,V(446,239,Loft),V(493,254,580),Oak,3.);
    Hut.Hew(HeadTop,V(443,34,579),V(495,266,603),Oak,3.);
    Hut.Hew(HeadW,V(478,-46,318),V(486,43,572),Door,1.8);
    Hut.Hew(HeadE,V(478,257,318),V(486,330,572),Door,1.8);
    Hut.Lozenge(HeadW,V(486.7,-2,446),Fore,24.,68.,Stave);
    Hut.Lozenge(HeadE,V(486.7,294,446),Fore,22.,68.,Stave);
    Hut.Hew(HeadTop,V(470,141,618),V(656,159,640),Oak,3.);
    Hut.Brace(HeadTop,V(488,150,588),V(576.8,150,625),5.,Oak);
    Hut.Turned(HeadTop,V(636,150,604),East,-6.,6.,18.,18.,Iron,14);
    for(int S:{-1,1})Hut.Spin(HeadTop,V(636,150,604),S<0?West:East,14,{{18,6,Stave},{0,6,Stave}});
    // The rope hangs from the groove of the wheel, and an iron block keeps it straight.
    Hut.Turned(HeadTop,V(652,150,478),Up,0.,128.,2.2,2.2,Hemp,6);
    Hut.Spin(HeadTop,V(652,150,470),Up,8,{{0,-9,Tint(Iron,.8)},{6.6,-6,Iron},{9,2,Tint(Iron,1.2)},{6.6,8.6,Tint(Iron,1.45)},{0,10,Iron}});

    // Side staves lean on stone and head boards. The crown is keyed by them.
    // Editions hood the hoist more or less deeply and seat the cupola to suit.
    constexpr double Split=40.,Rear=-525.;
    const double Prow=545.+35.*double((N/2u)%3u);
    auto Girth=[&](double X){const double T=(2.*X-Prow-Rear)/(Prow-Rear);return Outer+11.*(1.-T*T);};
    // Which way the outside of a true cask would look there. The facets are flat, since people walk on
    // them, but the light bends on over all of them and along the belly.
    auto Look=[&](double X,double A){return V(44.*(2.*X-Prow-Rear)/FMath::Square(Prow-Rear),cos(A),sin(A)).GetSafeNormal();};
    int Vault[2][3];
    for(int Front:{0,1})
    {
        Vault[Front][0]=Hut.Panel(EPiece::Roof,{Front?SideE:StoreE,Front?HeadE:BackHead});
        Vault[Front][2]=Hut.Panel(EPiece::Roof,{Front?SideW:YardW,Front?HeadW:BackHead});
        Vault[Front][1]=Hut.Panel(EPiece::Roof,{Vault[Front][0],Vault[Front][2],Front?HeadTop:BackHead});
        const double X0=Front?Split:Rear,X1=Front?Prow:Split,XM=(X0+X1)*.5;
        const double G0=Girth(X0),G1=Girth(X1),Belly=FMath::Max(G0,G1);
        const double Thick=(Belly-Inner)*.5*Flat,Fall=atan((G0-G1)*Flat/(X1-X0));
        for(int K=0;K<Facets;++K)
        {
            const int Part=K<2?0:K<5?1:2,Id=Vault[Front][Part];
            const double A0=K*Arc,A1=A0+Arc,Mid=A0+Arc*.5;
            const V Near(0,cos(A0),sin(A0)),Far(0,cos(A1),sin(A1));
            Hut.Block(Id,Ring(XM,Mid,(G0+G1)*.5*Flat-Thick),V((X1-X0)*.5,Belly*sin(Arc*.5),Thick),
                Hut.Roll(Mid-UE_DOUBLE_HALF_PI)*FJoinery::Tilt(Fall));
            for(int J=0;J<2;++J)
            {
                const FPaint Wood=Tint(Stain,(J?.88:1.07)*Chisel.FRandRange(.94,1.06));
                const double B0=A0+J*.5*Arc,B1=B0+.5*Arc;
                auto Seam=[&](double X,int I){return FMath::Lerp(Ring(X,A0,Girth(X)),Ring(X,A1,Girth(X)),(J+I)*.5);};
                Hut.Bent(Id,{Seam(X0,0),Seam(XM,0),Seam(XM,1),Seam(X0,1)},{Look(X0,B0),Look(XM,B0),Look(XM,B1),Look(X0,B1)},Wood);
                Hut.Bent(Id,{Seam(XM,0),Seam(X1,0),Seam(X1,1),Seam(XM,1)},{Look(XM,B0),Look(X1,B0),Look(X1,B1),Look(XM,B1)},Wood);
            }
            Hut.Bent(Id,{Ring(X0,A0,Inner),Ring(X1,A0,Inner),Ring(X1,A1,Inner),Ring(X0,A1,Inner)},{-Near,-Near,-Far,-Far},Tint(Pine,K%2?.8:.94));
            for(double X:{X0,X1})
                Hut.Face(Id,Ring(X,A0,Inner),Ring(X,A1,Inner),Ring(X,A1,Girth(X)),Ring(X,A0,Girth(X)),X<X1?Aft:Fore,Stave);
            for(int Lip:{0,1})
            {
                const bool Rim=Lip?K==1 || K==4 || K==6:K==0 || K==2 || K==5;
                if(!Rim)continue;
                const double A=Lip?A1:A0;
                const V Way=V(0,-sin(A),cos(A))*(Lip?1.:-1.);
                Hut.Face(Id,Ring(X0,A,Inner),Ring(X1,A,Inner),Ring(X1,A,Girth(X1)),Ring(X0,A,Girth(X0)),Way,Oak);
            }
            for(double X:{Front?300.:-226.,Front?Prow-25.:Rear+25.})
            {
                const double R=Girth(X)+4.5;
                Hut.Bent(Id,{Ring(X-13.,A0,R),Ring(X+13.,A0,R),Ring(X+13.,A1,R),Ring(X-13.,A1,R)},{Near,Near,Far,Far},Iron);
                for(int S:{-1,1})
                    Hut.Face(Id,Ring(X+S*13.,A0,R),Ring(X+S*13.,A1,R),Ring(X+S*13.,A1,R-14.),Ring(X+S*13.,A0,R-14.),S<0?Aft:Fore,Iron);
            }
        }
        for(int S:{-1,1})Hut.Hew(Vault[Front][S>0?0:2],V(X0+(Front?0.:18.),S*462,294),V(X1-(Front?18.:0.),S*487,317),Oak,3.);
    }

    // A smoke lantern sits over the cresset, with a copper vane to find it by.
    const int Cupola=Hut.Panel(EPiece::Prop,{Vault[0][1]},140);
    const double Perch=-250.+80.*double((N/5u)%3u);
    const V Crown(Perch,0,Spring+Girth(Perch)*Flat);
    Hut.Block(Cupola,Crown+Up*62.,V(50,50,64));
    Hut.Ashlar(Cupola,Crown-V(54,54,8),Crown+V(54,54,26),Oak,3.);
    // Whoever walks the crown stands right beside it, so the glass and its lid are properly round. The
    // glass has a soft belly, and an iron ring seats it on the wood.
    Hut.Spin(Cupola,Crown,Up,24,{{39.4,25,Tint(Amber,.84)},{41.6,37,Amber},{42,50,Tint(Amber,1.12)},{41.6,63,Amber},{39.4,77,Tint(Amber,.84)}});
    Hut.Spin(Cupola,Crown,Up,24,{{44.6,25.4,Tint(Iron,.6)},{45,28.4,Tint(Iron,1.5)},{40,31.4,Iron}});
    for(int S:{-1,1})for(int T:{-1,1})
        Hut.Hew(Cupola,Crown+V(S*39-6,T*39-6,26),Crown+V(S*39+6,T*39+6,78),Oak,2.);
    // The lid has a rolled rim, and an iron collar closes it round the pole.
    constexpr int Lid=28;
    Hut.Turned(Cupola,Crown,Up,76.,76.,0.,67.,Oak,Lid);
    Hut.Spin(Cupola,Crown,Up,Lid,{{66,75.8,Tint(Stave,.76)},{68.2,77.6,Stave},{68.6,82.4,Tint(Stave,1.1)},{65.6,86.6,Tint(Stave,1.2)}});
    Hut.Turned(Cupola,Crown,Up,86.,140.,66.4,7.,Stain,Lid);
    Hut.Spin(Cupola,Crown,Up,10,{{7.6,138.6,Tint(Iron,.8)},{7.9,141,Tint(Iron,1.4)},{4.4,144,Iron},{3.2,149,Tint(Iron,1.2)}});
    const double Wind=Chisel.FRandRange(-1.1,1.1);
    const FQuat Vane=Hut.Swing(Wind);
    const V Tail(cos(Wind),sin(Wind),0),Pivot=Crown+Up*214.;
    // The foot of the pole is hidden in the lid, and its head is rounded off.
    Hut.Turned(Cupola,Crown,Up,136.,247.,3.4,3.4,Iron,8);
    Hut.Spin(Cupola,Crown,Up,8,{{3.4,247,Iron},{0,250,Tint(Iron,1.3)}});
    Hut.Box(Cupola,Pivot,V(66,2.4,3),Copper,Vane);
    Hut.Box(Cupola,Pivot-Tail*66.,V(11,2.4,11),Copper,Vane*FJoinery::Tilt(UE_DOUBLE_PI*.25));
    if(Motif==1)Hut.Spin(Cupola,Pivot+Tail*12.+Up*20.,Tail,12,{{0,0,Copper},{14,0,Copper},{16.6,11,Tint(Copper,.72)},{17,24,Copper},{16.6,37,Tint(Copper,.72)},
        {14,48,Copper},{0,48,Copper}});
    else
    {
        // A maple leaf beaten out of one sheet, with five lobes that are broad enough to read from the
        // drop. Half of its outline, as a bearing from the tail and a distance from the heart. Every
        // fourth corner is the tip of a lobe, with a shoulder on either side and then a notch.
        static constexpr double Outline[][2]={{0,54},{.26,34},{.32,19},{.38,27},{.62,42},{.86,27},{.94,16},{1.02,21},{1.24,32},{1.46,20},{2.2,12}};
        constexpr int Half=UE_ARRAY_COUNT(Outline),Around=2*Half-1;
        const V Heart=Pivot+Tail*34.,Front=Tail^Up;
        auto Mark=[](int I){return I<Half?I:Around-I;};
        Hut.Skin(Cupola,2,Around,true,[&](int J,int I)
        {
            if(J!=1)return Heart+Front*(J?3.2:-3.2);
            const double A=Outline[Mark(I)][0]*(I<Half?1.:-1.);
            return Heart+(Tail*cos(A)+Up*sin(A))*Outline[Mark(I)][1];
        },[&](int J,int I){return Tint(Copper,J!=1?1.:Mark(I)%4?.8:1.2);});
    }

    // Raising a cask: splayed staves around a live cresset, on a raised pad of
    // its own. The flagstones under it belong to the ground.
    const int Cresset=Hut.Panel(EPiece::Masonry,{},400);
    const V Fire(-150,-120,0);
    Hut.Block(Cresset,Fire+Up*61.,V(66,66,61));
    for(int I=0;I<3;++I)for(int J=0;J<2;++J)
        Hut.Slab(Ground,V(-448.+I*298.7,-438.+J*438.,-6),V(-149.3+I*298.7,J*438.,1.),Tint(Basalt,(I+J)%2?1.32:1.14));
    Hut.Turned(Cresset,Fire,Up,-4.,14.,80.,76.,Basalt,16);
    Hut.Spin(Cresset,Fire,Up,16,{{76,14,Tint(Basalt,.7)},{0,14,Tint(Basalt,.7)}});
    Hut.Spin(Cresset,Fire,Up,9,{{42,32,Blend(Soot,Ember,.4)},{22,36,Ember},{0,38,Ember}});
    for(int K=0;K<3;++K)
    {
        // The flames wind round each other a little.
        const V Way(cos(K*2.1),sin(K*2.1),0);
        Hut.Blaze(Cresset,Fire+Way*16.+Up*32.,K?58.:86.,15.,V(-Way.Y,Way.X,0)*9.-Way*4.);
    }
    // Nine staves lean together over it. They are flat boards, but the light bends round them as it
    // does over the vault. They run a little way into the pad, so the ends they stand on are left out.
    constexpr double Foot=-1.03;
    for(int K=0;K<9;++K)
    {
        const double A=K*UE_DOUBLE_TWO_PI/9.;
        const FPaint Wood=Tint(Stave,K%2?.86:1.03);
        const V Out(cos(A)*cos(.16),sin(A)*cos(.16),sin(.16)),Broad(-sin(A),cos(A),0),Long=Out^Broad;
        auto Spot=[&](double Deep,double Side,double End){return Fire+V(51.*cos(A),51.*sin(A),67)+Out*(3.6*Deep)+Broad*(15.5*Side)+Long*(53.*End);};
        auto Round=[A](double Turn){return V(cos(A+Turn),sin(A+Turn),.16).GetSafeNormal();};
        for(double S:{1.,-1.})
            Hut.Bent(Cresset,{Spot(S,-1,Foot),Spot(S,1,Foot),Spot(S,1,1),Spot(S,-1,1)},{Round(-.3)*S,Round(.3)*S,Round(.3)*S,Round(-.3)*S},Wood);
        for(double S:{1.,-1.})
            Hut.Face(Cresset,Spot(-1,S,Foot),Spot(1,S,Foot),Spot(1,S,1),Spot(-1,S,1),Broad*S,Wood);
        Hut.Face(Cresset,Spot(-1,-1,1),Spot(1,-1,1),Spot(1,1,1),Spot(-1,1,1),Long,Wood);
    }
    // Two hoops clear the corners of the staves.
    Hut.Spin(Cresset,Fire,Up,18,{{64,31,Tint(Iron,.8)},{62.4,41,Tint(Iron,1.2)}});
    Hut.Spin(Cresset,Fire,Up,18,{{53.8,95,Tint(Iron,.8)},{52.2,105,Tint(Iron,1.2)}});

    const int Rack=Hut.Panel(EPiece::Prop,{},130);
    Hut.Block(Rack,V(336,-356,66),V(108,60,66));
    for(int K=0;K<5;++K)
        Hut.Cask(Rack,V(K<3?264+K*72:300+(K-3)*72,-413,K<3?37:98),East,113.,35.,Tint(Stave,K%2?.84:1.));
    const int Bench=Hut.Panel(EPiece::Prop,{},120);
    Hut.Wall(Bench,V(238,334,0),V(440,430,84),Oak);
    Hut.Slab(Bench,V(230,328,82),V(446,432,91),Stave);
    Hut.Slab(Bench,V(262,350,91),V(330,378,104),Tint(Stave,.8));
    Hut.Slab(Bench,V(356,346,91),V(418,352,97),Iron);
    for(int K=0;K<3;++K)Hut.Patch(Bench,V(250+K*62,333.4,16),V(304+K*62,333.4,68),West,Cloth);
    const int Stock=Hut.Panel(EPiece::Prop,{Landing});
    Hut.Block(Stock,V(386,378,Loft+46.),V(62,33,46));
    for(double X:{355.,417.})Hut.Cask(Stock,V(X,378,Loft),Up,92.,31.,X<380.?Stain:Stave);

    // Barrel stack. Rises of 112, 112 and 88 climb to the hoist hatch.
    const int Low=Hut.Panel(EPiece::Prop,{},130),High=Hut.Panel(EPiece::Prop,{Low});
    Hut.Block(Low,V(598,180,56),V(108,108,56));
    Hut.Block(High,V(544,180,168),V(54,108,56));
    for(int I=0;I<2;++I)for(int J=0;J<2;++J)
        Hut.Cask(Low,V(544+I*108,126+J*108,0),Up,112.,54.,Tint(Stave,(I+J)%2?.84:1.03),18);
    for(int J=0;J<2;++J)Hut.Cask(High,V(544,126+J*108,112),Up,112.,54.,J?Stave:Stain,18);

    // Green staves dry in a crossed tower, clear of either door.
    const int Seasoning=Hut.Panel(EPiece::Prop,{},130);
    const V Rick=(N/3u)%2u?V(612,-374,0):V(300,-566,0);
    Hut.Block(Seasoning,Rick+Up*87.,V(60,60,87));
    Hut.Slab(Seasoning,Rick-V(43,43,4),Rick+V(43,43,168),Dusk);
    for(int K=0;K<6;++K)for(int S:{-1,1})
        Hut.Box(Seasoning,Rick+(K%2?V(S*47,0,0):V(0,S*47,0))+Up*(14.5+K*29.),K%2?V(9,60,13.6):V(60,9,13.6),
            Tint(Stave,K%2?.82:.98));

    Hut.Chest(V(-60,366,0),-UE_DOUBLE_HALF_PI);
    Hut.Chest(V(314,-172,Loft),UE_DOUBLE_HALF_PI,Landing);
    Hut.Walk({V(1300,-100,0),V(390,-100,0),V(70,60,0),V(-60,216,0)});
    Hut.Walk({V(-140,-1250,0),V(-140,-345,0),V(-353,-348,0),V(-353,-260,0),V(-353,150,Loft),
              V(-353,270,Loft),V(240,270,Loft),V(314,120,Loft),V(314,-22,Loft)});
}
}

void Chalet(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second)
{
    const uint32 N=uint32(FMath::Max(1,Edition));
    if(Second)ChaletArt::Cooperage(Site,Origin,Yaw,N);
    else ChaletArt::Lodge(Site,Origin,Yaw,N);
}
}
