#include "NightCartography.h"
#include "NightBiomePaint.h"
#include "NightPaving.h"
#include "NightDestinations.h"
#include "NightRules.h"
#include "TextureResource.h"
#include "Misc/FileHelper.h"
#include "PixelFormat.h"
#include "Async/ParallelFor.h"

namespace Ink::Cartography
{
constexpr EParallelForFlags Quiet=EParallelForFlags::BackgroundPriority;

// Pigments are mixed in display space. The ground brings its own colour from
// the island's climate; these are the inks and glazes laid over it.
static C Print(uint32 Hex){return FColor(Hex>>16,(Hex>>8)&255,Hex&255).ReinterpretAsLinear();}
static float Ease(double A,double B,double Value){return float(FMath::SmoothStep(A,B,Value));}

static const C Shallow=Print(0x86e2c6),Lagoon=Print(0x2c9fa8),Deep=Print(0x14517a),Abyss=Print(0x0f3a61);
static const C Foam=Print(0xe3fff2),Shoreline=Print(0x17505f),Dust=Print(0xf2dcab),Clay=Print(0xd9a468),Kerb=Print(0x59513f);
static const C Dusk=Print(0x1f5a6b),Dawn=Print(0xfff3b8),Rim=Print(0x0d102c),Outline=Print(0x33263f);
static const C Cream=Print(0xfff1d3),Gold=Print(0xffc65c);
// A paved road: tar between its pale shoulders, and the warm line down its middle.
static const C Tarmac=Print(0x4c4a66),Amber=Print(0xf3b24f);
// These four multiply the ground instead of covering it.
static const C Gloom(.3f,.33f,.56f),Bower(.46f,.6f,.54f),Inkwell(.42f,.46f,.6f),Crag(.36f,.36f,.5f);
// Towards the afternoon sun, and the top left of the page.
static const Point Sunward(.777,-.629);

constexpr uint32 Tiles[8]={0xd8573f,0x4a5fa8,0xd9486a,0x2a8fa6,0x1f8f9a,0xc94f3d,0xf0705a,0xf0b23e};
// The canopy as a glider sees it, pushed a little way off the ground beneath.
constexpr uint32 Leaves[8]={0x3f9d6a,0x5f86b8,0xf08fb4,0xf28a3c,0x7d9f43,0x5f9f58,0x5fb5b0,0xb384ee};
constexpr uint32 Glazes[8]={0xe0584c,0x2a8fa6,0xd9486a,0x6a60c0,0xe2823f,0x4a9cb8,0xb04fa0,0xcf4256};

// Signed distances, negative inside the shape.
static double Slab(Point Q,Point Half,double Corner=0)
{
    const Point D(FMath::Abs(Q.X)-Half.X+Corner,FMath::Abs(Q.Y)-Half.Y+Corner);
    return Point(FMath::Max(D.X,0.),FMath::Max(D.Y,0.)).Size()+FMath::Min(FMath::Max(D.X,D.Y),0.)-Corner;
}
static double Cord(Point Q,Point A,Point B,double Radius)
{
    const Point D=B-A;
    return (Q-A-D*FMath::Clamp(((Q-A)|D)/FMath::Max(D.SizeSquared(),1e-9),0.,1.)).Size()-Radius;
}
static double Oval(Point Q,Point Half)
{
    const double U=Point(Q.X/Half.X,Q.Y/Half.Y).Size();
    const double G=Point(Q.X/(Half.X*Half.X),Q.Y/(Half.Y*Half.Y)).Size();
    return G>1e-9?U*(U-1.)/G:-FMath::Min(Half.X,Half.Y);
}
static double Facet(Point Q,std::initializer_list<Point> Corners)
{
    double Least=1e12;
    bool Inside=false;
    const Point* Last=Corners.end()-1;
    for(const Point& A:Corners)
    {
        const Point D=*Last-A,E=Q-A;
        Least=FMath::Min(Least,(E-D*FMath::Clamp((E|D)/D.SizeSquared(),0.,1.)).SizeSquared());
        if((A.Y>Q.Y)!=(Last->Y>Q.Y) && Q.X<A.X+D.X*E.Y/D.Y)Inside=!Inside;
        Last=&A;
    }
    return Inside?-FMath::Sqrt(Least):FMath::Sqrt(Least);
}
static Point Turn(Point Q,double A)
{
    const double Cos=cos(A),Sin=sin(A);
    return Point(Q.X*Cos-Q.Y*Sin,Q.X*Sin+Q.Y*Cos);
}

// One pixel under the brush. Every edge is softened across its own width.
struct FGlaze
{
    double Pixel;
    C Tone=Rim;
    float Body=0;
    void Fill(double Distance,const C& Dye,double Strength=1.,double Blur=0.)
    {
        const float Load=float(Strength*FMath::Clamp(.5-Distance/FMath::Max(Pixel,Blur),0.,1.));
        if(Load<=0)return;
        const float Total=Load+Body*(1.f-Load);
        Tone=FMath::Lerp(Tone,Dye,Load/Total);
        Body=Total;
    }
    void Inlay(double Distance,const C& Dye,const C& Wire,double Gauge)
    {
        Fill(Distance-Gauge,Wire);
        Fill(Distance,Dye);
    }
};

struct FNode
{
    float Height=0,North=0,East=0,Rise=0,Shore=0,Lane=0,Paved=0,Wash=0,Grove=0,Red=0,Green=0,Blue=0;
    float Slope() const {return FMath::Sqrt(North*North+East*East);}
    // Woods deepen the ground they stand on, so their reach shows at any size.
    C Soil() const {return C(Red,Green,Blue)*FMath::Lerp(C::White,Bower,.65f*Grove);}
};

// A crown from above, as three billows of equal size around the trunk.
struct FTree{Point At,Puffs[3];double Radius;C Leaf;};

// A smooth field over the whole island, on the same lattice as the ground.
// Everything in it is gentle enough to interpolate, which leaves the painter
// a handful of multiplies per pixel.
struct FSurvey
{
    int Side;
    double Step;
    TArray<FNode> Nodes;

    explicit FSurvey(int Width):Side(Width),Step(Breadth/(Width-1))
    {
        Nodes.SetNum(Side*Side);
        ParallelFor(Side,[this](int I)
        {
            for(int J=0;J<Side;++J)
            {
                const Point Q(I*Step-NightReach::Half,J*Step-NightReach::Half);
                FNode& Site=Nodes[I*Side+J];
                Site.Height=float(ANightIsland::Height(Q.X,Q.Y));
                Site.Lane=ANightIsland::RoadDistance(Q);
                // Asphalt is measured as far as the painter may ask between two nodes, and no further.
                Site.Paved=float(NightPaving::Stray(Q,1500.+1.5*Step));
                Site.Wash=float(.5*(sin(Q.X*2.13e-4+2.3*sin(Q.Y*1.31e-4+.7))+sin(Q.Y*2.96e-4-1.9*sin(Q.X*1.86e-4))));
                const FColor Ground=NightBiomePaint::At(Q);
                Site.Red=Ground.R/255.f;
                Site.Green=Ground.G/255.f;
                Site.Blue=Ground.B/255.f;
            }
        },Quiet);
        ParallelFor(Side,[this](int I)
        {
            const int I0=FMath::Max(0,I-1),I1=FMath::Min(Side-1,I+1);
            for(int J=0;J<Side;++J)
            {
                const int J0=FMath::Max(0,J-1),J1=FMath::Min(Side-1,J+1);
                FNode& Site=Nodes[I*Side+J];
                Site.North=(Nodes[I1*Side+J].Height-Nodes[I0*Side+J].Height)/float((I1-I0)*Step);
                Site.East=(Nodes[I*Side+J1].Height-Nodes[I*Side+J0].Height)/float((J1-J0)*Step);
            }
        },Quiet);
        Sound();
        Weigh();
    }

    FNode At(Point Q) const
    {
        const double U=FMath::Clamp((Q.X+NightReach::Half)/Step,0.,Side-1.001);
        const double V=FMath::Clamp((Q.Y+NightReach::Half)/Step,0.,Side-1.001);
        const int I=int(U),J=int(V);
        const float DU=float(U-I),DV=float(V-J);
        const float A=(1.f-DU)*(1.f-DV),B=(1.f-DU)*DV,D=DU*(1.f-DV),E=DU*DV;
        const FNode* Near=Nodes.GetData()+I*Side+J;
        auto Mix=[&](float FNode::*Field){return Near[0].*Field*A+Near[1].*Field*B+Near[Side].*Field*D+Near[Side+1].*Field*E;};
        FNode Site;
        Site.Height=Mix(&FNode::Height);
        Site.North=Mix(&FNode::North);
        Site.East=Mix(&FNode::East);
        Site.Rise=Mix(&FNode::Rise);
        Site.Shore=Mix(&FNode::Shore);
        Site.Lane=Mix(&FNode::Lane);
        Site.Paved=Mix(&FNode::Paved);
        Site.Wash=Mix(&FNode::Wash);
        Site.Grove=Mix(&FNode::Grove);
        Site.Red=Mix(&FNode::Red);
        Site.Green=Mix(&FNode::Green);
        Site.Blue=Mix(&FNode::Blue);
        return Site;
    }

    // The road alone, for the many marks that only have to keep off it.
    float LaneAt(Point Q) const
    {
        const double U=FMath::Clamp((Q.X+NightReach::Half)/Step,0.,Side-1.001);
        const double V=FMath::Clamp((Q.Y+NightReach::Half)/Step,0.,Side-1.001);
        const int I=int(U),J=int(V);
        const float DU=float(U-I),DV=float(V-J);
        const FNode* Near=Nodes.GetData()+I*Side+J;
        return FMath::Lerp(FMath::Lerp(Near[0].Lane,Near[1].Lane,DV),FMath::Lerp(Near[Side].Lane,Near[Side+1].Lane,DV),DU);
    }

    // How much of the ground lies under leaves, evened out over the width of a
    // glade. A quick study has no trees and leaves this at zero.
    void Plant(const TArray<FTree>& Trees)
    {
        TArray<float> Shade;
        Shade.SetNumZeroed(Nodes.Num());
        for(const FTree& Tree:Trees)
        {
            const int I=FMath::Clamp(FMath::RoundToInt32((Tree.At.X+NightReach::Half)/Step),0,Side-1);
            const int J=FMath::Clamp(FMath::RoundToInt32((Tree.At.Y+NightReach::Half)/Step),0,Side-1);
            Shade[I*Side+J]+=float(UE_DOUBLE_PI*FMath::Square(Tree.Radius/Step));
        }
        Soften(Shade,1100.);
        for(int K=0;K<Nodes.Num();++K)Nodes[K].Grove=FMath::Min(1.f,Shade[K]);
    }

private:
    // Distance to the waterline, positive on land. Lattice edges that cross it
    // pin down the exact spot, then two sweeps pass the nearest one along.
    void Sound()
    {
        constexpr float Far=1e6f;
        TArray<FVector2f> Coast;
        Coast.SetNumUninitialized(Side*Side);
        ParallelFor(Side,[&](int I)
        {
            for(int J=0;J<Side;++J)
            {
                const float Here=Nodes[I*Side+J].Height;
                auto Gap=[&](int K,int N)
                {
                    if(FMath::Min(K,N)<0 || FMath::Max(K,N)>=Side)return Far;
                    const float There=Nodes[K*Side+N].Height;
                    return (Here>0)!=(There>0)?Here/(Here-There):Far;
                };
                const float Up=Gap(I+1,J),Down=Gap(I-1,J),Right=Gap(I,J+1),Left=Gap(I,J-1);
                const float A=Up<Down?Up:-Down,B=Right<Left?Right:-Left;
                FVector2f& Spot=Coast[I*Side+J];
                if(FMath::Abs(A)<Far && FMath::Abs(B)<Far)
                {
                    // The shore cuts this corner. Take the foot of the perpendicular.
                    const float Sum=A*A+B*B;
                    Spot=Sum>0?FVector2f(A*B*B/Sum,A*A*B/Sum):FVector2f::ZeroVector;
                }
                else Spot=FMath::Abs(A)<FMath::Abs(B)?FVector2f(A,0.f):FVector2f(0.f,B);
            }
        },Quiet);
        auto Hear=[&](int I,int J,int DI,int DJ)
        {
            const int K=I+DI,N=J+DJ;
            if(FMath::Min(K,N)<0 || FMath::Max(K,N)>=Side)return;
            const FVector2f Via=Coast[K*Side+N]+FVector2f(float(DI),float(DJ));
            FVector2f& Best=Coast[I*Side+J];
            if(Via.SizeSquared()<Best.SizeSquared())Best=Via;
        };
        for(int Pass=0;Pass<2;++Pass)
        {
            const int Way=Pass?-1:1;
            for(int A=0;A<Side;++A)
            {
                const int I=Pass?Side-1-A:A;
                for(int B=0;B<Side;++B)
                {
                    const int J=Pass?Side-1-B:B;
                    Hear(I,J,-Way,-Way);
                    Hear(I,J,-Way,0);
                    Hear(I,J,-Way,Way);
                    Hear(I,J,0,-Way);
                }
                for(int B=0;B<Side;++B)Hear(I,Pass?B:Side-1-B,0,Way);
            }
        }
        for(int K=0;K<Nodes.Num();++K)
            Nodes[K].Shore=float((Nodes[K].Height>0?1.:-1.)*Coast[K].Size()*Step);
    }

    // Blur a field along its rows and turn the page. Three soft boxes each way.
    void Soften(TArray<float>& Field,double Width) const
    {
        const int Reach=FMath::Max(1,FMath::RoundToInt32(Width/Step));
        TArray<float> To;
        To.SetNumUninitialized(Side*Side);
        for(int Pass=0;Pass<6;++Pass)
        {
            ParallelFor(Side,[&](int I)
            {
                const float* Row=Field.GetData()+I*Side;
                double Sum=double(Reach)*Row[0];
                for(int J=0;J<=Reach;++J)Sum+=Row[FMath::Min(J,Side-1)];
                for(int J=0;J<Side;++J)
                {
                    To[J*Side+I]=float(Sum/(2*Reach+1));
                    Sum+=double(Row[FMath::Min(J+Reach+1,Side-1)])-Row[FMath::Max(J-Reach,0)];
                }
            },Quiet);
            Swap(Field,To);
        }
    }

    // How far each place stands above the country around it.
    void Weigh()
    {
        TArray<float> Around;
        Around.SetNumUninitialized(Nodes.Num());
        for(int K=0;K<Nodes.Num();++K)Around[K]=FMath::Max(0.f,Nodes[K].Height);
        Soften(Around,6400.);
        for(int K=0;K<Nodes.Num();++K)Nodes[K].Rise=Nodes[K].Height-Around[K];
    }
};

// Roads keep their true width until they would be too thin to follow.
static double Carriage(double Em){return FMath::Max(330.,1.15*Em);}

// Bare ground and open water at one spot. Em is the ground under one design
// unit where the sheet is read, and every line is cut to it. Slack is how far
// the survey can be out between two of its nodes.
static C Paint(const FNode& Site,Point Q,double Em,double Pixel,double Slack)
{
    auto Cover=[Pixel](double Inside){return FMath::Clamp(Inside/Pixel+.5,0.,1.);};
    auto Pen=[&Cover](double Half,double Gap){return float(Cover(Half-Gap)-Cover(-Half-Gap));};
    C Tone;
    if(Site.Shore<0)
    {
        // Pale water can be waded. It turns to lagoon where the bottom drops
        // out of reach, then darkens slowly towards the open sea.
        const double Out=-Site.Shore;
        const float Drop=FMath::Max(.6f*Ease(0.,11000.,Out),1.f-Ease(-NightRules::WadeLimit-32.,-NightRules::WadeLimit+9.,Site.Height));
        Tone=FMath::Lerp(Shallow,Lagoon,Drop);
        Tone=FMath::Lerp(Tone,Deep,Ease(7500.,39000.,Out));
        Tone=FMath::Lerp(Tone,Abyss,Ease(35000.,90000.,Out));
        Tone*=1.f+.03f*Site.Wash;
        // Engraved waterlines. Each stroke rides further from the shore than
        // the last, prints fainter, and lifts off the plate more often.
        const double Drift=FMath::Max(0.,Out+500.*Site.Wash);
        const int Front=FMath::Clamp(FMath::RoundToInt32(3.2*FMath::Loge(1.+Drift/7560.)),1,6);
        const float Stroke=Pen(.5*Em,FMath::Abs(Drift-7560.*(FMath::Exp(Front/3.2)-1.)));
        if(Stroke>0)
        {
            const double A=atan2(Q.Y,Q.X);
            const double Nib=sin(21.*A+2.4*Front)+.7*sin(34.*A-1.7*Front);
            const float Load=.56f*float(FMath::Exp(-.27*Front))*Ease(.22*Front-1.6,.22*Front-1.,Nib);
            Tone=FMath::Lerp(Tone,Foam,Stroke*Load);
        }
        Tone=FMath::Lerp(Tone,Foam,.82f*Pen(1.27*Em,FMath::Abs(Out-2.3*Em)));
    }
    else
    {
        // The light sits in the north-west, as it does over the island.
        constexpr float Relief=1.7f;
        const float Slope=Site.Slope();
        const float Facing=(1.f+Relief*(.629f*Site.East-.777f*Site.North))/FMath::Sqrt(1.f+Relief*Relief*Slope*Slope);
        const float Light=1.f+(Facing-1.f)*Ease(40.,420.,Site.Height);
        const float Shade=FMath::Clamp(.85f*(1.f-Light),0.f,.72f);
        Tone=FMath::Lerp(Site.Soil(),Cream,.1f+.3f*(1.f-Ease(.7*Em,3.4*Em,Site.Shore)));
        Tone*=1.f+.022f*Site.Wash+.09f*FMath::Clamp(Site.Rise/4200.f,-1.f,1.f);
        Tone*=FMath::Lerp(C::White,Gloom,Shade);
        Tone=FMath::Lerp(Tone,Dawn,FMath::Clamp(.55f*(Light-1.f),0.f,.3f));
        const float Pale=Ease(.64,.88,.3*Tone.R+.59*Tone.G+.11*Tone.B);
        // A contour every ten metres and a heavier one every fifty. The fine
        // ones retire where the slope would crowd them together.
        const int Level=FMath::RoundToInt32(Site.Height*.001f);
        if(Level>0 && Slope>.012f)
        {
            const bool Major=Level%5==0;
            const double Room=(Major?5000.:1000.)/(Slope*Em);
            const double Nib=(Major?.42:.26)*Em*FMath::Clamp(1.9-Light,.8,1.5);
            const float Stroke=Pen(Nib,FMath::Abs(Site.Height-1000.f*Level)/Slope);
            Tone=FMath::Lerp(Tone,Tone*Inkwell,Stroke*(Major?.62f:.42f)*Ease(3.5,7.,Room)*Ease(.012,.035,Slope));
        }
        // A cream road carries over deep country. Snow, salt and bleached sand
        // are as pale as it is, so there it turns to bare clay between firmer
        // kerbs. Both follow the ground, and one road can cross every region.
        const double Half=Carriage(Em);
        const C Track=FMath::Lerp(Dust,Clay,.85f*Pale)*FMath::Lerp(C::White,Gloom,.4f*Shade);
        Tone=FMath::Lerp(Tone,Kerb,FMath::Lerp(.55f,.8f,Pale)*float(Cover(Half+FMath::Lerp(.5,.75,double(Pale))*Em-Site.Lane)));
        Tone=FMath::Lerp(Tone,Track,float(Cover(Half-Site.Lane)));
        // The paved roads are drawn over the dirt they were laid on: tar at its true width for
        // as long as that can be followed, between shoulders of the same pale earth, with a warm
        // line down the middle. They show on dark ground by the shoulders and on pale by the tar.
        // The survey is too coarse to draw a centre line from, so it only says where to measure.
        const double Deck=FMath::Max(.5*NightPaving::Width,.74*Half),Verge=Deck+.6*Em;
        if(Site.Paved<Verge+Slack)
        {
            const double Off=NightPaving::Stray(Q,Verge+Pixel);
            const C Tar=Tarmac*FMath::Lerp(C::White,Gloom,.4f*Shade);
            Tone=FMath::Lerp(Tone,Track,float(Cover(Verge-Off)));
            Tone=FMath::Lerp(Tone,Tar,.94f*float(Cover(Deck-Off)));
            Tone=FMath::Lerp(Tone,Amber,.9f*Pen(.13*Em,Off));
        }
    }
    return FMath::Lerp(Tone,Shoreline,.94f*Pen((.71+.2*Site.Wash)*Em,FMath::Abs(Site.Shore)));
}

// One band of a sheet while it is on the press. Every band takes the same
// marks in the same order, so no seam can show where two workers meet.
struct FStrip
{
    const int Side,First,Count;
    const double Em,Pixel;
    TArray<FColor> Rows;

    FStrip(int Width,int Top,int Depth,double Weight)
        :Side(Width),First(Top),Count(Depth),Em(Weight),Pixel(Breadth/Width)
    {
        Rows.SetNumUninitialized(Side*Count);
    }
    Point Place(int I,int J) const {return Point((.5*Side-I-.5)*Pixel,(J+.5-.5*Side)*Pixel);}

    // Draw at a place on the island. The brush works in centimetres, with
    // north and east measured from the middle of the stamp.
    template<class Brush> void Stamp(Point At,double Reach,const Brush& Draw)
    {
        auto Row=[&](double North){return FMath::FloorToInt32((.5*Breadth-North)/Pixel);};
        auto Column=[&](double East){return FMath::FloorToInt32((.5*Breadth+East)/Pixel);};
        const int I0=FMath::Max(First,Row(At.X+Reach)),I1=FMath::Min(First+Count-1,Row(At.X-Reach));
        if(I0>I1)return;
        const int J0=FMath::Max(0,Column(At.Y-Reach)),J1=FMath::Min(Side-1,Column(At.Y+Reach));
        for(int I=I0;I<=I1;++I)
            for(int J=J0;J<=J1;++J)
            {
                FColor& Dot=Rows[(I-First)*Side+J];
                FGlaze Glaze{Pixel,Dot.ReinterpretAsLinear(),1.f};
                Draw(Place(I,J)-At,Glaze);
                Dot=Glaze.Tone.ToFColor(false);
            }
    }
    // The same with the page held upright, in units of your own: right, then up.
    template<class Brush> void Vignette(Point At,double Unit,double Reach,const Brush& Draw)
    {
        Stamp(At,Reach*Unit,[&](Point D,FGlaze& G)
        {
            FGlaze Small{G.Pixel/Unit,G.Tone,1.f};
            Draw(Point(D.Y,D.X)/Unit,Small);
            G.Tone=Small.Tone;
        });
    }
};

static void Ground(FStrip& Strip,const FSurvey& Survey)
{
    for(int I=0;I<Strip.Count;++I)
        for(int J=0;J<Strip.Side;++J)
        {
            // A little tooth in the paper keeps the wide washes from banding.
            uint32 Speck=(uint32(Strip.First+I)*73856093u)^(uint32(J)*19349663u);
            Speck=(Speck^(Speck>>13))*0x5bd1e995u;
            const Point Q=Strip.Place(Strip.First+I,J);
            C Tone=Paint(Survey.At(Q),Q,Strip.Em,Strip.Pixel,1.5*Survey.Step);
            Tone*=.994f+.012f*float(Speck>>24)/255.f;
            Tone.A=1;
            Strip.Rows[I*Strip.Side+J]=Tone.ToFColor(false);
        }
}

// Sixteen texels along one straight line through colour space: BC7 mode 6.
// Both shared low bits stay set, which keeps opaque ink fully opaque.
static void Pack(const FColor* Source,int Stride,uint8* Out)
{
    float Texel[16][3],Mean[3]={},Spread[3][3]={};
    for(int K=0;K<16;++K)
    {
        const FColor& Dot=Source[(K>>2)*Stride+(K&3)];
        Texel[K][0]=Dot.R;
        Texel[K][1]=Dot.G;
        Texel[K][2]=Dot.B;
        for(int A=0;A<3;++A)Mean[A]+=Texel[K][A]/16.f;
    }
    for(auto& Dot:Texel)
    {
        for(int A=0;A<3;++A)Dot[A]-=Mean[A];
        for(int A=0;A<3;++A)
            for(int B=0;B<3;++B)Spread[A][B]+=Dot[A]*Dot[B];
    }
    int Widest=Spread[1][1]>Spread[0][0]?1:0;
    if(Spread[2][2]>Spread[Widest][Widest])Widest=2;
    float Axis[3]={Spread[Widest][0],Spread[Widest][1],Spread[Widest][2]};
    for(int Pass=0;Pass<3;++Pass)
    {
        float Next[3];
        for(int A=0;A<3;++A)Next[A]=Spread[A][0]*Axis[0]+Spread[A][1]*Axis[1]+Spread[A][2]*Axis[2];
        const float Most=FMath::Max3(FMath::Abs(Next[0]),FMath::Abs(Next[1]),FMath::Abs(Next[2]));
        if(Most<=0)break;
        for(int A=0;A<3;++A)Axis[A]=Next[A]/Most;
    }
    const float Length=Axis[0]*Axis[0]+Axis[1]*Axis[1]+Axis[2]*Axis[2];
    float Along[16]={},Low=0,High=0;
    if(Length>0)
    {
        for(int K=0;K<16;++K)
        {
            Along[K]=(Texel[K][0]*Axis[0]+Texel[K][1]*Axis[1]+Texel[K][2]*Axis[2])/Length;
            Low=FMath::Min(Low,Along[K]);
            High=FMath::Max(High,Along[K]);
        }
    }
    auto Seven=[](float Value){return uint64(FMath::Clamp(FMath::RoundToInt32(.5f*(Value-1.f)),0,127));};
    uint64 Near[3],Far[3];
    for(int A=0;A<3;++A)
    {
        Near[A]=Seven(Mean[A]+Low*Axis[A]);
        Far[A]=Seven(Mean[A]+High*Axis[A]);
    }
    int Index[16];
    const float Gain=High>Low?15.f/(High-Low):0.f;
    for(int K=0;K<16;++K)Index[K]=FMath::Clamp(FMath::RoundToInt32((Along[K]-Low)*Gain),0,15);
    if(Index[0]>7)
    {
        // The first index has an implied zero on top, so read the line backwards.
        for(int A=0;A<3;++A)Swap(Near[A],Far[A]);
        for(int& Entry:Index)Entry=15-Entry;
    }
    uint64 Words[2]={64ull|(127ull<<49)|(127ull<<56)|(1ull<<63),1ull|(uint64(Index[0])<<1)};
    for(int A=0;A<3;++A)Words[0]|=(Near[A]<<(7+14*A))|(Far[A]<<(14+14*A));
    for(int K=1;K<16;++K)Words[1]|=uint64(Index[K])<<(4*K);
    FMemory::Memcpy(Out,Words,16);
}
static void Settle(const FColor* Source,int Wide,int High,bool Packed,uint8* Out)
{
    if(!Packed)
    {
        FMemory::Memcpy(Out,Source,SIZE_T(Wide)*High*sizeof(FColor));
        return;
    }
    for(int Y=0;Y<High;Y+=4)
        for(int X=0;X<Wide;X+=4,Out+=16)Pack(Source+Y*Wide+X,Wide,Out);
}
// Average each two by two square. In place, a row never overtakes its source.
static void Halve(const FColor* Source,int Wide,int High,FColor* Out)
{
    for(int Y=0;Y<High/2;++Y)
        for(int X=0;X<Wide/2;++X)
        {
            const uint8* A=reinterpret_cast<const uint8*>(Source+2*Y*Wide+2*X);
            const uint8* B=A+4*Wide;
            uint8* D=reinterpret_cast<uint8*>(Out+Y*(Wide/2)+X);
            for(int K=0;K<4;++K)D[K]=uint8((int(A[K])+A[K+4]+B[K]+B[K+4]+2)>>2);
        }
}

// Print a square sheet in bands. Each is painted, packed and halved by one
// worker, so the full bitmap never has to exist.
static void Impress(FSheet& Sheet,int Side,double Em,bool Solid,TFunctionRef<void(FStrip&)> Draw)
{
    constexpr int Depth=64;
    const bool Packed=Solid && GPixelFormats[PF_BC7].Supported;
    const int64 Bytes=Packed?1:4;
    Sheet.Plate=MakeUnique<FTexturePlatformData>();
    FTexturePlatformData& Plate=*Sheet.Plate;
    Plate.SizeX=Side;
    Plate.SizeY=Side;
    Plate.SetNumSlices(1);
    Plate.PixelFormat=Packed?PF_BC7:PF_B8G8R8A8;
    TArray<uint8*,TInlineAllocator<12>> Levels;
    for(int Wide=Side;Wide>=4;Wide/=2)
    {
        auto* Mip=new FTexture2DMipMap(Wide,Wide,1);
        Plate.Mips.Add(Mip);
        Mip->BulkData.Lock(LOCK_READ_WRITE);
        Levels.Add(Mip->BulkData.Realloc(Bytes*Wide*Wide));
    }
    TArray<FColor> Small;
    Small.SetNumUninitialized(Side/2*(Side/2));
#if !UE_BUILD_SHIPPING
    TArray<uint8> Export;
    if(Side>=1024 && FParse::Param(FCommandLine::Get(),TEXT("NightSheets")))Export.SetNumUninitialized(4*Side*Side);
#endif
    ParallelFor(Side/Depth,[&](int Band)
    {
        FStrip Strip(Side,Band*Depth,Depth,Em);
        Draw(Strip);
#if !UE_BUILD_SHIPPING
        if(!Export.IsEmpty())FMemory::Memcpy(Export.GetData()+4*Band*Depth*Side,Strip.Rows.GetData(),4*Depth*Side);
#endif
        Settle(Strip.Rows.GetData(),Side,Depth,Packed,Levels[0]+Bytes*Band*Depth*Side);
        Halve(Strip.Rows.GetData(),Side,Depth,Small.GetData()+int64(Band)*(Depth/2)*(Side/2));
    },Quiet);
    for(int Level=1,Wide=Side/2;Level<Levels.Num();++Level,Wide/=2)
    {
        Settle(Small.GetData(),Wide,Wide,Packed,Levels[Level]);
        Halve(Small.GetData(),Wide,Wide,Small.GetData());
    }
    for(FTexture2DMipMap& Mip:Plate.Mips)Mip.BulkData.Unlock();
#if !UE_BUILD_SHIPPING
    if(!Export.IsEmpty())
    {
        const FString Output=FPaths::ProjectSavedDir()+(!Solid?TEXT("Crests.bgra"):Em==OpenScale?TEXT("Overview.bgra"):TEXT("Detail.bgra"));
        if(!FFileHelper::SaveArrayToFile(Export,*Output))UE_LOG(LogTemp,Error,TEXT("Could not save chart %s"),*Output);
    }
#endif
}

UTexture2D* FSheet::Lift()
{
    auto* Image=NewObject<UTexture2D>(GetTransientPackage(),NAME_None,RF_Transient);
    Image->SetPlatformData(Plate.Release());
    Image->bNotOfflineProcessed=true;
    Image->SRGB=true;
    Image->NeverStream=true;
    Image->LODGroup=TEXTUREGROUP_UI;
    Image->Filter=TF_Trilinear;
    Image->AddressX=TA_Clamp;
    Image->AddressY=TA_Clamp;
    Image->UpdateResource();
    return Image;
}

// Each district wears its own landmark as an enamel pin, drawn in the few
// bold shapes that survive at thumbnail size. Up is +Y and the pin has radius 1.
// The eight towns sit on cool enamel, the two strongholds on warm.
constexpr uint32 Fields[Pins][2]={{0x6a4597,0x30235c},{0x2f6db0,0x1a2f63},{0x2aa38f,0x0f5f63},{0x483689,0x1c1746},
                                  {0x44cfd0,0x1683a4},{0x68c0e0,0x2a6ea6},{0x34439a,0x161c4d},{0x295a9e,0x121c4e},
                                  {0xb25a86,0x4c2450},{0xcf5240,0x6d1d33}};
static void Landmark(int District,Point Q,FGlaze& G)
{
    const C Wire=FMath::Lerp(Print(Fields[District][1]),Rim,.5f);
    auto Lay=[&](double Distance,uint32 Hex){G.Inlay(Distance,Print(Hex),Wire,.04);};
    auto Dab=[&](double Distance,uint32 Hex,double Strength=1.,double Blur=0.){G.Fill(Distance,Print(Hex),Strength,Blur);};
    switch(District)
    {
        case 0: // Lantern Plaza, an amber lantern under two rain hoods
        {
            const Point K=Q-Point(0,-.28);
            Lay(Slab(Q-Point(0,-.6),{.36,.05},.02),0xc2473f);
            Lay(Slab(K,{.25,.26},.04),0xffb04a);
            Dab(Slab(K,{.13,.15},.06),0xfff3c4,.95,.14);
            for(double Post:{-.125,.125})Dab(Cord(K,{Post,-.24},{Post,.24},.014),0x8f3b35);
            Lay(Facet(Q,{{-.57,.07},{-.42,-.02},{.42,-.02},{.57,.07},{.2,.27},{-.2,.27}}),0x35bfa9);
            Dab(Cord(Q,{-.42,0},{.42,0},.018),0xffd37a);
            Lay(Slab(Q-Point(0,.32),{.14,.05}),0xffb04a);
            Lay(Facet(Q,{{-.4,.43},{-.29,.36},{.29,.36},{.4,.43},{.09,.6},{-.09,.6}}),0x63dcc0);
            Lay((Q-Point(0,.68)).Size()-.06,0xffd37a);
            break;
        }
        case 1: // Beacon Hill, the banded lighthouse
        {
            for(double Beam:{-1.,1.})Dab(Facet({Q.X*Beam,Q.Y},{{.06,.4},{.95,.74},{.95,.18}}),0xffe9a6,.5);
            const double Tower=Facet(Q,{{-.23,-.6},{.23,-.6},{.13,.26},{-.13,.26}});
            Lay(Tower,0xfff1d6);
            for(double Band:{-.3,.06})Dab(FMath::Max(Tower,FMath::Abs(Q.Y-Band)-.09),0xf25b52);
            Lay(Slab(Q-Point(0,.28),{.2,.035}),0x39406e);
            Lay(Slab(Q-Point(0,.4),{.11,.09}),0xffdb78);
            Lay(Facet(Q,{{-.19,.49},{.19,.49},{0,.7}}),0xf25b52);
            Lay(Oval(Q-Point(0,-.94),{.95,.5}),0x5dc08c);
            break;
        }
        case 2: // Koi Gardens, two carp streamers on a gilt pole
        {
            Lay(Cord(Q,{-.5,-.72},{-.5,.6},.03),0xffd37a);
            Lay((Q-Point(-.5,.62)).Size()-.07,0xffd37a);
            auto Koi=[&](Point Nose,double Size,uint32 Dye)
            {
                const Point K=(Q-Nose)/Size;
                const double U=FMath::Clamp(K.X/.8,0.,1.),Spine=.05*sin(5.*U);
                const double Girth=.17-.1*U+.1*sin(UE_DOUBLE_PI*FMath::Pow(U,.75));
                const double Flank=FMath::Max3(FMath::Abs(K.Y-Spine)-Girth,-K.X,K.X-.8);
                const double Fluke=Facet(K-Point(0,-.048),{{.72,0},{1.14,.27},{1.,0},{1.14,-.27}});
                Dab(Cord(Q,{-.5,Nose.Y},Nose,.014),0xfff1d6);
                Lay(Size*FMath::Min(Flank,Fluke),Dye);
                Dab(Size*FMath::Max(Flank,K.X-.2),0xfff1d6);
                Dab(Size*FMath::Max(Flank,Oval(K-Point(.44,.13),{.11,.08})),0xfff1d6);
                Dab(Size*FMath::Max(Flank,Oval(K-Point(.67,-.06),{.08,.06})),0xfff1d6);
                Dab(Size*((K-Point(.12,.06)).Size()-.05),0x1b2247);
            };
            Koi({-.37,.27},.86,0xff6a55);
            Koi({-.37,-.29},.68,0x3f8fd8);
            break;
        }
        case 3: // Night Market, paper lanterns on a sagging line
        {
            Dab(.92*FMath::Abs(Q.Y-.46-.24*Q.X*Q.X)-.018,0xf6dca8);
            for(double Hook:{-.53,.53})
            {
                const Point K=Q-Point(Hook,.24);
                Dab(Cord(K,{0,.1},{0,.28},.014),0xf6dca8);
                Lay(Oval(K,{.15,.16}),0xffb04a);
                Dab(Oval(K,{.07,.08}),0xfff0b4,.9,.08);
            }
            const Point K=Q-Point(0,-.13);
            const double Shade=Oval(K,{.4,.35});
            Dab(Cord(K,{0,.3},{0,.6},.016),0xf6dca8);
            Lay(Cord(K,{0,-.42},{0,-.57},.03),0xffd37a);
            Lay(Slab(K,{.16,.41},.02),0xffd37a);
            Lay(Shade,0xf2493f);
            Dab(Oval(K-Point(-.08,.05),{.2,.18}),0xff9d62,.75,.22);
            for(double Rib:{-.2,-.02,.16})Dab(FMath::Max(Shade,FMath::Abs(K.Y-Rib)-.012),0xb3283a,.85);
            break;
        }
        case 4: // Sunwash, a striped parasol
        {
            Dab((Q-Point(.42,.42)).Size()-.2,0xfff0a8,.4,.16);
            Dab((Q-Point(.42,.42)).Size()-.14,0xffe68a);
            const Point K=Turn(Q-Point(-.1,-.06),-.2);
            Lay(Cord(K,{0,-.6},{0,.5},.03),0xfff1d6);
            const double Dome=FMath::Max(Oval(K,{.58,.46}),-K.Y);
            const double Bow=.58*FMath::Sqrt(FMath::Max(.01,1.-FMath::Square(K.Y/.46)));
            const double Gore=2.5*(K.X/Bow+1.);
            Lay(Dome,0xfff1d6);
            Dab(Dome,0xf96355,FMath::Clamp(.5+sin(UE_DOUBLE_PI*Gore)*Bow/(2.5*UE_DOUBLE_PI*G.Pixel),0.,1.));
            Lay(Oval(Q-Point(0,-1.02),{1.2,.52}),0xf8dfa6);
            break;
        }
        case 5: // Windward, the mill
        {
            const double Tower=Facet(Q,{{-.24,-.76},{.24,-.76},{.14,.1},{-.14,.1}});
            Lay(Tower,0xfff1d6);
            Dab(FMath::Max(Tower,FMath::Abs(Q.Y+.3)-.045),0x2ba79b);
            Dab(Slab(Q-Point(0,-.58),{.065,.11},.05),0x5b3d55);
            Lay(FMath::Max(Oval(Q-Point(0,.08),{.2,.24}),.08-Q.Y),0x2ba79b);
            for(int Sail=0;Sail<4;++Sail)
            {
                const Point K=Turn(Q-Point(0,.16),-.38-Sail*.5*UE_DOUBLE_PI);
                const double Cloth=Slab(K-Point(.38,.09),{.21,.075});
                Lay(Cloth,0xfff7e3);
                Dab(FMath::Max(Cloth,.47-K.X),0xf4594f);
                Dab(Cord(K,{0,0},{.61,0},.02),0x6b3b3a);
            }
            Lay((Q-Point(0,.16)).Size()-.065,0xffd37a);
            break;
        }
        case 6: // Saltglass, three gilt-banded crystals
        {
            auto Prism=[&](Point Foot,double Lean,double Rise,double Girth,uint32 Bright,uint32 Shade)
            {
                const Point K=Turn(Q-Foot,-Lean);
                const double Shape=Facet(K,{{-.8*Girth,0},{.8*Girth,0},{Girth,Rise-1.6*Girth},{0,Rise},{-Girth,Rise-1.6*Girth}});
                Lay(Shape,Bright);
                Dab(FMath::Max(Shape,.1*Girth-K.X),Shade);
                Dab(FMath::Max(Shape,FMath::Abs(K.Y-.36*Rise)-.03),0xffd37a);
            };
            Prism({-.17,-.6},.42,.88,.14,0xc6a8ff,0x8a68df);
            Prism({.17,-.6},-.4,.8,.13,0x9cc8ff,0x4f83dc);
            Prism({0,-.64},0,1.32,.19,0x9bfff2,0x37b8cc);
            Lay(Oval(Q-Point(0,-.76),{.56,.22}),0x5262a6);
            break;
        }
        case 7: // Moon Steps, the armillary on its dais
        {
            for(int Tread=0;Tread<3;++Tread)
                Lay(Slab(Q-Point(0,-.68+.13*Tread),{.5-.13*Tread,.065}),Tread==1?0xf9e3b0:0x2c9c97);
            const Point K=Q-Point(0,.17);
            const double Moon=K.Size()-.29;
            Lay(Cord(K,{0,-.5},{0,-.2},.035),0xd79a4e);
            // Each ring passes behind the moon, then across the front of it.
            auto Orbits=[&](double Face)
            {
                const Point A=Turn(K,.42),B=Turn(K,-.62);
                Lay(FMath::Max(FMath::Abs(Oval(A,{.6,.2}))-.024,Face*A.Y),0xffd37a);
                Lay(FMath::Max(FMath::Abs(Oval(B,{.53,.17}))-.022,Face*B.Y),0x7af0cf);
            };
            Orbits(-1);
            Lay(Moon,0xffd27a);
            Dab(FMath::Max(Moon,.3-(K-Point(-.09,.09)).Size()),0xef9a4b,.8);
            Dab((K-Point(-.1,.1)).Size()-.09,0xfff6cf,.9,.16);
            Orbits(1);
            break;
        }
        case 8: // Pearl Keep, a pearl held in a scallop above the battlements
        {
            const Point K=Q-Point(0,-.44);
            const double A=atan2(K.X,K.Y),Far=K.Size(),Groove=cos(7.5*A);
            const double Shell=FMath::Max(Far-.86-.05*FMath::Abs(Groove),(FMath::Abs(A)-1.02)*Far);
            Lay(Shell,0xffd8cc);
            Dab(FMath::Max(Shell,Far-.42),0xf6a9b4,.7,.3);
            Dab(FMath::Max(Shell,FMath::Abs(Groove)*Far/7.5-.012),0xcf7f97);
            double Wall=Slab(Q-Point(0,-.55),{.5,.12});
            for(double Merlon:{-.42,-.21,0.,.21,.42})Wall=FMath::Min(Wall,Slab(Q-Point(Merlon,-.41),{.06,.07}));
            Lay(Wall,0x8fa6dc);
            Dab(Slab(Q-Point(0,-.58),{.08,.13},.07),0x2a2350);
            const Point Orb=Q-Point(0,-.08);
            const double Pearl=Orb.Size()-.21;
            Lay(Pearl,0xfffaf2);
            Dab(FMath::Max(Pearl,.21-(Orb-Point(-.08,.08)).Size()),0xc8b6ea,.85);
            Dab((Orb-Point(-.07,.08)).Size()-.05,0xffffff,1.,.06);
            Lay(Oval(Q-Point(0,-1.),{.98,.38}),0x5b6fb8);
            break;
        }
        default: // Sun Citadel, the great bell in its gate
        {
            const double A=atan2(Q.X,Q.Y),Far=Q.Size();
            Dab(-cos(8.*A)*Far/8.,0xffb45e,.5);
            auto Arch=[&](double Half){return FMath::Max(Point(Q.X,FMath::Max(Q.Y-.08,0.)).Size()-Half,-.68-Q.Y);};
            Dab(Arch(.42),0x5c1830);
            Lay(FMath::Max(Arch(.58),-Arch(.42)),0xfff1d6);
            Lay(Facet(Q,{{-.09,.45},{.09,.45},{.13,.72},{-.13,.72}}),0x35bfa9);
            const Point K=Q-Point(0,-.12);
            const double Bell=FMath::Min(Oval(K-Point(0,.1),{.2,.24}),Facet(K,{{-.2,.12},{.2,.12},{.29,-.24},{-.29,-.24}}));
            Lay(Cord(K,{0,.3},{0,.5},.03),0x8f5a2e);
            Lay((K-Point(0,-.34)).Size()-.07,0xd98a2b);
            Lay(Bell,0xffc24a);
            Dab(FMath::Max(Bell,.07-K.X),0xe2912f,.8);
            Dab(FMath::Max(Bell,FMath::Abs(K.X+.1)-.03),0xfff0b4,.9);
            Lay(Slab(K-Point(0,-.25),{.33,.045},.03),0xffd98a);
            Lay(Slab(Q-Point(0,-.74),{.7,.08},.02),0x35a7b5);
        }
    }
}

static void Medallion(int District,Point Q,FGlaze& G)
{
    const double Radius=Q.Size();
    const C Core=Print(Fields[District][0]),Edge=Print(Fields[District][1]);
    G.Fill(-1.,FMath::Lerp(Core,Edge,Ease(.1,.95,(Q-Point(-.15,.25)).Size())));
    Landmark(District,Q,G);
    // A sliver of reflected sky, then the gilt ring lit from the same corner.
    G.Fill(FMath::Max(Radius-.74,.84-(Q-Point(.16,-.22)).Size()),Cream,.16);
    const double Sheen=.5+.35*(Q.Y-Q.X)/FMath::Max(Radius,.01);
    G.Fill(.8-Radius,Rim);
    G.Fill(FMath::Abs(Radius-.87)-.05,FMath::Lerp(Print(0xb5722f),Print(0xffe7a8),float(Sheen)));
    G.Body=float(FMath::Clamp(.5+(1.-Radius)/G.Pixel,0.,1.));
}

static void Windrose(Point Q,FGlaze& G)
{
    const double Radius=Q.Size(),Bearing=atan2(Q.X,Q.Y);
    G.Fill(Radius-.7,Rim,.34);
    G.Fill(FMath::Abs(Radius-.68)-.016,Cream,.85);
    G.Fill(FMath::Abs(Radius-.59)-.009,Cream,.55);
    auto Points=[&](double Shift,double Reach,double Half,uint32 Bright,uint32 Shade,bool Main)
    {
        const double Quarter=.5*UE_DOUBLE_PI,Turned=(Bearing-Shift)/Quarter;
        const double Arm=FMath::RoundToDouble(Turned),A=(Turned-Arm)*Quarter;
        const Point K(Radius*cos(A),Radius*sin(A));
        const double Flank=(FMath::Abs(K.Y)-Half*(1.-K.X/Reach))*Reach/Point(Reach,Half).Size();
        const bool North=Main && Arm==0;
        const uint32 Dye=K.Y<0?(North?0xff8a74:Bright):(North?0xd84a55:Shade);
        G.Inlay(FMath::Max(Flank,Radius-Reach),Print(Dye),Rim,.03);
    };
    Points(.25*UE_DOUBLE_PI,.6,.15,0xd9c79a,0x7d7192,false);
    Points(0,.94,.17,0xfff3d6,0x93819f,true);
    G.Inlay(Radius-.085,Gold,Rim,.03);
    G.Fill(Radius-.035,Rim);
}

// A lantern skiff for the empty corner of the sea.
static void Skiff(Point Q,FGlaze& G)
{
    const double Hull=Facet(Q,{{-.9,-.16},{-.55,-.3},{.4,-.32},{.98,-.06},{.64,-.58},{-.58,-.58}});
    const double Main=Facet(Q,{{.08,.84},{.66,.5},{.6,-.2},{.08,-.24}});
    const double Jib=Facet(Q,{{-.04,.66},{-.5,.3},{-.58,-.18},{-.04,-.24}});
    const double Sails=FMath::Min(Main,Jib);
    G.Fill(Hull,Foam);
    G.Fill(FMath::Max(Hull,FMath::Abs(Q.Y+.42-.06*Q.X)-.016),Deep);
    G.Fill(Cord(Q,{.02,-.3},{.02,.9},.02),Foam);
    G.Fill(Sails,Foam,.86);
    for(double Batten:{0.,.2,.4})G.Fill(FMath::Max(Sails,FMath::Abs(Q.Y-Batten-.12*FMath::Abs(Q.X))-.012),Deep,.7);
    G.Fill(Cord(Q,{.9,-.12},{.9,.2},.014),Foam);
    G.Fill((Q-Point(.9,.06)).Size()-.085,Gold);
    for(int K=0;K<2;++K)
    {
        const double Swell=FMath::Abs(Q.Y+.72+.15*K-.035*sin(9.*Q.X+2.*K))-.017;
        G.Fill(FMath::Max(Swell,FMath::Abs(Q.X-.04)-(.95-.35*K)),Foam,.8);
    }
}

// Each climate in miniature. These glaze the painted ground, so the country
// stays one picture and nothing here outranks a marker.
static void Country(int Region,Point Q,FGlaze& G)
{
    const C Ground=G.Tone;
    auto Wash=[&](double Distance,uint32 Hex,double Strength=.85){G.Fill(Distance,FMath::Lerp(Ground,Print(Hex),.74f),Strength);};
    auto Pen=[&](double Distance,double Strength=.55){G.Fill(Distance,Ground*Crag,Strength);};
    switch(Region)
    {
        case 0: // Tea, clipped into long round hedges
        {
            const Point K=Q+Point(0,.8);
            const double A=atan2(K.X,K.Y),Far=K.Size();
            for(int Row=2;Row>=0;--Row)
            {
                const double Arc=.66+.36*Row;
                const double Hedge=FMath::Max(FMath::Abs(Far-Arc)-.1-.03*cos((18.+8.*Row)*A),(FMath::Abs(A)-.76)*Far);
                Pen(Hedge-.05);
                Wash(Hedge,0x2e8f5c);
                Wash(FMath::Max(Hedge,Arc+.02-Far),0x9ad67a,.7);
            }
            break;
        }
        case 1: // Firs with the night's snow still on them
        {
            constexpr double Firs[][3]={{-.52,-.08,.72},{.5,-.02,.76},{0,-.3,1.}};
            for(const auto& Fir:Firs)
            {
                const Point K=(Q-Point(Fir[0],Fir[1]))/Fir[2];
                const double Tree=Fir[2]*FMath::Min(Facet(K,{{-.36,-.4},{.36,-.4},{0,.34}}),Facet(K,{{-.27,.02},{.27,.02},{0,.68}}));
                Pen(Tree-.06);
                Wash(Tree,0x44669c);
                Wash(FMath::Max(Tree,Fir[2]*(K.X+.04)),0xffffff,.3);
                Wash(FMath::Max(Tree,Fir[2]*(.3-K.Y)),0xffffff,.95);
            }
            break;
        }
        case 2: // A cherry in full flower
        {
            auto Puff=[&](double X,double Y,double Radius){return (Q-Point(X,Y)).Size()-Radius;};
            const double Crown=FMath::Min3(Puff(-.36,.06,.38),Puff(.36,.02,.36),Puff(.02,.36,.44));
            Pen(Cord(Q,{0,-.78},{.03,-.1},.05),.75);
            Pen(Crown-.06);
            Wash(Crown,0xf27aa6);
            Wash(FMath::Max(Crown,Puff(-.14,.4,.32)),0xffcfdd,.8);
            break;
        }
        case 3: // Maples, the near one already red
        {
            constexpr double Maples[][3]={{.46,-.1,.66},{-.18,0,1.}};
            for(const auto& Tree:Maples)
            {
                const Point K=(Q-Point(Tree[0],Tree[1]))/Tree[2];
                const double Crown=Tree[2]*FMath::Min(Oval(K-Point(0,-.02),{.46,.4}),Facet(K,{{-.34,.16},{.34,.16},{0,.78}}));
                Pen(Tree[2]*Cord(K,{0,-.85},{0,-.2},.055),.75);
                Pen(Crown-.06);
                Wash(Crown,Tree[2]<1.?0xf0a040:0xdb4f33);
                Wash(FMath::Max(Crown,Tree[2]*((K-Point(-.16,.18)).Size()-.24)),0xffbe6c,.6);
            }
            break;
        }
        case 4: // Two walking dunes and an agave
        {
            constexpr double Dunes[][3]={{.38,.36,.52},{-.16,-.06,.84}};
            for(const auto& Dune:Dunes)
            {
                const Point K=(Q-Point(Dune[0],Dune[1]))/Dune[2];
                const double Back=Oval(K,{1.,.62}),Hollow=Oval(K-Point(.16,-.36),{1.02,.56});
                Wash(Dune[2]*FMath::Max(Back,-Hollow),0xb8692c,.6);
                Pen(Dune[2]*FMath::Max(FMath::Abs(Back)-.035,.1-K.Y),.6);
                Wash(Dune[2]*FMath::Max3(Back+.05,-Hollow,K.X+.1),0xffe3a4,.6);
            }
            double Agave=1e9;
            for(int Leaf=-2;Leaf<=2;++Leaf)
                Agave=FMath::Min(Agave,Cord(Q,{.5,-.66},Point(.5,-.66)+Point(sin(.55*Leaf),cos(.55*Leaf))*.34,.04));
            Pen(Agave-.03,.5);
            Wash(Agave,0x6f9a62);
            break;
        }
        case 5: // Long grass laid over by the wind
        {
            for(int Blade=0;Blade<6;++Blade)
            {
                const double Rise=.62+.2*sin(2.1*Blade);
                const Point Foot(-.72+.23*Blade,-.52+.08*cos(1.7*Blade)),Knee=Foot+Point(.07,.55*Rise),Tip=Foot+Point(.4,Rise);
                const double Stalk=FMath::Min(Cord(Q,Foot,Knee,.045),Cord(Q,Knee,Tip,.035));
                Pen(Stalk-.035,.5);
                Wash(Stalk,Blade%2?0xf4d774:0x9f8a3a);
            }
            Wash(FMath::Max(FMath::Abs(Q.Y-.56-.08*sin(4.6*Q.X))-.025,FMath::Abs(Q.X+.06)-.8),0xfff6d2,.7);
            break;
        }
        case 6: // Salt crystals
        {
            constexpr double Prisms[][4]={{-.36,.3,.82,.15},{.38,-.26,.74,.14},{0,0,1.24,.2}};
            for(const auto& Prism:Prisms)
            {
                const Point K=Turn(Q-Point(Prism[0],-.62),-Prism[1]);
                const double Rise=Prism[2],Girth=Prism[3],Neck=Rise-1.3*Girth;
                const double Shape=Facet(K,{{-Girth,0},{Girth,0},{Girth,Neck},{0,Rise},{-Girth,Neck}});
                Pen(Shape-.05,.5);
                Wash(Shape,0xe4fbff);
                Wash(FMath::Max(Shape,-K.X),0x6db7dc,.75);
            }
            break;
        }
        default: // Lamp mushrooms
        {
            constexpr double Caps[][3]={{.44,-.14,.62},{-.2,0,1.}};
            for(const auto& Cap:Caps)
            {
                const double Size=Cap[2];
                const Point K=(Q-Point(Cap[0],Cap[1]))/Size;
                const double Stem=Size*Cord(K,{0,-.74},{0,.1},.09),Hood=Size*FMath::Max(Oval(K-Point(0,.08),{.54,.48}),.08-K.Y);
                G.Fill(Size*((K-Point(0,.2)).Size()-.5),Print(0xc9b6ff),.36,.5);
                Pen(Stem-.04,.5);
                Wash(Stem,0xeee4ff);
                Pen(Hood-.06);
                Wash(Hood,0x7f5fd6);
                for(const Point& Spot:{Point(-.2,.3),Point(.12,.38),Point(.28,.2)})Wash(Size*((K-Spot).Size()-.075),0xcafff2,1.);
            }
        }
    }
}

// A gabled house a few strokes high, for people who live between the towns.
static void Cottage(Point Q,const C& Dye,FGlaze& G)
{
    const double Gable=Facet(Q,{{-2.3,-1.7},{0,-1.7},{0,-.1},{-1.15,1.4},{-2.3,-.1}});
    const double Flank=Slab(Q-Point(1.15,-.9),{1.15,.8});
    const double Roof=Facet(Q,{{-1.25,1.7},{1.4,1.7},{2.75,-.25},{.1,-.25}});
    G.Fill(Slab(Q-Point(.5,-1.9),{2.7,.7},.6),Dusk,.4,.9);
    G.Fill(FMath::Min3(Gable,Flank,Roof)-.42,Outline,.9);
    G.Fill(Gable,Cream);
    G.Fill(Flank,FMath::Lerp(Cream,Dusk,.32f));
    G.Fill(Slab(Q-Point(-1.15,-1.15),{.42,.55}),Print(0xff9d3c));
    G.Fill(Roof,Dye);
    G.Fill(FMath::Max(Roof,1.1-Q.Y),Dawn,.35);
}

// One solid seen from above. Its edges run along the solid's own three axes.
struct FPlan
{
    Point At,Across[3];
    double Half[3],Reach=0;
    float Top;
    int Edges=0;
    C Dye;

    FPlan(const FNightBlock& Block,const C& Pigment):At(Block.Center),Top(float(Block.Center.Z)),Dye(Pigment)
    {
        const FVector Arms[]={Block.Rotation.GetAxisX()*Block.Extent.X,Block.Rotation.GetAxisY()*Block.Extent.Y,
                              Block.Rotation.GetAxisZ()*Block.Extent.Z};
        for(const FVector& Arm:Arms)
        {
            Top+=float(FMath::Abs(Arm.Z));
            const double Length=Arm.Size2D();
            if(Length<.01)continue;
            const Point Edge(-Arm.Y/Length,Arm.X/Length);
            Across[Edges]=Edge;
            Half[Edges]=0;
            for(const FVector& Other:Arms)Half[Edges]+=FMath::Abs(Point(Other)|Edge);
            ++Edges;
            Reach+=Length;
        }
    }
    double Gap(Point Q) const
    {
        double Most=-1e9;
        for(int K=0;K<Edges;++K)Most=FMath::Max(Most,FMath::Abs(Q|Across[K])-Half[K]);
        return Most;
    }
};
struct FRoof{Point At,Along,Half;C Dye;};
struct FStone{Point At,Along,Half;};
struct FHome{Point At;double Radius;C Dye;};

// Trees and boulders break like walls do, so they come as panels too. Two
// parts of their own keep the forest from being drawn as a sea of tiny houses.
constexpr ENightPart Bole=ENightPart(64),Boulder=ENightPart(65);

FScenery::FScenery(const ANightIsland& Island):Blocks(Island.Obstacles),Doors(Island.Passages)
{
    Parts.Reserve(Island.Architecture.Panels.Num());
    for(const FNightPanel& Panel:Island.Architecture.Panels)
        Parts.Add(!Panel.Wild?Panel.Type:Panel.Type==ENightPart::Timber?Bole:Boulder);
}

// Sorts bare collision back into the things a map maker would draw.
struct FWorks
{
    TArray<FPlan> Plans;
    TArray<FRoof> Roofs;
    TArray<FTree> Trees;
    TArray<FStone> Stones;
    TArray<FHome> Homes;

    explicit FWorks(const FScenery& Scenery)
    {
        const auto& Towns=ANightIsland::Places();
        const auto& Lots=NightReach::Lots();
        TBitArray<> Lived(false,Lots.Num());
        // The first eight towns are built from shops, the rest from panels.
        auto Village=[&](Point Q)
        {
            for(int K=0;K<FMath::Min(8,Towns.Num());++K)
                if((Q-Towns[K].At).SizeSquared()<FMath::Square(Towns[K].Flatten+60.))return K;
            return int(INDEX_NONE);
        };
        auto Plot=[&](Point Q)
        {
            int Best=INDEX_NONE;
            double Least=1e18;
            for(int K=0;K<Lots.Num();++K)
            {
                const double Gap=(Q-Point(Lots[K].Origin)).SizeSquared();
                if(Gap<Least && Gap<FMath::Square(Lots[K].Radius+150.)){Least=Gap;Best=K;}
            }
            return Best;
        };
        for(const FNightBlock& Block:Scenery.Blocks)
        {
            const Point At(Block.Center);
            const bool Owned=Scenery.Parts.IsValidIndex(Block.Panel);
            const ENightPart Part=Owned?Scenery.Parts[Block.Panel]:ENightPart::Masonry;
            if(Part==Bole)
            {
                Trees.Add(Crown(Block));
                continue;
            }
            if(Part==Boulder)
            {
                // Only one that hides a crouching fighter is worth the ink.
                if(Block.Center.Z+Block.Extent.Z-ANightIsland::Height(At.X,At.Y)>120.)
                    Stones.Add({At,Point(Block.Rotation.GetAxisX()).GetSafeNormal(),Point(Block.Extent)*1.4});
                continue;
            }
            const int Lot=NightReach::Clearance(At)<150.f?Plot(At):int(INDEX_NONE);
            // Loose blocks belong to the centrepieces of the first eight towns,
            // which have a roundel to stand for them.
            if(!Owned && Lot<8)continue;
            Plans.Emplace(Block,Pigment(Block,Part));
            if(Lot>=Pins)Lived[Lot]=true;
        }
        int Shops[8]={};
        for(const FNightPassage& Door:Scenery.Doors)
        {
            const Point At(Door.Center),Along=Point(Door.Forward).GetSafeNormal(),Across(-Along.Y,Along.X);
            const int Town=Village(At);
            if(Town==INDEX_NONE)continue;
            const C Dye=Print(Glazes[(Town+Shops[Town]++)%8]);
            // A shop rebuilt out of panels already has a truer plan.
            if(Plans.ContainsByPredicate([&](const FPlan& Plan){return Plan.Gap(At-Plan.At)<0;}))continue;
            // The passage and its cache carry the plan of the shop around them.
            const double Width=FMath::Clamp(FMath::Abs((Point(Door.Item)-At)|Across)/.47,250.,520.);
            const double Depth=FMath::Clamp(Door.Half-113.,200.,400.);
            Roofs.Add({At,Along,Point(Depth+77.,Width+64.),Dye});
        }
        for(int K=Pins;K<Lots.Num();++K)
        {
            const Point At(Lots[K].Origin);
            if(Lived[K])Homes.Add({At,double(Lots[K].Radius),Print(Tiles[NightReach::Climate(At).Region()])});
        }
        Plans.Sort([](const FPlan& A,const FPlan& B){return A.Top<B.Top;});
        Homes.Sort([](const FHome& A,const FHome& B){return A.At.X>B.At.X;});
    }

    // A trunk is all that stands in the way of a shot. The leaves above it
    // spread about twelve times as wide.
    static FTree Crown(const FNightBlock& Trunk)
    {
        const Point At(Trunk.Center),Nose=Point(Trunk.Rotation.GetAxisX()).GetSafeNormal();
        FTree Tree{At,{},12.*Trunk.Extent.X,C::White};
        for(int K=0;K<3;++K)Tree.Puffs[K]=Turn(Nose,K*UE_DOUBLE_TWO_PI/3.)*(.38*Tree.Radius);
        // Close to a border the neighbours' trees mix in, as they do outside.
        const NightReach::FClimate Air=NightReach::Climate(At);
        double Pick=.5+atan2(Nose.Y,Nose.X)/UE_DOUBLE_TWO_PI;
        int Kin=0;
        while(Kin<7 && Pick>Air.Weight[Kin])Pick-=Air.Weight[Kin++];
        Tree.Leaf=Print(Leaves[Kin]);
        return Tree;
    }

    static C Pigment(const FNightBlock& Block,ENightPart Part)
    {
        switch(Part)
        {
            case ENightPart::Timber:return Print(0xb98a5e);
            case ENightPart::Masonry:return Print(0xd9cdb8);
            case ENightPart::Glass:return Print(0x8fd8e6);
            case ENightPart::Floor:return Print(0xcda372);
            case ENightPart::Stair:return Print(0xe2c08a);
            case ENightPart::Prop:return Print(0x8a6a58);
            case ENightPart::Roof:break;
        }
        // Tiles take the light according to the way the slab is pitched.
        const FVector E=Block.Extent;
        FVector Up=E.Z<=E.X && E.Z<=E.Y?Block.Rotation.GetAxisZ():E.X<=E.Y?Block.Rotation.GetAxisX():Block.Rotation.GetAxisY();
        if(Up.Z<0)Up=-Up;
        const float Facing=float(Point(Up)|Sunward);
        const C Dye=Print(Tiles[NightReach::Climate(Point(Block.Center)).Region()]);
        return Facing>0?FMath::Lerp(Dye,Dawn,.55f*Facing):FMath::Lerp(Dye,Outline,-.5f*Facing);
    }
};

// Walk a loosely jittered lattice from the back of the page to the front. Each
// cell is seeded by its own address, so losing a mark never reshuffles the rest.
template<class Visitor> static void Scatter(double Pitch,uint32 Salt,const Visitor& Visit)
{
    const int Reach=FMath::CeilToInt32(NightReach::Half/Pitch);
    for(int I=Reach-1;I>=-Reach;--I)
        for(int J=-Reach;J<Reach;++J)
        {
            uint32 Hash=(uint32(I)*73856093u)^(uint32(J)*19349663u)^Salt;
            Hash=(Hash^(Hash>>13))*0x5bd1e995u;
            FRandomStream Dice(int32(Hash^(Hash>>15)));
            const double North=I+Dice.FRandRange(.15f,.85f),East=J+Dice.FRandRange(.15f,.85f);
            Visit(Point(North,East)*Pitch,Dice);
        }
}

// Short downhill strokes wherever the ground is too steep to climb.
struct FNick{Point At,Fall;double Load;};
static TArray<FNick> Hatch(const FSurvey& Survey,double Em)
{
    TArray<FNick> Nicks;
    Scatter(3.4*Em,31007u,[&](Point Q,FRandomStream& Dice)
    {
        const FNode Site=Survey.At(Q);
        const double Slope=Site.Slope();
        if(Slope<.72 || Site.Shore<1.5*Em || Site.Lane<330.+2.5*Em)return;
        const double Load=Ease(.72,1.05,Slope);
        Nicks.Add({Q,Point(-Site.North,-Site.East)*(Em*(2.6+3.2*Load)*Dice.FRandRange(.8f,1.2f)/Slope),Load});
    });
    return Nicks;
}

// How far a spot keeps clear of the ten great crests and their plaques, in
// units of the open chart. Lesser named places share the room that is left.
static double Berth(Point Q,Point Margin=Point::ZeroVector)
{
    const auto& Towns=NightDestinations::Districts();
    double Room=1e9;
    for(int K=0;K<FMath::Min(Pins,Towns.Num());++K)
        Room=FMath::Min(Room,Slab(Point(Q.Y-Towns[K].At.Y,Q.X-Towns[K].At.X)/OpenScale+Point(0,13.),Point(66.,39.)+Margin));
    for(int K=Pins;K<Towns.Num();++K)
        Room=FMath::Min(Room,Slab(Point(Q.Y-Towns[K].At.Y,Q.X-Towns[K].At.X)/OpenScale,
            Point(16.,16.)+Margin));
    return Room;
}

// Find each region a stretch of its own ground wide enough to take its name.
static void Christen(FRealm (&Realms)[8],const FSurvey& Survey,const TArray<FHome>& Homes)
{
    const auto& Towns=ANightIsland::Places();
    double Best[8];
    for(double& Score:Best)Score=-1e9;
    for(double X=-164000.;X<=164000.;X+=4000.)
        for(double Y=-164000.;Y<=164000.;Y+=4000.)
        {
            const Point Q(X,Y);
            const double Room=Berth(Q,Lettering);
            if(Room<3.)continue;
            const int Region=NightReach::Climate(Q).Region();
            double Light=0;
            bool Fits=true;
            for(int K=0;K<9 && Fits;++K)
            {
                const Point Spot=Q+Point((K/3-1)*18.,(K%3-1)*44.)*OpenScale;
                const FNode Site=Survey.At(Spot);
                const C Soil=Site.Soil();
                Fits=Site.Shore>1200.f && NightReach::Climate(Spot).Weight[Region]>.34f;
                Light+=(.3*Soil.R+.59*Soil.G+.11*Soil.B)/9.;
            }
            if(!Fits)continue;
            double Yard=16.;
            for(const FHome& Home:Homes)
                Yard=FMath::Min(Yard,Slab(Point(Q.Y-Home.At.Y,Q.X-Home.At.X)/OpenScale,Lettering+Point(3.,4.)));
            const double Stray=Towns.IsValidIndex(Region)?(Q-Towns[Region].At).Size()/OpenScale:0.;
            const double Score=FMath::Min(Room,40.)+.8*Yard-.15*Stray;
            if(Score<=Best[Region])continue;
            Best[Region]=Score;
            Realms[Region]={Q,true,Light>.5};
        }
}

struct FDash{Point A,B;};
struct FMotif{Point At;double Size;int Region;};
// The country, told by a few signs that mean what they show. Whatever grows in
// stands is drawn on a real one, and tea, dunes and grass keep to the open.
static TArray<FMotif> Compose(const FSurvey& Survey,const FRealm (&Realms)[8],const TArray<FDash>& Paths)
{
    TArray<FMotif> Motifs;
    Scatter(8200.,90121u,[&](Point Q,FRandomStream& Dice)
    {
        const double Size=OpenScale*Dice.FRandRange(5.2f,6.8f);
        const int Region=NightReach::Climate(Q).Region();
        if(Region==0 || Region==4 || Region==5)
        {
            if(Survey.At(Q).Grove>.1f)return;
        }
        else
        {
            // Step over to the thickest part of whatever wood is close by.
            const Point From=Q;
            float Thickest=.16f;
            for(int K=0;K<9;++K)
            {
                const Point Spot=From+Point(K/3-1,K%3-1)*2400.;
                const float Grove=Survey.At(Spot).Grove;
                if(Grove>Thickest){Thickest=Grove;Q=Spot;}
            }
            if(Thickest<=.16f)return;
        }
        // Roads, footpaths, yards, crests and names all keep their clear ground.
        const double Girth=.8*Size;
        const FNode Site=Survey.At(Q);
        if(Site.Shore<3200.f || Site.Lane<Girth+1000. || Site.Slope()>.5f)return;
        if(NightReach::Clearance(Q)<Girth+1100. || NightReach::Climate(Q).Weight[Region]<.55f || Berth(Q)<Girth/OpenScale)return;
        for(const FRealm& Realm:Realms)
            if(Realm.Found && Slab(Point(Q.Y-Realm.At.Y,Q.X-Realm.At.X)/OpenScale,Lettering+Point(6.,6.))<0)return;
        if(Paths.ContainsByPredicate([&](const FDash& Dash){return Cord(Q,Dash.A,Dash.B,Girth)<400.;}))return;
        // Two cells can settle on the same wood. The first one keeps it.
        if(Motifs.ContainsByPredicate([&](const FMotif& Other){return (Other.At-Q).SizeSquared()<FMath::Square(.95*(Size+Other.Size));}))return;
        Motifs.Add({Q,Size,Region});
    });
    return Motifs;
}

// The easiest way on foot from every doorstep to a road. Nothing here is
// steeper than a fighter can walk, it goes around a wood where it can, and
// neighbours share the trodden part. The open chart has no room for a home
// under a crest, so the first Open paths manage without the rest.
struct FWays{TArray<TArray<Point>> All;int Open=0;};
static FWays Wander(const FSurvey& Survey,const TArray<FHome>& Homes)
{
    constexpr int Wide=512,Cells=Wide*Wide;
    constexpr double Stride=Breadth/Wide;
    struct FStride{float Cost;int Cell;};
    auto Middle=[](int Cell){return Point((Cell/Wide+.5)*Stride-NightReach::Half,(Cell%Wide+.5)*Stride-NightReach::Half);};
    auto Nearer=[](const FStride& A,const FStride& B){return A.Cost<B.Cost;};
    TArray<float> Toll,Cost;
    TArray<int> Onward;
    TArray<FStride> Edge;
    Toll.SetNumUninitialized(Cells);
    Cost.Init(MAX_flt,Cells);
    Onward.Init(INDEX_NONE,Cells);
    for(int Cell=0;Cell<Cells;++Cell)
    {
        const FNode Site=Survey.At(Middle(Cell));
        const float Slope=Site.Slope();
        Toll[Cell]=Site.Height>30.f && Slope<.95f?1.f+7.f*Slope*Slope+2.6f*Site.Grove:0.f;
        if(Toll[Cell]<=0 || Site.Lane>=600.f)continue;
        Cost[Cell]=0;
        Edge.Add({0.f,Cell});
    }
    while(Edge.Num())
    {
        FStride Here;
        Edge.HeapPop(Here,Nearer,EAllowShrinking::No);
        if(Here.Cost>Cost[Here.Cell])continue;
        for(int Way=0;Way<9;++Way)
        {
            const int DI=Way/3-1,DJ=Way%3-1,I=Here.Cell/Wide+DI,J=Here.Cell%Wide+DJ;
            if(Way==4 || FMath::Min(I,J)<0 || FMath::Max(I,J)>=Wide)continue;
            const int There=I*Wide+J;
            if(Toll[There]<=0)continue;
            const float Total=Here.Cost+.5f*(Toll[Here.Cell]+Toll[There])*(DI && DJ?1.41421356f:1.f);
            if(Total>=Cost[There])continue;
            Cost[There]=Total;
            Onward[There]=Here.Cell;
            Edge.HeapPush(FStride{Total,There},Nearer);
        }
    }

    FWays Ways;
    TArray<Point> Spot;
    TBitArray<> Worn(false,Cells);
    TArray<TArray<int>> Courses;
    Spot.SetNumUninitialized(Cells);
    for(const bool Covered:{false,true})
    {
        for(const FHome& Home:Homes)
        {
            if((Berth(Home.At)<0)!=Covered)continue;
            // Set out from whichever side of the yard faces the road.
            const int I=FMath::FloorToInt32((Home.At.X+NightReach::Half)/Stride),J=FMath::FloorToInt32((Home.At.Y+NightReach::Half)/Stride);
            int Cell=INDEX_NONE;
            float Least=MAX_flt;
            for(int K=FMath::Max(0,I-2);K<=FMath::Min(Wide-1,I+2);++K)
                for(int N=FMath::Max(0,J-2);N<=FMath::Min(Wide-1,J+2);++N)
                    if(Cost[K*Wide+N]<Least){Cell=K*Wide+N;Least=Cost[Cell];}
            if(Cell==INDEX_NONE || Least<=0)continue;
            TArray<int>& Course=Courses.AddDefaulted_GetRef();
            for(bool Joined=false;!Joined && Cell!=INDEX_NONE;Cell=Onward[Cell])
            {
                Course.Add(Cell);
                Joined=Worn[Cell];
                if(Joined)continue;
                Worn[Cell]=true;
                Spot[Cell]=Middle(Cell);
            }
            // A doorstep that is already on somebody's path needs none.
            if(Course.Num()<2)Courses.Pop();
        }
        if(!Covered)Ways.Open=Courses.Num();
    }
    for(int Pass=0;Pass<10;++Pass)
        for(const TArray<int>& Course:Courses)
            for(int K=1;K+1<Course.Num();++K)
                Spot[Course[K]]=Spot[Course[K]]*.5+(Spot[Course[K-1]]+Spot[Course[K+1]])*.25;

    for(const TArray<int>& Course:Courses)
    {
        TArray<Point>& Way=Ways.All.AddDefaulted_GetRef();
        for(int Cell:Course)Way.Add(Spot[Cell]);
    }
    return Ways;
}

static TArray<FDash> Stitch(TConstArrayView<TArray<Point>> Ways,double Dash,double Gap)
{
    TArray<FDash> Dashes;
    for(const TArray<Point>& Way:Ways)
    {
        TArray<double> Mile={0.};
        for(int K=1;K<Way.Num();++K)Mile.Add(Mile.Last()+(Way[K]-Way[K-1]).Size());
        int Leg=1;
        auto Along=[&](double Far)
        {
            while(Leg+1<Way.Num() && Mile[Leg]<Far)++Leg;
            const double Share=(Far-Mile[Leg-1])/FMath::Max(Mile[Leg]-Mile[Leg-1],1e-6);
            return FMath::Lerp(Way[Leg-1],Way[Leg],FMath::Clamp(Share,0.,1.));
        };
        for(double Far=0;Far+.4*Dash<Mile.Last();Far+=Dash+Gap)
        {
            const Point A=Along(Far),B=Along(FMath::Min(Far+Dash,Mile.Last()));
            Dashes.Add({A,B});
        }
    }
    return Dashes;
}

static void Etch(FStrip& Strip,const TArray<FNick>& Nicks)
{
    for(const FNick& Nick:Nicks)
    {
        const double Length=Nick.Fall.Size(),Nib=(.15+.2*Nick.Load)*Strip.Em;
        Strip.Stamp(Nick.At,.5*Length+.5*Strip.Em,[&](Point D,FGlaze& G)
        {
            // Pressed hard at the lip, lifted before the foot.
            const double U=FMath::Clamp((D|Nick.Fall)/(Length*Length)+.5,0.,1.);
            G.Fill((D-Nick.Fall*(U-.5)).Size()-Nib*(1.-.8*U),G.Tone*Crag,(.3+.5*Nick.Load)*(1.-.6*U));
        });
    }
}
static void Tread(FStrip& Strip,const TArray<FDash>& Dashes)
{
    const double Nib=.4*Strip.Em;
    for(const FDash& Dash:Dashes)
    {
        const Point Half=(Dash.B-Dash.A)*.5;
        Strip.Stamp(Dash.A+Half,Half.Size()+3.*Nib,[&](Point D,FGlaze& G)
        {
            const double Gap=Cord(D,-Half,Half,0.);
            G.Fill(Gap-1.9*Nib,G.Tone*Crag,.42);
            G.Fill(Gap-Nib,Cream,.92);
        });
    }
}

// The whole island on one page. Homes and country are symbols at this size.
static void Illustrate(FStrip& Strip,const TArray<FMotif>& Motifs,const TArray<FDash>& Dashes,const TArray<FHome>& Homes)
{
    for(const FMotif& Motif:Motifs)
        Strip.Vignette(Motif.At,Motif.Size,1.2,[&](Point Q,FGlaze& G){Country(Motif.Region,Q,G);});
    Tread(Strip,Dashes);
    for(const FHome& Home:Homes)
    {
        if(Berth(Home.At)<0)continue;
        // Bigger plots are hamlets, drawn as three roofs from back to front.
        constexpr double Hamlet[][2]={{-3.1,1.1},{2.7,.7},{-.3,-1.6}};
        const bool Lone=Home.Radius<1400.;
        for(int K=Lone?2:0;K<3;++K)
        {
            const Point Nudge=Lone?Point(0,0):Point(Hamlet[K][1],Hamlet[K][0])*Strip.Em;
            Strip.Vignette(Home.At+Nudge,Strip.Em,4.2,[&](Point Q,FGlaze& G){Cottage(Q,Home.Dye,G);});
        }
    }
    // Small swells keep the corners company, well beyond the last waterline.
    constexpr double Swells[][2]={{170180,148360},{141090,178900},{178900,178180},{-167270,-132360},{-126540,-174540},
                                  {179630,-112000},{114900,-179630},{-114900,178900},{-178900,113450}};
    for(const auto& Swell:Swells)
        Strip.Vignette(Point(Swell[0],Swell[1]),2180.,3.2,[&](Point Q,FGlaze& G)
        {
            for(int K=-1;K<=1;++K)
            {
                const Point Crest=Q-Point(1.8*K,-.47*FMath::Abs(K));
                G.Fill(FMath::Max(FMath::Abs(Crest.Size()-1.)-.08,-Crest.Y),Foam,.34);
            }
        });
    constexpr double Boat=18900.;
    Strip.Stamp(Point(156360.,-156360.),1.24*Boat,[&](Point D,FGlaze& G)
    {
        FGlaze Page{G.Pixel/Boat};
        Skiff(Point(D.Y,D.X)/Boat,Page);
        G.Fill(-G.Pixel,Page.Tone,.52*Page.Body);
    });
}

// The close survey. Everything here stands exactly where it stands on the
// ground, at its true size.
static void Draft(FStrip& Strip,const FSurvey& Survey,const FWorks& Works,const TArray<FDash>& Dashes)
{
    const double Em=Strip.Em;
    const Point Cast=Sunward*-110.;
    const C Rock=Print(0xa79bb8),Cleft=Print(0x55496e),Lit=Print(0xdcd2e0),Teal=Print(0x2f7f86);
    const auto& Towns=ANightIsland::Places();
    // Trodden earth ties each yard to the ground around it.
    for(const FHome& Home:Works.Homes)
        Strip.Stamp(Home.At,1.2*Home.Radius,[&](Point D,FGlaze& G){G.Fill(D.Size()-.8*Home.Radius,Dust,.34,.7*Home.Radius);});
    for(int K=0;K<FMath::Min(8,Towns.Num());++K)
    {
        const double Square=.6*Towns[K].Flatten;
        Strip.Stamp(Towns[K].At,1.3*Square,[&](Point D,FGlaze& G){G.Fill(D.Size()-Square,Dust,.8,.4*Square);});
    }
    for(const FStone& Stone:Works.Stones)
    {
        const Point Across(-Stone.Along.Y,Stone.Along.X);
        Strip.Stamp(Stone.At,Stone.Half.Size()+140.,[&](Point D,FGlaze& G)
        {
            auto Local=[&](Point Q){return Point(Q|Stone.Along,Q|Across);};
            const double Shape=Oval(Local(D),Stone.Half);
            G.Fill(Oval(Local(D-Cast*.7),Stone.Half),Dusk,.4,70.);
            G.Inlay(Shape,Rock,Cleft,.24*Em);
            G.Fill(FMath::Max(Shape,Oval(Local(D-Sunward*(.26*Stone.Half.Y)),Stone.Half*.72)),Lit,.9,40.);
        });
    }
    // Crowns run together into one canopy with a single scalloped edge, and
    // every road cuts clean through it. Shade and rim go down for all of them
    // first, so no outline crosses the leaves of a neighbour.
    const double Verge=Carriage(Em)+.8*Em,Fringe=.5*FMath::Max(Strip.Pixel,110.);
    auto Crown=[](const FTree& Tree,Point D)
    {
        double Least=1e18;
        for(const Point& Puff:Tree.Puffs)Least=FMath::Min(Least,(D-Puff).SizeSquared());
        return FMath::Sqrt(Least)-.64*Tree.Radius;
    };
    for(const FTree& Tree:Works.Trees)
        Strip.Stamp(Tree.At,1.03*Tree.Radius+220.,[&](Point D,FGlaze& G)
        {
            const double Shadow=Crown(Tree,D-Cast*1.3),Hem=Crown(Tree,D)-.3*Em;
            if(FMath::Min(Shadow,Hem)>Fringe)return;
            const double Gap=Verge-Survey.LaneAt(Tree.At+D);
            G.Fill(FMath::Max(Shadow,Gap),Dusk,.24,110.);
            G.Fill(FMath::Max(Hem,Gap),Tree.Leaf*Crag,.6);
        });
    for(const FTree& Tree:Works.Trees)
        Strip.Stamp(Tree.At,1.03*Tree.Radius+Strip.Pixel,[&](Point D,FGlaze& G)
        {
            const double Shape=Crown(Tree,D);
            if(Shape>.5*Strip.Pixel)return;
            const float Bask=float(FMath::Clamp(1.4-(D-Sunward*(.36*Tree.Radius)).Size()/(.5*Tree.Radius),0.,1.));
            const C Leaf=FMath::Lerp(FMath::Lerp(Tree.Leaf,Dusk,.2f),FMath::Lerp(Tree.Leaf,Cream,.4f),Bask);
            G.Fill(FMath::Max(Shape,Verge-Survey.LaneAt(Tree.At+D)),Leaf,.86);
        });
    Tread(Strip,Dashes);
    // One outline runs around a whole building, however many solids it has.
    for(const FPlan& Plan:Works.Plans)
        Strip.Stamp(Plan.At,Plan.Reach+190.,[&](Point D,FGlaze& G){G.Fill(Plan.Gap(D-Cast),Dusk,.2,80.);});
    for(const FPlan& Plan:Works.Plans)
        Strip.Stamp(Plan.At,Plan.Reach+Em,[&](Point D,FGlaze& G){G.Fill(Plan.Gap(D)-.42*Em,Outline);});
    for(const FPlan& Plan:Works.Plans)
        Strip.Stamp(Plan.At,Plan.Reach+Strip.Pixel,[&](Point D,FGlaze& G){G.Fill(Plan.Gap(D),Plan.Dye);});
    for(const FRoof& Roof:Works.Roofs)
    {
        const Point Across(-Roof.Along.Y,Roof.Along.X);
        Strip.Stamp(Roof.At,Roof.Half.Size()+240.,[&](Point D,FGlaze& G)
        {
            auto Local=[&](Point Q){return Point(Q|Roof.Along,Q|Across);};
            const Point Q=Local(D);
            const double Eaves=Slab(Q,Roof.Half,20.);
            G.Fill(Slab(Local(D-Cast),Roof.Half,20.),Dusk,.42,80.);
            // Pale sills mark the two open ends, so a way through reads at a glance.
            G.Fill(Slab(Point(FMath::Abs(Q.X)-Roof.Half.X-70.,Q.Y),Point(70.,130.),20.),Cream);
            const double Facing=(Q.X<0?-1.:1.)*(Roof.Along|Sunward);
            const C Pitch=Facing>0?FMath::Lerp(Roof.Dye,Dawn,float(.42*Facing)):FMath::Lerp(Roof.Dye,Outline,float(-.36*Facing));
            G.Inlay(Eaves,Pitch,Outline,.42*Em);
            G.Fill(FMath::Max(Eaves,FMath::Abs(Q.X)-.24*Em),Gold,.9);
        });
    }
    // A gilt roundel at the foot of each town's landmark, seen once you are
    // close enough for its crest to step aside.
    for(int K=0;K<FMath::Min(8,Towns.Num());++K)
        Strip.Stamp(Towns[K].At,470.,[&](Point D,FGlaze& G)
        {
            const double Gap=D.Size();
            G.Fill((D-Cast).Size()-290.,Dusk,.36,90.);
            G.Inlay(Gap-290.,Gold,Outline,.42*Em);
            G.Fill(Gap-190.,Teal);
            G.Fill(Gap-90.,Cream);
        });
}

TSharedPtr<FPrint> Sketch()
{
    auto Proof=MakeShared<FPrint>();
    const FSurvey Survey(129);
    Impress(Proof->Overview,256,OpenScale,true,[&](FStrip& Strip){Ground(Strip,Survey);});
    return Proof;
}

TSharedPtr<FPrint> Engrave(const FScenery& Scenery)
{
    const double Began=FPlatformTime::Seconds();
    auto Proof=MakeShared<FPrint>();
    constexpr int Cell=256;
    Impress(Proof->Enamel,Cell*Columns,1.,false,[&](FStrip& Strip)
    {
        for(int Row=0;Row<Strip.Count;++Row)
            for(int J=0;J<Strip.Side;++J)
            {
                const int I=Strip.First+Row,Subject=I/Cell*Columns+J/Cell;
                const Point Q=Point((J%Cell+.5)*2./Cell-1.,1.-(I%Cell+.5)*2./Cell)/Bezel;
                FGlaze Glaze{2./(Cell*Bezel)};
                if(Subject<Pins)Medallion(Subject,Q,Glaze);
                else if(Subject==Rose)Windrose(Q,Glaze);
                Glaze.Tone.A=Glaze.Body;
                Strip.Rows[Row*Strip.Side+J]=Glaze.Tone.ToFColor(false);
            }
    });

    FSurvey Survey(NightReach::Grid+1);
    const FWorks Works(Scenery);
    Survey.Plant(Works.Trees);
    Christen(Proof->Realms,Survey,Works.Homes);
    const FWays Ways=Wander(Survey,Works.Homes);
    const auto OpenDashes=Stitch(MakeArrayView(Ways.All).Left(Ways.Open),2.4*OpenScale,2.*OpenScale);
    const auto FootDashes=Stitch(Ways.All,3.*FootScale,2.4*FootScale);
    const auto Motifs=Compose(Survey,Proof->Realms,OpenDashes);
    const auto OpenNicks=Hatch(Survey,OpenScale),FootNicks=Hatch(Survey,FootScale);
    const double Drawn=FPlatformTime::Seconds();
    // Without block compression both sheets halve to stay in the same memory.
    const int Fold=GPixelFormats[PF_BC7].Supported?1:2;
    Impress(Proof->Overview,2048/Fold,OpenScale,true,[&](FStrip& Strip)
    {
        Ground(Strip,Survey);
        Etch(Strip,OpenNicks);
        Illustrate(Strip,Motifs,OpenDashes,Works.Homes);
    });
    Impress(Proof->Detail,4096/Fold,FootScale,true,[&](FStrip& Strip)
    {
        Ground(Strip,Survey);
        Etch(Strip,FootNicks);
        Draft(Strip,Survey,Works,FootDashes);
    });
    UE_LOG(LogTemp,Display,TEXT("Night chart printed at %d and %d px, %d solids, %d trees, %d boulders, %d homes, %d paths, %d signs, survey %.0f ms, total %.0f ms"),
        2048/Fold,4096/Fold,Works.Plans.Num(),Works.Trees.Num(),Works.Stones.Num(),Works.Homes.Num(),Ways.All.Num(),Motifs.Num(),
        1000.*(Drawn-Began),1000.*(FPlatformTime::Seconds()-Began));
    return Proof;
}
}
